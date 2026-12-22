#include "ipc.h"
#include <errno.h>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <sys/uio.h>
#include <sys/stat.h>
#include <unistd.h>

static int lobby_fd;
Lobby *lobby;
static char lobby_path[48] = "/fleet_c_";

size_t length(const char *text) {
    size_t size = 0;
    while (text[size])
        ++size;
    return size;
}

void copy(char *destination, const char *source) {
    while (*source)
        *destination++ = *source++;
    *destination = 0;
}

void fail(const char *message) {
    struct iovec parts[] = {{(void *)message, length(message)}, {"\n", 1}};
    ssize_t ignored = writev(STDERR_FILENO, parts, 2);
    (void)ignored;
    _exit(1);
}

void print(const char *text) {
    size_t size = length(text);
    while (size) {
        ssize_t n = write(STDOUT_FILENO, text, size);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            _exit(1);
        text += n;
        size -= n;
    }
}

void lock_lobby(int mode) {
    while (flock(lobby_fd, mode) < 0)
        if (errno != EINTR)
            fail("flock failed");
}

void connect_lobby(const char *id, int create) {
    if (!*id || length(id) > 10)
        fail("Invalid server ID");
    for (int i = 0; id[i]; ++i)
        if (id[i] < '0' || id[i] > '9')
            fail("Invalid server ID");
    copy(lobby_path + length(lobby_path), id);
    lobby_fd = shm_open(lobby_path, O_RDWR | (create ? O_CREAT | O_EXCL : 0), 0600);
    if (lobby_fd < 0)
        fail("Cannot open lobby");
    lock_lobby(LOCK_EX);
    if (create && ftruncate(lobby_fd, sizeof(Lobby)) < 0) {
        shm_unlink(lobby_path);
        fail("ftruncate failed");
    }
    struct stat info;
    if (fstat(lobby_fd, &info) < 0 || info.st_size != sizeof(Lobby))
        fail("Invalid lobby");
    lobby = mmap(NULL, sizeof(Lobby), PROT_READ | PROT_WRITE, MAP_SHARED, lobby_fd, 0);
    if (lobby == MAP_FAILED || (create && sem_init(&lobby->wake, 1, 0))) {
        if (create)
            shm_unlink(lobby_path);
        fail("Cannot initialize lobby");
    }
    if (create)
        lobby->server = getpid();
    lock_lobby(LOCK_UN);
}

void disconnect_lobby(void) {
    if (munmap(lobby, sizeof(Lobby)) || close(lobby_fd))
        fail("Cannot close lobby");
}

void stop_lobby(void) {
    lock_lobby(LOCK_EX);
    lobby->stopped = 1;
    shm_unlink(lobby_path);
    sem_destroy(&lobby->wake);
    lock_lobby(LOCK_UN);
}
