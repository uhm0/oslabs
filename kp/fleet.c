#include "fleet.h"
#include "ipc.h"
#include <errno.h>
#include <sys/random.h>

static int fits(Fleet *fleet, int x, int y, int dx, int dy, int size) {
    for (int i = 0; i < size; ++i, x += dx, y += dy) {
        if (x >= 10 || y >= 10)
            return 0;
        for (int r = y - 1; r <= y + 1; ++r)
            for (int c = x - 1; c <= x + 1; ++c)
                if (r >= 0 && r < 10 && c >= 0 && c < 10 && fleet->cells[10 * r + c])
                    return 0;
    }
    return 1;
}

void deploy(Fleet *fleet) {
    int sizes[] = {0, 4, 3, 3, 2, 2, 2, 1, 1, 1, 1};
    int id = 1;
    while (id <= 10) {
        unsigned int random;
        if (getrandom(&random, sizeof(random), 0) != sizeof(random)) {
            if (errno == EINTR)
                continue;
            fail("getrandom failed");
        }
        int x = random % 10, y = random / 10 % 10;
        int dx = random / 100 % 2, dy = 1 - dx;
        if (!fits(fleet, x, y, dx, dy, sizes[id]))
            continue;
        for (int i = 0; i < sizes[id]; ++i)
            fleet->cells[10 * y + x + i * (10 * dy + dx)] = id;
        fleet->health[id] = sizes[id];
        ++id;
    }
    fleet->left = 20;
}

int coordinate(const char *s) {
    char column = s[0];
    if (column >= 'a' && column <= 'j')
        column -= 'a' - 'A';
    if (column < 'A' || column > 'J' || s[1] < '1' || s[1] > '9')
        return -1;
    int row = s[1] - '1';
    if (s[2]) {
        if (row || s[2] != '0' || s[3])
            return -1;
        row = 9;
    }
    return row * 10 + column - 'A';
}

void render(const Fleet *fleet, int own, char *out) {
    copy(out, "   ABCDEFGHIJ\n");
    out += length(out);
    for (int y = 0; y < 10; ++y) {
        *out++ = y == 9 ? '1' : ' ';
        *out++ = '0' + (y + 1) % 10;
        *out++ = ' ';
        for (int x = 0; x < 10; ++x) {
            int cell = fleet->cells[y * 10 + x];
            if (cell == -1)
                *out++ = 'o';
            else if (cell == -2)
                *out++ = 'X';
            else
                *out++ = own && cell ? '#' : '.';
        }
        *out++ = '\n';
    }
    *out = 0;
}
