#include "qfli_request_envelope.h"

#include <string.h>

#if defined(__aarch64__) && !defined(__x86_64__)
static const char qfli_compiled_abi[] = "arm64-v8a";
#elif defined(__x86_64__) && !defined(__aarch64__)
static const char qfli_compiled_abi[] = "x86_64";
#else
#error "The request envelope requires an unambiguous arm64-v8a or x86_64 target"
#endif

static int text_is(const qfli_json_token *token, const char *text, size_t length)
{
    return token != NULL && token->kind == QFLI_JSON_STRING &&
           token->text != NULL && token->length == length &&
           memcmp(token->text, text, length) == 0;
}

#define KEY_IS(token, literal) text_is((token), (literal), sizeof(literal) - 1u)

static int semantic_key(const qfli_json_token *key)
{
    return KEY_IS(key, "action") || KEY_IS(key, "language") ||
           KEY_IS(key, "projectRoot") || KEY_IS(key, "entry") ||
           KEY_IS(key, "outputDir") || KEY_IS(key, "assetsRoot") ||
           KEY_IS(key, "timeoutMs") || KEY_IS(key, "stdinPresent") ||
           KEY_IS(key, "argv") || KEY_IS(key, "options");
}

/* Only qfli_json constructs doc. Still keep each walk bounded to direct pairs
 * so a nested subtree cannot supply a correlation field. */
static int object_pair(const qfli_json_doc *doc, size_t parent, size_t index,
                       size_t end, const qfli_json_token **key,
                       const qfli_json_token **value)
{
    if (index >= end || end - index < 2u) return 0;
    *key = qfli_json_token_at(doc, index);
    *value = qfli_json_token_at(doc, index + 1u);
    return *key != NULL && *value != NULL &&
           (*key)->kind == QFLI_JSON_STRING && (*key)->parent == parent &&
           (*key)->end == index + 1u && (*value)->parent == parent &&
           (*value)->end > index + 1u && (*value)->end <= end;
}

static int lower_hex(const qfli_json_token *token, size_t length)
{
    if (token == NULL || token->kind != QFLI_JSON_STRING ||
        token->text == NULL || token->length != length) return 0;
    for (size_t i = 0; i < length; ++i) {
        unsigned char c = token->text[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return 0;
    }
    return 1;
}

static int ascii_letter(unsigned char c)
{
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

static int package_name(const qfli_json_token *token)
{
    int need_letter = 1;
    int has_dot = 0;
    if (token == NULL || token->kind != QFLI_JSON_STRING ||
        token->text == NULL || token->length < 3u || token->length > 223u)
        return 0;
    for (size_t i = 0; i < token->length; ++i) {
        unsigned char c = token->text[i];
        if (need_letter) {
            if (!ascii_letter(c)) return 0;
            need_letter = 0;
        } else if (c == '.') {
            need_letter = 1;
            has_dot = 1;
        } else if (!ascii_letter(c) && !(c >= '0' && c <= '9') && c != '_') {
            return 0;
        }
    }
    return has_dot && !need_letter;
}

static int version_code(const qfli_json_token *token)
{
    static const char maximum[] = "9223372036854775807";
    if (token == NULL || token->kind != QFLI_JSON_STRING ||
        token->text == NULL || token->length == 0u || token->length > 19u ||
        token->text[0] < '1' || token->text[0] > '9') return 0;
    for (size_t i = 1; i < token->length; ++i) {
        if (token->text[i] < '0' || token->text[i] > '9') return 0;
    }
    return token->length < 19u || memcmp(token->text, maximum, 19u) <= 0;
}

static int lease_check(const qfli_json_doc *doc, size_t lease_index,
                       qfli_request_envelope *result)
{
    const qfli_json_token *lease = qfli_json_token_at(doc, lease_index);
    size_t index = lease_index + 1u;
    if (lease == NULL || lease->kind != QFLI_JSON_OBJECT ||
        lease->end > qfli_json_token_count(doc) || lease->end < index) return 0;
    while (index < lease->end) {
        const qfli_json_token *key;
        const qfli_json_token *value;
        if (!object_pair(doc, lease_index, index, lease->end, &key, &value))
            return 0;
        if (KEY_IS(key, "packageName")) result->package_name = value;
        else if (KEY_IS(key, "longVersionCode")) result->long_version_code = value;
        else if (KEY_IS(key, "abi")) result->abi = value;
        else if (KEY_IS(key, "manifestSha256")) result->manifest_sha256 = value;
        else return 0;
        index = value->end;
    }
    return package_name(result->package_name) &&
           version_code(result->long_version_code) &&
           text_is(result->abi, qfli_compiled_abi, sizeof(qfli_compiled_abi) - 1u) &&
           lower_hex(result->manifest_sha256, 64u);
}

qfli_request_envelope_result qfli_request_envelope_check(
    const qfli_json_doc *doc, qfli_request_envelope *out)
{
    const qfli_json_token *root;
    qfli_request_envelope result = {0};
    size_t lease_index = SIZE_MAX;
    size_t index = 1u;
    if (out == NULL) return QFLI_REQUEST_ENVELOPE_PRE_REJECT;
    *out = result;
    root = qfli_json_token_at(doc, 0u);
    if (root == NULL || root->kind != QFLI_JSON_OBJECT ||
        root->parent != SIZE_MAX || root->end != qfli_json_token_count(doc))
        return QFLI_REQUEST_ENVELOPE_PRE_REJECT;
    while (index < root->end) {
        const qfli_json_token *key;
        const qfli_json_token *value;
        if (!object_pair(doc, 0u, index, root->end, &key, &value))
            return QFLI_REQUEST_ENVELOPE_PRE_REJECT;
        if (KEY_IS(key, "protocol")) result.protocol = value;
        else if (KEY_IS(key, "sessionId")) result.session_id = value;
        else if (KEY_IS(key, "lease")) lease_index = index + 1u;
        else if (!semantic_key(key)) return QFLI_REQUEST_ENVELOPE_PRE_REJECT;
        index = value->end;
    }
    if (!KEY_IS(result.protocol, "qfli-toolchain/1") ||
        !lower_hex(result.session_id, 32u) || lease_index == SIZE_MAX ||
        !lease_check(doc, lease_index, &result))
        return QFLI_REQUEST_ENVELOPE_PRE_REJECT;
    *out = result;
    return QFLI_REQUEST_ENVELOPE_OK;
}
