#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

/* Hosted behaviour harness for the serialized toolchain event writer.
 *
 * It links the real parser, envelope checker, accepted encoder, terminal
 * constructors, pipe sink and writer over real nonblocking pipes. Every
 * expected byte comes from the unchanged constructors on the same document,
 * so this file adds no wire format of its own. It reports a single PASS marker
 * as its only stdout; failures exit non-zero with one stderr line.
 *
 * This is not a driver, admission policy or device gate. It never claims
 * stdout emission, peer receipt, process exit, Android/OHOS runtime, Next-UID
 * correlation, preview availability or release acceptance. */

#include "../../native/toolchain/events/qfli_accepted_frame.h"
#include "../../native/toolchain/events/qfli_frame_sink.h"
#include "../../native/toolchain/events/qfli_terminal_frame.h"
#include "../../native/toolchain/events/qfli_toolchain_events.h"
#include "../../native/toolchain/request/qfli_request_envelope.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#if !defined(__linux__) || !defined(__x86_64__) || defined(__aarch64__)
#error "The toolchain-events writer harness requires actual hosted Linux x86_64"
#endif

#define SESSION_DONE "0123456789abcdef0123456789abcdef"
#define SESSION_ERROR "fedcba9876543210fedcba9876543210"
#define SESSION_OTHER "00112233445566778899aabbccddeeff"
#define HASH SESSION_DONE SESSION_ERROR

/* Three live correlation identities: the writer must keep them apart and may
 * never let one borrow another's stream. */
#define REQUEST(session) \
    "{\"lease\":{\"abi\":\"x86_64\",\"packageName\":\"a.B_2\"," \
    "\"longVersionCode\":\"42\",\"manifestSha256\":\"" HASH "\"}," \
    "\"sessionId\":\"" session "\",\"protocol\":\"qfli-toolchain\\/1\"}"

static const unsigned char done_request[] = REQUEST(SESSION_DONE);
static const unsigned char error_request[] = REQUEST(SESSION_ERROR);
static const unsigned char other_request[] = REQUEST(SESSION_OTHER);

/* Escaped bytes exercise quote, backslash, LF, TAB, NUL and UTF-8 without
 * asserting any path/argv content policy. */
static const unsigned char error_text[] = "bad \"q\"\\\n\t\0\xe4\xb8\xad";

/* Report one violated invariant with its line and stop the suite. */
#define CHECK(test) do { \
    if (!(test)) { \
        (void)fprintf(stderr, "toolchain-events writer:%d: %s\n", \
                      __LINE__, #test); \
        goto cleanup; \
    } \
} while (0)

/* Link-only allocation guards. The writer allocates nothing, so the count must
 * be identical before and after each API call. Fixtures allocate freely. */
static size_t allocation_calls;

void *__real_malloc(size_t size);
void *__real_calloc(size_t count, size_t size);
void *__real_realloc(void *pointer, size_t size);
void __real_free(void *pointer);
void *__real_aligned_alloc(size_t alignment, size_t size);
void *__wrap_malloc(size_t size);
void *__wrap_calloc(size_t count, size_t size);
void *__wrap_realloc(void *pointer, size_t size);
void __wrap_free(void *pointer);
void *__wrap_aligned_alloc(size_t alignment, size_t size);

void *__wrap_malloc(size_t size)
{
    ++allocation_calls;
    return __real_malloc(size);
}

void *__wrap_calloc(size_t count, size_t size)
{
    ++allocation_calls;
    return __real_calloc(count, size);
}

void *__wrap_realloc(void *pointer, size_t size)
{
    ++allocation_calls;
    return __real_realloc(pointer, size);
}

void __wrap_free(void *pointer)
{
    ++allocation_calls;
    __real_free(pointer);
}

void *__wrap_aligned_alloc(size_t alignment, size_t size)
{
    ++allocation_calls;
    return __real_aligned_alloc(alignment, size);
}

typedef struct {
    int fds[2];
    int opened;
} channel;

/* Close one owned descriptor exactly once; never retry a close. */
static int close_owned(channel *owned, int which)
{
    int descriptor = owned->fds[which];
    if (descriptor < 0) return 1;
    owned->fds[which] = -1;
    return close(descriptor) == 0;
}

static void retire_channel(channel *owned)
{
    if (!owned->opened) return;
    if (!close_owned(owned, 1))
        (void)fprintf(stderr, "writer descriptor retirement failed\n");
    if (!close_owned(owned, 0))
        (void)fprintf(stderr, "writer peer retirement failed\n");
    owned->opened = 0;
}

static int open_channel(channel *owned)
{
    owned->fds[0] = -1;
    owned->fds[1] = -1;
    owned->opened = 0;
    if (pipe2(owned->fds, O_NONBLOCK | O_CLOEXEC) != 0) return 0;
    owned->opened = 1;
    return 1;
}

/* The caller keeps SIGPIPE ignored, as the sink requires. */
static int bind_sink(qfli_frame_sink *sink, channel *owned)
{
    if (!open_channel(owned)) return 0;
    return qfli_frame_sink_init(sink, owned->fds[1]) == QFLI_FRAME_SINK_OK;
}

static int deadline_in(struct timespec *deadline, time_t seconds)
{
    if (clock_gettime(CLOCK_MONOTONIC, deadline) != 0) {
        (void)fprintf(stderr, "writer monotonic clock failed\n");
        return 0;
    }
    deadline->tv_sec += seconds;
    return 1;
}

static int before_deadline(const struct timespec *deadline)
{
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) return 0;
    return now.tv_sec < deadline->tv_sec ||
           (now.tv_sec == deadline->tv_sec && now.tv_nsec < deadline->tv_nsec);
}

/* Mutable input is destroyed before checking: the writer must copy what it
 * needs out of the document instead of borrowing raw input storage. */
static qfli_json_doc *parse_owned(const unsigned char *request, size_t length)
{
    qfli_json_doc *doc = NULL;
    qfli_request_envelope envelope = {0};
    unsigned char *raw = malloc(length == 0u ? 1u : length);
    int ok = 0;

    CHECK(raw != NULL);
    memcpy(raw, request, length);
    CHECK(qfli_json_parse(raw, length, &doc) == QFLI_JSON_OK);
    memset(raw, 0xdd, length);
    free(raw);
    raw = NULL;
    CHECK(qfli_request_envelope_check(doc, &envelope) ==
          QFLI_REQUEST_ENVELOPE_OK);
    ok = 1;
cleanup:
    free(raw);
    if (!ok) {
        qfli_json_free(doc);
        doc = NULL;
    }
    return doc;
}

/* Drain until the peer would block, hang up, or the budget ends. Returns the
 * byte count, or SIZE_MAX on an unexpected read outcome. */
static size_t drain(int fd, unsigned char *into, size_t capacity)
{
    struct timespec deadline;
    size_t total = 0u;

    if (!deadline_in(&deadline, 5)) return SIZE_MAX;
    while (total < capacity) {
        ssize_t count;
        if (!before_deadline(&deadline)) return SIZE_MAX;
        count = read(fd, into + total, capacity - total);
        if (count > 0) {
            total += (size_t)count;
        } else if (count < 0 && errno == EINTR) {
            continue;
        } else {
            /* EAGAIN, or EOF after the writer retired: either way, done. */
            break;
        }
    }
    return total;
}

/* Consume exactly the expected bytes, stopping at the end of the requested
 * range. There is deliberately no trailing-byte probe here: a later frame may
 * legitimately follow on the same descriptor. Premature EOF, a byte mismatch
 * or an expired deadline fails. */
static int expect_prefix(int fd, const unsigned char *expected, size_t length)
{
    unsigned char seen[4096];
    struct timespec deadline;
    size_t total = 0u;

    if (!deadline_in(&deadline, 5)) return 0;
    while (total < length) {
        size_t want = sizeof(seen) < length - total ? sizeof(seen)
                                                    : length - total;
        ssize_t count;

        if (!before_deadline(&deadline)) return 0;
        count = read(fd, seen, want);
        if (count > 0) {
            if (memcmp(seen, expected + total, (size_t)count) != 0) return 0;
            total += (size_t)count;
        } else if (count < 0 && errno == EINTR) {
            continue;
        } else if (count < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            struct timespec pause = {0, 1000000L};
            (void)nanosleep(&pause, NULL);
        } else {
            return 0;
        }
    }
    return 1;
}

/* Exact bytes, then prove nothing extra was appended. A closed writer reports
 * EOF and an open writer with nothing queued reports EAGAIN: both mean "no
 * extra byte" and both succeed. EINTR retries within the same deadline. */
static int expect_stream(int fd, const unsigned char *expected, size_t length)
{
    unsigned char extra;
    struct timespec deadline;

    if (!expect_prefix(fd, expected, length)) return 0;
    if (!deadline_in(&deadline, 5)) return 0;
    for (;;) {
        ssize_t tail;

        if (!before_deadline(&deadline)) return 0;
        tail = read(fd, &extra, 1u);
        if (tail == 0) return 1;
        if (tail > 0) return 0;
        if (errno == EINTR) continue;
        if (errno == EAGAIN || errno == EWOULDBLOCK) return 1;
        return 0;
    }
}

/* A rejected call emits no byte. EOF after retirement also counts. */
static int expect_silent(int fd)
{
    unsigned char byte;
    ssize_t count;

    do {
        count = read(fd, &byte, 1u);
    } while (count < 0 && errno == EINTR);
    if (count == 0) return 1;
    return count < 0 && (errno == EAGAIN || errno == EWOULDBLOCK);
}

/* ---- shared fixtures --------------------------------------------------- */

typedef struct {
    unsigned char accepted[1024];
    size_t accepted_length;
    unsigned char done[1024];
    size_t done_length;
    /* Worst case is 4096 NULs, each escaped as six bytes, plus framing. */
    unsigned char error[32768];
    size_t error_length;
} expected_frames;

/* Expected bytes come only from the unchanged constructors. */
static int build_expected(const qfli_json_doc *doc, const unsigned char *text,
                          size_t text_length, expected_frames *out)
{
    memset(out, 0xa5, sizeof(*out));
    return qfli_accepted_frame_encode(doc, out->accepted,
                                      sizeof(out->accepted),
                                      &out->accepted_length) ==
               QFLI_ACCEPTED_FRAME_OK &&
           qfli_terminal_frame_done(doc, 2u, 0u, 0, out->done,
                                    sizeof(out->done), &out->done_length) ==
               QFLI_TERMINAL_FRAME_OK &&
           qfli_terminal_frame_error(doc, 2u, QFLI_TERMINAL_RUN_FAILED, text,
                                     text_length, 7u, 1, out->error,
                                     sizeof(out->error),
                                     &out->error_length) ==
               QFLI_TERMINAL_FRAME_OK;
}

/* ---- terminal once ----------------------------------------------------- */

/* Accepted then exactly one terminal frame, byte-compared with the unchanged
 * constructors, followed by unconditional silent rejection. */
static int terminal_once(int is_error)
{
    qfli_json_doc *doc = NULL;
    qfli_json_doc *other = NULL;
    qfli_frame_sink sink = {-1, 0};
    qfli_toolchain_events events;
    channel owned = {{-1, -1}, 0};
    expected_frames frames;
    struct timespec deadline;
    unsigned char text[sizeof(error_text) - 1u];
    size_t allocated;
    int ok = 0;

    doc = parse_owned(is_error ? error_request : done_request,
                      is_error ? sizeof(error_request) - 1u
                               : sizeof(done_request) - 1u);
    CHECK(doc != NULL);
    /* Every document fixture is built before the allocation snapshot below, so
     * the guard measures writer work only and never trips on JSON parsing. */
    other = parse_owned(other_request, sizeof(other_request) - 1u);
    CHECK(other != NULL);
    memcpy(text, error_text, sizeof(text));
    CHECK(build_expected(doc, text, sizeof(text), &frames));
    CHECK(bind_sink(&sink, &owned));
    allocated = allocation_calls;
    CHECK(qfli_toolchain_events_init(&events, &sink, doc) ==
          QFLI_TOOLCHAIN_EVENTS_OK);
    CHECK(deadline_in(&deadline, 5));

    /* A terminal frame before accepted is an ordering error, not output. */
    CHECK(qfli_toolchain_events_write_done(&events, doc, 2u, 0u, 0,
                                           &deadline) ==
          QFLI_TOOLCHAIN_EVENTS_INVALID_SEQUENCE);
    CHECK(qfli_toolchain_events_write_error(&events, doc, 2u,
          QFLI_TERMINAL_INTERNAL, text, sizeof(text), 1u, 0, &deadline) ==
          QFLI_TOOLCHAIN_EVENTS_INVALID_SEQUENCE);
    CHECK(expect_silent(owned.fds[0]));

    /* Another session's document cannot open this channel. The fixture exists
     * before the allocation snapshot, so only writer work is measured. */
    CHECK(qfli_toolchain_events_write_accepted(&events, other,
                                               &deadline) ==
          QFLI_TOOLCHAIN_EVENTS_FRAME_REJECT);
    CHECK(expect_silent(owned.fds[0]));

    CHECK(qfli_toolchain_events_write_accepted(&events, doc, &deadline) ==
          QFLI_TOOLCHAIN_EVENTS_OK);
    /* Accepted is single-shot and the next sequence is exactly 2. */
    CHECK(qfli_toolchain_events_write_accepted(&events, doc, &deadline) ==
          QFLI_TOOLCHAIN_EVENTS_INVALID_SEQUENCE);
    CHECK(qfli_toolchain_events_write_done(&events, doc, 1u, 0u, 0,
                                           &deadline) ==
          QFLI_TOOLCHAIN_EVENTS_INVALID_SEQUENCE);
    CHECK(qfli_toolchain_events_write_done(&events, doc, 3u, 0u, 0,
                                           &deadline) ==
          QFLI_TOOLCHAIN_EVENTS_INVALID_SEQUENCE);
    CHECK(qfli_toolchain_events_write_done(&events, doc, 8193u, 0u, 0,
                                           &deadline) ==
          QFLI_TOOLCHAIN_EVENTS_INVALID_SEQUENCE);
    CHECK(qfli_toolchain_events_write_accepted(&events, doc, NULL) ==
          QFLI_TOOLCHAIN_EVENTS_INVALID_ARGUMENT);

    /* Retryable terminal argument errors keep sequence and channel alive. */
    CHECK(qfli_toolchain_events_write_done(&events, doc, 2u, 256u, 0,
                                           &deadline) ==
          QFLI_TOOLCHAIN_EVENTS_INVALID_TERMINAL);
    CHECK(qfli_toolchain_events_write_done(&events, doc, 2u, 0u, 2,
                                           &deadline) ==
          QFLI_TOOLCHAIN_EVENTS_INVALID_TERMINAL);
    CHECK(qfli_toolchain_events_write_error(&events, doc, 2u,
          (qfli_terminal_error_code)19, NULL, 0u, 1u, 0, &deadline) ==
          QFLI_TOOLCHAIN_EVENTS_INVALID_TERMINAL);

    if (is_error) {
        CHECK(qfli_toolchain_events_write_error(&events, doc, 2u,
              QFLI_TERMINAL_RUN_FAILED, text, sizeof(text), 7u, 1,
              &deadline) == QFLI_TOOLCHAIN_EVENTS_OK);
    } else {
        CHECK(qfli_toolchain_events_write_done(&events, doc, 2u, 0u, 0,
                                               &deadline) ==
              QFLI_TOOLCHAIN_EVENTS_OK);
    }

    /* One terminal event ends the stream: every later call is rejected and
     * silent, including accepted itself. */
    CHECK(qfli_toolchain_events_write_done(&events, doc, 3u, 0u, 0,
                                           &deadline) ==
          QFLI_TOOLCHAIN_EVENTS_INVALID_STATE);
    CHECK(qfli_toolchain_events_write_error(&events, doc, 3u,
          QFLI_TERMINAL_INTERNAL, NULL, 0u, 1u, 0, &deadline) ==
          QFLI_TOOLCHAIN_EVENTS_INVALID_STATE);
    CHECK(qfli_toolchain_events_write_accepted(&events, doc, &deadline) ==
          QFLI_TOOLCHAIN_EVENTS_INVALID_STATE);
    CHECK(allocation_calls == allocated);

    qfli_toolchain_events_release(&events);
    CHECK(fcntl(owned.fds[1], F_GETFD) >= 0);
    CHECK(allocation_calls == allocated);

    CHECK(close_owned(&owned, 1));
    {
        unsigned char expected_stream[sizeof(frames.accepted) + sizeof(frames.error)];
        size_t expected_length = frames.accepted_length;
        memcpy(expected_stream, frames.accepted, frames.accepted_length);
        if (is_error) {
            memcpy(expected_stream + expected_length, frames.error,
                   frames.error_length);
            expected_length += frames.error_length;
        } else {
            memcpy(expected_stream + expected_length, frames.done,
                   frames.done_length);
            expected_length += frames.done_length;
        }
        CHECK(expect_stream(owned.fds[0], expected_stream, expected_length));
    }
    ok = 1;
cleanup:
    retire_channel(&owned);
    qfli_json_free(other);
    qfli_json_free(doc);
    return ok;
}

/* ---- retryable argument rejection -------------------------------------- */

/* Preflight rejections leave the channel usable and the counter intact: the
 * same sequence number still succeeds afterwards. */
static int retryable_rejection(void)
{
    qfli_json_doc *doc = NULL;
    qfli_json_doc *other = NULL;
    qfli_json_doc *broken = NULL;
    qfli_frame_sink sink;
    qfli_toolchain_events events;
    channel owned = {{-1, -1}, 0};
    expected_frames frames;
    struct timespec deadline;
    unsigned char text[sizeof(error_text) - 1u];
    unsigned char malformed[] = "{\"protocol\":\"qfli-toolchain/1\"}";
    size_t allocated;
    int ok = 0;

    doc = parse_owned(error_request, sizeof(error_request) - 1u);
    CHECK(doc != NULL);
    /* Built before the allocation snapshot so the writer-only guard measures
     * the writer and not JSON parsing. */
    other = parse_owned(other_request, sizeof(other_request) - 1u);
    CHECK(other != NULL);
    CHECK(qfli_json_parse(malformed, sizeof(malformed) - 1u, &broken) ==
          QFLI_JSON_OK);
    memcpy(text, error_text, sizeof(text));
    CHECK(build_expected(doc, text, sizeof(text), &frames));
    CHECK(bind_sink(&sink, &owned));
    CHECK(qfli_toolchain_events_init(&events, &sink, doc) ==
          QFLI_TOOLCHAIN_EVENTS_OK);
    CHECK(deadline_in(&deadline, 5));

    /* Documented precedence for terminal calls is: state, null arguments,
     * ordering, construction, session. On a writer that has not written the
     * accepted frame yet, ordering rejects the call before the session is ever
     * compared, so a foreign session must report INVALID_SEQUENCE here rather
     * than FRAME_REJECT. A separate writer is used because this channel is
     * about to be started. */
    {
        qfli_frame_sink unstarted_sink;
        qfli_toolchain_events unstarted;
        channel channel_b = {{-1, -1}, 0};
        struct timespec unstarted_deadline;

        CHECK(bind_sink(&unstarted_sink, &channel_b));
        CHECK(qfli_toolchain_events_init(&unstarted, &unstarted_sink, doc) ==
              QFLI_TOOLCHAIN_EVENTS_OK);
        CHECK(deadline_in(&unstarted_deadline, 5));
        CHECK(qfli_toolchain_events_write_done(&unstarted, other, 2u, 0u, 0,
                                               &unstarted_deadline) ==
              QFLI_TOOLCHAIN_EVENTS_INVALID_SEQUENCE);
        CHECK(qfli_toolchain_events_write_error(&unstarted, other, 2u,
              QFLI_TERMINAL_INTERNAL, NULL, 0u, 1u, 0,
              &unstarted_deadline) ==
              QFLI_TOOLCHAIN_EVENTS_INVALID_SEQUENCE);
        /* The same call with the correct document is also an ordering error,
         * so the rejection came from ordering and not from the session. */
        CHECK(qfli_toolchain_events_write_done(&unstarted, doc, 2u, 0u, 0,
                                               &unstarted_deadline) ==
              QFLI_TOOLCHAIN_EVENTS_INVALID_SEQUENCE);
        CHECK(expect_silent(channel_b.fds[0]));
        qfli_toolchain_events_release(&unstarted);
        retire_channel(&channel_b);
    }

    allocated = allocation_calls;
    CHECK(qfli_toolchain_events_write_accepted(&events, doc, &deadline) ==
          QFLI_TOOLCHAIN_EVENTS_OK);
    /* The channel is still open and holds only the accepted frame, so the
     * strict whole-stream check proves accepted alone was written. */
    CHECK(expect_stream(owned.fds[0], frames.accepted,
                        frames.accepted_length));

    /* Null deadline and null document are argument errors, not poison. */
    CHECK(qfli_toolchain_events_write_done(&events, doc, 2u, 0u, 0, NULL) ==
          QFLI_TOOLCHAIN_EVENTS_INVALID_ARGUMENT);
    CHECK(qfli_toolchain_events_write_error(&events, doc, 2u,
          QFLI_TERMINAL_INTERNAL, NULL, 0u, 1u, 0, NULL) ==
          QFLI_TOOLCHAIN_EVENTS_INVALID_ARGUMENT);
    CHECK(qfli_toolchain_events_write_done(&events, NULL, 2u, 0u, 0,
                                           &deadline) ==
          QFLI_TOOLCHAIN_EVENTS_INVALID_ARGUMENT);
    /* The real envelope checker rejects a malformed document. The fixture is
     * built before the snapshot so the guard measures only the writer. */
    CHECK(qfli_toolchain_events_write_done(&events, broken, 2u, 0u, 0,
                                           &deadline) ==
          QFLI_TOOLCHAIN_EVENTS_FRAME_REJECT);
    CHECK(qfli_toolchain_events_write_error(&events, broken, 2u,
          QFLI_TERMINAL_INTERNAL, NULL, 0u, 1u, 0, &deadline) ==
          QFLI_TOOLCHAIN_EVENTS_FRAME_REJECT);
    CHECK(expect_silent(owned.fds[0]));

    /* Terminal frames must also match the session captured at init; a foreign
     * session is rejected as a frame error, not a sequence error. The fixture
     * is built before the allocation snapshot, so the guard measures the writer
     * only. Both terminal writers must reject it, emit nothing and leave the
     * accepted stream live so the correct document can still finish it. */
    CHECK(qfli_toolchain_events_write_done(&events, other, 2u, 0u, 0,
                                           &deadline) ==
          QFLI_TOOLCHAIN_EVENTS_FRAME_REJECT);
    CHECK(expect_silent(owned.fds[0]));
    CHECK(qfli_toolchain_events_write_error(&events, other, 2u,
          QFLI_TERMINAL_INTERNAL, NULL, 0u, 1u, 0, &deadline) ==
          QFLI_TOOLCHAIN_EVENTS_FRAME_REJECT);
    CHECK(expect_silent(owned.fds[0]));

    CHECK(qfli_toolchain_events_write_error(&events, doc, 2u,
          QFLI_TERMINAL_RUN_FAILED, text, sizeof(text), 7u, 1, &deadline) ==
          QFLI_TOOLCHAIN_EVENTS_OK);
    CHECK(allocation_calls == allocated);
    qfli_toolchain_events_release(&events);
    CHECK(close_owned(&owned, 1));
    {
        unsigned char expected_stream[sizeof(frames.error)];
        memcpy(expected_stream, frames.error, frames.error_length);
        CHECK(expect_stream(owned.fds[0], expected_stream,
                            frames.error_length));
    }
    ok = 1;
cleanup:
    retire_channel(&owned);
    qfli_json_free(broken);
    qfli_json_free(other);
    qfli_json_free(doc);
    return ok;
}

/* The writer's ceiling is decoded bytes, not escaped length: 4096 NULs encode
 * to 24576 bytes and must still fit the 65536-byte sink budget, while 4097
 * bytes of any content is rejected before encoding. */
static int text_boundary(void)
{
    qfli_json_doc *doc = NULL;
    qfli_frame_sink sink;
    qfli_toolchain_events events;
    channel owned = {{-1, -1}, 0};
    expected_frames frames;
    struct timespec deadline;
    unsigned char text[4097];
    size_t allocated;
    int ok = 0;

    doc = parse_owned(error_request, sizeof(error_request) - 1u);
    CHECK(doc != NULL);
    memset(text, 0, sizeof(text));
    CHECK(build_expected(doc, text, 4096u, &frames));
    CHECK(bind_sink(&sink, &owned));
    CHECK(qfli_toolchain_events_init(&events, &sink, doc) ==
          QFLI_TOOLCHAIN_EVENTS_OK);
    CHECK(deadline_in(&deadline, 5));
    allocated = allocation_calls;
    CHECK(qfli_toolchain_events_write_accepted(&events, doc, &deadline) ==
          QFLI_TOOLCHAIN_EVENTS_OK);
    /* Accepted is the only frame on the channel, so it is drained exactly once
     * with the strict check before any terminal byte exists. */
    CHECK(expect_stream(owned.fds[0], frames.accepted,
                        frames.accepted_length));

    /* 4097 decoded bytes is rejected before encoding and emits nothing. */
    CHECK(qfli_toolchain_events_write_error(&events, doc, 2u,
          QFLI_TERMINAL_BAD_REQUEST, text, 4097u, 1u, 0, &deadline) ==
          QFLI_TOOLCHAIN_EVENTS_INVALID_TERMINAL);
    CHECK(expect_silent(owned.fds[0]));
    CHECK(qfli_toolchain_events_write_error(&events, doc, 2u,
          QFLI_TERMINAL_RUN_FAILED, text, 4096u, 7u, 1, &deadline) ==
          QFLI_TOOLCHAIN_EVENTS_OK);
    CHECK(allocation_calls == allocated);
    qfli_toolchain_events_release(&events);
    CHECK(close_owned(&owned, 1));
    /* Accepted was consumed once: only the exact terminal frame remains. */
    CHECK(expect_stream(owned.fds[0], frames.error, frames.error_length));
    ok = 1;
cleanup:
    retire_channel(&owned);
    qfli_json_free(doc);
    return ok;
}

/* ---- poison: expired deadline, then no later writes -------------------- */

/* An already expired deadline fails closed even on a writable pipe: not one
 * byte is emitted, and the channel never accepts anything again. */
static int expired_poison(void)
{
    qfli_json_doc *doc = NULL;
    qfli_frame_sink sink;
    qfli_toolchain_events events;
    channel owned = {{-1, -1}, 0};
    struct timespec now, expired = {0, 0};
    size_t allocated;
    int ok = 0;

    doc = parse_owned(done_request, sizeof(done_request) - 1u);
    CHECK(doc != NULL);
    CHECK(bind_sink(&sink, &owned));
    CHECK(qfli_toolchain_events_init(&events, &sink, doc) ==
          QFLI_TOOLCHAIN_EVENTS_OK);
    CHECK(deadline_in(&now, 5));
    /* Monotonic time is strictly past the zero deadline, so it is expired. */
    CHECK(now.tv_sec > 0);
    allocated = allocation_calls;
    CHECK(qfli_toolchain_events_write_accepted(&events, doc, &expired) ==
          QFLI_TOOLCHAIN_EVENTS_TRANSPORT);
    /* Poison outranks every caller-fixable error. */
    CHECK(qfli_toolchain_events_write_accepted(&events, doc, &now) ==
          QFLI_TOOLCHAIN_EVENTS_TRANSPORT);
    CHECK(qfli_toolchain_events_write_done(&events, doc, 2u, 0u, 0, &now) ==
          QFLI_TOOLCHAIN_EVENTS_TRANSPORT);
    CHECK(qfli_toolchain_events_write_error(&events, doc, 2u,
          QFLI_TERMINAL_INTERNAL, NULL, 0u, 1u, 0, &now) ==
          QFLI_TOOLCHAIN_EVENTS_TRANSPORT);
    CHECK(qfli_toolchain_events_write_done(&events, NULL, 2u, 0u, 0, NULL) ==
          QFLI_TOOLCHAIN_EVENTS_TRANSPORT);
    CHECK(allocation_calls == allocated);
    qfli_toolchain_events_release(&events);
    CHECK(expect_silent(owned.fds[0]));
    CHECK(close_owned(&owned, 1));
    CHECK(expect_silent(owned.fds[0]));
    ok = 1;
cleanup:
    retire_channel(&owned);
    qfli_json_free(doc);
    return ok;
}

/* A full pipe fails mid-frame. The peer sees the accepted frame plus a strict
 * terminal prefix, never the remainder, and no later call emits anything. */
static int partial_prefix_poison(void)
{
    qfli_json_doc *doc = NULL;
    qfli_frame_sink sink;
    qfli_toolchain_events events;
    channel owned = {{-1, -1}, 0};
    expected_frames frames;
    struct timespec deadline;
    unsigned char text[4096];
    unsigned char seen[8192];
    size_t allocated, prefix;
    int capacity;
    int ok = 0;

    doc = parse_owned(error_request, sizeof(error_request) - 1u);
    CHECK(doc != NULL);
    memset(text, 'y', sizeof(text));
    CHECK(build_expected(doc, text, sizeof(text), &frames));
    CHECK(open_channel(&owned));
    /* Harness-only capacity control, applied while the pipe is still empty
     * so the shrink never races the accepted frame. */
    capacity = fcntl(owned.fds[1], F_SETPIPE_SZ, 4096);
    CHECK(capacity >= 4096 && (size_t)capacity < frames.error_length);
    CHECK(qfli_frame_sink_init(&sink, owned.fds[1]) == QFLI_FRAME_SINK_OK);
    CHECK(qfli_toolchain_events_init(&events, &sink, doc) ==
          QFLI_TOOLCHAIN_EVENTS_OK);
    CHECK(deadline_in(&deadline, 5));
    allocated = allocation_calls;
    CHECK(qfli_toolchain_events_write_accepted(&events, doc, &deadline) ==
          QFLI_TOOLCHAIN_EVENTS_OK);
    CHECK(qfli_toolchain_events_write_error(&events, doc, 2u,
          QFLI_TERMINAL_RUN_FAILED, text, sizeof(text), 7u, 1, &deadline) ==
          QFLI_TOOLCHAIN_EVENTS_TRANSPORT);
    /* Every later call reports poison and writes nothing more. */
    CHECK(qfli_toolchain_events_write_error(&events, doc, 3u,
          QFLI_TERMINAL_INTERNAL, NULL, 0u, 1u, 0, &deadline) ==
          QFLI_TOOLCHAIN_EVENTS_TRANSPORT);
    CHECK(qfli_toolchain_events_write_accepted(&events, doc, &deadline) ==
          QFLI_TOOLCHAIN_EVENTS_TRANSPORT);
    CHECK(allocation_calls == allocated);
    qfli_toolchain_events_release(&events);
    CHECK(close_owned(&owned, 1));

    /* Exact accepted frame, then a strict non-empty prefix of the terminal.
     * The accepted comparison must not probe past the frame: the terminal
     * prefix is already in flight behind it. */
    CHECK(expect_prefix(owned.fds[0], frames.accepted,
                        frames.accepted_length));
    prefix = drain(owned.fds[0], seen, sizeof(seen));
    CHECK(prefix != SIZE_MAX);
    CHECK(prefix > 0u && prefix < frames.error_length);
    CHECK(memcmp(seen, frames.error, prefix) == 0);
    CHECK(expect_silent(owned.fds[0]));
    ok = 1;
cleanup:
    retire_channel(&owned);
    qfli_json_free(doc);
    return ok;
}

/* ---- shared sink poison ------------------------------------------------ */
/* The writer borrows the sink, so a real transport failure must retire the
 * sink for every user, not just this writer. Observed through the public API
 * only: a second writer cannot bind the poisoned sink, while an unpoisoned
 * sink accepts a bind. The harness never calls the sink directly. */
static int sink_poison_is_shared(void)
{
    qfli_json_doc *doc = NULL;
    qfli_frame_sink sink;
    qfli_frame_sink fresh;
    qfli_toolchain_events events;
    qfli_toolchain_events second;
    channel owned = {{-1, -1}, 0};
    channel spare = {{-1, -1}, 0};
    struct timespec now;
    int ok = 0;

    doc = parse_owned(done_request, sizeof(done_request) - 1u);
    CHECK(doc != NULL);
    CHECK(bind_sink(&sink, &owned));
    CHECK(bind_sink(&fresh, &spare));
    CHECK(qfli_toolchain_events_init(&events, &sink, doc) ==
          QFLI_TOOLCHAIN_EVENTS_OK);
    /* An expired deadline is a real transport failure with zero bytes sent. */
    {
        struct timespec expired = {0, 0};
        CHECK(qfli_toolchain_events_write_accepted(&events, doc, &expired) ==
              QFLI_TOOLCHAIN_EVENTS_TRANSPORT);
    }
    CHECK(deadline_in(&now, 5));
    /* The writer refuses further work... */
    CHECK(qfli_toolchain_events_write_done(&events, doc, 2u, 0u, 0, &now) ==
          QFLI_TOOLCHAIN_EVENTS_TRANSPORT);
    /* ...and the borrowed sink is retired for everyone: a different writer
     * cannot bind it any more. */
    CHECK(qfli_toolchain_events_init(&second, &sink, doc) ==
          QFLI_TOOLCHAIN_EVENTS_INVALID_STATE);
    /* Control: an untouched sink still binds, so the rejection above came from
     * the poison and not from a blanket init failure. */
    CHECK(qfli_toolchain_events_init(&second, &fresh, doc) ==
          QFLI_TOOLCHAIN_EVENTS_OK);
    qfli_toolchain_events_release(&second);
    qfli_toolchain_events_release(&events);
    CHECK(close_owned(&spare, 1));
    CHECK(close_owned(&owned, 1));
    CHECK(expect_silent(spare.fds[0]));
    CHECK(expect_silent(owned.fds[0]));
    ok = 1;
cleanup:
    retire_channel(&spare);
    retire_channel(&owned);
    qfli_json_free(doc);
    return ok;
}

/* ---- caller-retired sink ----------------------------------------------- */

/* The sink owner may retire a borrowed sink outside this writer, which is what
 * qfli_frame_sink does when its own transport fails. The writer must then
 * report TRANSPORT without attempting a syscall, stay poisoned, and remain
 * silent. The retirement is a state change of the borrowed sink, not a write
 * through it, so the harness still never calls the sink to send bytes. */
static int caller_retires_borrowed_sink(void)
{
    qfli_json_doc *doc = NULL;
    qfli_frame_sink sink;
    qfli_toolchain_events events;
    channel owned = {{-1, -1}, 0};
    expected_frames frames;
    struct timespec deadline;
    int ok = 0;

    doc = parse_owned(done_request, sizeof(done_request) - 1u);
    CHECK(doc != NULL);
    CHECK(build_expected(doc, NULL, 0u, &frames));
    CHECK(bind_sink(&sink, &owned));
    CHECK(qfli_toolchain_events_init(&events, &sink, doc) ==
          QFLI_TOOLCHAIN_EVENTS_OK);
    CHECK(deadline_in(&deadline, 5));
    CHECK(qfli_toolchain_events_write_accepted(&events, doc, &deadline) ==
          QFLI_TOOLCHAIN_EVENTS_OK);
    /* Retire the borrowed sink exactly as the sink retires itself. */
    sink.ready = 0;
    /* A valid sequence and deadline still cannot reach the transport. */
    CHECK(qfli_toolchain_events_write_done(&events, doc, 2u, 0u, 0,
                                           &deadline) ==
          QFLI_TOOLCHAIN_EVENTS_TRANSPORT);
    /* The writer recorded the poison and keeps reporting it, silently. */
    CHECK(qfli_toolchain_events_write_done(&events, doc, 2u, 0u, 0,
                                           &deadline) ==
          QFLI_TOOLCHAIN_EVENTS_TRANSPORT);
    CHECK(qfli_toolchain_events_write_error(&events, doc, 2u,
          QFLI_TERMINAL_INTERNAL, NULL, 0u, 1u, 0, &deadline) ==
          QFLI_TOOLCHAIN_EVENTS_TRANSPORT);
    CHECK(qfli_toolchain_events_write_accepted(&events, doc, &deadline) ==
          QFLI_TOOLCHAIN_EVENTS_TRANSPORT);
    qfli_toolchain_events_release(&events);
    CHECK(close_owned(&owned, 1));
    /* Only the accepted frame, sent before the retirement, reached the pipe. */
    CHECK(expect_stream(owned.fds[0], frames.accepted,
                        frames.accepted_length));
    CHECK(expect_silent(owned.fds[0]));
    ok = 1;
cleanup:
    retire_channel(&owned);
    qfli_json_free(doc);
    return ok;
}

/* A preflight rejection must not poison the shared sink: the writer and the
 * sink both stay usable after NO_SPACE/INVALID_TERMINAL. */
static int preflight_keeps_sink_usable(void)
{
    qfli_json_doc *doc = NULL;
    qfli_frame_sink sink;
    qfli_toolchain_events events;
    channel owned = {{-1, -1}, 0};
    expected_frames frames;
    struct timespec deadline;
    unsigned char text[4097];
    int ok = 0;

    doc = parse_owned(error_request, sizeof(error_request) - 1u);
    CHECK(doc != NULL);
    /* A valid, fully readable 4097-byte fixture: the rejection is about the
     * byte count, not about content or a read past the buffer. */
    memset(text, 'y', sizeof(text));
    CHECK(build_expected(doc, text, 4096u, &frames));
    CHECK(bind_sink(&sink, &owned));
    CHECK(qfli_toolchain_events_init(&events, &sink, doc) ==
          QFLI_TOOLCHAIN_EVENTS_OK);
    CHECK(deadline_in(&deadline, 5));
    CHECK(qfli_toolchain_events_write_accepted(&events, doc, &deadline) ==
          QFLI_TOOLCHAIN_EVENTS_OK);
    /* Drain accepted exactly once before the rejections: the later silence
     * check must observe rejected calls only, never queued accepted bytes. */
    CHECK(expect_stream(owned.fds[0], frames.accepted,
                        frames.accepted_length));
    /* Argument and text rejections are preflight-only. */
    CHECK(qfli_toolchain_events_write_done(&events, doc, 2u, 256u, 0,
                                           &deadline) ==
          QFLI_TOOLCHAIN_EVENTS_INVALID_TERMINAL);
    CHECK(qfli_toolchain_events_write_error(&events, doc, 2u,
          QFLI_TERMINAL_BAD_REQUEST, text, 4097u, 1u, 0,
          &deadline) == QFLI_TOOLCHAIN_EVENTS_INVALID_TERMINAL);
    CHECK(expect_silent(owned.fds[0]));
    /* The same terminal sequence still succeeds: nothing was poisoned. */
    CHECK(qfli_toolchain_events_write_error(&events, doc, 2u,
          QFLI_TERMINAL_RUN_FAILED, text, 4096u, 7u, 1, &deadline) ==
          QFLI_TOOLCHAIN_EVENTS_OK);
    qfli_toolchain_events_release(&events);
    CHECK(close_owned(&owned, 1));
    /* Accepted was already consumed once; the terminal frame is exact and
     * final, with no second accepted read. */
    CHECK(expect_stream(owned.fds[0], frames.error, frames.error_length));
    ok = 1;
cleanup:
    retire_channel(&owned);
    qfli_json_free(doc);
    return ok;
}

/* ---- init and argument precedence -------------------------------------- */

static int init_rejections(void)
{
    qfli_json_doc *doc = NULL;
    qfli_json_doc *broken = NULL;
    qfli_frame_sink failed_sink;
    qfli_toolchain_events events;
    channel owned = {{-1, -1}, 0};
    unsigned char malformed[] = "{\"protocol\":\"qfli-toolchain/1\"}";
    struct timespec deadline;
    int ok = 0;

    doc = parse_owned(done_request, sizeof(done_request) - 1u);
    CHECK(doc != NULL);
    CHECK(qfli_json_parse(malformed, sizeof(malformed) - 1u, &broken) ==
          QFLI_JSON_OK);
    CHECK(qfli_toolchain_events_init(NULL, NULL, NULL) ==
          QFLI_TOOLCHAIN_EVENTS_INVALID_ARGUMENT);
    CHECK(qfli_toolchain_events_init(&events, NULL, doc) ==
          QFLI_TOOLCHAIN_EVENTS_INVALID_ARGUMENT);
    CHECK(qfli_toolchain_events_init(&events, NULL, NULL) ==
          QFLI_TOOLCHAIN_EVENTS_INVALID_ARGUMENT);
    /* A sink that never completed qfli_frame_sink_init is not repairable by
     * the writer. Produce that state through the sink's own documented
     * failure path instead of writing its fields. */
    CHECK(qfli_frame_sink_init(&failed_sink, -1) != QFLI_FRAME_SINK_OK);
    CHECK(qfli_toolchain_events_init(&events, &failed_sink, doc) ==
          QFLI_TOOLCHAIN_EVENTS_INVALID_STATE);
    CHECK(qfli_toolchain_events_init(&events, &failed_sink, broken) ==
          QFLI_TOOLCHAIN_EVENTS_INVALID_STATE);

    /* A real ready sink with a malformed document is rejected before any
     * byte is written. */
    {
        qfli_frame_sink sink;

        CHECK(open_channel(&owned));
        CHECK(qfli_frame_sink_init(&sink, owned.fds[1]) ==
              QFLI_FRAME_SINK_OK);
        CHECK(qfli_toolchain_events_init(&events, &sink, broken) ==
              QFLI_TOOLCHAIN_EVENTS_FRAME_REJECT);
        CHECK(expect_silent(owned.fds[0]));
    }

    /* Every write on a writer that init never bound is INVALID_STATE, before
     * any other argument check. */
    CHECK(deadline_in(&deadline, 5));
    {
        static const struct timespec zero = {0, 0};
        CHECK(qfli_toolchain_events_write_accepted(&events, doc, &zero) ==
              QFLI_TOOLCHAIN_EVENTS_INVALID_STATE);
        CHECK(qfli_toolchain_events_write_done(&events, doc, 2u, 0u, 0,
                                               &zero) ==
              QFLI_TOOLCHAIN_EVENTS_INVALID_STATE);
        CHECK(qfli_toolchain_events_write_error(&events, doc, 2u,
              QFLI_TERMINAL_INTERNAL, NULL, 0u, 1u, 0, &zero) ==
              QFLI_TOOLCHAIN_EVENTS_INVALID_STATE);
        CHECK(qfli_toolchain_events_write_accepted(&events, NULL,
                                                   &deadline) ==
              QFLI_TOOLCHAIN_EVENTS_INVALID_STATE);
    }
    /* Null release is a no-op; an unbound writer stays unbound. */
    qfli_toolchain_events_release(NULL);
    qfli_toolchain_events_release(&events);
    CHECK(qfli_toolchain_events_write_done(&events, doc, 2u, 0u, 0,
                                           &deadline) ==
          QFLI_TOOLCHAIN_EVENTS_INVALID_STATE);
    ok = 1;
cleanup:
    qfli_json_free(broken);
    qfli_json_free(doc);
    retire_channel(&owned);
    return ok;
}

/* The writer must copy the correlation out of init's document. This proves it
 * by releasing that document, writing accepted on the same channel, and
 * checking the emitted frame still carries the recorded session. A writer that
 * borrowed tokens would read freed storage here. */
static int init_document_is_copied(void)
{
    qfli_json_doc *doc = NULL;
    qfli_json_doc *replacement = NULL;
    qfli_frame_sink sink;
    qfli_toolchain_events events;
    channel owned = {{-1, -1}, 0};
    unsigned char first[1024];
    size_t first_length = 0u;
    unsigned char done[1024];
    size_t done_length = 0u;
    struct timespec deadline;
    int ok = 0;

    doc = parse_owned(done_request, sizeof(done_request) - 1u);
    CHECK(doc != NULL);
    CHECK(qfli_accepted_frame_encode(doc, first, sizeof(first),
                                     &first_length) ==
          QFLI_ACCEPTED_FRAME_OK);
    CHECK(bind_sink(&sink, &owned));
    CHECK(qfli_toolchain_events_init(&events, &sink, doc) ==
          QFLI_TOOLCHAIN_EVENTS_OK);
    CHECK(deadline_in(&deadline, 5));
    /* Destroy the document the writer was initialised from. */
    qfli_json_free(doc);
    doc = NULL;
    /* A document with the same session is the only valid continuation. */
    replacement = parse_owned(done_request, sizeof(done_request) - 1u);
    CHECK(replacement != NULL);
    CHECK(qfli_toolchain_events_write_accepted(&events, replacement,
                                               &deadline) ==
          QFLI_TOOLCHAIN_EVENTS_OK);
    CHECK(qfli_toolchain_events_write_done(&events, replacement, 2u, 0u, 0,
                                           &deadline) ==
          QFLI_TOOLCHAIN_EVENTS_OK);
    qfli_toolchain_events_release(&events);
    CHECK(close_owned(&owned, 1));
    /* Accepted then done share this descriptor, so accepted is a prefix. The
     * terminal frame must still be exact and last. */
    CHECK(qfli_terminal_frame_done(replacement, 2u, 0u, 0, done,
                                   sizeof(done), &done_length) ==
          QFLI_TERMINAL_FRAME_OK);
    CHECK(expect_prefix(owned.fds[0], first, first_length));
    CHECK(expect_stream(owned.fds[0], done, done_length));
    ok = 1;
cleanup:
    retire_channel(&owned);
    qfli_json_free(replacement);
    qfli_json_free(doc);
    return ok;
}

/* Two writers on two channels keep their documents, sessions and sequences
 * apart even when their calls interleave. */
static int independent_streams(void)
{
    qfli_json_doc *done = NULL;
    qfli_json_doc *error = NULL;
    qfli_frame_sink sinks[2] = {{-1, 0}, {-1, 0}};
    qfli_toolchain_events events[2];
    channel owned[2] = {{{-1, -1}, 0}, {{-1, -1}, 0}};
    expected_frames frames[2];
    struct timespec deadline;
    unsigned char text[sizeof(error_text) - 1u];
    int ok = 0;

    done = parse_owned(done_request, sizeof(done_request) - 1u);
    error = parse_owned(error_request, sizeof(error_request) - 1u);
    CHECK(done != NULL && error != NULL);
    memcpy(text, error_text, sizeof(text));
    CHECK(build_expected(done, text, sizeof(text), &frames[0]));
    CHECK(build_expected(error, text, sizeof(text), &frames[1]));
    CHECK(bind_sink(&sinks[0], &owned[0]));
    CHECK(bind_sink(&sinks[1], &owned[1]));
    CHECK(qfli_toolchain_events_init(&events[0], &sinks[0], done) ==
          QFLI_TOOLCHAIN_EVENTS_OK);
    CHECK(qfli_toolchain_events_init(&events[1], &sinks[1], error) ==
          QFLI_TOOLCHAIN_EVENTS_OK);
    CHECK(deadline_in(&deadline, 5));
    CHECK(qfli_toolchain_events_write_accepted(&events[0], done,
                                               &deadline) ==
          QFLI_TOOLCHAIN_EVENTS_OK);
    CHECK(qfli_toolchain_events_write_accepted(&events[1], error,
                                               &deadline) ==
          QFLI_TOOLCHAIN_EVENTS_OK);
    CHECK(qfli_toolchain_events_write_done(&events[0], done, 2u, 0u, 0,
                                           &deadline) ==
          QFLI_TOOLCHAIN_EVENTS_OK);
    CHECK(qfli_toolchain_events_write_error(&events[1], error, 2u,
          QFLI_TERMINAL_RUN_FAILED, text, sizeof(text), 7u, 1, &deadline) ==
          QFLI_TOOLCHAIN_EVENTS_OK);
    qfli_toolchain_events_release(&events[0]);
    qfli_toolchain_events_release(&events[1]);
    CHECK(close_owned(&owned[0], 1) && close_owned(&owned[1], 1));
    /* Each descriptor carries accepted then its own terminal frame, so the
     * accepted comparisons are prefixes and the terminal comparisons are
     * exact and final. */
    CHECK(expect_prefix(owned[0].fds[0], frames[0].accepted,
                        frames[0].accepted_length));
    CHECK(expect_stream(owned[0].fds[0], frames[0].done,
                        frames[0].done_length));
    CHECK(expect_prefix(owned[1].fds[0], frames[1].accepted,
                        frames[1].accepted_length));
    CHECK(expect_stream(owned[1].fds[0], frames[1].error,
                        frames[1].error_length));
    ok = 1;
cleanup:
    retire_channel(&owned[0]);
    retire_channel(&owned[1]);
    qfli_json_free(done);
    qfli_json_free(error);
    return ok;
}

int main(void)
{
    struct sigaction ignored = {0}, previous;
    int installed = 0;

    ignored.sa_handler = SIG_IGN;
    if (sigemptyset(&ignored.sa_mask) != 0 ||
        sigaction(SIGPIPE, &ignored, &previous) != 0) {
        (void)fprintf(stderr, "writer SIGPIPE setup failed\n");
        return 1;
    }
    installed = 1;
    if (!terminal_once(0) || !terminal_once(1) || !retryable_rejection() ||
        !text_boundary() || !expired_poison() || !partial_prefix_poison() ||
        !sink_poison_is_shared() || !caller_retires_borrowed_sink() ||
        !preflight_keeps_sink_usable() ||
        !init_rejections() || !init_document_is_copied() ||
        !independent_streams())
        goto cleanup;
    if (fputs("PASS qfli_toolchain_events\n", stdout) == EOF ||
        fflush(stdout) != 0)
        goto cleanup;
    if (sigaction(SIGPIPE, &previous, NULL) != 0) {
        (void)fprintf(stderr, "writer SIGPIPE restoration failed\n");
        return 1;
    }
    return 0;
cleanup:
    if (installed)
        (void)sigaction(SIGPIPE, &previous, NULL);
    return 1;
}
