#ifndef QFLI_TEST_FRAME_SINK_INTERPOSE_H
#define QFLI_TEST_FRAME_SINK_INTERPOSE_H
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

/* Match the production feature phase; preload its entire libc inventory. */
#include <stddef.h>
#include <time.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#include "../../native/toolchain/events/qfli_frame_sink.h"

int qfli_test_fstat(int fd, struct stat *value);
int qfli_test_fcntl(int fd, int command, ...);
int qfli_test_sigaction(int signal_number, const struct sigaction *action,
                       struct sigaction *previous);
int qfli_test_clock_gettime(clockid_t clock_id, struct timespec *value);
ssize_t qfli_test_write(int fd, const void *bytes, size_t length);
int qfli_test_poll(struct pollfd *fds, nfds_t count, int timeout);

#undef fstat
#undef fcntl
#undef sigaction
#undef clock_gettime
#undef write
#undef poll
#define fstat qfli_test_fstat
#define fcntl qfli_test_fcntl
/* A function-like macro preserves the struct sigaction tag. */
#define sigaction(...) qfli_test_sigaction(__VA_ARGS__)
#define clock_gettime qfli_test_clock_gettime
#define write qfli_test_write
#define poll qfli_test_poll
#endif
