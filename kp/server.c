#include "fleet.h"
#include "ipc.h"
#include <errno.h>
#include <signal.h>
#include <time.h>
#include <unistd.h>

typedef struct {
    char login[NAME], room[NAME];
    int rival, turn;
    Fleet fleet;
} Player;

static Player players[PLAYERS];
static volatile sig_atomic_t stopped;

static void stop(int sig) {
    (void)sig;
    stopped = 1;
}

static int equal(const char *a, const char *b) {
    while (*a && *a == *b) {
        ++a;
        ++b;
    }
    return *a == *b;
}

static int valid(const char *s) {
    if (!*s || length(s) >= NAME)
        return 0;
    while (*s)
        if ((unsigned char)*s++ <= ' ')
            return 0;
    return 1;
}

static int find_player(const char *name, int by_room) {
    for (int i = 0; i < PLAYERS; ++i)
        if (equal(name, by_room ? players[i].room : players[i].login))
            return i;
    return -1;
}

static void send(int i, const char *text) {
    Slot *slot = &lobby->slots[i];
    size_t n = length(text);
    if (slot->used + n >= OUTPUT)
        slot->used = 0;
    copy(slot->output + slot->used, text);
    slot->used += n;
}

static void leave(int i) {
    Player *p = &players[i];
    if (p->rival >= 0) {
        Player *other = &players[p->rival];
        send(p->rival, "Opponent left. Game over.\n");
        other->room[0] = 0;
        other->rival = -1;
    }
    p->room[0] = 0;
    p->rival = -1;
}

static void join(int i, int host) {
    Player *p = &players[i], *h = &players[host];
    copy(p->room, h->room);
    p->rival = host;
    h->rival = i;
    p->turn = 0;
    h->turn = 1;
    p->fleet = (Fleet){0};
    h->fleet = (Fleet){0};
    deploy(&p->fleet);
    deploy(&h->fleet);
    send(host, p->login);
    send(host, " joined. Your turn.\n");
    send(i, "Game started. Opponent's turn.\n");
}

static void shoot(int i, const char *arg) {
    Player *p = &players[i];
    int j = p->rival;
    int pos = coordinate(arg);
    if (!p->turn) {
        send(i, "Not your turn.\n");
        return;
    }
    if (pos < 0) {
        send(i, "Use shoot A1 through J10.\n");
        return;
    }
    Fleet *target = &players[j].fleet;
    int id = target->cells[pos];
    if (id < 0) {
        send(i, "Already fired there.\n");
        return;
    }
    send(j, p->login);
    send(j, " fired at ");
    send(j, arg);
    if (!id) {
        target->cells[pos] = -1;
        p->turn = 0;
        players[j].turn = 1;
        send(i, "Miss. Opponent's turn.\n");
        send(j, ": miss. Your turn.\n");
        return;
    }
    target->cells[pos] = -2;
    --target->health[id];
    send(i, target->health[id] ? "Hit.\n" : "Sunk.\n");
    send(j, target->health[id] ? ": hit.\n" : ": sunk.\n");
    if (!--target->left) {
        send(i, "Victory!\n");
        send(j, "Defeat.\n");
        p->rival = players[j].rival = -1;
        p->room[0] = players[j].room[0] = 0;
    }
}

static void handle(int i) {
    Slot *slot = &lobby->slots[i];
    Player *p = &players[i];
    char *cmd = slot->command;
    if (!p->login[0]) {
        if (!valid(cmd) || find_player(cmd, 0) >= 0) {
            slot->closed = 1;
            send(i, "Invalid or duplicate login.\n");
            return;
        }
        copy(p->login, cmd);
        p->rival = -1;
        send(i, "Connected. Commands: create NAME, join NAME, list, invite LOGIN, board, shoot A1, leave, quit\n");
        return;
    }
    char *arg = cmd;
    while (*arg && *arg != ' ')
        ++arg;
    if (*arg)
        *arg++ = 0;
    if (equal(cmd, "quit")) {
        leave(i);
        p->login[0] = 0;
        slot->closed = 1;
        send(i, "Bye.\n");
        return;
    }
    if (equal(cmd, "list")) {
        send(i, "Open games:");
        for (int k = 0; k < PLAYERS; ++k) {
            if (players[k].room[0] && players[k].rival < 0) {
                send(i, " ");
                send(i, players[k].room);
            }
        }
        send(i, "\n");
        return;
    }
    if (equal(cmd, "create") || equal(cmd, "join")) {
        if (p->room[0]) {
            send(i, "Leave the current game first.\n");
            return;
        }
        if (!valid(arg)) {
            send(i, "Invalid game name.\n");
            return;
        }
        int host = find_player(arg, 1);
        if (equal(cmd, "create")) {
            if (host >= 0) {
                send(i, "Game already exists.\n");
                return;
            }
            copy(p->room, arg);
            send(i, "Game created. Waiting for opponent.\n");
            return;
        }
        if (host < 0 || players[host].rival >= 0) {
            send(i, "Game unavailable.\n");
            return;
        }
        join(i, host);
        return;
    }
    if (equal(cmd, "leave")) {
        leave(i);
        send(i, "In lobby.\n");
        return;
    }
    if (equal(cmd, "invite")) {
        if (!p->room[0] || p->rival >= 0) {
            send(i, "Create a game first.\n");
            return;
        }
        int j = find_player(arg, 0);
        if (!valid(arg) || j < 0 || j == i || players[j].room[0]) {
            send(i, "Player unavailable.\n");
            return;
        }
        send(j, p->login);
        send(j, " invites you: join ");
        send(j, p->room);
        send(j, "\n");
        send(i, "Invitation sent.\n");
        return;
    }
    if (p->rival < 0) {
        send(i, "No active game.\n");
        return;
    }
    if (equal(cmd, "shoot")) {
        shoot(i, arg);
        return;
    }
    if (equal(cmd, "board")) {
        char board[160];
        send(i, "Your fleet:\n");
        render(&p->fleet, 1, board);
        send(i, board);
        send(i, "Opponent:\n");
        render(&players[p->rival].fleet, 0, board);
        send(i, board);
        send(i, p->turn ? "Your turn.\n" : "Opponent's turn.\n");
        return;
    }
    send(i, "Unknown command.\n");
}

int main(void) {
    char digits[16] = {0};
    char *id = digits + sizeof(digits) - 1;
    for (pid_t n = getpid(); n; n /= 10)
        *--id = '0' + n % 10;
    signal(SIGINT, stop);
    signal(SIGTERM, stop);
    connect_lobby(id, 1);
    print("Server ID: ");
    print(id);
    print("\n");
    while (!stopped) {
        struct timespec until;
        if (clock_gettime(CLOCK_REALTIME, &until) < 0)
            fail("clock_gettime failed");
        ++until.tv_sec;
        if (sem_timedwait(&lobby->wake, &until) < 0 && errno != ETIMEDOUT && errno != EINTR)
            fail("sem_timedwait failed");
        lock_lobby(LOCK_EX);
        for (int i = 0; i < PLAYERS; ++i) {
            Slot *slot = &lobby->slots[i];
            if (!slot->pid)
                continue;
            if (kill(slot->pid, 0) < 0 && errno == ESRCH) {
                if (players[i].login[0])
                    leave(i);
                players[i].login[0] = 0;
                slot->pid = 0;
            } else if (slot->pending) {
                handle(i);
                slot->pending = 0;
            }
        }
        lock_lobby(LOCK_UN);
    }
    stop_lobby();
    disconnect_lobby();
    return 0;
}
