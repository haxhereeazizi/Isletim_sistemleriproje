#ifndef DEADLOCK_H
#define DEADLOCK_H

#include "monitor.h"


typedef struct
{
    int deadlocked[MAX_THREADS]; // ilerlemesi imkansiz is parcaciklari
    int in_cycle[MAX_THREADS];   // mutex dongusunde yer alanlar
    int cycle[MAX_THREADS];      // dongu sirasi
    int cycle_length;            // 0: mutex dongusu yok
    int victim;                  // kurtarma adayi 
} DeadlockResult;

// Verilen sistem goruntusunu analiz eder. kilit almaz, yan etkisi yok
void deadlock_analyze(const SystemState *state, DeadlockResult *result);

// Tespiti terminale ve loga yazar
void deadlock_report(const SystemState *state, const DeadlockResult *result);

// --- Yapay kilitlenme testi (Deney 3) ---

// thread_name adli is parcacigi once first, sonra second kilidini alir.
// Is parcaciklari baslatilmadan ONCE cagrilmalidir.
void deadlock_set_injection(const char *thread_name, int first, int second);

// Uretici/tuketici her dongude cagirir; tanim yoksa hicbir sey yapmaz
void deadlock_inject_step(void);

#endif