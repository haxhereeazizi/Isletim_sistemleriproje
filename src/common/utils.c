
#define _POSIX_C_SOURCE 200809L

#include "utils.h"
#include <time.h>
#include <errno.h>

// Milisaniye cinsinden bekleme fonksiyonu
void sleep_ms(int milliseconds)
{
    if (milliseconds <= 0)
        return;

    struct timespec duration;

    duration.tv_sec = milliseconds / 1000;
    duration.tv_nsec = (milliseconds % 1000) * 1000000L;

    while (nanosleep(&duration, &duration) == -1
           && errno == EINTR)
    {
        // Kesinti olursa kalan sureyi bekle
    }
}
