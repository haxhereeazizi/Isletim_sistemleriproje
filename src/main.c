
#include <stdio.h>
#include <pthread.h>
#include "buffer.h"
#include "worker.h"
#include "common/utils.h"

int main(void)
{
    Buffer bufferA;
    Buffer bufferB;

    pthread_t threads[6];

    int duration_seconds =60;
    int created = 0;
    int status = 0;

    // A tamponunu olustur
    if (buffer_init(&bufferA, 22) != 0)
    {
        fprintf(stderr, "A tamponu olusturulamadi!\n");
        return 1;
    }

    // B tamponunu olustur
    if (buffer_init(&bufferB, 12) != 0)
    {
        fprintf(stderr, "B tamponu olusturulamadi!\n");
        buffer_destroy(&bufferA);
        return 1;
    }

    // Is parcaciklarinin yapilandirmalari
    WorkerConfig configs[6] =
    {
        {"P1", NULL, &bufferA, 2},
        {"P2", NULL, &bufferA, 3},
        {"P3", NULL, &bufferB, 2},

        {"C1", &bufferA, NULL, 2},
        {"C2", &bufferB, NULL, 3},
        {"C3", &bufferB, &bufferA, 2}
    };

    printf("Sistem baslatildi.\n");
    printf("A tampon kapasitesi: 22\n");
    printf("B tampon kapasitesi: 12\n");
    printf("Calisma suresi: %d saniye\n\n",
           duration_seconds);

    // Uretici ve tuketici thread'lerini olustur
    for (int i = 0; i < 6; i++)
    {
        void *(*function)(void *);

        if (i < 3)
            function = producer;
        else
            function = consumer;

        if (pthread_create(&threads[i], NULL,
                           function, &configs[i]) != 0)
        {
            fprintf(stderr,
                    "Thread olusturulamadi: %s\n",
                    configs[i].id);

            status = 1;
            break;
        }

        created++;
    }

    // Sistem belirtilen sure boyunca calisir
    if (status == 0)
    {
        sleep_ms(duration_seconds * 1000);

        printf("\nCalisma suresi doldu!\n");
    }

    printf("Thread'ler durduruluyor...\n");

    // Tamponlari kapat ve bekleyenleri uyandir
    buffer_close(&bufferA);
    buffer_close(&bufferB);

    // Olusturulan tum thread'lerin bitmesini bekle
    for (int i = 0; i < created; i++)
    {
        pthread_join(threads[i], NULL);
    }

    // Son tampon durumlarini goster
    printf("\n========== SON DURUM ==========\n");

    printf("A tamponunda kalan veri: %d/%d\n",
           bufferA.count, bufferA.capacity);

    printf("B tamponunda kalan veri: %d/%d\n",
           bufferB.count, bufferB.capacity);

    // Kullanilan kaynaklari temizle
    buffer_destroy(&bufferA);
    buffer_destroy(&bufferB);

    if (status == 0)
        printf("Program basariyla tamamlandi.\n");

    return status;
}
