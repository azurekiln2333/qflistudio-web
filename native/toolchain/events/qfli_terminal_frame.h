#ifndef QFLI_TERMINAL_FRAME_H
#define QFLI_TERMINAL_FRAME_H

#include "../json/qfli_json.h"
#include <stdint.h>

typedef enum {
    QFLI_TERMINAL_FRAME_OK = 0,
    QFLI_TERMINAL_FRAME_PRE_REJECT,
    QFLI_TERMINAL_FRAME_NO_SPACE,
    QFLI_TERMINAL_FRAME_INVALID_ARGUMENT
} qfli_terminal_frame_result;

typedef enum {
    QFLI_TERMINAL_BAD_REQUEST = 0,
    QFLI_TERMINAL_UNSUPPORTED_ACTION,
    QFLI_TERMINAL_UNSUPPORTED_LANGUAGE,
    QFLI_TERMINAL_MANIFEST_INVALID,
    QFLI_TERMINAL_SIGNATURE_MISMATCH,
    QFLI_TERMINAL_PACKAGE_CHANGED,
    QFLI_TERMINAL_ABI_UNSUPPORTED,
    QFLI_TERMINAL_TOOLCHAIN_UNAVAILABLE,
    QFLI_TERMINAL_BUSY,
    QFLI_TERMINAL_PAYLOAD_TOO_LARGE,
    QFLI_TERMINAL_PAYLOAD_INTEGRITY,
    QFLI_TERMINAL_INSUFFICIENT_SPACE,
    QFLI_TERMINAL_COMPILE_FAILED,
    QFLI_TERMINAL_RUN_FAILED,
    QFLI_TERMINAL_OUTPUT_LIMIT,
    QFLI_TERMINAL_PROTOCOL_ERROR,
    QFLI_TERMINAL_TIMEOUT,
    QFLI_TERMINAL_CANCELLED,
    QFLI_TERMINAL_INTERNAL
} qfli_terminal_error_code;

#ifdef __cplusplus
extern "C" {
#endif

/* Recheck the real envelope, then encode one complete terminal JSONL frame.
 * seq is 2..8192; output_truncated is 0 or 1. done exit_code is 0..255;
 * error exit_code is 1..255. error text is strict UTF-8, at most 4096 bytes,
 * with embedded NUL/control bytes escaped. NULL text requires zero length.
 * NULL buffer/written is INVALID_ARGUMENT; otherwise bad doc is PRE_REJECT,
 * then bad terminal arguments are INVALID_ARGUMENT. Failure clears supplied
 * written and preserves the entire buffer. Exact capacity fits. No NUL
 * terminator; written includes the final LF. Inputs/buffer/written must not
 * overlap, and inputs remain stable for the call. Inputs are never modified.
 * Output outlives doc/text. No allocation, IO, global state or side effects.
 * These are byte constructors, not a writer or sequence/terminal state machine.
 * The future writer owns effective limits, ordering, transport and exit. */
qfli_terminal_frame_result qfli_terminal_frame_done(
    const qfli_json_doc *doc, uint32_t seq, unsigned int exit_code,
    int output_truncated, unsigned char *buffer, size_t capacity, size_t *written);

qfli_terminal_frame_result qfli_terminal_frame_error(
    const qfli_json_doc *doc, uint32_t seq, qfli_terminal_error_code code,
    const unsigned char *text, size_t text_length, unsigned int exit_code,
    int output_truncated, unsigned char *buffer, size_t capacity, size_t *written);

#ifdef __cplusplus
}
#endif

#endif
