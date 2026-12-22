#ifndef C_KP_IPC_H
#define C_KP_IPC_H

#include <semaphore.h>
#include <stddef.h>
#include <sys/file.h>
#include <sys/types.h>

enum { PLAYERS = 16, NAME = 32, COMMAND = 128, OUTPUT = 4096 };

typedef struct {
    pid_t pid;
    int pending, closed;
    char command[COMMAND];
    char output[OUTPUT];
    size_t used;
} Slot;

typedef struct {
    sem_t wake;
    pid_t server;
    int stopped;
    Slot slots[PLAYERS];
} Lobby;

extern Lobby *lobby;

size_t length(const char *text);
void copy(char *destination, const char *source);
void fail(const char *message);
void print(const char *text);
void lock_lobby(int mode);
void connect_lobby(const char *id, int create);
void disconnect_lobby(void);
void stop_lobby(void);

#endif
