#ifndef QFLI_TOOLCHAIN_EVENTS_H
#define QFLI_TOOLCHAIN_EVENTS_H

#include <stddef.h>
#include <stdint.h>
#include <time.h>

#include "qfli_frame_sink.h"
#include "qfli_terminal_frame.h"
#include "../json/qfli_json.h"

#define QFLI_TOOLCHAIN_EVENTS_MAX_TEXT 4096u
#define QFLI_TOOLCHAIN_EVENTS_SESSION_BYTES 32u

typedef enum {
    QFLI_TOOLCHAIN_EVENTS_OK = 0,
    QFLI_TOOLCHAIN_EVENTS_FRAME_REJECT,
    QFLI_TOOLCHAIN_EVENTS_INVALID_ARGUMENT,
    QFLI_TOOLCHAIN_EVENTS_INVALID_STATE,
    QFLI_TOOLCHAIN_EVENTS_INVALID_SEQUENCE,
    QFLI_TOOLCHAIN_EVENTS_INVALID_TERMINAL,
    QFLI_TOOLCHAIN_EVENTS_NO_SPACE,
    QFLI_TOOLCHAIN_EVENTS_TRANSPORT
} qfli_toolchain_events_result;

/* Caller-owned serialized writer state. Initialize exactly once per channel.
 * Calls on one writer must be serialized. Never copy, inspect or modify fields
 * directly; never reinitialize a poisoned writer to resume output. The writer
 * borrows the sink until release; each request document is borrowed only for
 * the duration of its write call. */
typedef struct {
    qfli_frame_sink *sink;
    char session[QFLI_TOOLCHAIN_EVENTS_SESSION_BYTES];
    size_t next_seq;
    unsigned char started;
    unsigned char terminal;
    unsigned char poisoned;
    unsigned char initialized;
    /* One sink-bounded frame buffer. Error text is capped before encoding. */
    unsigned char buffer[QFLI_FRAME_SINK_MAX_FRAME];
} qfli_toolchain_events;

#ifdef __cplusplus
extern "C" {
#endif

/* Bind an already initialized, ready sink and record the exact 32-byte
 * lowercase sessionId of doc's validated correlation envelope. Borrow sink
 * until release; its ready flag carries permanent transport poison. Sequence 1
 * is always the accepted event. Terminal frames recheck their document and
 * must use the recorded session. Failure leaves the writer unbound; success
 * clears state and sets next_seq to 2. */
qfli_toolchain_events_result qfli_toolchain_events_init(
    qfli_toolchain_events *events, qfli_frame_sink *sink,
    const qfli_json_doc *doc);

/* Encode and send the one accepted event. It must be the first event on the
 * channel, and doc must carry the sessionId recorded by init. No transport
 * write happens unless encoding succeeds. */
qfli_toolchain_events_result qfli_toolchain_events_write_accepted(
    qfli_toolchain_events *events, const qfli_json_doc *doc,
    const struct timespec *deadline);

/* Encode and send one done event for the recorded session. seq must equal the
 * writer's next sequence and is inside the terminal constructor bound 2..8192.
 * A successful terminal write ends the event stream; further events return
 * INVALID_STATE. */
qfli_toolchain_events_result qfli_toolchain_events_write_done(
    qfli_toolchain_events *events, const qfli_json_doc *doc, unsigned seq,
    unsigned exit_code, int output_truncated, const struct timespec *deadline);

/* Encode and send one error event for the recorded session. Its text is at
 * most 4096 decoded bytes and its code is one of the frozen protocol tokens.
 * A successful terminal write ends the event stream; further events return
 * INVALID_STATE. */
qfli_toolchain_events_result qfli_toolchain_events_write_error(
    qfli_toolchain_events *events, const qfli_json_doc *doc, unsigned seq,
    qfli_terminal_error_code error_code, const unsigned char *text,
    size_t text_length, unsigned exit_code, int output_truncated,
    const struct timespec *deadline);

/* Retire the writer state. It never closes the borrowed sink descriptor and
 * never writes. Discard the state; do not reinit it on the same channel. */
void qfli_toolchain_events_release(qfli_toolchain_events *events);

#ifdef __cplusplus
}
#endif

#endif
