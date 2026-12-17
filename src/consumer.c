
#include <stdio.h>
#include "worker.h"
#include "common/utils.h"

// Normal ve hibrit tuketici
void *consumer(void *arg)
{
    WorkerConfig *config = (WorkerConfig *)arg;

    unsigned long consumed = 0;
    unsigned long produced = 0;

    while (1)
    {
        int value;

        // Tampon kapatildiysa donguden cik
        if (!buffer_get(config->input, &value))
            break;

        consumed++;

        printf("[%s] Tuketilen veri: %d\n",
               config->id, value);

        sleep_ms(config->interval_ms);

        // Hibrit tuketici ise veri uret
        if (config->output != NULL)
        {
            int processed_value =
                (value % 1000) * 2;

            if (!buffer_put(config->output,
                            processed_value))
                break;

            produced++;

            printf("[%s] Islenen veri: %d\n",
                   config->id, processed_value);
        }
    }

    printf("[%s] Durduruldu. Toplam tuketim: %lu"
           " | Toplam uretim: %lu\n",
           config->id, consumed, produced);

    return NULL;
}
