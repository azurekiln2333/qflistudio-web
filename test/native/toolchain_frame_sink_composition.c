#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

/* Real constructors and pipe transport, not driver admission/order validation. */
#include "../../native/toolchain/events/qfli_accepted_frame.h"
#include "../../native/toolchain/events/qfli_frame_sink.h"
#include "../../native/toolchain/events/qfli_terminal_frame.h"
#include "../../native/toolchain/request/qfli_request_envelope.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#if !defined(__linux__) || !defined(__x86_64__) || defined(__aarch64__)
#error "The composition harness requires actual hosted Linux x86_64"
#endif

#define SESSION_DONE "0123456789abcdef0123456789abcdef"
#define SESSION_ERROR "fedcba9876543210fedcba9876543210"
#define HASH SESSION_DONE SESSION_ERROR
#define REQUEST(session) \
    "{\"lease\":{\"abi\":\"x86_64\",\"packageName\":\"\\u0061.B_2\"," \
    "\"longVersionCode\":\"42\",\"manifestSha256\":\"" HASH "\"}," \
    "\"sessionId\":\"" session "\",\"protocol\":\"qfli-toolchain\\/1\"}"
#define ACCEPTED(session) \
    "{\"protocol\":\"qfli-toolchain/1\",\"sessionId\":\"" session \
    "\",\"seq\":1,\"event\":\"accepted\",\"lease\":{\"packageName\":\"a.B_2\"," \
    "\"longVersionCode\":\"42\",\"abi\":\"x86_64\",\"manifestSha256\":\"" HASH "\"}}\n"
#define TERMINAL_PREFIX(session) \
    "{\"protocol\":\"qfli-toolchain/1\",\"sessionId\":\"" session "\",\"seq\":2,"

static const unsigned char done_request[] = REQUEST(SESSION_DONE);
static const unsigned char error_request[] = REQUEST(SESSION_ERROR);
static const unsigned char error_text[] = "bad \"q\"\\\n\t\0\xe4\xb8\xad";
static const unsigned char done_stream[] =
    ACCEPTED(SESSION_DONE) TERMINAL_PREFIX(SESSION_DONE)
    "\"event\":\"done\",\"exitCode\":0,\"outputTruncated\":false}\n";
static const unsigned char error_stream[] =
    ACCEPTED(SESSION_ERROR) TERMINAL_PREFIX(SESSION_ERROR)
    "\"event\":\"error\",\"code\":\"run_failed\",\"text\":\"bad \\\"q\\\"\\\\\\n\\t\\u0000\xe4\xb8\xad"
    "\",\"exitCode\":7,\"outputTruncated\":true}\n";

#define CHECK(test) do { \
    if (!(test)) { \
        (void)fprintf(stderr, "frame-sink composition:%d: %s\n", __LINE__, #test); \
        goto cleanup; \
    } \
} while (0)

static int close_owned(int *fd)
{
    int result;
    if (*fd < 0) return 1;
    result = close(*fd);
    *fd = -1;
    if (result == 0) return 1;
    (void)fprintf(stderr, "composition descriptor cleanup failed\n");
    return 0;
}

static int deadline_after(struct timespec *deadline)
{
    if (clock_gettime(CLOCK_MONOTONIC, deadline) != 0) {
        (void)fprintf(stderr, "composition monotonic clock failed\n");
        return 0;
    }
    deadline->tv_sec += (time_t)3;
    return 1;
}

static int before_deadline(const struct timespec *deadline)
{
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) return 0;
    return now.tv_sec < deadline->tv_sec ||
           (now.tv_sec == deadline->tv_sec && now.tv_nsec < deadline->tv_nsec);
}

static int borrowed_unchanged(int fd, int flags, int descriptor_flags)
{
    struct sigaction disposition;
    return fcntl(fd, F_GETFL) == flags &&
           fcntl(fd, F_GETFD) == descriptor_flags &&
           sigaction(SIGPIPE, NULL, &disposition) == 0 &&
           disposition.sa_handler == SIG_IGN;
}

static qfli_json_doc *parse_owned(const unsigned char *request, size_t length)
{
    qfli_json_doc *doc = NULL;
    qfli_request_envelope envelope = {0};
    unsigned char *raw = malloc(length);
    int ok = 0;
    CHECK(raw != NULL);
    memcpy(raw, request, length);
    CHECK(qfli_json_parse(raw, length, &doc) == QFLI_JSON_OK);
    CHECK(memcmp(raw, request, length) == 0);
    memset(raw, 0xdd, length);
    free(raw);
    raw = NULL;
    CHECK(qfli_request_envelope_check(doc, &envelope) == QFLI_REQUEST_ENVELOPE_OK);
    ok = 1;
cleanup:
    free(raw);
    if (!ok) { qfli_json_free(doc); doc = NULL; }
    return doc;
}

/* The caller closes its writer first. Each read is nonblocking and bounded. */
static int expect_stream(int fd, const unsigned char *expected, size_t length)
{
    unsigned char chunk[4096];
    struct timespec deadline;
    size_t offset = 0u;
    int ok = 0;
    CHECK(deadline_after(&deadline));
    for (;;) {
        ssize_t count;
        CHECK(before_deadline(&deadline));
        count = read(fd, chunk, sizeof(chunk));
        if (count > 0) {
            size_t size = (size_t)count;
            CHECK(size <= length - offset);
            CHECK(memcmp(chunk, expected + offset, size) == 0);
            offset += size;
        } else if (count == 0) {
            CHECK(offset == length);
            break;
        } else {
            CHECK(errno == EINTR);
        }
    }
    ok = 1;
cleanup:
    return ok;
}

static int session(int is_error)
{
    qfli_json_doc *doc = NULL;
    qfli_frame_sink sink;
    unsigned char accepted[1024], terminal[1024];
    unsigned char accepted_before[sizeof(accepted)], terminal_before[sizeof(terminal)];
    unsigned char text[sizeof(error_text) - 1u];
    const unsigned char *expected = is_error ? error_stream : done_stream;
    size_t expected_length = is_error ? sizeof(error_stream) - 1u : sizeof(done_stream) - 1u;
    size_t accepted_length = SIZE_MAX, terminal_length = SIZE_MAX, written;
    struct timespec deadline, deadline_before;
    int fds[2] = {-1, -1};
    int flags, descriptor_flags;
    int ok = 0;
    doc = is_error ? parse_owned(error_request, sizeof(error_request) - 1u) :
                     parse_owned(done_request, sizeof(done_request) - 1u);
    CHECK(doc != NULL);
    memset(accepted, 0xa5, sizeof(accepted));
    memset(terminal, 0xa5, sizeof(terminal));
    memcpy(text, error_text, sizeof(text));
    CHECK(qfli_accepted_frame_encode(doc, accepted, sizeof(accepted), &accepted_length) == QFLI_ACCEPTED_FRAME_OK);
    if (is_error) {
        CHECK(qfli_terminal_frame_error(doc, 2u, QFLI_TERMINAL_RUN_FAILED, text, sizeof(text),
              7u, 1, terminal, sizeof(terminal), &terminal_length) == QFLI_TERMINAL_FRAME_OK);
    } else {
        CHECK(qfli_terminal_frame_done(doc, 2u, 0u, 0, terminal, sizeof(terminal),
              &terminal_length) == QFLI_TERMINAL_FRAME_OK);
    }
    CHECK(memcmp(text, error_text, sizeof(text)) == 0);
    qfli_json_free(doc);
    doc = NULL;
    memset(text, 0xdd, sizeof(text));
    CHECK(accepted_length + terminal_length == expected_length);
    CHECK(memcmp(accepted, expected, accepted_length) == 0);
    CHECK(memcmp(terminal, expected + accepted_length, terminal_length) == 0);
    memcpy(accepted_before, accepted, sizeof(accepted));
    memcpy(terminal_before, terminal, sizeof(terminal));
    CHECK(pipe2(fds, O_NONBLOCK | O_CLOEXEC) == 0);
    flags = fcntl(fds[1], F_GETFL);
    descriptor_flags = fcntl(fds[1], F_GETFD);
    CHECK(flags >= 0 && descriptor_flags >= 0);
    CHECK(qfli_frame_sink_init(&sink, fds[1]) == QFLI_FRAME_SINK_OK);
    CHECK(sink.fd == fds[1] && sink.ready == 1);
    CHECK(deadline_after(&deadline));
    deadline_before = deadline;
    written = SIZE_MAX;
    CHECK(qfli_frame_sink_write(&sink, accepted, accepted_length, &deadline, &written) == QFLI_FRAME_SINK_OK);
    CHECK(written == accepted_length);
    written = SIZE_MAX;
    CHECK(qfli_frame_sink_write(&sink, terminal, terminal_length, &deadline, &written) == QFLI_FRAME_SINK_OK);
    CHECK(written == terminal_length && sink.ready == 1);
    CHECK(deadline.tv_sec == deadline_before.tv_sec && deadline.tv_nsec == deadline_before.tv_nsec);
    CHECK(memcmp(accepted, accepted_before, sizeof(accepted)) == 0);
    CHECK(memcmp(terminal, terminal_before, sizeof(terminal)) == 0);
    CHECK(borrowed_unchanged(fds[1], flags, descriptor_flags));
    CHECK(close_owned(&fds[1]));
    CHECK(expect_stream(fds[0], expected, expected_length));
    ok = 1;
cleanup:
    qfli_json_free(doc);
    if (!close_owned(&fds[1])) ok = 0;
    if (!close_owned(&fds[0])) ok = 0;
    return ok;
}

static int partial_timeout(void)
{
    qfli_json_doc *doc = NULL;
    qfli_frame_sink sink;
    unsigned char text[4096], large[32768], large_before[sizeof(large)];
    unsigned char terminal[1024], terminal_before[sizeof(terminal)];
    struct timespec deadline, deadline_before;
    size_t length = SIZE_MAX, terminal_length = SIZE_MAX, written, appended;
    int fds[2] = {-1, -1};
    int flags, descriptor_flags, capacity;
    int ok = 0;
    doc = parse_owned(error_request, sizeof(error_request) - 1u);
    CHECK(doc != NULL);
    memset(text, 1, sizeof(text));
    memset(large, 0xa5, sizeof(large));
    memset(terminal, 0xa5, sizeof(terminal));
    CHECK(qfli_terminal_frame_error(doc, 2u, QFLI_TERMINAL_RUN_FAILED, text, sizeof(text),
          7u, 0, large, sizeof(large), &length) == QFLI_TERMINAL_FRAME_OK);
    for (size_t i = 0u; i < sizeof(text); ++i) CHECK(text[i] == 1u);
    CHECK(qfli_terminal_frame_done(doc, 3u, 0u, 0, terminal, sizeof(terminal),
          &terminal_length) == QFLI_TERMINAL_FRAME_OK);
    qfli_json_free(doc);
    doc = NULL;
    memset(text, 0xdd, sizeof(text));
    memcpy(large_before, large, sizeof(large));
    memcpy(terminal_before, terminal, sizeof(terminal));
    CHECK(pipe2(fds, O_NONBLOCK | O_CLOEXEC) == 0);
    /* Harness-only capacity control. No reads occur until after both calls. */
    capacity = fcntl(fds[1], F_SETPIPE_SZ, 4096);
    CHECK(capacity > 0 && (size_t)capacity < length);
    CHECK(fcntl(fds[1], F_GETPIPE_SZ) == capacity);
    flags = fcntl(fds[1], F_GETFL);
    descriptor_flags = fcntl(fds[1], F_GETFD);
    CHECK(flags >= 0 && descriptor_flags >= 0);
    CHECK(qfli_frame_sink_init(&sink, fds[1]) == QFLI_FRAME_SINK_OK);
    CHECK(deadline_after(&deadline));
    deadline_before = deadline;
    written = SIZE_MAX;
    CHECK(qfli_frame_sink_write(&sink, large, length, &deadline, &written) == QFLI_FRAME_SINK_TIMEOUT);
    CHECK(written > 0u && written < length && written <= (size_t)capacity);
    CHECK(!before_deadline(&deadline));
    CHECK(sink.ready == 0 && sink.fd == fds[1]);
    CHECK(deadline.tv_sec == deadline_before.tv_sec && deadline.tv_nsec == deadline_before.tv_nsec);
    CHECK(borrowed_unchanged(fds[1], flags, descriptor_flags));
    CHECK(deadline_after(&deadline));
    appended = SIZE_MAX;
    CHECK(qfli_frame_sink_write(&sink, terminal, terminal_length, &deadline, &appended) == QFLI_FRAME_SINK_POISONED);
    CHECK(appended == 0u && sink.ready == 0);
    CHECK(memcmp(large, large_before, sizeof(large)) == 0);
    CHECK(memcmp(terminal, terminal_before, sizeof(terminal)) == 0);
    CHECK(borrowed_unchanged(fds[1], flags, descriptor_flags));
    CHECK(close_owned(&fds[1]));
    CHECK(expect_stream(fds[0], large_before, written));
    ok = 1;
cleanup:
    qfli_json_free(doc);
    if (!close_owned(&fds[1])) ok = 0;
    if (!close_owned(&fds[0])) ok = 0;
    return ok;
}

int main(void)
{
    struct sigaction ignored = {0}, previous;
    int installed = 0;
    int ok = 0;
    ignored.sa_handler = SIG_IGN;
    CHECK(sigemptyset(&ignored.sa_mask) == 0);
    CHECK(sigaction(SIGPIPE, &ignored, &previous) == 0);
    installed = 1;
    CHECK(session(0));
    CHECK(session(1));
    CHECK(partial_timeout());
    ok = 1;
cleanup:
    if (installed && sigaction(SIGPIPE, &previous, NULL) != 0) {
        (void)fprintf(stderr, "composition SIGPIPE restoration failed\n");
        ok = 0;
    }
    if (!ok) return 1;
    if (fputs("PASS qfli_frame_sink_composition\n", stdout) == EOF || fflush(stdout) != 0) return 1;
    return 0;
}
