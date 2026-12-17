
#include "buffer.h"
#include <stdio.h>
#include <stdlib.h>

// Tamponu olustur
int buffer_init(Buffer *buffer, int capacity)
{
    if (capacity <= 0)
        return -1;

    buffer->data = malloc(capacity * sizeof(int));

    if (buffer->data == NULL)
        return -1;

    buffer->capacity = capacity;
    buffer->count = 0;
    buffer->in = 0;
    buffer->out = 0;
    buffer->closed = 0;

    if (pthread_mutex_init(&buffer->mutex, NULL) != 0)
    {
        free(buffer->data);
        return -1;
    }

    if (pthread_cond_init(&buffer->not_full, NULL) != 0)
    {
        pthread_mutex_destroy(&buffer->mutex);
        free(buffer->data);
        return -1;
    }

    if (pthread_cond_init(&buffer->not_empty, NULL) != 0)
    {
        pthread_cond_destroy(&buffer->not_full);
        pthread_mutex_destroy(&buffer->mutex);
        free(buffer->data);
        return -1;
    }

    return 0;
}

// Tampona veri ekle
int buffer_put(Buffer *buffer, int value)
{
    pthread_mutex_lock(&buffer->mutex);

    // Tampon doluysa ve aciksa bekle
    while (buffer->count == buffer->capacity
           && !buffer->closed)
    {
        printf("Tampon dolu! Uretici bekliyor.\n");

        pthread_cond_wait(&buffer->not_full,
                          &buffer->mutex);
    }

    // Tampon kapatildiysa islemi sonlandir
    if (buffer->closed)
    {
        pthread_mutex_unlock(&buffer->mutex);
        return 0;
    }

    buffer->data[buffer->in] = value;

    buffer->in = (buffer->in + 1)
                 % buffer->capacity;

    buffer->count++;

    printf("Eklenen: %d | Doluluk: %d/%d\n",
           value, buffer->count, buffer->capacity);

    pthread_cond_signal(&buffer->not_empty);

    pthread_mutex_unlock(&buffer->mutex);

    return 1;
}

// Tampondan veri cikar
int buffer_get(Buffer *buffer, int *value)
{
    pthread_mutex_lock(&buffer->mutex);

    // Tampon bossa ve aciksa bekle
    while (buffer->count == 0
           && !buffer->closed)
    {
        printf("Tampon bos! Tuketici bekliyor.\n");

        pthread_cond_wait(&buffer->not_empty,
                          &buffer->mutex);
    }

    // Tampon kapatildiysa islemi sonlandir
    if (buffer->closed)
    {
        pthread_mutex_unlock(&buffer->mutex);
        return 0;
    }

    *value = buffer->data[buffer->out];

    buffer->out = (buffer->out + 1)
                  % buffer->capacity;

    buffer->count--;

    printf("Cikarilan: %d | Doluluk: %d/%d\n",
           *value, buffer->count, buffer->capacity);

    pthread_cond_signal(&buffer->not_full);

    pthread_mutex_unlock(&buffer->mutex);

    return 1;
}

// Tamponu kapat ve bekleyen thread'leri uyandir
void buffer_close(Buffer *buffer)
{
    pthread_mutex_lock(&buffer->mutex);

    buffer->closed = 1;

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
