#include "qfli_terminal_frame.h"
#include "../request/qfli_request_envelope.h"

#include <string.h>

typedef struct {
    const unsigned char *data;
    size_t length;
    int escaped;
} frame_part;

#define LITERAL(value) \
    ((frame_part){ (const unsigned char *)(value), sizeof(value) - 1u, 0 })

static frame_part error_code_part(qfli_terminal_error_code code)
{
    switch (code) {
    case QFLI_TERMINAL_BAD_REQUEST: return LITERAL("bad_request");
    case QFLI_TERMINAL_UNSUPPORTED_ACTION: return LITERAL("unsupported_action");
    case QFLI_TERMINAL_UNSUPPORTED_LANGUAGE: return LITERAL("unsupported_language");
    case QFLI_TERMINAL_MANIFEST_INVALID: return LITERAL("manifest_invalid");
    case QFLI_TERMINAL_SIGNATURE_MISMATCH: return LITERAL("signature_mismatch");
    case QFLI_TERMINAL_PACKAGE_CHANGED: return LITERAL("package_changed");
    case QFLI_TERMINAL_ABI_UNSUPPORTED: return LITERAL("abi_unsupported");
    case QFLI_TERMINAL_TOOLCHAIN_UNAVAILABLE: return LITERAL("toolchain_unavailable");
    case QFLI_TERMINAL_BUSY: return LITERAL("busy");
    case QFLI_TERMINAL_PAYLOAD_TOO_LARGE: return LITERAL("payload_too_large");
    case QFLI_TERMINAL_PAYLOAD_INTEGRITY: return LITERAL("payload_integrity");
    case QFLI_TERMINAL_INSUFFICIENT_SPACE: return LITERAL("insufficient_space");
    case QFLI_TERMINAL_COMPILE_FAILED: return LITERAL("compile_failed");
    case QFLI_TERMINAL_RUN_FAILED: return LITERAL("run_failed");
    case QFLI_TERMINAL_OUTPUT_LIMIT: return LITERAL("output_limit");
    case QFLI_TERMINAL_PROTOCOL_ERROR: return LITERAL("protocol_error");
    case QFLI_TERMINAL_TIMEOUT: return LITERAL("timeout");
    case QFLI_TERMINAL_CANCELLED: return LITERAL("cancelled");
    case QFLI_TERMINAL_INTERNAL: return LITERAL("internal");
    default: return LITERAL("");
    }
}

/* Text is a decoded byte slice, not a C string or parser-owned token. Accept
 * every Unicode scalar, including NUL, controls and noncharacters. */
static int scalar_utf8(const unsigned char *text, size_t length)
{
    size_t offset = 0u;
    while (offset < length) {
        unsigned char lead = text[offset++];
        uint32_t scalar;
        size_t need;
        if (lead < 0x80u) continue;
        if (lead >= 0xc2u && lead <= 0xdfu) {
            scalar = (uint32_t)(lead & 0x1fu);
            need = 1u;
        } else if (lead >= 0xe0u && lead <= 0xefu) {
            scalar = (uint32_t)(lead & 0x0fu);
            need = 2u;
        } else if (lead >= 0xf0u && lead <= 0xf4u) {
            scalar = (uint32_t)(lead & 0x07u);
            need = 3u;
        } else {
            return 0;
        }
        if (need > length - offset) return 0;
        for (size_t i = 0u; i < need; ++i) {
            unsigned char next = text[offset++];
            if ((next & 0xc0u) != 0x80u) return 0;
            scalar = (scalar << 6) | (uint32_t)(next & 0x3fu);
        }
        if ((need == 1u && scalar < 0x80u) ||
            (need == 2u && scalar < 0x800u) ||
            (scalar >= 0xd800u && scalar <= 0xdfffu) ||
            (need == 3u && (scalar < 0x10000u || scalar > 0x10ffffu)))
            return 0;
    }
    return 1;
}

/* Both preflight and emission use exactly the same escaping rule. UTF-8 is
 * already validated, so non-ASCII bytes can be preserved without decoding. */
static size_t escape_byte(unsigned char byte, unsigned char out[6])
{
    unsigned char short_escape;
    switch (byte) {
    case '"': short_escape = '"'; break;
    case '\\': short_escape = '\\'; break;
    case '\b': short_escape = 'b'; break;
    case '\f': short_escape = 'f'; break;
    case '\n': short_escape = 'n'; break;
    case '\r': short_escape = 'r'; break;
    case '\t': short_escape = 't'; break;
    default:
        if (byte < 0x20u) {
            out[0] = '\\';
            out[1] = 'u';
            out[2] = '0';
            out[3] = '0';
            out[4] = (unsigned char)"0123456789abcdef"[byte >> 4];
            out[5] = (unsigned char)"0123456789abcdef"[byte & 0x0fu];
            return 6u;
        }
        out[0] = byte;
        return 1u;
    }
    out[0] = '\\';
    out[1] = short_escape;
    return 2u;
}

/* Callers have checked the ranges before supplying four/three scratch bytes. */
static size_t decimal_bytes(uint32_t value, unsigned char *out)
{
    size_t length = 1u;
    for (uint32_t rest = value; rest >= 10u; rest /= 10u) ++length;
    for (size_t i = length; i != 0u; --i) {
        out[i - 1u] = (unsigned char)('0' + value % 10u);
        value /= 10u;
    }
    return length;
}

static qfli_terminal_frame_result encode_frame(
    const qfli_json_doc *doc, uint32_t seq, unsigned int exit_code,
    int output_truncated, int is_error, qfli_terminal_error_code code,
    const unsigned char *text, size_t text_length, unsigned char *buffer,
    size_t capacity, size_t *written)
{
    qfli_request_envelope envelope;
    frame_part code_part = LITERAL("");
    unsigned char seq_text[4];
    unsigned char exit_text[3];
    unsigned char escaped[6];
    size_t total = 0u;
    size_t offset = 0u;
    size_t seq_length;
    size_t exit_length;

    if (written != NULL) *written = 0u;
    if (buffer == NULL || written == NULL)
        return QFLI_TERMINAL_FRAME_INVALID_ARGUMENT;
    if (qfli_request_envelope_check(doc, &envelope) != QFLI_REQUEST_ENVELOPE_OK)
        return QFLI_TERMINAL_FRAME_PRE_REJECT;
    if (seq < 2u || seq > 8192u || exit_code > 255u ||
        (is_error && exit_code == 0u) ||
        (output_truncated != 0 && output_truncated != 1))
        return QFLI_TERMINAL_FRAME_INVALID_ARGUMENT;
    if (is_error) {
        code_part = error_code_part(code);
        if (code_part.length == 0u || text_length > 4096u ||
            (text == NULL && text_length != 0u) ||
            !scalar_utf8(text, text_length))
            return QFLI_TERMINAL_FRAME_INVALID_ARGUMENT;
    }

    seq_length = decimal_bytes(seq, seq_text);
    exit_length = decimal_bytes((uint32_t)exit_code, exit_text);
    /* The actual checker excludes JSON metacharacters from both correlation
     * strings. Copy its decoded token text rather than any request spelling. */
    const frame_part parts[] = {
        LITERAL("{\"protocol\":\""),
        { envelope.protocol->text, envelope.protocol->length, 0 },
        LITERAL("\",\"sessionId\":\""),
        { envelope.session_id->text, envelope.session_id->length, 0 },
        LITERAL("\",\"seq\":"),
        { seq_text, seq_length, 0 },
        is_error ? LITERAL(",\"event\":\"error\",\"code\":\"") :
                   LITERAL(",\"event\":\"done\""),
        code_part,
        is_error ? LITERAL("\",\"text\":\"") : LITERAL(""),
        { text, text_length, 1 },
        is_error ? LITERAL("\"") : LITERAL(""),
        LITERAL(",\"exitCode\":"),
        { exit_text, exit_length, 0 },
        LITERAL(",\"outputTruncated\":"),
        output_truncated ? LITERAL("true") : LITERAL("false"),
        LITERAL("}\n")
    };

    /* Keep total <= capacity at every step, including every expanded text
     * byte. Subtractions/additions cannot wrap, even for capacity SIZE_MAX.
     * All argument checks precede NO_SPACE; destination is still untouched. */
    for (size_t i = 0u; i < sizeof(parts) / sizeof(parts[0]); ++i) {
        if (parts[i].escaped) {
            for (size_t j = 0u; j < parts[i].length; ++j) {
                size_t length = escape_byte(parts[i].data[j], escaped);
                if (length > capacity - total)
                    return QFLI_TERMINAL_FRAME_NO_SPACE;
                total += length;
            }
        } else {
            if (parts[i].length > capacity - total)
                return QFLI_TERMINAL_FRAME_NO_SPACE;
            total += parts[i].length;
        }
    }

    /* Stable, nonoverlapping inputs make this second pass infallible. Skip
     * empty slices so NULL text with zero length never reaches memcpy. */
    for (size_t i = 0u; i < sizeof(parts) / sizeof(parts[0]); ++i) {
        if (parts[i].escaped) {
            for (size_t j = 0u; j < parts[i].length; ++j) {
                size_t length = escape_byte(parts[i].data[j], escaped);
                memcpy(buffer + offset, escaped, length);
                offset += length;
            }
        } else if (parts[i].length != 0u) {
            memcpy(buffer + offset, parts[i].data, parts[i].length);
            offset += parts[i].length;
        }
    }
    *written = total;
    return QFLI_TERMINAL_FRAME_OK;
}

#undef LITERAL

qfli_terminal_frame_result qfli_terminal_frame_done(
    const qfli_json_doc *doc, uint32_t seq, unsigned int exit_code,
    int output_truncated, unsigned char *buffer, size_t capacity, size_t *written)
{
    return encode_frame(doc, seq, exit_code, output_truncated, 0,
                        QFLI_TERMINAL_BAD_REQUEST, NULL, 0u,
                        buffer, capacity, written);
}

qfli_terminal_frame_result qfli_terminal_frame_error(
    const qfli_json_doc *doc, uint32_t seq, qfli_terminal_error_code code,
    const unsigned char *text, size_t text_length, unsigned int exit_code,
    int output_truncated, unsigned char *buffer, size_t capacity, size_t *written)
{
    return encode_frame(doc, seq, exit_code, output_truncated, 1, code,
                        text, text_length, buffer, capacity, written);
}
