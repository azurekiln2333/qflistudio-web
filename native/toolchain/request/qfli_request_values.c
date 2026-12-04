#include "qfli_request_values.h"

#include <string.h>

#define QFLI_REQUEST_VALUES_MIN_TIMEOUT 1000u
#define QFLI_REQUEST_VALUES_MAX_TIMEOUT 120000u
#define QFLI_REQUEST_VALUES_MAX_ARG_BYTES 4096u
#define QFLI_REQUEST_VALUES_MAX_ARGV_BYTES 16384u

static int key_is(const qfli_json_token *key, const char *text, size_t length)
{
    return key != NULL && key->kind == QFLI_JSON_STRING &&
           key->text != NULL && key->length == length &&
           memcmp(key->text, text, length) == 0;
}

#define KEY_IS(key, literal) key_is((key), (literal), sizeof(literal) - 1u)

static int timeout_check(const qfli_json_token *token, uint32_t *timeout_ms)
{
    uint32_t value = 0u;
    if (token == NULL || token->kind != QFLI_JSON_NUMBER ||
        token->text == NULL || token->length == 0u) return 0;
    for (size_t i = 0u; i < token->length; ++i) {
        unsigned char c = token->text[i];
        uint32_t digit;
        if (c < '0' || c > '9') return 0;
        digit = (uint32_t)(c - '0');
        if (value > (QFLI_REQUEST_VALUES_MAX_TIMEOUT - digit) / 10u) return 0;
        value = value * 10u + digit;
    }
    if (value < QFLI_REQUEST_VALUES_MIN_TIMEOUT) return 0;
    *timeout_ms = value;
    return 1;
}

static int argv_check(const qfli_json_doc *doc, size_t array_index,
                      qfli_request_values *result)
{
    const qfli_json_token *array = qfli_json_token_at(doc, array_index);
    size_t index;
    if (array == NULL || array->kind != QFLI_JSON_ARRAY) return 0;
    index = array_index + 1u;
    while (index < array->end) {
        const qfli_json_token *argument = qfli_json_token_at(doc, index);
        if (result->argc >= QFLI_REQUEST_VALUES_MAX_ARGS ||
            argument == NULL || argument->kind != QFLI_JSON_STRING ||
            argument->parent != array_index || argument->end != index + 1u ||
            argument->text == NULL ||
            argument->length > QFLI_REQUEST_VALUES_MAX_ARG_BYTES ||
            argument->length >
                QFLI_REQUEST_VALUES_MAX_ARGV_BYTES - result->argv_bytes ||
            memchr(argument->text, '\0', argument->length) != NULL) return 0;
        result->argv[result->argc] = argument;
        ++result->argc;
        result->argv_bytes += argument->length;
        index = argument->end;
    }
    return 1;
}

qfli_request_values_result qfli_request_values_check(
    const qfli_json_doc *doc, qfli_request_values *out)
{
    qfli_request_values result = {0};
    const qfli_json_token *root;
    const qfli_json_token *timeout = NULL;
    const qfli_json_token *stdin_present = NULL;
    size_t argv_index = SIZE_MAX;
    size_t index = 1u;
    if (out == NULL) return QFLI_REQUEST_VALUES_BAD_REQUEST;
    *out = result;
    root = qfli_json_token_at(doc, 0u);
    if (root == NULL || root->kind != QFLI_JSON_OBJECT ||
        root->parent != SIZE_MAX || root->end != qfli_json_token_count(doc))
        return QFLI_REQUEST_VALUES_BAD_REQUEST;
    while (index < root->end) {
        const qfli_json_token *key;
        const qfli_json_token *value;
        if (root->end - index < 2u) return QFLI_REQUEST_VALUES_BAD_REQUEST;
        key = qfli_json_token_at(doc, index);
        value = qfli_json_token_at(doc, index + 1u);
        /* Walk direct root pairs, skipping every unselected value subtree. */
        if (key == NULL || value == NULL || key->kind != QFLI_JSON_STRING ||
            key->parent != 0u || key->end != index + 1u || value->parent != 0u ||
            value->end <= index + 1u || value->end > root->end)
            return QFLI_REQUEST_VALUES_BAD_REQUEST;
        if (KEY_IS(key, "timeoutMs")) timeout = value;
        else if (KEY_IS(key, "stdinPresent")) stdin_present = value;
        else if (KEY_IS(key, "argv")) argv_index = index + 1u;
        index = value->end;
    }
    if (!timeout_check(timeout, &result.timeout_ms) || stdin_present == NULL ||
        (stdin_present->kind != QFLI_JSON_TRUE &&
         stdin_present->kind != QFLI_JSON_FALSE) ||
        argv_index == SIZE_MAX || !argv_check(doc, argv_index, &result))
        return QFLI_REQUEST_VALUES_BAD_REQUEST;
    result.stdin_present = stdin_present->kind == QFLI_JSON_TRUE;
    *out = result;
    return QFLI_REQUEST_VALUES_OK;
}
