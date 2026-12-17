
#ifndef BUFFER_H
#define BUFFER_H

#include <pthread.h>

// Sinirli tampon veri yapisi
typedef struct
{
    int *data;
    int capacity;
    int count;
    int in;
    int out;

    int closed; // Tamponun kapatilma durumu

    pthread_mutex_t mutex;
    pthread_cond_t not_full;
    pthread_cond_t not_empty;

} Buffer;

// Tampon fonksiyonlari
int buffer_init(Buffer *buffer, int capacity);
void buffer_destroy(Buffer *buffer);

int buffer_put(Buffer *buffer, int value);
int buffer_get(Buffer *buffer, int *value);

void buffer_close(Buffer *buffer);

#endif
