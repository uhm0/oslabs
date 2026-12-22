#include "channel.h"
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static int open_output(void) {
    char path[PATH_MAX];
    size_t len = 0;
    for (;;) {
        char c;
        ssize_t n = read(STDIN_FILENO, &c, 1);
        if (n < 0 && errno == EINTR)
            continue;
        if (n < 0)
            fail("Cannot read file name");
        if (!n || c == '\n')
            break;
        if (len == sizeof(path) - 1 || !c)
            fail("Invalid file name");
        path[len++] = c;
    }
    if (!len)
        fail("Expected two file names");
    path[len] = 0;
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd < 0)
        fail("Cannot open output file");
    return fd;
}

static void wait_empty(Channel *ch, char *name) {
    for (;;) {
        struct timespec until;
        if (clock_gettime(CLOCK_REALTIME, &until) < 0)
            fail("clock_gettime failed");
        ++until.tv_sec;
        if (sem_timedwait(ch->empty, &until) == 0)
            return;
        if (errno == EINTR)
            continue;
        if (errno != ETIMEDOUT || waitpid(ch->pid, NULL, WNOHANG) != 0) {
            if (name)
                unlink_channel(name);
            fail("Child unavailable");
        }
    }
}

int main(void) {
    int files[2];
    Channel children[2];
    for (int i = 0; i < 2; ++i)
        files[i] = open_output();

    char path[PATH_MAX];
    ssize_t len = readlink("/proc/self/exe", path, sizeof(path));
    if (len < 0 || len == sizeof(path))
        fail("readlink failed");
    while (len && path[len - 1] != '/')
        --len;
    path[len] = 0;
    if (chdir(path) < 0)
        fail("chdir failed");

    char name[32] = "/m_lab3_0_";
    int pos = sizeof("/m_lab3_0_") - 1;
    pid_t pid = getpid();
    for (pid_t n = pid; n; n /= 10)
        ++pos;
    while (pid) {
        name[--pos] = '0' + pid % 10;
        pid /= 10;
    }
    for (int i = 0; i < 2; ++i) {
        name[8] = '0' + i;
        Channel *ch = &children[i];
        *ch = open_channel(name, 1);
        ch->pid = fork();
        if (ch->pid < 0) {
            unlink_channel(name);
            fail("fork failed");
        }
        if (!ch->pid) {
            if (dup2(files[i], STDOUT_FILENO) < 0)
                fail("dup2 failed");
            execl("./child", "child", name, (char *)NULL);
            fail("exec failed");
        }
        close(files[i]);
        wait_empty(ch, name);
        unlink_channel(name);
        post(ch->empty);
    }

    char buf[sizeof(children[0].block->data)];
    int target = 0;
    for (;;) {
        ssize_t n = read(STDIN_FILENO, buf, sizeof(buf));
        if (n < 0 && errno == EINTR)
            continue;
        if (n < 0)
            fail("read failed");
        if (!n)
            break;
        ssize_t pos = 0;
        while (pos < n) {
            Channel *ch = &children[target];
            wait_empty(ch, NULL);
            Block *block = ch->block;
            block->size = 0;
            while (pos < n && buf[pos] != '\n')
                block->data[block->size++] = buf[pos++];
            block->more = pos == n;
            if (!block->more) {
                ++pos;
                target = 1 - target;
            }
            post(ch->ready);
        }
    }

    int failed = 0;
    for (int i = 0; i < 2; ++i) {
        Channel *ch = &children[i];
        wait_empty(ch, NULL);
        ch->block->size = -1;
        post(ch->ready);
        close_channel(ch);
        int status;
        while (waitpid(ch->pid, &status, 0) < 0)
            if (errno != EINTR)
                fail("waitpid failed");
        if (!WIFEXITED(status) || WEXITSTATUS(status))
            failed = 1;
    }
    return failed;
}
