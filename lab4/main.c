#include "api.h"
#include <errno.h>
#include <limits.h>
#include <sys/mman.h>
#include <unistd.h>

static void output(int fd, const char *s) {
    size_t size = 0;
    while (s[size])
        ++size;
    while (size) {
        ssize_t n = write(fd, s, size);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            _exit(1);
        s += n;
        size -= n;
    }
}

static void fail(const char *message) {
    output(STDERR_FILENO, message);
    output(STDERR_FILENO, "\n");
    _exit(1);
}

static void number(int value, char separator) {
    char buf[16];
    char *p = buf + sizeof(buf) - 1;
    *p = 0;
    *--p = separator;
    unsigned n = value < 0 ? 0u - value : (unsigned)value;
    do {
        *--p = '0' + n % 10;
        n /= 10;
    } while (n);
    if (value < 0)
        *--p = '-';
    output(STDOUT_FILENO, p);
}

#ifdef DYNAMIC
#include <dlfcn.h>

static void *library;
static int (*count_primes)(int, int);
static int *(*sort_array)(int *, size_t);

static void load(int second) {
    if (library && dlclose(library))
        fail(dlerror());
    library = dlopen(second ? "$ORIGIN/libsecond.so" : "$ORIGIN/libfirst.so", RTLD_NOW);
    if (!library)
        fail(dlerror());
    union { void *address; int (*function)(int, int); } count;
    union { void *address; int *(*function)(int *, size_t); } order;
    count.address = dlsym(library, "prime_count");
    count_primes = count.function;
    order.address = dlsym(library, "sort");
    sort_array = order.function;
    if (!count_primes || !sort_array)
        fail("Invalid library");
}
#else
#define count_primes prime_count
#define sort_array sort
#endif

static void execute(int *args, size_t n) {
#ifdef DYNAMIC
    static int second;
    if (n == 1 && args[0] == 0) {
        second = !second;
        load(second);
        output(STDOUT_FILENO, second ? "Library 2\n" : "Library 1\n");
        return;
    }
#endif
    if (n == 3 && args[0] == 1 && args[1] >= 1 && args[1] <= args[2]) {
        int count = count_primes(args[1], args[2]);
        if (count < 0)
            fail("Cannot allocate sieve");
        number(count, '\n');
    } else if (n > 1 && args[0] == 2) {
        int *result = sort_array(args + 1, n - 1);
        for (size_t i = 0; i < n - 1; ++i)
            number(result[i], i == n - 2 ? '\n' : ' ');
    } else {
        output(STDOUT_FILENO, "Invalid command\n");
    }
}

int main(void) {
#ifdef DYNAMIC
    load(0);
#endif
    size_t capacity = 64, count = 0;
    int *args = mmap(NULL, capacity * sizeof(int), PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (args == MAP_FAILED)
        fail("mmap failed");
    char buf[4096];
    long long value = 0;
    int sign = 0, digits = 0, invalid = 0;
    for (;;) {
        ssize_t n = read(STDIN_FILENO, buf, sizeof(buf));
        if (n < 0 && errno == EINTR)
            continue;
        if (n < 0)
            fail("read failed");
        if (!n && !count && !sign && !invalid)
            break;
        if (!n)
            buf[0] = '\n';
        for (ssize_t i = 0; i < (n ? n : 1); ++i) {
            char c = buf[i];
            if (invalid && c != '\n')
                continue;
            if (!sign && (c == '-' || c == '+')) {
                sign = c == '-' ? -1 : 1;
                continue;
            }
            if (c >= '0' && c <= '9') {
                if (!sign)
                    sign = 1;
                digits = 1;
                value = value * 10 + c - '0';
                if (value > (long long)INT_MAX + (sign < 0))
                    invalid = 1;
                continue;
            }
            if ((c != ' ' && c != '\t' && c != '\r' && c != '\n') || (sign && !digits))
                invalid = 1;
            if (digits && !invalid) {
                if (count == capacity) {
                    size_t bytes = capacity * sizeof(int);
                    args = mremap(args, bytes, 2 * bytes, MREMAP_MAYMOVE);
                    if (args == MAP_FAILED)
                        fail("mremap failed");
                    capacity *= 2;
                }
                args[count++] = sign * value;
            }
            sign = digits = 0;
            value = 0;
            if (c == '\n') {
                if (invalid || !count)
                    output(STDOUT_FILENO, "Invalid input\n");
                else
                    execute(args, count);
                count = 0;
                invalid = 0;
            }
        }
        if (!n)
            break;
    }
#ifdef DYNAMIC
    if (dlclose(library))
        fail(dlerror());
#endif
    return munmap(args, capacity * sizeof(int)) < 0;
}
