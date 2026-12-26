#ifndef PERFORMANCE_H
#define PERFORMANCE_H

// Performans analizi modulu (Kisi 3)
// Izleme modulunun topladigi sayaclardan odevde istenen metrikleri hesaplar.

typedef struct
{
    double elapsed;          // olculen calisma suresi (sn)
    unsigned long produced;  // tamponlara eklenen oge sayisi
    unsigned long consumed;  // tamponlardan alinan oge sayisi
    double throughput;       // tuketim / sn
    double avg_wait_ms;      // bekleme basina ortalama sure
    double avg_blocked_s;    // is parcacigi basina ortalama bloke suresi
    double blocked_percent;  // toplam is parcacigi zamaninin bloke gecen orani
    double mutex_wait_s;     // tum is parcaciklarinin toplam mutex beklemesi
    double buffer_wait_s;    // tum is parcaciklarinin toplam tampon beklemesi
    double cpu_percent;      // (kullanici + cekirdek zamani) / gecen sure
    unsigned long deadlocks; // tespit edilen kilitlenme sayisi
    double deadlock_rate;    // kilitlenme / sn
} PerformanceResult;

// Metrikleri hesaplar (tum is parcaciklari sonlandiktan sonra cagrilmalidir)
PerformanceResult performance_collect(double elapsed, double cpu_seconds);

// Sonuclari terminale yazdirir
void performance_print(const PerformanceResult *r);

// Sonuclari CSV dosyasinin sonuna ekler. Basarida 0, hatada -1
int performance_append_csv(const char *path, const char *label,
                           const PerformanceResult *r);

#endif
