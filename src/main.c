// Ana program (Kisi 3): yapilandirmayi okur, tamponlari ve is parcaciklarini
// kurar, belirtilen sure calistirir ve sonuclari raporlar.

#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <sys/resource.h>
#include <time.h>
#include "buffer.h"
#include "worker.h"
#include "config.h"
#include "performance.h"
#include "common/utils.h"
#include "monitor.h"
#include "deadlock.h"
#include "logger.h"

// Komut satiri secenekleri
typedef struct
{
    const char *config_path;
    const char *log_path; // NULL: logs/<yapilandirma adi>.log
    const char *csv_path; // NULL: CSV yazilmaz
    int quiet;
    int recover;
} Options;

static void print_usage(const char *program)
{
    fprintf(stderr,
            "Kullanim: %s <yapilandirma> [secenekler]\n"
            "  --sessiz        terminale yalnizca onemli olaylari yazar\n"
            "  --kurtarma-yok  kilitlenme tespit edilir ama cozulmez\n"
            "  --log DOSYA     log dosyasinin yolu\n"
            "  --csv DOSYA     performans sonuclarini CSV'ye ekler\n",
            program);
}

static int parse_options(int argc, char **argv, Options *o)
{
    *o = (Options){NULL, NULL, NULL, 0, 1};

    for (int i = 1; i < argc; i++)
    {
        if (strcmp(argv[i], "--sessiz") == 0)
            o->quiet = 1;
        else if (strcmp(argv[i], "--kurtarma-yok") == 0)
            o->recover = 0;
        else if (strcmp(argv[i], "--log") == 0 && i + 1 < argc)
            o->log_path = argv[++i];
        else if (strcmp(argv[i], "--csv") == 0 && i + 1 < argc)
            o->csv_path = argv[++i];
        else if (argv[i][0] != '-' && o->config_path == NULL)
            o->config_path = argv[i];
        else
            return -1;
    }
    return o->config_path != NULL ? 0 : -1;
}

// "configs/experiment1.txt" yolundan "experiment1" adini cikarir
static void config_label(const char *path, char *label, size_t size)
{
    const char *slash = strrchr(path, '/');
    snprintf(label, size, "%s", slash != NULL ? slash + 1 : path);
    char *dot = strrchr(label, '.');
    if (dot != NULL && dot != label)
        *dot = '\0';
}

static double now_seconds(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

// Surecin o ana kadar harcadigi toplam CPU zamani (sn)
static double cpu_seconds(void)
{
    struct rusage usage;
    if (getrusage(RUSAGE_SELF, &usage) != 0)
        return 0;
    return usage.ru_utime.tv_sec + usage.ru_stime.tv_sec +
           (usage.ru_utime.tv_usec + usage.ru_stime.tv_usec) / 1e6;
}

static void print_config(const Config *c)
{
    printf("Sistem baslatiliyor. Calisma suresi: %d saniye\n",
           c->duration_seconds);
    for (int i = 0; i < c->buffer_count; i++)
        printf("  Tampon %s, kapasite %d\n",
               c->buffers[i].name, c->buffers[i].capacity);
    for (int i = 0; i < c->thread_count; i++)
    {
        const ThreadSpec *t = &c->threads[i];
        printf("  %-4s %s%s%s%s%s  (%d ms)\n", t->id,
               t->input >= 0 ? c->buffers[t->input].name : "",
               t->input >= 0 ? " -> " : "", t->id,
               t->output >= 0 ? " -> " : "",
               t->output >= 0 ? c->buffers[t->output].name : "",
               t->interval_ms);
    }
    printf("\n");
    fflush(stdout);
}

int main(int argc, char **argv)
{
    // Buyuk diziler yiginda yer kaplamasin diye static tanimlanir
    static Config config;
    static Buffer buffers[MAX_RESOURCES];
    static WorkerConfig workers[MAX_THREADS];
    static pthread_t threads[MAX_THREADS];

    Options options;
    if (parse_options(argc, argv, &options) != 0)
    {
        print_usage(argv[0]);
        return EXIT_FAILURE;
    }
    if (config_load(options.config_path, &config) != 0)
        return EXIT_FAILURE;

    char label[64], default_log[128];
    config_label(options.config_path, label, sizeof(label));
    snprintf(default_log, sizeof(default_log), "logs/%s.log", label);

    // Log dosyasi acilamazsa program yalnizca terminal ciktisiyla devam eder
    const char *log_path = options.log_path ? options.log_path : default_log;
    if (log_init(log_path, options.quiet) != 0)
        fprintf(stderr, "Uyari: log dosyasi acilamadi\n");
    monitor_init();

    int status = EXIT_SUCCESS;
    int ready = 0;   // basariyla olusturulan tampon sayisi
    int created = 0; // basariyla olusturulan thread sayisi

    for (; ready < config.buffer_count; ready++)
    {
        if (buffer_init(&buffers[ready], config.buffers[ready].capacity) != 0)
        {
            fprintf(stderr, "%s tamponu olusturulamadi\n",
                    config.buffers[ready].name);
            status = EXIT_FAILURE;
            goto cleanup;
        }
        buffer_monitor(&buffers[ready], config.buffers[ready].name);
    }

    // Is parcaciklari baslamadan once calisma bilgileri hazirlanir
    for (int i = 0; i < config.thread_count; i++)
    {
        const ThreadSpec *t = &config.threads[i];
        workers[i] = (WorkerConfig){
            t->id,
            t->input >= 0 ? &buffers[t->input] : NULL,
            t->output >= 0 ? &buffers[t->output] : NULL,
            t->interval_ms};

        if (t->lock_first >= 0)
            deadlock_set_injection(t->id,
                                   buffers[t->lock_first].monitor_id,
                                   buffers[t->lock_second].monitor_id);
    }

    print_config(&config);

    if (monitor_start(options.recover) != 0)
    {
        fprintf(stderr, "Izleyici baslatilamadi\n");
        status = EXIT_FAILURE;
        goto cleanup;
    }

    double start = now_seconds();
    double cpu_start = cpu_seconds();

    for (; created < config.thread_count; created++)
    {
        // Girisi olmayan uretici, girisi olan tuketicidir
        void *(*function)(void *) =
            config.threads[created].input < 0 ? producer : consumer;

        if (pthread_create(&threads[created], NULL, function,
                           &workers[created]) != 0)
        {
            fprintf(stderr, "Thread olusturulamadi: %s\n",
                    workers[created].id);
            status = EXIT_FAILURE;
            break;
        }
    }

    if (status == EXIT_SUCCESS)
        sleep_ms(config.duration_seconds * 1000);

    double elapsed = now_seconds() - start;
    double cpu_used = cpu_seconds() - cpu_start;

    printf("\nThread'ler durduruluyor...\n");

    // Sira onemli: once izleyici durur, sonra tamponlar kapatilir
    monitor_stop();
    for (int i = 0; i < ready; i++)
        buffer_close(&buffers[i]);
    for (int i = 0; i < created; i++)
        pthread_join(threads[i], NULL);

    if (status == EXIT_SUCCESS)
    {
        printf("\n========== SON DURUM ==========\n");
        for (int i = 0; i < ready; i++)
            printf("%s tamponunda kalan veri: %d/%d\n",
                   config.buffers[i].name, buffers[i].count,
                   buffers[i].capacity);

        monitor_print_report(elapsed);

        PerformanceResult result = performance_collect(elapsed, cpu_used);
        performance_print(&result);
        if (options.csv_path != NULL &&
            performance_append_csv(options.csv_path, label, &result) != 0)
            status = EXIT_FAILURE;
    }

cleanup:
    log_close();
    for (int i = 0; i < ready; i++)
        buffer_destroy(&buffers[i]);
    return status;
}
