#ifndef CONFIG_H
#define CONFIG_H

// Yapilandirma ayristiricisi (Kisi 3)
//
// Desteklenen satirlar ('//' veya '#' sonrasi yorum sayilir):
//   A[22]      A tamponu, kapasite 22
//   t:20       calisma suresi (saniye)
//   P1>A       P1, A tamponuna uretir
//   A>C1       C1, A tamponundan tuketir
//   B>C3>A     C3, B'den tuketir ve A'ya uretir
//   P1:2       P1'in uretim araligi / islem suresi (ms)
//   P1!A,B     (Deney 3) P1 once A, sonra B kilidini alir

#include "monitor.h"

// Tek bir tamponun tanimi
typedef struct
{
    char name[NAME_LEN];
    int capacity;
} BufferSpec;

// Tek bir is parcaciginin tanimi
typedef struct
{
    char id[NAME_LEN];
    int input;       // tukettigi tamponun sirasi (-1: uretici)
    int output;      // urettigi tamponun sirasi (-1: saf tuketici)
    int interval_ms; // -1: henuz tanimlanmadi
    int lock_first;  // yapay kilitlenmede ilk alinan tampon (-1: yok)
    int lock_second; // yapay kilitlenmede ikinci alinan tampon (-1: yok)
} ThreadSpec;

// Dosyanin tamami
typedef struct
{
    BufferSpec buffers[MAX_RESOURCES];
    int buffer_count;
    ThreadSpec threads[MAX_THREADS];
    int thread_count;
    int duration_seconds;
} Config;

// Dosyayi okur ve dogrular. Basarida 0, hatada -1 doner (hata stderr'e yazilir)
int config_load(const char *path, Config *config);

#endif
