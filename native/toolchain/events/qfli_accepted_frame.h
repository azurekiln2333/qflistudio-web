#ifndef QFLI_ACCEPTED_FRAME_H
#define QFLI_ACCEPTED_FRAME_H

#include "../json/qfli_json.h"

typedef enum {
    QFLI_ACCEPTED_FRAME_OK = 0,
    QFLI_ACCEPTED_FRAME_PRE_REJECT,
    QFLI_ACCEPTED_FRAME_NO_SPACE,
    QFLI_ACCEPTED_FRAME_INVALID_ARGUMENT
} qfli_accepted_frame_result;

#ifdef __cplusplus
extern "C" {
#endif

/* Recheck doc's correlation envelope and encode one complete accepted frame.
 * Success copies exact decoded values, fixed seq=1 and a final LF to buffer;
 * written includes LF. No NUL terminator is appended. Capacity is bytes.
 * NULL buffer/written returns INVALID_ARGUMENT; NULL doc returns PRE_REJECT.
 * Every failure clears supplied written and leaves buffer untouched.
 * Doc, buffer and written storage must not overlap. Doc is never modified.
 * The caller owns buffer; its bytes remain valid after doc is freed.
 * No allocation, IO, diagnostics, global state or semantic/action checks.
 * Encoding is not event emission; a future caller owns ordering, effective
 * transport limits, writing, terminal events and action authorization. */
qfli_accepted_frame_result qfli_accepted_frame_encode(
    const qfli_json_doc *doc, unsigned char *buffer, size_t capacity,
    size_t *written);

#ifdef __cplusplus
}
#endif

#endif
