#ifndef MONITOR_H
#define MONITOR_H

#include <pthread.h>

// Is parcacigi ve kaynak izleme modulu (Kisi 2)
//
// Kilit sirasi: tampon mutex -> izleyici mutex -> log mutex
// Izleyici thread tampon mutexlerini hic almaz; boylece sistem kilitlense de calismaya devam eder.

#define MAX_THREADS 64
#define MAX_RESOURCES 8
#define NAME_LEN 16

// Bir is parcaciginin anlik bekleme durumu
typedef enum
{
    WAIT_NONE,     // calisiyor veya uyuyor
    WAIT_MUTEX,    // mutex kilidi bekliyor
    WAIT_NOT_FULL, // dolu tamponda yer bekliyor
    WAIT_NOT_EMPTY // bos tamponda veri bekliyor
} WaitKind;

// Her bir is parcacigina ait izleme ve performans verileri
typedef struct
{
    char name[NAME_LEN];
    int active;            // kayitli ve henuz sonlanmamis mi
    int input, output;     // tukettigi / urettigi kaynak numarasi (-1: yok)
    WaitKind wait;         // su anki bekleme turu
    int wait_resource;     // beklenen kaynak numarasi
    unsigned long epoch;   // her durum degisiminde artan surum sayaci
    double wait_start;     // beklemenin basladigi an (sn)
    int cancellable;       // bekleme kurtarma amaciyla iptal edilebilir mi
    int abort_requested;   // kurban secildigini belirten bayrak
    int reported_blocked;  // uzun bekleme uyarisi verildi mi

    // Performans olcumleri (raporlama icin Kisi 3 de kullanabilir)
    double mutex_wait_time;  // mutex beklerken gecen toplam sure (sn)
    double buffer_wait_time; // dolu/bos tampon beklerken gecen sure (sn)
    unsigned long wait_count;
    unsigned long produced, consumed;
} ThreadInfo;

// Izlenen mutex kaynagina ait bilgiler
typedef struct
{
    char name[NAME_LEN];
    pthread_mutex_t *mutex;
    int holder;               // kilidi tutan thread indeksi (-1: serbest)
    unsigned long contention; // kilit mesgulken yapilan istek sayisi
} ResourceInfo;

// Tum sistemin anlik durum goruntusu (snapshot)
typedef struct
{
    ThreadInfo threads[MAX_THREADS];
    int thread_count;
    ResourceInfo resources[MAX_RESOURCES];
    int resource_count;
} SystemState;

// Genel kilitlenme ve kurtarma istatistikleri
typedef struct
{
    unsigned long deadlocks;  // tespit edilen kilitlenme sayisi
    unsigned long recoveries; // basarili kurtarma sayisi
} MonitorStats;

// Izleyiciyi ve istatistikleri sifirlar
void monitor_init(void);

// Izlenecek bir mutex tanimlar, kaynak numarasini dondurur (-1: hata)
int monitor_add_resource(pthread_mutex_t *mutex, const char *name);

// Thread kayit, cikis ve isim sorgulama fonksiyonlari
void monitor_register_thread(const char *name, int input, int output);
void monitor_unregister_thread(void);
const char *monitor_thread_name(void);

// Izlenen kilit ve kosul degiskeni islemleri
void monitor_lock(int resource);
int monitor_lock_cancellable(int resource); // 0: alindi, -1: iptal edildi
void monitor_unlock(int resource);
void monitor_cond_wait(int resource, pthread_cond_t *cond, WaitKind kind);

// Uretim ve tuketim sayaclarini gunceller
void monitor_count_produced(void);
void monitor_count_consumed(void);

// Izleyici thread'i baslatir (recover=1 ise kilitlenmeler cozulur)
int monitor_start(int recover);

// Izleyiciyi durdurur (tamponlar kapatilmadan ONCE cagrilmalidir)
void monitor_stop(void);

// Istatistik, durum kopyasi ve ozet rapor fonksiyonlari
MonitorStats monitor_get_stats(void);
void monitor_get_state(SystemState *out);
void monitor_print_report(double duration_seconds);

#endif