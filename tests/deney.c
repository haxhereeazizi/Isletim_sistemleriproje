// Deney 3 ve 5 icin test surucusu (Kisi 2)
// Kisi 3'un yapilandirma ayristiricisi hazir olana kadar kullanilir.
// Kullanim: ./deney <3|5|5x> [sure_sn] [--sessiz] [--kurtarma-yok]
//   5x: Deney 5'in saf A tuketicisi olmayan hali (tespit dogrulama testi)

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "buffer.h"
#include "worker.h"
#include "logger.h"
#include "monitor.h"
#include "deadlock.h"
#include "common/utils.h"

static Buffer A, B;
static WorkerConfig configs[32];
static void *(*functions[32])(void *);
static char names[32][NAME_LEN];
static int count = 0;

static void add(char type, int number, Buffer *in, Buffer *out, int ms)
{
    snprintf(names[count], NAME_LEN, "%c%d", type, number);
    configs[count] = (WorkerConfig){names[count], in, out, ms};
    functions[count] = type == 'P' ? producer : consumer;
    count++;
}

int main(int argc, char **argv)
{
    const char *experiment = argc > 1 ? argv[1] : "";
    int duration = 60, quiet = 0, recover = 1;

    for (int i = 2; i < argc; i++)
    {
        if (strcmp(argv[i], "--sessiz") == 0)
            quiet = 1;
        else if (strcmp(argv[i], "--kurtarma-yok") == 0)
            recover = 0;
        else
            duration = atoi(argv[i]);
    }

    int is3 = strcmp(experiment, "3") == 0;
    int is5 = strcmp(experiment, "5") == 0;
    int is5x = strcmp(experiment, "5x") == 0;
    if (!(is3 || is5 || is5x) || duration <= 0)
    {
        fprintf(stderr, "Kullanim: %s <3|5|5x> [sure_sn] [--sessiz] "
                        "[--kurtarma-yok]\n", argv[0]);
        return 1;
    }

    char path[64];
    snprintf(path, sizeof(path), "logs/experiment%s.log", experiment);
    if (log_init(path, quiet) != 0)
        return 1;

    monitor_init();
    if (buffer_init(&A, 5) != 0 || buffer_init(&B, 5) != 0)
        return 1;
    buffer_monitor(&A, "A");
    buffer_monitor(&B, "B");

    if (is3)
    {
        for (int i = 1; i <= 4; i++)
            add('P', i, NULL, i <= 2 ? &A : &B, 10);
        for (int i = 1; i <= 5; i++)
            add('C', i, i <= 3 ? &A : &B, NULL, 10);
        // Tek numaralilar A->B, cift numaralilar B->A sirasiyla kilit alir
        for (int i = 0; i < count; i++)
        {
            int odd = atoi(names[i] + 1) % 2;
            deadlock_set_injection(names[i],
                                   odd ? A.monitor_id : B.monitor_id,
                                   odd ? B.monitor_id : A.monitor_id);
        }
    }
    else
    {
        for (int i = 1; i <= 2; i++)
            add('P', i, NULL, &A, is5x ? 10 : 100);
        for (int i = 1; i <= 2; i++)
            add('C', i, &A, &B, 10);
        for (int i = 3; i <= 8; i++)
            add('C', i, &B, &A, 10);
        for (int i = 9; i <= 10 && !is5x; i++)
            add('C', i, &A, NULL, 10);
    }

    pthread_t threads[32];
    int created = 0;
    if (monitor_start(recover) != 0)
        return 1;
    while (created < count &&
           pthread_create(&threads[created], NULL, functions[created],
                          &configs[created]) == 0)
        created++;

    if (created == count)
        sleep_ms(duration * 1000);

    // Once izleyici durur, sonra tamponlar kapatilir
    monitor_stop();
    buffer_close(&A);
    buffer_close(&B);
    for (int i = 0; i < created; i++)
        pthread_join(threads[i], NULL);

    monitor_print_report(duration);
    buffer_destroy(&A);
    buffer_destroy(&B);
    log_close();
    return created == count ? 0 : 1;
}
