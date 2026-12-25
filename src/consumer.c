#include <stdio.h>
#include "worker.h"
#include "common/utils.h"
#include "deadlock.h"
#include "monitor.h"

// Normal ve hibrit tuketici
void *consumer(void *arg)
{
    WorkerConfig *config = (WorkerConfig *)arg;

    // Tuketici icin giris tamponu zorunludur
    if (config->input == NULL)
    {
        fprintf(stderr, "[%s] Hata: giris tamponu tanimli degil\n",
                config->id);
        return NULL;
    }

    // Izleyiciye kayit: giris tamponu ve (hibrit tuketiciyse) cikis tamponu kaynak numaralari bildirilir
    monitor_register_thread(config->id, config->input->monitor_id,
                            config->output ? config->output->monitor_id : -1);

    unsigned long consumed = 0; // Bu thread'in toplam tuketim sayaci
    unsigned long produced = 0; // Hibrit modda yapilan toplam uretim sayaci

    while (1)
    {
        int value;

        // Yapay kilitlenme adimi: yalnizca Deney 3'te ilgili thread'ler icin tanimliysa calisir
        deadlock_inject_step();

        // Tampon kapatildiysa donguden cik (tuketim loglama ve sayaci buffer_get icinde yapilir)
        if (!buffer_get(config->input, &value))
            break;

        consumed++;

        // Veri isleme suresini simule et
        sleep_ms(config->interval_ms);

        // Hibrit tuketici ise veriyi isleyip cikis tamponuna yeni veri uret
        if (config->output != NULL)
        {
            int processed_value =
                (value % 1000) * 2;

            // Cikis tamponu kapatildiysa donguden cik (uretim loglama ve sayaci buffer_put icinde yapilir)
            if (!buffer_put(config->output,
                            processed_value))
                break;

            produced++;
        }
    }

    // Thread sonlanirken kendi toplam tuketim ve uretim ozetini terminale yazdir
    printf("[%s] Durduruldu. Toplam tuketim: %lu"
           " | Toplam uretim: %lu\n",
           config->id, consumed, produced);

    // Izleme modulunden cikis kaydi yap (aktif thread durumunu kapatir)
    monitor_unregister_thread();
    return NULL;
}