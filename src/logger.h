#ifndef LOGGER_H
#define LOGGER_H

// Loglama modulu 
// Tum is parcaciklari ayni anda guvenle cagirabilir.

// path: log dosyasi (NULL ise dosyaya yazilmaz)
// quiet: 1 ise terminale yalnizca onemli olaylar (DEADLOCK, BLOCKED) yazilir
int log_init(const char *path, int quiet);
void log_close(void);

// Ornek cikti: [LOCK] C2 acquired Mutex A
void log_event(const char *tag, const char *format, ...)
    __attribute__((format(printf, 2, 3)));

#endif