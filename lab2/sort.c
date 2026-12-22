#include <errno.h>
#include <limits.h>
#include <pthread.h>
#include <stdint.h>
#include <sys/mman.h>
#include <time.h>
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

static void *allocate(size_t size) {
    void *p = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (p == MAP_FAILED)
        fail("mmap failed");
    return p;
}

static void step(int *a, size_t begin, size_t end, size_t width, size_t gap) {
    for (size_t pair = begin; pair < end; ++pair) {
        size_t i = pair + (pair & ~(gap - 1));
        size_t j = i + gap;
        if ((i & width) ? a[i] < a[j] : a[i] > a[j]) {
            int t = a[i];
            a[i] = a[j];
            a[j] = t;
        }
    }
}

static void sequential(int *a, size_t n) {
    for (size_t width = 2; width <= n; width *= 2)
        for (size_t gap = width / 2; gap; gap /= 2)
            step(a, 0, n / 2, width, gap);
}

typedef struct {
    int *data;
    size_t n, begin, end;
    pthread_barrier_t *barrier;
    pthread_t thread;
} Worker;

static void *worker(void *arg) {
    Worker *w = arg;
    for (size_t width = 2; width <= w->n; width *= 2) {
        for (size_t gap = width / 2; gap; gap /= 2) {
            step(w->data, w->begin, w->end, width, gap);
            int rc = pthread_barrier_wait(w->barrier);
            if (rc && rc != PTHREAD_BARRIER_SERIAL_THREAD)
                fail("pthread_barrier_wait failed");
        }
    }
    return NULL;
}

static void parallel(int *a, size_t n, int count, Worker *workers) {
    pthread_barrier_t barrier;
    if (pthread_barrier_init(&barrier, NULL, count))
        fail("pthread_barrier_init failed");
    for (int i = 0; i < count; ++i) {
        Worker *w = &workers[i];
        w->data = a;
        w->n = n;
        w->begin = n / 2 * i / count;
        w->end = n / 2 * (i + 1) / count;
        w->barrier = &barrier;
        if (i && pthread_create(&w->thread, NULL, worker, w))
            fail("pthread_create failed");
    }
    worker(workers);
    for (int i = 1; i < count; ++i)
        if (pthread_join(workers[i].thread, NULL))
            fail("pthread_join failed");
    pthread_barrier_destroy(&barrier);
}

static long long now(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) < 0)
        fail("clock_gettime failed");
    return ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

static void number(long long value, int decimals) {
    char buf[32];
    char *p = buf + sizeof(buf) - 1;
    *p = 0;
    unsigned long long n = value < 0 ? 0ULL - value : (unsigned long long)value;
    for (int i = 0; i <= decimals || n; ++i) {
        if (decimals && i == decimals)
            *--p = '.';
        *--p = '0' + n % 10;
        n /= 10;
    }
    if (value < 0)
        *--p = '-';
    output(STDOUT_FILENO, p);
}

static void report(int threads, long long elapsed, long long sequential) {
    if (threads) {
        output(STDOUT_FILENO, "Threads: ");
        number(threads, 0);
        output(STDOUT_FILENO, ", time: ");
    } else {
        output(STDOUT_FILENO, "Sequential: ");
    }
    number(elapsed, 0);
    output(STDOUT_FILENO, " ns");
    if (threads) {
        double speedup = elapsed ? (double)sequential / elapsed : 0;
        output(STDOUT_FILENO, ", speedup: ");
        number(speedup * 1000 + 0.5, 3);
        output(STDOUT_FILENO, ", efficiency: ");
        number(speedup * 100000 / threads + 0.5, 3);
        output(STDOUT_FILENO, "%");
    }
    output(STDOUT_FILENO, "\n");
}

static size_t read_array(int **array, size_t *capacity) {
    char buf[4096];
    size_t size = 0;
    long long value = 0;
    int sign = 0, digits = 0;
    for (;;) {
        ssize_t n = read(STDIN_FILENO, buf, sizeof(buf));
        if (n < 0 && errno == EINTR)
            continue;
        if (n < 0)
            fail("read failed");
        if (!n)
            buf[0] = ' ';
        for (ssize_t i = 0; i < (n ? n : 1); ++i) {
            char c = buf[i];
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
                    fail("Integer overflow");
                continue;
            }
            if (c != ' ' && (c < '\t' || c > '\r'))
                fail("Expected an integer");
            if (!sign)
                continue;
            if (!digits)
                fail("Expected digits after sign");
            if (size == *capacity) {
                size_t bytes = size * sizeof(int);
                *array = mremap(*array, bytes, 2 * bytes, MREMAP_MAYMOVE);
                if (*array == MAP_FAILED)
                    fail("mremap failed");
                *capacity *= 2;
            }
            (*array)[size++] = sign * value;
            sign = digits = 0;
            value = 0;
        }
        if (!n)
            return size;
    }
}

int main(int argc, char **argv) {
    int limit = 0;
    size_t generated = 0;
    for (int i = 1; i < argc; i += 2) {
        if (i + 1 == argc || argv[i][0] != '-' || !argv[i][1] || argv[i][2])
            fail("Usage: ./sort -t threads [-n size]");
        int value = 0;
        for (const char *p = argv[i + 1]; *p; ++p) {
            int digit = *p - '0';
            if (digit < 0 || digit > 9 || value > (INT_MAX - digit) / 10)
                fail("Invalid argument");
            value = value * 10 + digit;
        }
        if (!value)
            fail("Expected a positive argument");
        if (argv[i][1] == 't')
            limit = value;
        else if (argv[i][1] == 'n')
            generated = value;
        else
            fail("Unknown option");
    }
    if (!limit)
        fail("Usage: ./sort -t threads [-n size]");
    size_t n = 1, size = 0;
    while (n < generated)
        n *= 2;
    int *input = allocate(n * sizeof(int));
    if (generated) {
        uint32_t state = 42;
        while (size < generated) {
            state = 1664525 * state + 1013904223;
            input[size++] = (int)state;
        }
    } else {
        size = read_array(&input, &n);
    }
    if (!size)
        fail("Empty array");
    for (size_t i = size; i < n; ++i)
        input[i] = INT_MAX;
    size_t bytes = n * sizeof(int);
    int *result = allocate(bytes);
    int *work = allocate(bytes);
    Worker *workers = allocate(limit * sizeof(Worker));
    for (size_t i = 0; i < n; ++i)
        result[i] = input[i];
    long long start = now();
    sequential(result, n);
    long long elapsed = now() - start;
    report(0, elapsed, elapsed);
    for (int count = 1; count <= limit; ++count) {
        for (size_t i = 0; i < n; ++i)
            work[i] = input[i];
        start = now();
        parallel(work, n, count, workers);
        long long duration = now() - start;
        for (size_t i = 0; i < n; ++i)
            if (result[i] != work[i] || (i && work[i - 1] > work[i]))
                fail("Sort verification failed");
        report(count, duration, elapsed);
    }
    if (!generated) {
        for (size_t i = 0; i < size; ++i) {
            number(result[i], 0);
            output(STDOUT_FILENO, i + 1 == size ? "\n" : " ");
        }
    }
    munmap(input, bytes);
    munmap(result, bytes);
    munmap(work, bytes);
    munmap(workers, limit * sizeof(Worker));
    return 0;
}
