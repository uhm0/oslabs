#ifndef C_LAB3_CHANNEL_H
#define C_LAB3_CHANNEL_H

#include <semaphore.h>
#include <sys/types.h>

typedef struct {
    int size, more;
    char data[4096];
} Block;

typedef struct {
    Block *block;
    sem_t *empty, *ready;
    pid_t pid;
} Channel;

void fail(const char *message);
void unlink_channel(char *name);
Channel open_channel(char *name, int create);
void post(sem_t *sem);
void close_channel(Channel *ch);

#endif
