#include "performance.h"
#include "monitor.h"
#include <stdio.h>

PerformanceResult performance_collect(double elapsed, double cpu_seconds)
{
    static SystemState state; // buyuk yapi oldugu icin yiginda tutulmaz
    PerformanceResult r = {0};
    unsigned long waits = 0;

    monitor_get_state(&state);
    for (int i = 0; i < state.thread_count; i++)
    {
        const ThreadInfo *t = &state.threads[i];
        r.produced += t->produced;
        r.consumed += t->consumed;
        r.mutex_wait_s += t->mutex_wait_time;
        r.buffer_wait_s += t->buffer_wait_time;
        waits += t->wait_count;
    }

    double blocked = r.mutex_wait_s + r.buffer_wait_s;
    r.elapsed = elapsed;
    r.deadlocks = monitor_get_stats().deadlocks;

    if (elapsed > 0)
    {
        r.throughput = r.consumed / elapsed;
        r.cpu_percent = 100.0 * cpu_seconds / elapsed;
        r.deadlock_rate = r.deadlocks / elapsed;
    }
    if (waits > 0)
        r.avg_wait_ms = blocked * 1000 / waits;
    if (state.thread_count > 0)
    {
        r.avg_blocked_s = blocked / state.thread_count;
        if (elapsed > 0)
            r.blocked_percent = 100.0 * r.avg_blocked_s / elapsed;
    }
    return r;
}

void performance_print(const PerformanceResult *r)
{
    printf("\n========== PERFORMANS ANALIZI ==========\n");
    printf("Olculen sure                  : %.2f s\n", r->elapsed);
    printf("Uretilen / tuketilen oge      : %lu / %lu\n",
           r->produced, r->consumed);
    printf("Verim (throughput)            : %.1f oge/s\n", r->throughput);
    printf("Ortalama bekleme suresi       : %.2f ms\n", r->avg_wait_ms);
    printf("Ort. bloke suresi (thread)    : %.2f s (%%%.1f)\n",
           r->avg_blocked_s, r->blocked_percent);
    printf("Toplam mutex / tampon bekleme : %.2f s / %.2f s\n",
           r->mutex_wait_s, r->buffer_wait_s);
    printf("CPU kullanimi (tek cekirdek)  : %%%.1f\n", r->cpu_percent);
    printf("Kilitlenme sikligi            : %lu (%.2f /s)\n",
           r->deadlocks, r->deadlock_rate);
}

int performance_append_csv(const char *path, const char *label,
                           const PerformanceResult *r)
{
    FILE *file = fopen(path, "a");
    if (file == NULL)
    {
        perror(path);
        return -1;
    }

    // Dosya bos ise once baslik satiri yazilir
    fseek(file, 0, SEEK_END);
    if (ftell(file) == 0)
        fprintf(file, "deney,sure_s,uretim,tuketim,verim,ort_bekleme_ms,"
                      "ort_bloke_s,bloke_yuzde,mutex_bekleme_s,"
                      "tampon_bekleme_s,cpu_yuzde,kilitlenme,kilitlenme_hz\n");

    fprintf(file, "%s,%.2f,%lu,%lu,%.1f,%.2f,%.2f,%.1f,%.2f,%.2f,%.1f,%lu,%.2f\n",
            label, r->elapsed, r->produced, r->consumed, r->throughput,
            r->avg_wait_ms, r->avg_blocked_s, r->blocked_percent,
            r->mutex_wait_s, r->buffer_wait_s, r->cpu_percent,
            r->deadlocks, r->deadlock_rate);

    return fclose(file) == 0 ? 0 : -1;
}
