#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

static void fail(const char *message) {
    size_t n = 0;
    while (message[n])
        ++n;
    ssize_t ignored = write(STDERR_FILENO, message, n);
    (void)ignored;
    _exit(1);
}

static int open_output(void) {
    char path[PATH_MAX];
    size_t len = 0;
    for (;;) {
        char c;
        ssize_t n = read(STDIN_FILENO, &c, 1);
        if (n < 0 && errno == EINTR)
            continue;
        if (n < 0)
            fail("Cannot read file name\n");
        if (!n || c == '\n')
            break;
        if (len == sizeof(path) - 1 || !c)
            fail("Invalid file name\n");
        path[len++] = c;
    }
    if (!len)
        fail("Expected two file names\n");
    path[len] = 0;
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd < 0)
        fail("Cannot open output file\n");
    return fd;
}

static void send_part(int fd, const char *data, size_t size) {
    while (size) {
        ssize_t sent = write(fd, data, size);
        if (sent < 0 && errno == EINTR)
            continue;
        if (sent <= 0)
            fail("Cannot write to pipe\n");
        data += sent;
        size -= sent;
    }
}

int main(void) {
    int files[2], pipes[2][2];
    pid_t children[2];
    for (int i = 0; i < 2; ++i)
        files[i] = open_output();

    char path[PATH_MAX];
    ssize_t len = readlink("/proc/self/exe", path, sizeof(path));
    if (len < 0 || len == sizeof(path))
        fail("readlink failed\n");
    while (len && path[len - 1] != '/')
        --len;
    path[len] = 0;
    if (chdir(path) < 0)
        fail("chdir failed\n");

    for (int i = 0; i < 2; ++i) {
        if (pipe2(pipes[i], O_CLOEXEC) < 0)
            fail("pipe failed\n");
        children[i] = fork();
        if (children[i] < 0)
            fail("fork failed\n");
        if (children[i] == 0) {
            if (dup2(pipes[i][0], STDIN_FILENO) < 0 || dup2(files[i], STDOUT_FILENO) < 0)
                fail("dup2 failed\n");
            execl("./child", "child", (char *)NULL);
            fail("exec child failed\n");
        }
        close(pipes[i][0]);
        close(files[i]);
    }

    signal(SIGPIPE, SIG_IGN);
    char buf[4096];
    int target = 0;
    for (;;) {
        ssize_t n = read(STDIN_FILENO, buf, sizeof(buf));
        if (n < 0 && errno == EINTR)
            continue;
        if (n < 0)
            fail("read failed\n");
        if (!n)
            break;
        ssize_t start = 0;
        for (ssize_t i = 0; i < n; ++i) {
            if (buf[i] != '\n')
                continue;
            send_part(pipes[target][1], buf + start, i + 1 - start);
            start = i + 1;
            target = 1 - target;
        }
        send_part(pipes[target][1], buf + start, n - start);
    }
    close(pipes[0][1]);
    close(pipes[1][1]);
    int failed = 0;
    for (int i = 0; i < 2; ++i) {
        int status;
        while (waitpid(children[i], &status, 0) < 0)
            if (errno != EINTR)
                fail("waitpid failed\n");
        if (!WIFEXITED(status) || WEXITSTATUS(status))
            failed = 1;
    }
    if (failed)
        fail("Child failed\n");
    return 0;
}
