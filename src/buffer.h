
#ifndef BUFFER_H
#define BUFFER_H

#include <pthread.h>

// Sinirli tampon (bounded buffer) veri yapisi
typedef struct
{
    int *data;                  
    int capacity;               
    int count;                  
    int in;                     
    int out;                    

    int closed;                 // Tamponun kapatilma durumu (1: kapali, 0: acik)

    pthread_mutex_t mutex;      
    pthread_cond_t not_full;    
    pthread_cond_t not_empty;   

    int monitor_id;             
} Buffer;

// Tampon olusturma ve kaynak temizleme fonksiyonlari
int buffer_init(Buffer *buffer, int capacity);
void buffer_destroy(Buffer *buffer);

// Tampona veri ekleme ve tampondan veri cikarma fonksiyonlari
int buffer_put(Buffer *buffer, int value);
int buffer_get(Buffer *buffer, int *value);

// Tamponu kapatip bekleyen tum thread'leri uyandirir
void buffer_close(Buffer *buffer);

// Tamponun mutexini deadlock ve kaynak takibi icin izleyiciye tanitir (thread'lerden once cagrilir)
void buffer_monitor(Buffer *buffer, const char *name);

#endif
