#ifndef QFLI_REQUEST_VALUES_H
#define QFLI_REQUEST_VALUES_H

#include "../json/qfli_json.h"

#define QFLI_REQUEST_VALUES_MAX_ARGS 64u

typedef enum {
    QFLI_REQUEST_VALUES_OK = 0,
    QFLI_REQUEST_VALUES_BAD_REQUEST
} qfli_request_values_result;

typedef struct {
    uint32_t timeout_ms;
    int stdin_present;
    size_t argc;
    size_t argv_bytes;
    const qfli_json_token *argv[QFLI_REQUEST_VALUES_MAX_ARGS];
} qfli_request_values;

#ifdef __cplusplus
extern "C" {
#endif

/* Check only required timeoutMs, stdinPresent and argv in a strict-parser
 * OBJECT. The caller must validate the envelope and emit accepted first;
 * this helper neither calls that checker nor emits any event or diagnostic.
 * timeoutMs requires an integer lexeme in 1000..120000. stdin_present is 0/1.
 * argv permits 64 STRINGs, each at most 4096 decoded UTF-8 bytes without NUL,
 * and at most 16384 bytes total, excluding separators and C terminators.
 * Empty strings and an empty array are valid with either stdinPresent value.
 * No allocation, IO, document mutation or document release is performed.
 * NULL arguments reject. Every failure clears all supplied scalars and all
 * 64 pointers. Success borrows the actual argv STRING tokens in array order;
 * unused pointers are NULL. Tokens/text remain valid only until doc is freed.
 * These are host ceilings only, not complete effective limits or admission.
 * Later composition must enforce min(package,host), including smaller/zero
 * argv limits, the action's stdinPolicy and all other semantic fields. */
qfli_request_values_result qfli_request_values_check(
    const qfli_json_doc *doc, qfli_request_values *out);

#ifdef __cplusplus
}
#endif

#endif
