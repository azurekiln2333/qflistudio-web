#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "../../native/toolchain/events/qfli_frame_sink.h"

#if defined(__ANDROID__)
#if (defined(__aarch64__) && defined(__x86_64__)) || \
    (!defined(__aarch64__) && !defined(__x86_64__))
#error "Expected actual Android arm64 or x86_64 compiler"
#endif
int main(void)
{
    qfli_frame_sink sink;
    const unsigned char frame[] = "{}\n";
    const struct timespec deadline = {0, 0};
    size_t written = 0;
    qfli_frame_sink_result result = qfli_frame_sink_init(&sink, -1);
    result = (qfli_frame_sink_result)(result +
        qfli_frame_sink_write(&sink, frame, sizeof(frame) - 1, &deadline, &written));
    return (int)result; /* Link probe only; never executed. */
}
#else
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#define CHECK(value) do { if (!(value)) { \
    (void)fprintf(stderr, "frame-sink:%d: %s\n", __LINE__, #value); exit(1); \
} } while (0)
enum operation { STAT_CALL, FLAGS_CALL, SIGNAL_CALL, CLOCK_CALL, WRITE_CALL, POLL_CALL, CALLS };
static unsigned counts[CALLS];
static int fail_operation = -1, fail_errno, fail_ordinal;
static int write_steps[16], poll_steps[16], expected_timeout;
static size_t write_count, write_index, poll_count, poll_index;
static struct timespec times[16];
static size_t time_count, time_index;
static const unsigned char frame[] = "{}\n";

int qfli_test_fstat(int fd, struct stat *value);
int qfli_test_fcntl(int fd, int command, ...);
int qfli_test_sigaction(int number, const struct sigaction *action, struct sigaction *previous);
int qfli_test_clock_gettime(clockid_t id, struct timespec *value);
ssize_t qfli_test_write(int fd, const void *bytes, size_t length);
int qfli_test_poll(struct pollfd *fds, nfds_t count, int timeout);

static int fault(enum operation operation)
{
    ++counts[operation];
    if (fail_operation == (int)operation && counts[operation] == (unsigned)fail_ordinal) {
        errno = fail_errno;
        return 1;
    }
    return 0;
}
int qfli_test_fstat(int fd, struct stat *value)
{ return fault(STAT_CALL) ? -1 : fstat(fd, value); }
int qfli_test_fcntl(int fd, int command, ...)
{ CHECK(command == F_GETFL); return fault(FLAGS_CALL) ? -1 : fcntl(fd, command); }
int qfli_test_sigaction(int number, const struct sigaction *action, struct sigaction *previous)
{
    CHECK(number == SIGPIPE && action == NULL && previous != NULL);
    return fault(SIGNAL_CALL) ? -1 : sigaction(number, action, previous);
}
int qfli_test_clock_gettime(clockid_t id, struct timespec *value)
{
    CHECK(id == CLOCK_MONOTONIC);
    if (fault(CLOCK_CALL)) return -1;
    if (time_count) {
        CHECK(time_index < time_count);
        *value = times[time_index++];
        return 0;
    }
    return clock_gettime(id, value);
}
ssize_t qfli_test_write(int fd, const void *bytes, size_t length)
{
    if (fault(WRITE_CALL)) return -1;
    if (write_index < write_count) {
        int step = write_steps[write_index++];
        if (step < 0) { errno = -step; return -1; }
        if (!step) return 0;
        if ((size_t)step < length) length = (size_t)step;
    }
    return write(fd, bytes, length); /* Positive returns always emit real bytes. */
}
int qfli_test_poll(struct pollfd *fds, nfds_t count, int timeout)
{
    CHECK(count == 1 && fds[0].events == POLLOUT && timeout > 0);
    if (expected_timeout) CHECK(timeout == expected_timeout);
    if (fault(POLL_CALL)) return -1;
    if (poll_index < poll_count) {
        int step = poll_steps[poll_index++];
        if (step < 0) { errno = -step; return -1; }
        fds[0].revents = (short)step;
        return step ? 1 : 0;
    }
    return poll(fds, count, timeout);
}
static void reset(void)
{
    memset(counts, 0, sizeof(counts));
    fail_operation = -1; fail_errno = EIO; fail_ordinal = 1;
    write_count = write_index = poll_count = poll_index = time_count = time_index = 0;
    expected_timeout = 0;
}
static struct timespec deadline_ms(long milliseconds)
{
    struct timespec result;
    CHECK(clock_gettime(CLOCK_MONOTONIC, &result) == 0);
    result.tv_sec += milliseconds / 1000;
    result.tv_nsec += (milliseconds % 1000) * 1000000L;
    if (result.tv_nsec >= 1000000000L) { ++result.tv_sec; result.tv_nsec -= 1000000000L; }
    return result;
}
static void close_pair(int fds[2])
{ CHECK(close(fds[0]) == 0); CHECK(close(fds[1]) == 0); }
static void new_sink(int fds[2], qfli_frame_sink *sink)
{
    reset();
    CHECK(pipe2(fds, O_NONBLOCK | O_CLOEXEC) == 0);
    CHECK(qfli_frame_sink_init(sink, fds[1]) == QFLI_FRAME_SINK_OK);
    reset();
}
static void poison_stays(qfli_frame_sink *sink)
{
    unsigned before[CALLS];
    struct timespec deadline = deadline_ms(1000);
    size_t written = 99;
    memcpy(before, counts, sizeof(before));
    CHECK(!sink->ready);
    CHECK(qfli_frame_sink_write(sink, frame, 3, &deadline, &written) == QFLI_FRAME_SINK_POISONED);
    CHECK(written == 0 && memcmp(before, counts, sizeof(before)) == 0);
}
static void prefix(int fd, const unsigned char *bytes, size_t length)
{
    unsigned char received[65536];
    size_t used = 0;
    for (;;) {
        ssize_t count = read(fd, received + used, sizeof(received) - used);
        if (count > 0) { used += (size_t)count; CHECK(used <= length); }
        else { CHECK(count < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)); break; }
    }
    CHECK(used == length && memcmp(received, bytes, length) == 0);
}
static void handler(int number) { (void)number; }
static void preconditions(void)
{
    int fds[2], sockets[2], file;
    qfli_frame_sink sink = {99, 1};
    struct sigaction action = {0};
    reset();
    CHECK(qfli_frame_sink_init(NULL, -1) == QFLI_FRAME_SINK_INVALID_ARGUMENT);
    CHECK(qfli_frame_sink_init(&sink, -1) == QFLI_FRAME_SINK_IO);
    CHECK(sink.fd == -1 && sink.ready == 0);
    CHECK(pipe2(fds, O_CLOEXEC) == 0);
    CHECK(qfli_frame_sink_init(&sink, fds[1]) == QFLI_FRAME_SINK_BAD_FD);
    CHECK(fcntl(fds[1], F_SETFL, O_NONBLOCK) == 0);
    CHECK(qfli_frame_sink_init(&sink, fds[0]) == QFLI_FRAME_SINK_BAD_FD);
    file = open("/dev/null", O_WRONLY | O_NONBLOCK); CHECK(file >= 0);
    CHECK(qfli_frame_sink_init(&sink, file) == QFLI_FRAME_SINK_BAD_FD); CHECK(close(file) == 0);
    CHECK(socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK, 0, sockets) == 0);
    CHECK(qfli_frame_sink_init(&sink, sockets[1]) == QFLI_FRAME_SINK_BAD_FD); close_pair(sockets);
    CHECK(sigemptyset(&action.sa_mask) == 0);
    action.sa_handler = SIG_DFL; CHECK(sigaction(SIGPIPE, &action, NULL) == 0);
    CHECK(qfli_frame_sink_init(&sink, fds[1]) == QFLI_FRAME_SINK_SIGPIPE_UNSAFE);
    action.sa_handler = handler; CHECK(sigaction(SIGPIPE, &action, NULL) == 0);
    CHECK(qfli_frame_sink_init(&sink, fds[1]) == QFLI_FRAME_SINK_SIGPIPE_UNSAFE);
    CHECK(counts[WRITE_CALL] == 0);
    action.sa_handler = SIG_IGN; CHECK(sigaction(SIGPIPE, &action, NULL) == 0);
    close_pair(fds);
}
static void arguments(void)
{
    int fds[2]; qfli_frame_sink sink; size_t written;
    struct timespec deadline = deadline_ms(1000), bad = {-1, 0};
    const unsigned char bad_frames[][4] = {"", "\n", "{}", "{\n}", {0, '}', '\n', 0}};
    const size_t lengths[] = {0, 1, 2, 4, 3};
    new_sink(fds, &sink);
    for (size_t i = 0; i < sizeof(lengths) / sizeof(lengths[0]); ++i) {
        written = 99;
        CHECK(qfli_frame_sink_write(&sink, bad_frames[i], lengths[i], &deadline, &written) == QFLI_FRAME_SINK_INVALID_ARGUMENT);
        CHECK(written == 0 && sink.ready);
    }
    CHECK(qfli_frame_sink_write(&sink, frame, 65537, &deadline, &written) == QFLI_FRAME_SINK_INVALID_ARGUMENT);
    CHECK(qfli_frame_sink_write(&sink, frame, 3, &bad, &written) == QFLI_FRAME_SINK_INVALID_ARGUMENT);
    bad.tv_sec = 0; bad.tv_nsec = 1000000000L;
    CHECK(qfli_frame_sink_write(&sink, frame, 3, &bad, &written) == QFLI_FRAME_SINK_INVALID_ARGUMENT);
    CHECK(qfli_frame_sink_write(NULL, frame, 3, &deadline, &written) == QFLI_FRAME_SINK_INVALID_ARGUMENT);
    CHECK(qfli_frame_sink_write(&sink, NULL, 3, &deadline, &written) == QFLI_FRAME_SINK_INVALID_ARGUMENT);
    CHECK(qfli_frame_sink_write(&sink, frame, 3, NULL, &written) == QFLI_FRAME_SINK_INVALID_ARGUMENT);
    CHECK(qfli_frame_sink_write(&sink, frame, 3, &deadline, NULL) == QFLI_FRAME_SINK_INVALID_ARGUMENT);
    for (size_t i = 0; i < CALLS; ++i) CHECK(counts[i] == 0);
    CHECK(qfli_frame_sink_write(&sink, frame, 3, &deadline, &written) == QFLI_FRAME_SINK_OK);
    CHECK(written == 3 && sink.ready); prefix(fds[0], frame, 3); close_pair(fds);
}
static void injected(void)
{
    for (int operation = STAT_CALL; operation < CALLS; ++operation) {
        int fds[2]; qfli_frame_sink sink; size_t written = 99;
        struct timespec deadline = deadline_ms(1000);
        new_sink(fds, &sink); fail_operation = operation;
        if (operation == POLL_CALL) { write_steps[0] = -EAGAIN; write_count = 1; }
        CHECK(qfli_frame_sink_write(&sink, frame, 3, &deadline, &written) == QFLI_FRAME_SINK_IO);
        CHECK(written == 0); poison_stays(&sink); prefix(fds[0], frame, 0); close_pair(fds);
    }
    for (int operation = STAT_CALL; operation <= SIGNAL_CALL; ++operation) {
        int fds[2]; qfli_frame_sink sink;
        CHECK(pipe2(fds, O_NONBLOCK) == 0); reset(); fail_operation = operation; fail_errno = EINTR;
        CHECK(qfli_frame_sink_init(&sink, fds[1]) == QFLI_FRAME_SINK_IO);
        CHECK(sink.fd == -1 && !sink.ready && counts[operation] == 1); close_pair(fds);
    }
    for (int ending = 0; ending < 3; ++ending) {
        int fds[2]; qfli_frame_sink sink; size_t written; struct timespec deadline = deadline_ms(1000);
        new_sink(fds, &sink); write_steps[0] = 1; write_steps[1] = ending == 0 ? 0 : (ending == 1 ? -EPIPE : -EIO); write_count = 2;
        CHECK(qfli_frame_sink_write(&sink, frame, 3, &deadline, &written) == QFLI_FRAME_SINK_IO);
        CHECK(written == 1); poison_stays(&sink); prefix(fds[0], frame, 1); close_pair(fds);
    }
    {
        int fds[2]; qfli_frame_sink sink; size_t written; struct timespec deadline = deadline_ms(1000);
        new_sink(fds, &sink); write_steps[0] = -EINTR; write_steps[1] = 1; write_steps[2] = -EAGAIN; write_steps[3] = 1; write_count = 4;
        poll_steps[0] = -EINTR; poll_steps[1] = 0; poll_steps[2] = POLLOUT; poll_count = 3;
        CHECK(qfli_frame_sink_write(&sink, frame, 3, &deadline, &written) == QFLI_FRAME_SINK_OK);
        CHECK(written == 3 && counts[WRITE_CALL] == 5 && counts[POLL_CALL] == 3 && counts[CLOCK_CALL] == 8);
        prefix(fds[0], frame, 3); close_pair(fds);
    }
    {
        const int events[] = {POLLERR, POLLHUP, POLLNVAL, POLLIN, POLLOUT | POLLERR};
        for (size_t i = 0; i < sizeof(events) / sizeof(events[0]); ++i) {
            int fds[2]; qfli_frame_sink sink; size_t written; struct timespec deadline = deadline_ms(1000);
            new_sink(fds, &sink); write_steps[0] = -EAGAIN; write_count = 1; poll_steps[0] = events[i]; poll_count = 1;
            CHECK(qfli_frame_sink_write(&sink, frame, 3, &deadline, &written) == QFLI_FRAME_SINK_IO);
            CHECK(written == 0); poison_stays(&sink); close_pair(fds);
        }
    }
}
static void clock_cases(void)
{
    for (int mode = 0; mode < 4; ++mode) {
        int fds[2]; qfli_frame_sink sink; size_t written;
        struct timespec deadline = {20, 0};
        new_sink(fds, &sink);
        if (mode == 0) { times[0] = deadline; time_count = 1; }
        else if (mode == 1) {
            times[0] = (struct timespec){19, 0}; times[1] = deadline; time_count = 2;
            write_steps[0] = -EAGAIN; write_count = 1;
        } else if (mode == 2) {
            times[0] = (struct timespec){19, 0}; times[1] = deadline; time_count = 2;
            write_steps[0] = 1; write_count = 1;
        } else { times[0] = (struct timespec){-1, 0}; time_count = 1; }
        CHECK(qfli_frame_sink_write(&sink, frame, 3, &deadline, &written) ==
              (mode == 3 ? QFLI_FRAME_SINK_IO : QFLI_FRAME_SINK_TIMEOUT));
        CHECK(written == (mode == 2 ? 1u : 0u) && counts[POLL_CALL] == 0);
        poison_stays(&sink); prefix(fds[0], frame, written); close_pair(fds);
    }
    for (int huge = 0; huge < 2; ++huge) {
        int fds[2]; qfli_frame_sink sink; size_t written;
        struct timespec deadline = huge ? (struct timespec){(time_t)INT_MAX, 0} : (struct timespec){20, 1};
        new_sink(fds, &sink); times[0] = (struct timespec){19, 0}; times[1] = (struct timespec){20, 0}; times[2] = times[1]; time_count = 3;
        write_steps[0] = -EAGAIN; write_count = 1; poll_steps[0] = POLLOUT; poll_count = 1; expected_timeout = huge ? INT_MAX : 1;
        CHECK(qfli_frame_sink_write(&sink, frame, 3, &deadline, &written) == QFLI_FRAME_SINK_OK);
        CHECK(written == 3 && time_index == 3); prefix(fds[0], frame, 3); close_pair(fds);
    }
}
static void real_pipe(void)
{
    int fds[2], status; qfli_frame_sink sink; size_t written;
    unsigned char large[65536]; struct timespec deadline; pid_t child;
    memset(large, ' ', sizeof(large)); large[0] = '0'; large[sizeof(large) - 1] = '\n';
    new_sink(fds, &sink); CHECK(fcntl(fds[1], F_SETPIPE_SZ, 4096) > 0);
    child = fork(); CHECK(child >= 0);
    if (child == 0) {
        size_t used = 0; unsigned char buffer[1024];
        CHECK(close(fds[1]) == 0); CHECK(fcntl(fds[0], F_SETFL, 0) == 0);
        for (;;) { ssize_t count = read(fds[0], buffer, sizeof(buffer));
            if (count > 0) { CHECK((size_t)count <= sizeof(large) - used); CHECK(memcmp(buffer, large + used, (size_t)count) == 0); used += (size_t)count; }
            else if (count == 0) break; else CHECK(errno == EINTR);
        }
        CHECK(used == sizeof(large)); CHECK(close(fds[0]) == 0); _exit(0);
    }
    deadline = deadline_ms(3000);
    CHECK(qfli_frame_sink_write(&sink, large, sizeof(large), &deadline, &written) == QFLI_FRAME_SINK_OK);
    CHECK(written == sizeof(large) && sink.ready); CHECK(close(fds[1]) == 0); CHECK(close(fds[0]) == 0);
    CHECK(waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    new_sink(fds, &sink); CHECK(close(fds[0]) == 0); deadline = deadline_ms(1000);
    CHECK(qfli_frame_sink_write(&sink, frame, 3, &deadline, &written) == QFLI_FRAME_SINK_IO);
    CHECK(written == 0); poison_stays(&sink); CHECK(close(fds[1]) == 0);
    new_sink(fds, &sink); CHECK(fcntl(fds[1], F_SETPIPE_SZ, 4096) > 0);
    CHECK(write(fds[1], large, 4096) == 4096); deadline = deadline_ms(20);
    CHECK(qfli_frame_sink_write(&sink, frame, 3, &deadline, &written) == QFLI_FRAME_SINK_TIMEOUT);
    CHECK(written == 0); poison_stays(&sink); prefix(fds[0], large, 4096); close_pair(fds);
}
int main(void)
{
    struct sigaction action = {0}, previous, after;
    sigset_t blocked, old_mask, actual_mask;
    action.sa_handler = SIG_IGN; CHECK(sigemptyset(&action.sa_mask) == 0);
    CHECK(sigaction(SIGPIPE, &action, &previous) == 0);
    CHECK(sigemptyset(&blocked) == 0 && sigaddset(&blocked, SIGUSR1) == 0);
    CHECK(sigprocmask(SIG_BLOCK, &blocked, &old_mask) == 0);
    preconditions(); arguments(); injected(); clock_cases(); real_pipe();
    CHECK(sigaction(SIGPIPE, NULL, &after) == 0 && after.sa_handler == SIG_IGN);
    CHECK(sigprocmask(SIG_SETMASK, NULL, &actual_mask) == 0 && sigismember(&actual_mask, SIGUSR1) == 1);
    CHECK(sigprocmask(SIG_SETMASK, &old_mask, NULL) == 0);
    CHECK(sigaction(SIGPIPE, &previous, NULL) == 0);
    CHECK(fputs("PASS qfli_frame_sink\n", stdout) != EOF && fflush(stdout) == 0);
    return 0;
}
#endif
