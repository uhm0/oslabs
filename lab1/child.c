#include <errno.h>
#include <sys/mman.h>
#include <unistd.h>

static void reverse_bytes(char *s, size_t n) {
    for (size_t i = 0; i < n / 2; ++i) {
        char tmp = s[i];
        s[i] = s[n - i - 1];
        s[n - i - 1] = tmp;
    }
}

static int output_reversed(char *line, size_t size) {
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
            return 1;
        pos += n;
    }
    return 0;
}

int main(void) {
    char buf[4096];
    size_t size = 0, capacity = sizeof(buf);
    char *line = mmap(NULL, capacity, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (line == MAP_FAILED)
        return 1;
    for (;;) {
        ssize_t n = read(STDIN_FILENO, buf, sizeof(buf));
        if (n < 0 && errno == EINTR)
            continue;
        if (n < 0)
            return 1;
        if (!n)
            break;
        for (ssize_t i = 0; i < n; ++i) {
            if (buf[i] == '\n') {
                if (output_reversed(line, size))
                    return 1;
                size = 0;
                continue;
            }
            if (size + 1 == capacity) {
                line = mremap(line, capacity, capacity * 2, MREMAP_MAYMOVE);
                if (line == MAP_FAILED)
                    return 1;
                capacity *= 2;
            }
            line[size++] = buf[i];
        }
    }
    if (size && output_reversed(line, size))
        return 1;
    return munmap(line, capacity) < 0;
}
