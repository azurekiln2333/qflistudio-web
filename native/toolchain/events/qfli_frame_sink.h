#ifndef QFLI_FRAME_SINK_H
#define QFLI_FRAME_SINK_H

#include <stddef.h>
#include <time.h>

#define QFLI_FRAME_SINK_MAX_FRAME 65536u

typedef enum {
    QFLI_FRAME_SINK_OK = 0,
    QFLI_FRAME_SINK_INVALID_ARGUMENT,
    QFLI_FRAME_SINK_BAD_FD,
    QFLI_FRAME_SINK_SIGPIPE_UNSAFE,
    QFLI_FRAME_SINK_IO,
    QFLI_FRAME_SINK_TIMEOUT,
    QFLI_FRAME_SINK_POISONED
} qfli_frame_sink_result;

/* Caller-owned private state. Initialize once per new channel; do not copy or
 * modify fields, or reinitialize a failed stream to bypass permanent poison. */
typedef struct {
    int fd;
    int ready;
} qfli_frame_sink;

#ifdef __cplusplus
extern "C" {
#endif

/* Borrow an already O_WRONLY|O_NONBLOCK pipe/FIFO. SIGPIPE must already be
 * SIG_IGN. Query only: never close/dup fd, change flags or signal disposition,
 * or alter the thread signal mask/pending set. Failure leaves fd=-1/ready=0.
 * Syscall failures return IO (metadata EINTR is not retried); unsuitable fd
 * returns BAD_FD and a nonignored SIGPIPE returns SIGPIPE_UNSAFE. */
qfli_frame_sink_result qfli_frame_sink_init(qfli_frame_sink *sink, int fd);

/* Send a caller-validated JSONL frame of 2..65536 bytes including final LF.
 * Reject interior LF or any NUL; no JSON/UTF-8/event validation is performed.
 * deadline is absolute CLOCK_MONOTONIC, nonnegative seconds and normalized
 * nanoseconds. Sample time before every write/retry and poll. Completion means
 * the last write accepted all bytes, with no post-completion clock requirement.
 * Handle short writes, write/poll EINTR and EAGAIN within the original deadline.
 * Poll rounds remaining time up to milliseconds; scheduling is not real-time.
 * Supply written: cleared first, then exact bytes accepted by positive writes
 * even on failure. INVALID_ARGUMENT is preflight-only and preserves readiness.
 * All fd/signal/clock/transport failures and TIMEOUT poison permanently, even
 * before any bytes. A poisoned call returns POISONED/zero without syscalls.
 * Never retry a failed frame or append a terminal frame to its partial prefix.
 * One serialized caller owns the stream and keeps fd, open-file-description
 * flags and SIGPIPE disposition stable for the entire channel lifetime,
 * including between calls; no close/reuse, flag mutation or alternate writes.
 * No thread cancellation, nonlocal exit or reentrant call during init/write.
 * sink, bytes, deadline and written storage must not overlap; all inputs stay
 * stable during the call. The fd and input bytes remain caller-owned.
 * No allocation, diagnostics, event state, sequence or aggregate budgets.
 * OK proves kernel acceptance only, not peer receipt or terminal completion. */
qfli_frame_sink_result qfli_frame_sink_write(
    qfli_frame_sink *sink, const unsigned char *bytes, size_t length,
    const struct timespec *deadline, size_t *written);

#ifdef __cplusplus
}
#endif

#endif
