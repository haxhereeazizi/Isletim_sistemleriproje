#include "buffer.h"
#include "logger.h"
#include "monitor.h"
#include <stdio.h>
#include <stdlib.h>

// Tamponu olustur
int buffer_init(Buffer *buffer, int capacity)
{
    if (capacity <= 0)
        return -1;

    // Kapasite kadar tamsayi alani ayir
    buffer->data = malloc(capacity * sizeof(int));

    if (buffer->data == NULL)
        return -1;

    buffer->capacity = capacity;
    buffer->count = 0;
    buffer->in = 0;
    buffer->out = 0;
    buffer->closed = 0;
    buffer->monitor_id = -1; // Baslangicta izleyiciye bagli degil

    // Karsilikli dislama (mutex) kilidini baslat
    if (pthread_mutex_init(&buffer->mutex, NULL) != 0)
    {
        free(buffer->data);
        return -1;
    }

    // Tamponun bosalmasini bekleyen ureticiler icin kosul degiskeni
    if (pthread_cond_init(&buffer->not_full, NULL) != 0)
    {
        pthread_mutex_destroy(&buffer->mutex);
        free(buffer->data);
        return -1;
    }

    // Tampona veri gelmesini bekleyen tuketiciler icin kosul degiskeni
    if (pthread_cond_init(&buffer->not_empty, NULL) != 0)
    {
        pthread_cond_destroy(&buffer->not_full);
        pthread_mutex_destroy(&buffer->mutex);
        free(buffer->data);
        return -1;
    }

    return 0;
}

// Izlenen tamponlarda kilit islemleri deadlock ve kaynak takibi icin izleyici uzerinden yapilir
static void lock_buffer(Buffer *buffer)
{
    if (buffer->monitor_id >= 0)
        monitor_lock(buffer->monitor_id);
    else
        pthread_mutex_lock(&buffer->mutex);
}

// Izlenen tamponlarda kilit birakma islemini izleyici uzerinden loglayarak yapar
static void unlock_buffer(Buffer *buffer)
{
    if (buffer->monitor_id >= 0)
        monitor_unlock(buffer->monitor_id);
    else
        pthread_mutex_unlock(&buffer->mutex);
}

// Tampon dolu veya bos oldugunda beklemeyi izleyiciye bildirerek gerceklestirir
static void wait_buffer(Buffer *buffer, pthread_cond_t *cond, WaitKind kind)
{
    if (buffer->monitor_id >= 0)
        monitor_cond_wait(buffer->monitor_id, cond, kind);
    else
        pthread_cond_wait(cond, &buffer->mutex);
}

// Tamponun mutexini izleme modulune kaynak olarak kaydeder (thread'lerden once cagrilir)
void buffer_monitor(Buffer *buffer, const char *name)
{
    buffer->monitor_id = monitor_add_resource(&buffer->mutex, name);
}

// Tampona veri ekle
int buffer_put(Buffer *buffer, int value)
{
    lock_buffer(buffer);

    // Tampon doluysa ve aciksa bekle
    while (buffer->count == buffer->capacity
           && !buffer->closed)
    {
        wait_buffer(buffer, &buffer->not_full, WAIT_NOT_FULL);
    }

    // Tampon kapatildiysa islemi sonlandir
    if (buffer->closed)
    {
        unlock_buffer(buffer);
        return 0;
    }

    // Dairesel tampon mantigiyla veriyi ekle ve sayaci artir
    buffer->data[buffer->in] = value;

    buffer->in = (buffer->in + 1)
                 % buffer->capacity;

    buffer->count++;

    // Kilit altinda loglanir: "produced" her zaman "consumed"dan once gorunur
    log_event("INFO", "%s produced item %d (buffer %d/%d)",
              monitor_thread_name(), value, buffer->count, buffer->capacity);
    monitor_count_produced(); // Uretim istatistigini guncelle

    // Bekleyen bir tuketici varsa uyandir
    pthread_cond_signal(&buffer->not_empty);

    unlock_buffer(buffer);

    return 1;
}

// Tampondan veri cikar
int buffer_get(Buffer *buffer, int *value)
{
    lock_buffer(buffer);

    // Tampon bossa ve aciksa bekle
    while (buffer->count == 0
           && !buffer->closed)
    {
        wait_buffer(buffer, &buffer->not_empty, WAIT_NOT_EMPTY);
    }

    // Tampon kapatildiysa islemi sonlandir
    if (buffer->closed)
    {
        unlock_buffer(buffer);
        return 0;
    }

    // Dairesel tampon mantigiyla veriyi cikar ve sayaci azalt
    *value = buffer->data[buffer->out];

    buffer->out = (buffer->out + 1)
                  % buffer->capacity;

    buffer->count--;

    // Tuketim olayini thread-safe sekilde logla ve sayaci artir
    log_event("INFO", "%s consumed item %d (buffer %d/%d)",
              monitor_thread_name(), *value, buffer->count, buffer->capacity);
    monitor_count_consumed();

    // Bekleyen bir uretici varsa uyandir
    pthread_cond_signal(&buffer->not_full);

    unlock_buffer(buffer);

    return 1;
}

// Tamponu kapat ve bekleyen thread'leri uyandir
void buffer_close(Buffer *buffer)
{
    pthread_mutex_lock(&buffer->mutex);

    buffer->closed = 1;

    // Tum bekleyen uretici ve tuketicileri uyandirarak temiz kapanisi sagla
    pthread_cond_broadcast(&buffer->not_full);
    pthread_cond_broadcast(&buffer->not_empty);

    pthread_mutex_unlock(&buffer->mutex);
}

// Tampon kaynaklarini temizle
void buffer_destroy(Buffer *buffer)
{
    pthread_cond_destroy(&buffer->not_full);
    pthread_cond_destroy(&buffer->not_empty);

    pthread_mutex_destroy(&buffer->mutex);

    free(buffer->data);
}
