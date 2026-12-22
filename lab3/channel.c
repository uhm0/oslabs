#include "channel.h"
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/uio.h>
#include <unistd.h>

void fail(const char *message) {
    size_t n = 0;
    while (message[n])
        ++n;
    struct iovec parts[] = {{(void *)message, n}, {"\n", 1}};
    ssize_t ignored = writev(STDERR_FILENO, parts, 2);
    (void)ignored;
    _exit(1);
}

void unlink_channel(char *name) {
    name[1] = 'm';
    shm_unlink(name);
    name[1] = 'e';
    sem_unlink(name);
    name[1] = 'r';
    sem_unlink(name);
    name[1] = 'm';
}

Channel open_channel(char *name, int create) {
    int flags = create ? O_CREAT | O_EXCL : 0;
    int fd = shm_open(name, O_RDWR | flags, 0600);
    if (fd < 0)
        fail("shm_open failed");
    if (create && ftruncate(fd, sizeof(Block)) < 0) {
        shm_unlink(name);
        fail("ftruncate failed");
    }
    Channel ch = {0};
    ch.block = mmap(NULL, sizeof(Block), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    name[1] = 'e';
    ch.empty = sem_open(name, flags, 0600, 0);
    name[1] = 'r';
    ch.ready = sem_open(name, flags, 0600, 0);
    name[1] = 'm';
    if (ch.block == MAP_FAILED || ch.empty == SEM_FAILED || ch.ready == SEM_FAILED) {
        if (create)
            unlink_channel(name);
        fail("mmap or sem_open failed");
    }
    return ch;
}

void post(sem_t *sem) {
    if (sem_post(sem) < 0)
        fail("sem_post failed");
}

void close_channel(Channel *ch) {
    if (sem_close(ch->empty) || sem_close(ch->ready) || munmap(ch->block, sizeof(Block)))
        fail("Cannot close channel");
}
