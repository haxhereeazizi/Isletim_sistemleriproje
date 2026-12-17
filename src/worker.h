
#ifndef WORKER_H
#define WORKER_H

#include "buffer.h"

typedef struct
{
    const char *id;
    Buffer *input;
    Buffer *output;
    int interval_ms;

} WorkerConfig;

void *producer(void *arg);
void *consumer(void *arg);

#endif
