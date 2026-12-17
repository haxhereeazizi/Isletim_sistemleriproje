
#include <stdio.h>
#include "worker.h"
#include "common/utils.h"

// Uretici is parcacigi
void *producer(void *arg)
{
    WorkerConfig *config = (WorkerConfig *)arg;

    int value = 1;
    unsigned long produced = 0;

    while (1)
    {
        sleep_ms(config->interval_ms);

        // Tampon kapatildiysa donguden cik
        if (!buffer_put(config->output, value))
            break;

        printf("[%s] Uretilen veri: %d\n",
               config->id, value);

        produced++;

        // Tamsayi tasmasini onlemek icin
        // uretilen degerleri sinirli tut
        value = (value % 1000) + 1;
    }

    printf("[%s] Durduruldu. Toplam uretim: %lu\n",
           config->id, produced);

    return NULL;
}
