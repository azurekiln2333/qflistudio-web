#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include "qfli_frame_sink.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <sys/stat.h>
#include <unistd.h>

/* Query once per API call. Metadata EINTR is an IO failure, not a retry.
 * The caller keeps the borrowed descriptor and SIG_IGN stable throughout. */
static qfli_frame_sink_result check_transport(int fd)
{
    struct stat metadata;
    struct sigaction disposition;
    int flags;

    if (fstat(fd, &metadata) < 0)
        return QFLI_FRAME_SINK_IO;
    if (!S_ISFIFO(metadata.st_mode))
        return QFLI_FRAME_SINK_BAD_FD;
    flags = fcntl(fd, F_GETFL);
    if (flags < 0)
        return QFLI_FRAME_SINK_IO;
    if ((flags & O_ACCMODE) != O_WRONLY || (flags & O_NONBLOCK) == 0)
        return QFLI_FRAME_SINK_BAD_FD;
    if (sigaction(SIGPIPE, NULL, &disposition) < 0)
        return QFLI_FRAME_SINK_IO;
    if (disposition.sa_handler != SIG_IGN)
        return QFLI_FRAME_SINK_SIGPIPE_UNSAFE;
    return QFLI_FRAME_SINK_OK;
}

static int normalized_nonnegative(const struct timespec *value)
{
    return value->tv_sec >= (time_t)0 && value->tv_nsec >= 0L &&
           value->tv_nsec < 1000000000L;
}

static qfli_frame_sink_result sample_before_deadline(
    const struct timespec *deadline, struct timespec *now)
{
    if (clock_gettime(CLOCK_MONOTONIC, now) < 0 ||
        !normalized_nonnegative(now))
        return QFLI_FRAME_SINK_IO;
    if (now->tv_sec > deadline->tv_sec ||
        (now->tv_sec == deadline->tv_sec && now->tv_nsec >= deadline->tv_nsec))
        return QFLI_FRAME_SINK_TIMEOUT;
    return QFLI_FRAME_SINK_OK;
}

/* Both samples are normalized/nonnegative, and deadline is strictly later.
 * Subtract seconds without converting a whole absolute timestamp to ns/ms.
 * Clamp before multiplication and before the fractional-ms addition. */
static int remaining_poll_ms(const struct timespec *deadline,
                             const struct timespec *now)
{
    uintmax_t seconds = (uintmax_t)deadline->tv_sec - (uintmax_t)now->tv_sec;
    long nanoseconds = deadline->tv_nsec - now->tv_nsec;
    int whole_ms;
    int fractional_ms;

    if (nanoseconds < 0L) {
        --seconds;
        nanoseconds += 1000000000L;
    }
    if (seconds > (uintmax_t)(INT_MAX / 1000))
        return INT_MAX;
    whole_ms = (int)seconds * 1000;
    fractional_ms = (int)((nanoseconds + 999999L) / 1000000L);
    if (fractional_ms > INT_MAX - whole_ms)
        return INT_MAX;
    return whole_ms + fractional_ms;
}

static qfli_frame_sink_result wait_writable(
    int fd, const struct timespec *deadline)
{
    for (;;) {
        struct timespec now;
        struct pollfd descriptor = { .fd = fd, .events = POLLOUT, .revents = 0 };
        qfli_frame_sink_result result = sample_before_deadline(deadline, &now);
        int status;

        if (result != QFLI_FRAME_SINK_OK)
            return result;
        /* This sample is new after EAGAIN and after every poll interruption
         * or timeout. No pre-write timestamp is reused for a poll wait. */
        status = poll(&descriptor, 1U, remaining_poll_ms(deadline, &now));
        if (status < 0) {
            if (errno == EINTR)
                continue;
            return QFLI_FRAME_SINK_IO;
        }
        if (status == 0)
            continue;
        if ((descriptor.revents & (POLLERR | POLLHUP | POLLNVAL)) != 0 ||
            (descriptor.revents & POLLOUT) == 0)
            return QFLI_FRAME_SINK_IO;
        return QFLI_FRAME_SINK_OK;
    }
}

static qfli_frame_sink_result poison(qfli_frame_sink *sink,
                                     qfli_frame_sink_result result)
{
    sink->ready = 0;
    return result;
}

qfli_frame_sink_result qfli_frame_sink_init(qfli_frame_sink *sink, int fd)
{
    qfli_frame_sink_result result;

    if (sink == NULL)
        return QFLI_FRAME_SINK_INVALID_ARGUMENT;
    sink->fd = -1;
    sink->ready = 0;
    result = check_transport(fd);
    if (result != QFLI_FRAME_SINK_OK)
        return result;
    sink->fd = fd;
    sink->ready = 1;
    return QFLI_FRAME_SINK_OK;
}

qfli_frame_sink_result qfli_frame_sink_write(
    qfli_frame_sink *sink, const unsigned char *bytes, size_t length,
    const struct timespec *deadline, size_t *written)
{
    qfli_frame_sink_result result;
    size_t offset = 0U;

    if (written != NULL)
        *written = 0U;
    if (sink == NULL || bytes == NULL || deadline == NULL || written == NULL)
        return QFLI_FRAME_SINK_INVALID_ARGUMENT;
    if (!sink->ready)
        return QFLI_FRAME_SINK_POISONED;
    if (length < 2U || length > QFLI_FRAME_SINK_MAX_FRAME ||
        !normalized_nonnegative(deadline) || bytes[length - 1U] != '\n')
        return QFLI_FRAME_SINK_INVALID_ARGUMENT;
    for (size_t i = 0U; i < length; ++i) {
        if (bytes[i] == 0U || (bytes[i] == '\n' && i != length - 1U))
            return QFLI_FRAME_SINK_INVALID_ARGUMENT;
    }

    result = check_transport(sink->fd);
    if (result != QFLI_FRAME_SINK_OK)
        return poison(sink, result);
    while (offset < length) {
        struct timespec now;
        ssize_t count;
        int error;

        result = sample_before_deadline(deadline, &now);
        if (result != QFLI_FRAME_SINK_OK)
            return poison(sink, result);
        count = write(sink->fd, bytes + offset, length - offset);
        if (count > 0) {
            offset += (size_t)count;
            *written = offset;
            /* Final positive write completes immediately; do not sample the
             * clock again after all bytes have been accepted by write. */
            continue;
        }
        if (count == 0)
            return poison(sink, QFLI_FRAME_SINK_IO);
        error = errno;
        if (error == EINTR)
            continue;
        if (error != EAGAIN && error != EWOULDBLOCK)
            return poison(sink, QFLI_FRAME_SINK_IO);
        result = wait_writable(sink->fd, deadline);
        if (result != QFLI_FRAME_SINK_OK)
            return poison(sink, result);
    }
    return QFLI_FRAME_SINK_OK;
}
