
#include <stdio.h>
#include "worker.h"
#include "common/utils.h"
#include "deadlock.h"
#include "monitor.h"

// Uretici is parcacigi
void *producer(void *arg)
{
    WorkerConfig *config = (WorkerConfig *)arg;

    // Uretici icin cikis tamponu zorunludur
    if (config->output == NULL)
    {
        fprintf(stderr, "[%s] Hata: cikis tamponu tanimli degil\n",
                config->id);
        return NULL;
    }

    // Izleyiciye kayit: bu thread hangi tampona uretiyor
    monitor_register_thread(config->id, -1, config->output->monitor_id);

    int value = 1;
    unsigned long produced = 0;

    while (1)
    {
        sleep_ms(config->interval_ms);
        deadlock_inject_step(); // yalnizca Deney 3'te etkili

        // Tampon kapatildiysa donguden cik
        if (!buffer_put(config->output, value))
            break;

        produced++;

        // Tamsayi tasmasini onlemek icin
        // uretilen degerleri sinirli tut
        value = (value % 1000) + 1;
    }

    printf("[%s] Durduruldu. Toplam uretim: %lu\n",
           config->id, produced);

    monitor_unregister_thread();
    return NULL;
}
