#include "deadlock.h"
#include "logger.h"
#include "common/utils.h"
#include <stdio.h>
#include <string.h>

#define HOLD_MS 2 // Yapay kilitlenmede iki kilit arasindaki bekleme suresi (dongu olasiligini artirir)

// Yapay kilitlenme (Deney 3) icin hangi thread'in kilitleri hangi sirayla alacagini tutar
typedef struct
{
    char name[NAME_LEN]; 
    int first;           
    int second;          
} Injection;

// Yalnizca is parcaciklari baslamadan once yazilir sonrasinda salt okunurdur
static Injection injections[MAX_THREADS];
static int injection_count = 0;

// Bekleyen t is parcaciginin, ilerleyebilen  yani progress[i] == 1 gibi baska bir is parcacigi
// tarafindan serbest birakilip birakilamayacagini kontrol eder.
static int can_be_released(const SystemState *s, const ThreadInfo *t,
                           const int *progress)
{
    if (t->wait == WAIT_MUTEX)
    {
        // Mutex beklemesi: yalnizca kilidi tutan is parcacigi birakabilir
        int holder = s->resources[t->wait_resource].holder;
        return holder < 0 || progress[holder];
    }

    // Tampon beklemesi
    // Uygun HERHANGI bir is parcaciginin ilerlemesi yeterlidir 
    for (int i = 0; i < s->thread_count; i++)
    {
        const ThreadInfo *other = &s->threads[i];
        int helps = t->wait == WAIT_NOT_FULL
                        ? other->input == t->wait_resource   // Yer acilmasi icin tuketici gerekir
                        : other->output == t->wait_resource; // Veri gelmesi icin uretici gerekir
        if (other->active && helps && progress[i])
            return 1;
    }
    return 0;
}

// Verilen anlik sistem goruntusu uzerinde kilitlenme analizi yapar.
// Kilit almaz ve global durumu degistirmez bu nedenle self-deadlock olusturmaz.
void deadlock_analyze(const SystemState *s, DeadlockResult *result)
{
    int progress[MAX_THREADS] = {0}; // 1: ilerleyebilir, 0: henuz ilerleyemiyor

    memset(result, 0, sizeof(*result));
    result->victim = -1;

    // 1) Cizge indirgeme baslangici: hicbir kaynak beklemeyen aktif thread'ler ilerleyebilir
    for (int i = 0; i < s->thread_count; i++)
        progress[i] = s->threads[i].active && s->threads[i].wait == WAIT_NONE;

    // 2) Sabit nokta dongusu: ilerleyebilenlerin uyandirabilecegi diger thread'leri isaretle
    int changed = 1;
    while (changed)
    {
        changed = 0;
        for (int i = 0; i < s->thread_count; i++)
        {
            const ThreadInfo *t = &s->threads[i];
            if (t->active && !progress[i] && can_be_released(s, t, progress))
            {
                progress[i] = 1;
                changed = 1;
            }
        }
    }

    // 3) Indirgeme sonunda hala ilerleyemeyen aktif thread'ler kilitlenmis kabul edilir
    for (int i = 0; i < s->thread_count; i++)
        result->deadlocked[i] = s->threads[i].active && !progress[i];

    // 4) Wait-for Graph'ta dongu ara:
    //    kilitlenmis thread'lerden baslayip "bekleyen -> kilidi tutan" kenarlarini izle
    for (int start = 0; start < s->thread_count; start++)
    {
        int position[MAX_THREADS] = {0}; // Dugumun izlenen yoldaki sirasi -> 0: ziyaret edilmedi
        int path[MAX_THREADS];           // Mevcut arama yolundaki thread indeksleri
        int length = 0, current = start;

        while (current >= 0 && result->deadlocked[current] &&
               s->threads[current].wait == WAIT_MUTEX && !position[current])
        {
            path[length++] = current;
            position[current] = length;
            current = s->resources[s->threads[current].wait_resource].holder;
        }

        // Ayni dugume tekrar ulasildiysa dongusel bekleme bulunmustur
        if (current >= 0 && position[current])
        {
            for (int i = position[current] - 1; i < length; i++)
            {
                int id = path[i];
                result->cycle[result->cycle_length++] = id;
                result->in_cycle[id] = 1;

                // Kurtarma icin iptal edilebilir bir thread kurban secilir
                if (s->threads[id].cancellable)
                    result->victim = id;
            }
            break;
        }
    }
}

// Tespit edilen kilitlenme sonucunu terminale ve log dosyasina yazar
void deadlock_report(const SystemState *s, const DeadlockResult *result)
{
    char text[200];
    size_t used = 0;
    text[0] = '\0';

    if (result->cycle_length > 0)
    {
        // Mutex dongusu (circular wait) detaylarini listele
        log_event("DEADLOCK", "Circular wait detected!");
        for (int i = 0; i < result->cycle_length; i++)
        {
            const ThreadInfo *t = &s->threads[result->cycle[i]];
            const ResourceInfo *r = &s->resources[t->wait_resource];
            log_event("DEADLOCK", "  %s waits for Mutex %s held by %s",
                      t->name, r->name, s->threads[r->holder].name);
        }
    }
    else
    {
        // Dongusuz tampon kilitlenmesi yani tum uretici/tuketicilerin dolu/bos beklemesi
        log_event("DEADLOCK", "Resource deadlock detected (buffer wait)!");
    }

    // Kilitlenmeden etkilenen tum bloke thread adlarini tek satirda raporla
    for (int i = 0; i < s->thread_count && used < sizeof(text); i++)
        if (result->deadlocked[i])
            used += snprintf(text + used, sizeof(text) - used, " %s",
                             s->threads[i].name);
    log_event("DEADLOCK", "  blocked threads:%s", text);
}

// Belirtilen thread icin yapay kilitlenme kilit sirasini kaydeder -> Deney 3 için
// Is parcaciklari olusturulmadan ONCE cagrilmalidir.
void deadlock_set_injection(const char *thread_name, int first, int second)
{
    if (injection_count >= MAX_THREADS || first == second ||
        first < 0 || second < 0)
        return;
    Injection *in = &injections[injection_count++];
    snprintf(in->name, NAME_LEN, "%s", thread_name);
    in->first = first;
    in->second = second;
}

// Uretici/tuketici dongulerinde cagrilir, mevcut thread icin enjeksiyon tanimliysa
// iki kilidi belirli sirayla (iptal edilebilir olarak) almayi dener.
void deadlock_inject_step(void)
{
    for (int i = 0; i < injection_count; i++)
    {
        const Injection *in = &injections[i];
        if (strcmp(in->name, monitor_thread_name()) != 0)
            continue;

        // Ilk kilidi al (kapanis veya kurtarma istegi gelirse vazgec)
        if (monitor_lock_cancellable(in->first) != 0)
            return;

        // Diger thread'in zit sirayla ilk kilidi almasi icin kisa sure bekle
        sleep_ms(HOLD_MS);

        // Ikinci kilidi al; basarisizsa (kurban secildi) ilk kilit birakilip geri cekilinir
        if (monitor_lock_cancellable(in->second) == 0)
            monitor_unlock(in->second);
        monitor_unlock(in->first);
        return;
    }
}