#define _POSIX_C_SOURCE 200809L

#include "logger.h"
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

// log_mutex tutulurken baska hicbir kilit alinmaz; dongusel beklemeye katilmaz
static pthread_mutex_t log_mutex = PTHREAD_MUTEX_INITIALIZER;
static FILE *log_file = NULL;
static int log_quiet = 0;
static struct timespec start_time;

// Loglama sistemini baslatir, baslangic zamanini kaydeder ve varsa log dosyasini acar
int log_init(const char *path, int quiet)
{
    clock_gettime(CLOCK_MONOTONIC, &start_time);
    log_quiet = quiet;

    if (path != NULL)
    {
        // "logs/x.log" gibi bir yolda dizin yoksa once olustur
        // (dizin zaten varsa mkdir hata verir, bu normal ve onemsizdir)
        char directory[128];
        const char *slash = strrchr(path, '/');
        if (slash != NULL && (size_t)(slash - path) < sizeof(directory))
        {
            memcpy(directory, path, slash - path);
            directory[slash - path] = '\0';
            mkdir(directory, 0755);
        }

        log_file = fopen(path, "w");
        if (log_file == NULL)
        {
            perror(path);
            return -1;
        }
    }
    return 0;
}

// Acik log dosyasini thread-safe sekilde kapatir
void log_close(void)
{
    pthread_mutex_lock(&log_mutex);
    if (log_file != NULL)
    {
        fclose(log_file);
        log_file = NULL;
    }
    pthread_mutex_unlock(&log_mutex);
}

// Olayi zaman damgasi ve etiketle terminale ve/veya log dosyasina yazar
void log_event(const char *tag, const char *format, ...)
{
    char message[256];
    va_list args;
    struct timespec now;

    // Metin kilit disinda hazirlanir, kritik bolge kisa tutulur
    va_start(args, format);
    vsnprintf(message, sizeof(message), format, args);
    va_end(args);

    // Sessiz modda bile kritik uyarilar terminale yazdirilir
    int important = strcmp(tag, "DEADLOCK") == 0 ||
                    strcmp(tag, "BLOCKED") == 0;

    pthread_mutex_lock(&log_mutex);

    // Zaman damgasi kilit icinde alinir: dosyadaki satir sirasi zamanla uyumlu olur
    clock_gettime(CLOCK_MONOTONIC, &now);
    double elapsed = (now.tv_sec - start_time.tv_sec) +
                     (now.tv_nsec - start_time.tv_nsec) / 1e9;

    if (!log_quiet || important)
        printf("[%s] %s\n", tag, message);

    if (log_file != NULL)
        fprintf(log_file, "%9.4f [%s] %s\n", elapsed, tag, message);

    pthread_mutex_unlock(&log_mutex);
}