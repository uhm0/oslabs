#include "ipc.h"
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <unistd.h>

static int read_line(char *line) {
    size_t n = 0;
    for (;;) {
        char c;
        ssize_t size = read(STDIN_FILENO, &c, 1);
        if (size < 0 && errno == EINTR)
            continue;
        if (size < 0)
            fail("read failed");
        if (!size && !n)
            return 0;
        if (!size || c == '\n') {
            line[n] = 0;
            return 1;
        }
        if (n + 1 == COMMAND)
            fail("Line too long");
        if (c != '\r')
            line[n++] = c;
    }
}

int main(int argc, char **argv) {
    if (argc != 2 && argc != 3)
        fail("Usage: ./client SERVER_ID [LOGIN]");
    char line[COMMAND];
    if (argc == 2) {
        print("Login: ");
        if (!read_line(line))
            return 1;
    } else {
        if (length(argv[2]) >= NAME)
            fail("Login too long");
        copy(line, argv[2]);
    }
    connect_lobby(argv[1], 0);
    Slot *slot = NULL;
    lock_lobby(LOCK_EX);
    for (int i = 0; i < PLAYERS; ++i) {
        if (!lobby->slots[i].pid) {
            slot = &lobby->slots[i];
            *slot = (Slot){.pid = getpid()};
            break;
        }
    }
    lock_lobby(LOCK_UN);
    if (!slot)
        fail("Lobby full");
    int submit = 1;
    struct pollfd input = {STDIN_FILENO, POLLIN, 0};
    for (;;) {
        char message[OUTPUT];
        lock_lobby(LOCK_EX);
        if (lobby->stopped || kill(lobby->server, 0) < 0) {
            lock_lobby(LOCK_UN);
            print("Server stopped.\n");
            break;
        }
        if (submit) {
            copy(slot->command, line);
            slot->pending = 1;
            submit = 0;
            if (sem_post(&lobby->wake))
                fail("sem_post failed");
        }
        int pending = slot->pending, closed = slot->closed;
        slot->output[slot->used] = 0;
        copy(message, slot->output);
        slot->used = 0;
        if (closed)
            slot->pid = 0;
        lock_lobby(LOCK_UN);
        print(message);
        if (closed)
            break;
        if (pending) {
            poll(NULL, 0, 2);
            continue;
        }
        int ready = poll(&input, 1, 60);
        if (ready < 0 && errno != EINTR)
            fail("poll failed");
        if (ready > 0) {
            if (!read_line(line))
                copy(line, "quit");
            submit = 1;
        }
    }
    disconnect_lobby();
    return 0;
}
