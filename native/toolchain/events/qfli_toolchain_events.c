#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include "qfli_toolchain_events.h"

#include "qfli_accepted_frame.h"
#include "../request/qfli_request_envelope.h"

#include <stddef.h>
#include <string.h>

/* Clear public state but retain the frame storage. This avoids clearing 64 KiB
 * on init/release; constructors overwrite exactly the output prefix. */
static void reset_state(qfli_toolchain_events *events)
{
    memset(events, 0, offsetof(qfli_toolchain_events, buffer));
    events->sink = NULL;
}

/* The envelope checker validates lowercase session IDs. Copy the fixed-width
 * identity into the writer so no token borrowed from doc outlives the call. */
static int copy_session(const qfli_request_envelope *envelope, char *session)
{
    const qfli_json_token *token = envelope->session_id;

    if (token == NULL || token->text == NULL ||
        token->length != QFLI_TOOLCHAIN_EVENTS_SESSION_BYTES)
        return 0;
    memcpy(session, token->text, QFLI_TOOLCHAIN_EVENTS_SESSION_BYTES);
    return 1;
}

static int same_session(const qfli_toolchain_events *events,
                        const qfli_json_doc *doc)
{
    qfli_request_envelope envelope;

    if (qfli_request_envelope_check(doc, &envelope) !=
            QFLI_REQUEST_ENVELOPE_OK ||
        envelope.session_id == NULL || envelope.session_id->text == NULL ||
        envelope.session_id->length != QFLI_TOOLCHAIN_EVENTS_SESSION_BYTES)
        return 0;
    return memcmp(envelope.session_id->text, events->session,
                  QFLI_TOOLCHAIN_EVENTS_SESSION_BYTES) == 0;
}

/* One accepted/terminal frame is preflighted completely before the sink can
 * write. Any sink failure retires the shared sink and permanently poisons this
 * writer, so a partial prefix is never replayed or followed by another event. */
static qfli_toolchain_events_result transport(
    qfli_toolchain_events *events, size_t length,
    const struct timespec *deadline)
{
    qfli_frame_sink_result sent;
    size_t written = 0U;

    if (length > QFLI_FRAME_SINK_MAX_FRAME)
        return QFLI_TOOLCHAIN_EVENTS_NO_SPACE;

    sent = qfli_frame_sink_write(events->sink, events->buffer, length,
                                 deadline, &written);
    if (sent == QFLI_FRAME_SINK_INVALID_ARGUMENT)
        return QFLI_TOOLCHAIN_EVENTS_INVALID_ARGUMENT;
    if (sent != QFLI_FRAME_SINK_OK) {
        events->poisoned = 1U;
        return QFLI_TOOLCHAIN_EVENTS_TRANSPORT;
    }
    return QFLI_TOOLCHAIN_EVENTS_OK;
}

static qfli_toolchain_events_result entry_state(
    qfli_toolchain_events *events)
{
    if (events == NULL)
        return QFLI_TOOLCHAIN_EVENTS_INVALID_ARGUMENT;
    if (!events->initialized || events->sink == NULL)
        return QFLI_TOOLCHAIN_EVENTS_INVALID_STATE;
    if (events->poisoned)
        return QFLI_TOOLCHAIN_EVENTS_TRANSPORT;
    if (events->terminal)
        return QFLI_TOOLCHAIN_EVENTS_INVALID_STATE;
    /* The sink owns permanent poison as well. Keep the writer fail-closed if
     * the caller or another sink user retired it outside this writer. */
    if (!events->sink->ready) {
        events->poisoned = 1U;
        return QFLI_TOOLCHAIN_EVENTS_TRANSPORT;
    }
    return QFLI_TOOLCHAIN_EVENTS_OK;
}

qfli_toolchain_events_result qfli_toolchain_events_init(
    qfli_toolchain_events *events, qfli_frame_sink *sink,
    const qfli_json_doc *doc)
{
    qfli_request_envelope envelope;
    char session[QFLI_TOOLCHAIN_EVENTS_SESSION_BYTES];

    if (events == NULL)
        return QFLI_TOOLCHAIN_EVENTS_INVALID_ARGUMENT;
    reset_state(events);
    if (sink == NULL || doc == NULL)
        return QFLI_TOOLCHAIN_EVENTS_INVALID_ARGUMENT;
    if (sink->fd < 0 || !sink->ready)
        return QFLI_TOOLCHAIN_EVENTS_INVALID_STATE;
    if (qfli_request_envelope_check(doc, &envelope) !=
            QFLI_REQUEST_ENVELOPE_OK ||
        !copy_session(&envelope, session))
        return QFLI_TOOLCHAIN_EVENTS_FRAME_REJECT;

    /* Borrow the actual sink so a failure clears its ready flag permanently. */
    events->sink = sink;
    memcpy(events->session, session, sizeof(session));
    events->next_seq = 2U;
    events->initialized = 1U;
    return QFLI_TOOLCHAIN_EVENTS_OK;
}

qfli_toolchain_events_result qfli_toolchain_events_write_accepted(
    qfli_toolchain_events *events, const qfli_json_doc *doc,
    const struct timespec *deadline)
{
    qfli_accepted_frame_result encoded;
    qfli_toolchain_events_result state;
    size_t written = 0U;

    state = entry_state(events);
    if (state != QFLI_TOOLCHAIN_EVENTS_OK)
        return state;
    if (deadline == NULL || doc == NULL)
        return QFLI_TOOLCHAIN_EVENTS_INVALID_ARGUMENT;
    if (events->started)
        return QFLI_TOOLCHAIN_EVENTS_INVALID_SEQUENCE;
    if (!same_session(events, doc))
        return QFLI_TOOLCHAIN_EVENTS_FRAME_REJECT;

    encoded = qfli_accepted_frame_encode(doc, events->buffer,
                                         sizeof(events->buffer), &written);
    if (encoded == QFLI_ACCEPTED_FRAME_NO_SPACE)
        return QFLI_TOOLCHAIN_EVENTS_NO_SPACE;
    if (encoded != QFLI_ACCEPTED_FRAME_OK)
        return QFLI_TOOLCHAIN_EVENTS_FRAME_REJECT;

    state = transport(events, written, deadline);
    if (state != QFLI_TOOLCHAIN_EVENTS_OK)
        return state;
    events->started = 1U;
    return QFLI_TOOLCHAIN_EVENTS_OK;
}

static qfli_toolchain_events_result check_sequence(
    const qfli_toolchain_events *events, unsigned seq)
{
    if (!events->started || seq != events->next_seq)
        return QFLI_TOOLCHAIN_EVENTS_INVALID_SEQUENCE;
    return QFLI_TOOLCHAIN_EVENTS_OK;
}

static qfli_toolchain_events_result finish_terminal(
    qfli_toolchain_events *events, qfli_terminal_frame_result encoded,
    size_t written, const struct timespec *deadline)
{
    qfli_toolchain_events_result state;

    if (encoded == QFLI_TERMINAL_FRAME_PRE_REJECT)
        return QFLI_TOOLCHAIN_EVENTS_FRAME_REJECT;
    if (encoded == QFLI_TERMINAL_FRAME_NO_SPACE)
        return QFLI_TOOLCHAIN_EVENTS_NO_SPACE;
    if (encoded != QFLI_TERMINAL_FRAME_OK)
        return QFLI_TOOLCHAIN_EVENTS_INVALID_TERMINAL;

    state = transport(events, written, deadline);
    if (state != QFLI_TOOLCHAIN_EVENTS_OK)
        return state;
    events->terminal = 1U;
    return QFLI_TOOLCHAIN_EVENTS_OK;
}

qfli_toolchain_events_result qfli_toolchain_events_write_done(
    qfli_toolchain_events *events, const qfli_json_doc *doc, unsigned seq,
    unsigned exit_code, int output_truncated, const struct timespec *deadline)
{
    qfli_terminal_frame_result encoded;
    qfli_toolchain_events_result state;
    size_t written = 0U;

    if (events == NULL)
        return QFLI_TOOLCHAIN_EVENTS_INVALID_ARGUMENT;
    state = entry_state(events);
    if (state != QFLI_TOOLCHAIN_EVENTS_OK)
        return state;
    if (deadline == NULL || doc == NULL)
        return QFLI_TOOLCHAIN_EVENTS_INVALID_ARGUMENT;
    state = check_sequence(events, seq);
    if (state != QFLI_TOOLCHAIN_EVENTS_OK)
        return state;

    encoded = qfli_terminal_frame_done(doc, (uint32_t)seq, exit_code,
                                       output_truncated, events->buffer,
                                       sizeof(events->buffer), &written);
    if (encoded == QFLI_TERMINAL_FRAME_OK && !same_session(events, doc))
        encoded = QFLI_TERMINAL_FRAME_PRE_REJECT;
    return finish_terminal(events, encoded, written, deadline);
}

qfli_toolchain_events_result qfli_toolchain_events_write_error(
    qfli_toolchain_events *events, const qfli_json_doc *doc, unsigned seq,
    qfli_terminal_error_code error_code, const unsigned char *text,
    size_t text_length, unsigned exit_code, int output_truncated,
    const struct timespec *deadline)
{
    qfli_terminal_frame_result encoded;
    qfli_toolchain_events_result state;
    size_t written = 0U;

    if (events == NULL)
        return QFLI_TOOLCHAIN_EVENTS_INVALID_ARGUMENT;
    state = entry_state(events);
    if (state != QFLI_TOOLCHAIN_EVENTS_OK)
        return state;
    if (deadline == NULL || doc == NULL)
        return QFLI_TOOLCHAIN_EVENTS_INVALID_ARGUMENT;
    state = check_sequence(events, seq);
    if (state != QFLI_TOOLCHAIN_EVENTS_OK)
        return state;
    if (text_length > QFLI_TOOLCHAIN_EVENTS_MAX_TEXT)
        return QFLI_TOOLCHAIN_EVENTS_INVALID_TERMINAL;

    encoded = qfli_terminal_frame_error(doc, (uint32_t)seq, error_code, text,
                                        text_length, exit_code,
                                        output_truncated, events->buffer,
                                        sizeof(events->buffer), &written);
    if (encoded == QFLI_TERMINAL_FRAME_OK && !same_session(events, doc))
        encoded = QFLI_TERMINAL_FRAME_PRE_REJECT;
    return finish_terminal(events, encoded, written, deadline);
}

void qfli_toolchain_events_release(qfli_toolchain_events *events)
{
    if (events == NULL)
        return;
    /* The borrowed sink descriptor stays open; the caller retires it. */
    reset_state(events);
}
