#define _POSIX_C_SOURCE 200809L

#include "monitor.h"
#include "deadlock.h"
#include "logger.h"
#include "common/utils.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#define CHECK_PERIOD_MS 50   // Izleyicinin kontrol araligi
#define CONFIRM_CHECKS 3     // Kilitlenmenin kesinlesmesi icin gereken ardisik kontrol sayisi
#define BLOCKED_LIMIT_S 0.5  // Bu sureyi asan beklemeler [BLOCKED] olarak raporlanir
#define LOCK_SLICE_MS 10     // Iptal edilebilir kilitlerde bayrak kontrol araligi

static SystemState state;
static MonitorStats stats;
static pthread_mutex_t state_mutex = PTHREAD_MUTEX_INITIALIZER;
static __thread int self = -1; // Cagiran is parcaciginin tablo indeksi

static pthread_t monitor_thread;
static int monitor_running = 0; // state_mutex ile korunur
static int shutting_down = 0;   // state_mutex ile korunur
static int recover_enabled = 1;

// Monotonik saat ile saniye cinsinden zaman damgasi doner
static double now_seconds(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

// Izleme durumunu, istatistikleri ve kapanis bayragini sifirlar
void monitor_init(void)
{
    pthread_mutex_lock(&state_mutex);
    memset(&state, 0, sizeof(state));
    memset(&stats, 0, sizeof(stats));
    shutting_down = 0;
    pthread_mutex_unlock(&state_mutex);
}

// Yeni bir mutex kaynagini izleme tablosuna ekler ve kaynak ID'sini doner
int monitor_add_resource(pthread_mutex_t *mutex, const char *name)
{
    int id = -1;

    pthread_mutex_lock(&state_mutex);
    if (state.resource_count < MAX_RESOURCES)
    {
        id = state.resource_count++;
        ResourceInfo *r = &state.resources[id];
        snprintf(r->name, NAME_LEN, "%s", name);
        r->mutex = mutex;
        r->holder = -1;
    }
    pthread_mutex_unlock(&state_mutex);
    return id;
}

// Calisan thread'i ve bagli oldugu tamponlari izleme tablosuna kaydeder
void monitor_register_thread(const char *name, int input, int output)
{
    pthread_mutex_lock(&state_mutex);
    if (state.thread_count < MAX_THREADS)
    {
        self = state.thread_count++;
        ThreadInfo *t = &state.threads[self];
        snprintf(t->name, NAME_LEN, "%s", name);
        t->active = 1;
        t->input = input;
        t->output = output;
    }
    pthread_mutex_unlock(&state_mutex);

    if (self < 0)
        log_event("ERROR", "%s izlenemiyor: tablo dolu", name);
}

// Sonlanan thread'i aktif olmaktan cikarir
void monitor_unregister_thread(void)
{
    if (self < 0)
        return;
    pthread_mutex_lock(&state_mutex);
    state.threads[self].active = 0;
    pthread_mutex_unlock(&state_mutex);
}

// Mevcut thread'in adini doner (yalnizca kayitta yazildigi icin kilitsiz okunur)
const char *monitor_thread_name(void)
{
    return self >= 0 ? state.threads[self].name : "?";
}

// Bekleme baslangicini kaydeder (state_mutex tutulurken cagrilir)
static void begin_wait(WaitKind kind, int resource, int cancellable)
{
    if (self < 0)
        return;
    ThreadInfo *t = &state.threads[self];
    t->wait = kind;
    t->wait_resource = resource;
    t->wait_start = now_seconds();
    t->cancellable = cancellable;
    t->reported_blocked = 0;
    t->epoch++;
    t->wait_count++;
}

// Bekleme suresini ilgili sayaca ekler ve durumu temizler (state_mutex tutulurken cagrilir)
static void end_wait(void)
{
    if (self < 0)
        return;
    ThreadInfo *t = &state.threads[self];
    double waited = now_seconds() - t->wait_start;

    if (t->wait == WAIT_MUTEX)
        t->mutex_wait_time += waited;
    else
        t->buffer_wait_time += waited;

    t->wait = WAIT_NONE;
    t->abort_requested = 0;
    t->epoch++;
}

// Kaynak kilidini alir; cekisme, bekleme suresi ve iptal durumlarini takip eder
static int lock_resource(int resource, int cancellable)
{
    ResourceInfo *r = &state.resources[resource];

    // Once beklemeden dene; kilit mesgulse cekisme (contention) olarak say
    if (pthread_mutex_trylock(r->mutex) != 0)
    {
        pthread_mutex_lock(&state_mutex);
        r->contention++;
        begin_wait(WAIT_MUTEX, resource, cancellable);
        pthread_mutex_unlock(&state_mutex);
        log_event("WAIT", "%s waiting for Mutex %s",
                  monitor_thread_name(), r->name);

        if (!cancellable)
        {
            pthread_mutex_lock(r->mutex);
        }
        else
        {
            // Kisa sure dilimleriyle bekle ki kurtarma/kapanis iptali fark edilebilsin
            for (;;)
            {
                struct timespec limit;
                clock_gettime(CLOCK_REALTIME, &limit);
                limit.tv_nsec += LOCK_SLICE_MS * 1000000L;
                if (limit.tv_nsec >= 1000000000L)
                {
                    limit.tv_sec++;
                    limit.tv_nsec -= 1000000000L;
                }

                if (pthread_mutex_timedlock(r->mutex, &limit) != ETIMEDOUT)
                    break;

                pthread_mutex_lock(&state_mutex);
                int cancel = shutting_down ||
                             (self >= 0 && state.threads[self].abort_requested);
                if (cancel)
                    end_wait();
                pthread_mutex_unlock(&state_mutex);
                if (cancel)
                    return -1;
            }
        }

        pthread_mutex_lock(&state_mutex);
        end_wait();
    }
    else
    {
        pthread_mutex_lock(&state_mutex);
    }

    r->holder = self;
    pthread_mutex_unlock(&state_mutex);
    log_event("LOCK", "%s acquired Mutex %s", monitor_thread_name(), r->name);
    return 0;
}

// Normal (iptal edilemeyen) kilit alma sarmalayicisi
void monitor_lock(int resource)
{
    lock_resource(resource, 0);
}

// Kurtarma amaciyla iptal edilebilen kilit alma sarmalayicisi
int monitor_lock_cancellable(int resource)
{
    return lock_resource(resource, 1);
}

// Kilit sahibi bilgisini temizler ve mutexi serbest birakir
void monitor_unlock(int resource)
{
    ResourceInfo *r = &state.resources[resource];

    log_event("LOCK", "%s released Mutex %s", monitor_thread_name(), r->name);
    pthread_mutex_lock(&state_mutex);
    r->holder = -1;
    pthread_mutex_unlock(&state_mutex);
    pthread_mutex_unlock(r->mutex);
}

// Kosul degiskeninde beklerken kilit ve bekleme durumunu gunceller
void monitor_cond_wait(int resource, pthread_cond_t *cond, WaitKind kind)
{
    ResourceInfo *r = &state.resources[resource];

    log_event("WAIT", "%s waiting on buffer %s (%s), releases Mutex %s",
              monitor_thread_name(), r->name,
              kind == WAIT_NOT_FULL ? "full" : "empty", r->name);

    pthread_mutex_lock(&state_mutex);
    r->holder = -1; // cond_wait bekleme sirasinda mutexi birakir
    begin_wait(kind, resource, 0);
    pthread_mutex_unlock(&state_mutex);

    pthread_cond_wait(cond, r->mutex);

    pthread_mutex_lock(&state_mutex);
    end_wait();
    r->holder = self;
    pthread_mutex_unlock(&state_mutex);
}

// Cagiran thread'in uretim sayacini artirir
void monitor_count_produced(void)
{
    if (self < 0)
        return;
    pthread_mutex_lock(&state_mutex);
    state.threads[self].produced++;
    pthread_mutex_unlock(&state_mutex);
}

// Cagiran thread'in tuketim sayacini artirir
void monitor_count_consumed(void)
{
    if (self < 0)
        return;
    pthread_mutex_lock(&state_mutex);
    state.threads[self].consumed++;
    pthread_mutex_unlock(&state_mutex);
}

// BLOCKED_LIMIT_S suresini asan beklemeleri bir kez raporlar
static void report_blocked(void)
{
    char lines[MAX_THREADS][96];
    int count = 0;
    double now = now_seconds();

    pthread_mutex_lock(&state_mutex);
    for (int i = 0; i < state.thread_count; i++)
    {
        ThreadInfo *t = &state.threads[i];
        if (!t->active || t->wait == WAIT_NONE || t->reported_blocked ||
            now - t->wait_start < BLOCKED_LIMIT_S)
            continue;
        t->reported_blocked = 1;
        snprintf(lines[count++], sizeof(lines[0]),
                 "%s blocked for %.2f s on %s %s", t->name, now - t->wait_start,
                 t->wait == WAIT_MUTEX ? "Mutex" : "buffer",
                 state.resources[t->wait_resource].name);
    }
    pthread_mutex_unlock(&state_mutex);

    for (int i = 0; i < count; i++)
        log_event("BLOCKED", "%s", lines[i]);
}

// Arka planda periyodik olarak sistem kopyasi alip kilitlenme analizi ve kurtarma yapar
static void *monitor_loop(void *arg)
{
    (void)arg;
    static SystemState snapshot; // Yalnizca izleyici thread kullanir
    unsigned long seen_epoch[MAX_THREADS] = {0};
    int seen_count[MAX_THREADS] = {0};
    int reported[MAX_THREADS] = {0}; // Ayni kilitlenmenin tekrar sayilmasini onler

    for (;;)
    {
        sleep_ms(CHECK_PERIOD_MS);

        pthread_mutex_lock(&state_mutex);
        int running = monitor_running;
        snapshot = state;
        pthread_mutex_unlock(&state_mutex);
        if (!running)
            break;

        report_blocked();

        DeadlockResult result;
        deadlock_analyze(&snapshot, &result);

        // Gecici beklemeleri elemek icin thread durumu CONFIRM_CHECKS kez ayni kalmalidir
        for (int i = 0; i < snapshot.thread_count; i++)
        {
            unsigned long epoch = snapshot.threads[i].epoch;
            if (!result.deadlocked[i])
                seen_count[i] = 0;
            else if (seen_count[i] > 0 && seen_epoch[i] == epoch)
                seen_count[i]++;
            else
            {
                seen_count[i] = 1;
                reported[i] = 0;
            }
            seen_epoch[i] = epoch;
        }

        // Onay kontrolu: dongu varsa dongudekiler, yoksa tum kilitli kume
        int members = 0, unconfirmed = 0, fresh = 0;
        for (int i = 0; i < snapshot.thread_count; i++)
        {
            int relevant = result.cycle_length > 0 ? result.in_cycle[i]
                                                   : result.deadlocked[i];
            if (!relevant)
                continue;
            members++;
            if (seen_count[i] < CONFIRM_CHECKS)
                unconfirmed++;
            if (!reported[i])
                fresh++;
        }

        // Yeni kilitlenme kontrolu (ayni kumenin tekrar raporlanmasini engeller)
        int is_new = result.cycle_length > 0 ? fresh > 0 : fresh == members;
        if (members == 0 || unconfirmed > 0 || !is_new)
            continue;

        deadlock_report(&snapshot, &result);

        pthread_mutex_lock(&state_mutex);
        stats.deadlocks++;

        // Kurtarma: dongudeki iptal edilebilir kurban thread'e geri cekilme sinyali verilir
        int victim = result.victim;
        if (recover_enabled && victim >= 0 &&
            state.threads[victim].epoch == snapshot.threads[victim].epoch)
        {
            state.threads[victim].abort_requested = 1;
            stats.recoveries++;
        }
        else
        {
            victim = -1;
        }
        pthread_mutex_unlock(&state_mutex);

        if (victim >= 0)
            log_event("RECOVERY", "%s selected as victim, releasing its lock",
                      snapshot.threads[victim].name);

        for (int i = 0; i < snapshot.thread_count; i++)
            if (result.deadlocked[i])
                reported[i] = 1;
    }
    return NULL;
}

// Izleyici thread'i baslatir (recover: 1 ise otomatik kurtarma acik)
int monitor_start(int recover)
{
    recover_enabled = recover;
    monitor_running = 1;
    if (pthread_create(&monitor_thread, NULL, monitor_loop, NULL) != 0)
    {
        monitor_running = 0;
        return -1;
    }
    return 0;
}

// Izleyici thread'i durdurur ve iptal edilebilir beklemeleri sonlandirir
void monitor_stop(void)
{
    pthread_mutex_lock(&state_mutex);
    int was_running = monitor_running;
    monitor_running = 0;
    shutting_down = 1;
    pthread_mutex_unlock(&state_mutex);

    if (was_running)
        pthread_join(monitor_thread, NULL);
}

// Kilitlenme ve kurtarma sayaclarinin thread-safe kopyasini doner
MonitorStats monitor_get_stats(void)
{
    pthread_mutex_lock(&state_mutex);
    MonitorStats copy = stats;
    pthread_mutex_unlock(&state_mutex);
    return copy;
}

// Tum sistem durumunun thread-safe kopyasini alir
void monitor_get_state(SystemState *out)
{
    pthread_mutex_lock(&state_mutex);
    *out = state;
    pthread_mutex_unlock(&state_mutex);
}

// Tum thread'ler sonlandiktan sonra performans ve kilitlenme ozet raporunu yazdirir
void monitor_print_report(double duration)
{
    static SystemState s;
    MonitorStats m = monitor_get_stats();
    unsigned long consumed = 0, produced = 0, waits = 0;
    double mutex_time = 0, buffer_time = 0;

    monitor_get_state(&s);
    printf("\n========== IZLEME RAPORU ==========\n");
    printf("%-6s %9s %9s %14s %14s\n", "Thread", "uretim", "tuketim",
           "mutex bek.(s)", "tampon bek.(s)");
    for (int i = 0; i < s.thread_count; i++)
    {
        ThreadInfo *t = &s.threads[i];
        printf("%-6s %9lu %9lu %14.3f %14.3f\n", t->name, t->produced,
               t->consumed, t->mutex_wait_time, t->buffer_wait_time);
        produced += t->produced;
        consumed += t->consumed;
        waits += t->wait_count;
        mutex_time += t->mutex_wait_time;
        buffer_time += t->buffer_wait_time;
    }
    for (int i = 0; i < s.resource_count; i++)
        printf("Mutex %s cekisme sayisi: %lu\n", s.resources[i].name,
               s.resources[i].contention);

    printf("Toplam uretim: %lu | Toplam tuketim: %lu\n", produced, consumed);
    printf("Verim: %.1f tuketim/sn\n", consumed / duration);
    printf("Ortalama bekleme: %.2f ms\n",
           waits ? (mutex_time + buffer_time) * 1000 / waits : 0.0);
    printf("Is parcacigi basina ortalama bloke suresi: %.2f s\n",
           s.thread_count ? (mutex_time + buffer_time) / s.thread_count : 0.0);
    printf("Kilitlenme sayisi: %lu (%.2f /sn) | Kurtarma: %lu\n", m.deadlocks,
           m.deadlocks / duration, m.recoveries);
}