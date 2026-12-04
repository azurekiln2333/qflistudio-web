#include "qfli_accepted_frame.h"
#include "../request/qfli_request_envelope.h"

#include <string.h>

typedef struct {
    const unsigned char *data;
    size_t length;
} frame_slice;

qfli_accepted_frame_result qfli_accepted_frame_encode(
    const qfli_json_doc *doc, unsigned char *buffer, size_t capacity,
    size_t *written) {
    qfli_request_envelope envelope;
    size_t total = 0;
    size_t offset = 0;
    size_t i;

    if (written != NULL) *written = 0;
    if (buffer == NULL || written == NULL)
        return QFLI_ACCEPTED_FRAME_INVALID_ARGUMENT;
    if (qfli_request_envelope_check(doc, &envelope) != QFLI_REQUEST_ENVELOPE_OK)
        return QFLI_ACCEPTED_FRAME_PRE_REJECT;

    /* The real checker bounds every string and excludes JSON metacharacters.
     * Copy decoded bytes, never the request's escape spelling. */
#define LITERAL(value) { (const unsigned char *)(value), sizeof(value) - 1u }
    const frame_slice parts[] = {
        LITERAL("{\"protocol\":\""),
        { envelope.protocol->text, envelope.protocol->length },
        LITERAL("\",\"sessionId\":\""),
        { envelope.session_id->text, envelope.session_id->length },
        LITERAL("\",\"seq\":1,\"event\":\"accepted\",\"lease\":{\"packageName\":\""),
        { envelope.package_name->text, envelope.package_name->length },
        LITERAL("\",\"longVersionCode\":\""),
        { envelope.long_version_code->text, envelope.long_version_code->length },
        LITERAL("\",\"abi\":\""),
        { envelope.abi->text, envelope.abi->length },
        LITERAL("\",\"manifestSha256\":\""),
        { envelope.manifest_sha256->text, envelope.manifest_sha256->length },
        LITERAL("\"}}\n")
    };
#undef LITERAL

    /* total stays <= capacity, so subtraction and the following addition
     * cannot overflow. Do not touch the destination until all parts fit. */
    for (i = 0; i < sizeof(parts) / sizeof(parts[0]); ++i) {
        if (parts[i].length > capacity - total)
            return QFLI_ACCEPTED_FRAME_NO_SPACE;
        total += parts[i].length;
    }
    for (i = 0; i < sizeof(parts) / sizeof(parts[0]); ++i) {
        memcpy(buffer + offset, parts[i].data, parts[i].length);
        offset += parts[i].length;
    }
    *written = total;
    return QFLI_ACCEPTED_FRAME_OK;
}
