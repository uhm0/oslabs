#include "channel.h"
#include <errno.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <unistd.h>

static void reverse_bytes(char *s, size_t n) {
    for (size_t i = 0; i < n / 2; ++i) {
        char tmp = s[i];
        s[i] = s[n - i - 1];
        s[n - i - 1] = tmp;
    }
}

static void output_reversed(char *line, size_t size) {
    for (size_t i = 0; i < size;) {
        size_t start = i++;
        while (i < size && (line[i] & 0xc0) == 0x80)
            ++i;
        reverse_bytes(line + start, i - start);
    }
    reverse_bytes(line, size);
    line[size++] = '\n';
    size_t pos = 0;
    while (pos < size) {
        ssize_t n = write(STDOUT_FILENO, line + pos, size - pos);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            fail("write failed");
        pos += n;
    }
}

int main(int argc, char **argv) {
    if (argc != 2 || prctl(PR_SET_PDEATHSIG, SIGTERM) < 0 || getppid() == 1)
        fail("Run parent first");
    Channel ch = open_channel(argv[1], 0);
    size_t size = 0, capacity = sizeof(ch.block->data) + 1;
    char *line = mmap(NULL, capacity, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (line == MAP_FAILED)
        fail("mmap failed");
    post(ch.empty);
    for (;;) {
        while (sem_wait(ch.ready) < 0)
            if (errno != EINTR)
                fail("sem_wait failed");
        if (ch.block->size < 0)
            break;
        if (size + ch.block->size >= capacity) {
            line = mremap(line, capacity, capacity * 2, MREMAP_MAYMOVE);
            if (line == MAP_FAILED)
                fail("mremap failed");
            capacity *= 2;
        }
        for (int i = 0; i < ch.block->size; ++i)
            line[size++] = ch.block->data[i];
        if (!ch.block->more) {
            output_reversed(line, size);
            size = 0;
        }
        post(ch.empty);
    }
    if (size)
        output_reversed(line, size);
    if (munmap(line, capacity) < 0)
        fail("munmap failed");
    close_channel(&ch);
    return 0;
}
