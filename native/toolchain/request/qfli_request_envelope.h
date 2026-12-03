#ifndef QFLI_REQUEST_ENVELOPE_H
#define QFLI_REQUEST_ENVELOPE_H

#include "../json/qfli_json.h"

typedef enum {
    QFLI_REQUEST_ENVELOPE_OK = 0,
    QFLI_REQUEST_ENVELOPE_PRE_REJECT
} qfli_request_envelope_result;

typedef struct {
    const qfli_json_token *protocol;
    const qfli_json_token *session_id;
    const qfli_json_token *package_name;
    const qfli_json_token *long_version_code;
    const qfli_json_token *abi;
    const qfli_json_token *manifest_sha256;
} qfli_request_envelope;

#ifdef __cplusplus
extern "C" {
#endif

/* Check only the closed root/lease and correlation syntax in a parsed document.
 * Known semantic fields may be absent or any valid JSON value at this stage.
 * The function allocates nothing, performs no IO, and does not modify/free doc.
 * NULL arguments reject; every failure clears all supplied output pointers.
 * Success borrows the actual STRING tokens from doc, valid until doc is freed.
 * A successful check establishes no installed identity, snapshot or action
 * authorization. A future caller owns accepted/event ordering and semantics.
 * Only actual aarch64 and x86_64 compiler targets are supported. */
qfli_request_envelope_result qfli_request_envelope_check(
    const qfli_json_doc *doc, qfli_request_envelope *out);

#ifdef __cplusplus
}
#endif

#endif
