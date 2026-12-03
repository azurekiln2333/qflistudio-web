/*
 * qfli_json — strict, iterative, allocation-bounded JSON syntax reader.
 *
 * The parser never recurses on caller input. Container state is kept in an
 * explicit stack, decoded text and number lexemes live in a document-owned
 * pool, and all object keys are collected in input-bounded references and
 * checked by an iterative bottom-up sort. Duplicate keys are compared by
 * decoded bytes.
 */

#include "qfli_json.h"

#include <stdlib.h>
#include <string.h>

#define QFLI_JSON_EMPTY_OFFSET ((size_t)0)

/* Frame states are deliberately explicit so commas and trailing commas cannot
 * be accepted by falling through a generic value parser. */
enum {
    QFLI_JSON_OBJECT_KEY_OR_END = 0,
    QFLI_JSON_OBJECT_KEY_AFTER_COMMA,
    QFLI_JSON_OBJECT_COLON,
    QFLI_JSON_OBJECT_VALUE,
    QFLI_JSON_OBJECT_COMMA_OR_END,
    QFLI_JSON_ARRAY_VALUE_OR_END,
    QFLI_JSON_ARRAY_VALUE_AFTER_COMMA,
    QFLI_JSON_ARRAY_COMMA_OR_END
};

typedef struct {
    qfli_json_kind kind;
    size_t token;
    int state;
} qfli_json_frame;

typedef struct {
    size_t object_token;
    size_t token_index;
} qfli_json_key_ref;

struct qfli_json_doc {
    qfli_json_token *tokens;
    size_t *text_offsets;
    size_t token_count;
    size_t token_capacity;
    unsigned char *pool;
    size_t pool_used;
    size_t pool_capacity;
};

typedef struct {
    const unsigned char *raw;
    size_t raw_length;
    size_t pos;

    qfli_json_doc *doc;

    qfli_json_frame *frames;
    size_t frame_count;
    size_t frame_capacity;

    unsigned char *scratch;
    size_t scratch_capacity;

    qfli_json_key_ref *keys;
    size_t key_count;
    size_t key_capacity;
} qfli_json_parser;

/* ------------------------------------------------------------------ */
/* Capacity and cleanup helpers                                       */
/* ------------------------------------------------------------------ */

/* Return 1 on a valid capacity, 0 when the input bound is exceeded, and -1
 * when the requested allocation cannot be represented. */
static int qfli_json_capacity(size_t current, size_t needed, size_t limit,
                              size_t *out_capacity) {
    size_t next;

    if (needed > limit) {
        return 0;
    }
    next = current != 0 ? current : 16u;
    if (next > limit) {
        next = limit;
    }
    while (next < needed) {
        if (next > limit / 2u) {
            next = limit;
            break;
        }
        next *= 2u;
    }
    if (next < needed) {
        return 0;
    }
    *out_capacity = next;
    return 1;
}

static void qfli_json_doc_contents_free(qfli_json_doc *doc) {
    if (doc == NULL) {
        return;
    }
    free(doc->tokens);
    free(doc->text_offsets);
    free(doc->pool);
    doc->tokens = NULL;
    doc->text_offsets = NULL;
    doc->pool = NULL;
}

static void qfli_json_parser_work_free(qfli_json_parser *parser) {
    free(parser->frames);
    free(parser->scratch);
    free(parser->keys);
    parser->frames = NULL;
    parser->scratch = NULL;
    parser->keys = NULL;
}

static void qfli_json_parser_abort(qfli_json_parser *parser) {
    qfli_json_parser_work_free(parser);
    qfli_json_doc_contents_free(parser->doc);
    free(parser->doc);
    parser->doc = NULL;
}

static int qfli_json_ensure_tokens(qfli_json_parser *parser, size_t needed) {
    size_t capacity;
    qfli_json_token *tokens;
    size_t *text_offsets;
    int status;

    if (needed <= parser->doc->token_capacity) {
        return 1;
    }
    status = qfli_json_capacity(parser->doc->token_capacity, needed,
                                parser->raw_length, &capacity);
    if (status != 1) {
        return status;
    }
    if (capacity > SIZE_MAX / sizeof(*tokens) ||
        capacity > SIZE_MAX / sizeof(*text_offsets)) {
        return -1;
    }
    tokens = (qfli_json_token *)realloc(
        parser->doc->tokens, capacity * sizeof(*tokens));
    if (tokens == NULL) {
        return -1;
    }
    parser->doc->tokens = tokens;
    parser->doc->token_capacity = capacity;

    text_offsets = (size_t *)realloc(parser->doc->text_offsets,
                                     capacity * sizeof(*text_offsets));
    if (text_offsets == NULL) {
        return -1;
    }
    parser->doc->text_offsets = text_offsets;
    return 1;
}

static size_t qfli_json_pool_limit(const qfli_json_parser *parser) {
    return parser->raw_length + 1u;
}

static int qfli_json_ensure_pool(qfli_json_parser *parser, size_t needed) {
    size_t capacity;
    unsigned char *pool;
    int status;

    if (needed <= parser->doc->pool_capacity) {
        return 1;
    }
    status = qfli_json_capacity(parser->doc->pool_capacity, needed,
                                qfli_json_pool_limit(parser), &capacity);
    if (status != 1) {
        return status;
    }
    pool = (unsigned char *)realloc(parser->doc->pool, capacity);
    if (pool == NULL) {
        return -1;
    }
    parser->doc->pool = pool;
    parser->doc->pool_capacity = capacity;
    return 1;
}

static int qfli_json_ensure_frames(qfli_json_parser *parser, size_t needed) {
    size_t capacity;
    qfli_json_frame *frames;
    int status;

    if (needed <= parser->frame_capacity) {
        return 1;
    }
    status = qfli_json_capacity(parser->frame_capacity, needed,
                                parser->raw_length, &capacity);
    if (status != 1) {
        return status;
    }
    if (capacity > SIZE_MAX / sizeof(*frames)) {
        return -1;
    }
    frames = (qfli_json_frame *)realloc(parser->frames,
                                        capacity * sizeof(*frames));
    if (frames == NULL) {
        return -1;
    }
    parser->frames = frames;
    parser->frame_capacity = capacity;
    return 1;
}

static int qfli_json_ensure_scratch(qfli_json_parser *parser, size_t needed) {
    size_t capacity;
    unsigned char *scratch;
    int status;

    if (needed <= parser->scratch_capacity) {
        return 1;
    }
    status = qfli_json_capacity(parser->scratch_capacity, needed,
                                parser->raw_length, &capacity);
    if (status != 1) {
        return status;
    }
    scratch = (unsigned char *)realloc(parser->scratch, capacity);
    if (scratch == NULL) {
        return -1;
    }
    parser->scratch = scratch;
    parser->scratch_capacity = capacity;
    return 1;
}

static int qfli_json_pool_append(qfli_json_parser *parser,
                                 const unsigned char *data, size_t length,
                                 size_t *out_offset) {
    size_t needed;
    int status;

    if (parser->doc->pool_used == 0) {
        status = qfli_json_ensure_pool(parser, 1u);
        if (status != 1) {
            return status;
        }
        parser->doc->pool[0] = 0;
        parser->doc->pool_used = 1u;
    }
    if (length == 0) {
        *out_offset = QFLI_JSON_EMPTY_OFFSET;
        return 1;
    }
    if (parser->doc->pool_used > qfli_json_pool_limit(parser) ||
        length > qfli_json_pool_limit(parser) - parser->doc->pool_used) {
        return 0;
    }
    needed = parser->doc->pool_used + length;
    status = qfli_json_ensure_pool(parser, needed);
    if (status != 1) {
        return status;
    }
    memcpy(parser->doc->pool + parser->doc->pool_used, data, length);
    *out_offset = parser->doc->pool_used;
    parser->doc->pool_used = needed;
    return 1;
}

/* ------------------------------------------------------------------ */
/* Basic input and token helpers                                      */
/* ------------------------------------------------------------------ */

static int qfli_json_at(const qfli_json_parser *parser, size_t index,
                        unsigned char *out_byte) {
    if (index >= parser->raw_length) {
        return 0;
    }
    *out_byte = parser->raw[index];
    return 1;
}

static int qfli_json_is_ws(unsigned char byte) {
    return byte == 0x20u || byte == 0x09u || byte == 0x0Au || byte == 0x0Du;
}

static int qfli_json_is_digit(unsigned char byte) {
    return byte >= (unsigned char)'0' && byte <= (unsigned char)'9';
}

static void qfli_json_skip_ws(qfli_json_parser *parser) {
    while (parser->pos < parser->raw_length &&
           qfli_json_is_ws(parser->raw[parser->pos])) {
        ++parser->pos;
    }
}

static size_t qfli_json_emit(qfli_json_parser *parser, qfli_json_kind kind,
                             size_t parent) {
    size_t index;
    int status;

    if (parser->doc->token_count == SIZE_MAX) {
        return SIZE_MAX;
    }
    index = parser->doc->token_count;
    status = qfli_json_ensure_tokens(parser, index + 1u);
    if (status != 1) {
        return SIZE_MAX;
    }
    parser->doc->tokens[index].kind = kind;
    parser->doc->tokens[index].parent = parent;
    parser->doc->tokens[index].end = index + 1u;
    parser->doc->tokens[index].text = NULL;
    parser->doc->tokens[index].length = 0;
    parser->doc->text_offsets[index] = SIZE_MAX;
    parser->doc->token_count = index + 1u;
    return index;
}

static void qfli_json_set_text(qfli_json_parser *parser, size_t token,
                               size_t offset, size_t length) {
    parser->doc->text_offsets[token] = offset;
    parser->doc->tokens[token].length = length;
}

static int qfli_json_open_frame(qfli_json_parser *parser,
                                qfli_json_kind kind, size_t token) {
    int status = qfli_json_ensure_frames(parser, parser->frame_count + 1u);

    if (status != 1) {
        return status;
    }
    parser->frames[parser->frame_count].kind = kind;
    parser->frames[parser->frame_count].token = token;
    parser->frames[parser->frame_count].state =
        kind == QFLI_JSON_OBJECT ? QFLI_JSON_OBJECT_KEY_OR_END
                                 : QFLI_JSON_ARRAY_VALUE_OR_END;
    parser->frame_count += 1u;
    return 1;
}

/* ------------------------------------------------------------------ */
/* Duplicate-key collection                                             */
/* ------------------------------------------------------------------ */

static int qfli_json_ensure_keys(qfli_json_parser *parser, size_t needed) {
    size_t capacity;
    qfli_json_key_ref *keys;
    int status;

    if (needed <= parser->key_capacity) {
        return 1;
    }
    status = qfli_json_capacity(parser->key_capacity, needed,
                                parser->raw_length, &capacity);
    if (status != 1) {
        return status;
    }
    if (capacity > SIZE_MAX / sizeof(*keys)) {
        return -1;
    }
    keys = (qfli_json_key_ref *)realloc(parser->keys,
                                        capacity * sizeof(*keys));
    if (keys == NULL) {
        return -1;
    }
    parser->keys = keys;
    parser->key_capacity = capacity;
    return 1;
}

static int qfli_json_add_key(qfli_json_parser *parser, size_t object_token,
                             size_t token_index) {
    int status;

    if (parser->key_count == SIZE_MAX) {
        return -1;
    }
    status = qfli_json_ensure_keys(parser, parser->key_count + 1u);
    if (status != 1) {
        return status;
    }
    parser->keys[parser->key_count].object_token = object_token;
    parser->keys[parser->key_count].token_index = token_index;
    parser->key_count += 1u;
    return 1;
}

static int qfli_json_key_compare(const qfli_json_parser *parser,
                                 qfli_json_key_ref left,
                                 qfli_json_key_ref right) {
    const qfli_json_token *left_token =
        &parser->doc->tokens[left.token_index];
    const qfli_json_token *right_token =
        &parser->doc->tokens[right.token_index];
    size_t left_offset = parser->doc->text_offsets[left.token_index];
    size_t right_offset = parser->doc->text_offsets[right.token_index];
    size_t common;
    int comparison;

    if (left.object_token < right.object_token) {
        return -1;
    }
    if (left.object_token > right.object_token) {
        return 1;
    }
    common = left_token->length < right_token->length
                 ? left_token->length : right_token->length;
    comparison = common == 0
                     ? 0
                     : memcmp(parser->doc->pool + left_offset,
                              parser->doc->pool + right_offset, common);
    if (comparison < 0) {
        return -1;
    }
    if (comparison > 0) {
        return 1;
    }
    if (left_token->length < right_token->length) {
        return -1;
    }
    if (left_token->length > right_token->length) {
        return 1;
    }
    return 0;
}

/* Sort key references by object, then by decoded bytes. Bottom-up merge sort
 * is iterative and deterministic. Since the sum of key lengths is bounded by
 * input bytes, byte comparisons add at most O(input * log(input)) work. */
static int qfli_json_sort_keys(qfli_json_parser *parser) {
    qfli_json_key_ref *scratch;
    size_t width;

    if (parser->key_count < 2u) {
        return 1;
    }
    if (parser->key_count > SIZE_MAX / sizeof(*scratch)) {
        return -1;
    }
    scratch = (qfli_json_key_ref *)malloc(parser->key_count * sizeof(*scratch));
    if (scratch == NULL) {
        return -1;
    }
    for (width = 1u; width < parser->key_count;) {
        size_t begin;

        for (begin = 0; begin < parser->key_count;) {
            size_t middle = begin +
                (parser->key_count - begin < width
                     ? parser->key_count - begin : width);
            size_t right_width = parser->key_count - middle < width
                                     ? parser->key_count - middle : width;
            size_t end = middle + right_width;
            size_t left = begin;
            size_t right = middle;
            size_t output = begin;

            while (left < middle && right < end) {
                if (qfli_json_key_compare(parser, parser->keys[left],
                                          parser->keys[right]) <= 0) {
                    scratch[output++] = parser->keys[left++];
                } else {
                    scratch[output++] = parser->keys[right++];
                }
            }
            while (left < middle) {
                scratch[output++] = parser->keys[left++];
            }
            while (right < end) {
                scratch[output++] = parser->keys[right++];
            }
            begin = end;
        }
        memcpy(parser->keys, scratch,
               parser->key_count * sizeof(*parser->keys));
        if (width > parser->key_count / 2u) {
            break;
        }
        width *= 2u;
    }
    free(scratch);
    return 1;
}

static int qfli_json_has_duplicate_keys(qfli_json_parser *parser) {
    size_t index;
    int status = qfli_json_sort_keys(parser);

    if (status != 1) {
        return status;
    }
    for (index = 1u; index < parser->key_count; ++index) {
        if (qfli_json_key_compare(parser, parser->keys[index - 1u],
                                  parser->keys[index]) == 0) {
            return 0;
        }
    }
    return 1;
}

/* ------------------------------------------------------------------ */
/* String decoding and number scanning                                */
/* ------------------------------------------------------------------ */

static int qfli_json_read_hex4(qfli_json_parser *parser, uint32_t *out_code) {
    uint32_t code = 0;
    size_t count;
    unsigned char byte;

    for (count = 0; count < 4u; ++count) {
        if (!qfli_json_at(parser, parser->pos, &byte)) {
            return 0;
        }
        code <<= 4;
        if (byte >= '0' && byte <= '9') {
            code |= (uint32_t)(byte - '0');
        } else if (byte >= 'A' && byte <= 'F') {
            code |= (uint32_t)(byte - 'A') + 10u;
        } else if (byte >= 'a' && byte <= 'f') {
            code |= (uint32_t)(byte - 'a') + 10u;
        } else {
            return 0;
        }
        ++parser->pos;
    }
    *out_code = code;
    return 1;
}

static size_t qfli_json_put_utf8(unsigned char *out, uint32_t code) {
    if (code < 0x80u) {
        out[0] = (unsigned char)code;
        return 1u;
    }
    if (code < 0x800u) {
        out[0] = (unsigned char)(0xC0u | (code >> 6));
        out[1] = (unsigned char)(0x80u | (code & 0x3Fu));
        return 2u;
    }
    if (code < 0x10000u) {
        out[0] = (unsigned char)(0xE0u | (code >> 12));
        out[1] = (unsigned char)(0x80u | ((code >> 6) & 0x3Fu));
        out[2] = (unsigned char)(0x80u | (code & 0x3Fu));
        return 3u;
    }
    out[0] = (unsigned char)(0xF0u | (code >> 18));
    out[1] = (unsigned char)(0x80u | ((code >> 12) & 0x3Fu));
    out[2] = (unsigned char)(0x80u | ((code >> 6) & 0x3Fu));
    out[3] = (unsigned char)(0x80u | (code & 0x3Fu));
    return 4u;
}

static int qfli_json_decode_utf8(qfli_json_parser *parser, size_t *written) {
    size_t pos = parser->pos;
    unsigned char lead;
    uint32_t code;
    size_t need;
    size_t count;
    int status;

    if (!qfli_json_at(parser, pos, &lead)) {
        return 0;
    }
    if (lead < 0x80u) {
        status = qfli_json_ensure_scratch(parser, *written + 1u);
        if (status != 1) {
            return status;
        }
        parser->scratch[*written] = lead;
        *written += 1u;
        parser->pos = pos + 1u;
        return 1;
    }
    if (lead >= 0xC2u && lead <= 0xDFu) {
        need = 1u;
        code = (uint32_t)(lead & 0x1Fu);
    } else if (lead >= 0xE0u && lead <= 0xEFu) {
        need = 2u;
        code = (uint32_t)(lead & 0x0Fu);
    } else if (lead >= 0xF0u && lead <= 0xF4u) {
        need = 3u;
        code = (uint32_t)(lead & 0x07u);
    } else {
        return 0;
    }
    if (parser->raw_length - pos <= need) {
        return 0;
    }
    for (count = 1u; count <= need; ++count) {
        unsigned char next = parser->raw[pos + count];

        if ((next & 0xC0u) != 0x80u) {
            return 0;
        }
        code = (code << 6) | (uint32_t)(next & 0x3Fu);
    }
    if ((need == 1u && code < 0x80u) ||
        (need == 2u && code < 0x800u) ||
        (need == 2u && code >= 0xD800u && code <= 0xDFFFu) ||
        (need == 3u && (code < 0x10000u || code > 0x10FFFFu))) {
        return 0;
    }
    status = qfli_json_ensure_scratch(parser, *written + need + 1u);
    if (status != 1) {
        return status;
    }
    memcpy(parser->scratch + *written, parser->raw + pos, need + 1u);
    *written += need + 1u;
    parser->pos = pos + need + 1u;
    return 1;
}

/* Decode one JSON string. The returned bytes are valid only until the next
 * string scan, so callers append them to the document before scanning again. */
static int qfli_json_scan_string(qfli_json_parser *parser,
                                 const unsigned char **out_text,
                                 size_t *out_length) {
    size_t written = 0;
    unsigned char byte;
    int status;

    if (!qfli_json_at(parser, parser->pos, &byte) || byte != '"') {
        return 0;
    }
    ++parser->pos;
    for (;;) {
        if (!qfli_json_at(parser, parser->pos, &byte)) {
            return 0;
        }
        if (byte == '"') {
            ++parser->pos;
            *out_text = parser->scratch;
            *out_length = written;
            return 1;
        }
        if (byte < 0x20u) {
            return 0;
        }
        if (byte != '\\') {
            status = qfli_json_decode_utf8(parser, &written);
            if (status != 1) {
                return status;
            }
            continue;
        }

        ++parser->pos;
        if (!qfli_json_at(parser, parser->pos, &byte)) {
            return 0;
        }
        ++parser->pos;
        if (byte == 'u') {
            uint32_t code;
            size_t produced_code;

            if (!qfli_json_read_hex4(parser, &code)) {
                return 0;
            }
            if (code >= 0xD800u && code <= 0xDBFFu) {
                uint32_t low;

                if (!qfli_json_at(parser, parser->pos, &byte) ||
                    byte != '\\') {
                    return 0;
                }
                ++parser->pos;
                if (!qfli_json_at(parser, parser->pos, &byte) || byte != 'u') {
                    return 0;
                }
                ++parser->pos;
                if (!qfli_json_read_hex4(parser, &low) ||
                    low < 0xDC00u || low > 0xDFFFu) {
                    return 0;
                }
                code = 0x10000u + ((code - 0xD800u) << 10) +
                       (low - 0xDC00u);
            } else if (code >= 0xDC00u && code <= 0xDFFFu) {
                return 0;
            }
            status = qfli_json_ensure_scratch(parser, written + 4u);
            if (status != 1) {
                return status;
            }
            produced_code = qfli_json_put_utf8(parser->scratch + written, code);
            written += produced_code;
            continue;
        }

        status = qfli_json_ensure_scratch(parser, written + 1u);
        if (status != 1) {
            return status;
        }
        switch (byte) {
        case '"': parser->scratch[written] = '"'; break;
        case '\\': parser->scratch[written] = '\\'; break;
        case '/': parser->scratch[written] = '/'; break;
        case 'b': parser->scratch[written] = 0x08u; break;
        case 'f': parser->scratch[written] = 0x0Cu; break;
        case 'n': parser->scratch[written] = 0x0Au; break;
        case 'r': parser->scratch[written] = 0x0Du; break;
        case 't': parser->scratch[written] = 0x09u; break;
        default: return 0;
        }
        written += 1u;
    }
}

static int qfli_json_scan_number(qfli_json_parser *parser, size_t *out_start,
                                 size_t *out_length) {
    size_t start = parser->pos;
    size_t pos = start;
    unsigned char byte;

    if (!qfli_json_at(parser, pos, &byte)) {
        return 0;
    }
    if (byte == '-') {
        ++pos;
        if (!qfli_json_at(parser, pos, &byte)) {
            return 0;
        }
    }
    if (byte == '0') {
        ++pos;
    } else if (byte >= '1' && byte <= '9') {
        do {
            ++pos;
        } while (qfli_json_at(parser, pos, &byte) && qfli_json_is_digit(byte));
    } else {
        return 0;
    }
    if (qfli_json_at(parser, pos, &byte) && byte == '.') {
        ++pos;
        if (!qfli_json_at(parser, pos, &byte) || !qfli_json_is_digit(byte)) {
            return 0;
        }
        do {
            ++pos;
        } while (qfli_json_at(parser, pos, &byte) && qfli_json_is_digit(byte));
    }
    if (qfli_json_at(parser, pos, &byte) && (byte == 'e' || byte == 'E')) {
        ++pos;
        if (!qfli_json_at(parser, pos, &byte)) {
            return 0;
        }
        if (byte == '+' || byte == '-') {
            ++pos;
        }
        if (!qfli_json_at(parser, pos, &byte) || !qfli_json_is_digit(byte)) {
            return 0;
        }
        do {
            ++pos;
        } while (qfli_json_at(parser, pos, &byte) && qfli_json_is_digit(byte));
    }
    parser->pos = pos;
    *out_start = start;
    *out_length = pos - start;
    return 1;
}

/* ------------------------------------------------------------------ */
/* Grammar                                                             */
/* ------------------------------------------------------------------ */

static int qfli_json_parse_value(qfli_json_parser *parser, size_t parent,
                                 size_t *out_index);

static int qfli_json_parse_key(qfli_json_parser *parser, size_t object_token) {
    const unsigned char *text;
    size_t length;
    size_t offset;
    size_t key_token;
    int status;

    status = qfli_json_scan_string(parser, &text, &length);
    if (status != 1) {
        return status;
    }
    status = qfli_json_pool_append(parser, text, length, &offset);
    if (status != 1) {
        return status;
    }
    key_token = qfli_json_emit(parser, QFLI_JSON_STRING, object_token);
    if (key_token == SIZE_MAX) {
        return -1;
    }
    qfli_json_set_text(parser, key_token, offset, length);
    return qfli_json_add_key(parser, object_token, key_token);
}

static int qfli_json_parse_literal(qfli_json_parser *parser,
                                   qfli_json_kind kind,
                                   const char *literal, size_t length,
                                   size_t parent, size_t *out_index) {
    size_t index;

    if (parser->raw_length - parser->pos < length ||
        memcmp(parser->raw + parser->pos, literal, length) != 0) {
        return 0;
    }
    parser->pos += length;
    index = qfli_json_emit(parser, kind, parent);
    if (index == SIZE_MAX) {
        return -1;
    }
    *out_index = index;
    return 1;
}

static int qfli_json_parse_value(qfli_json_parser *parser, size_t parent,
                                 size_t *out_index) {
    unsigned char byte;
    size_t index;
    int status;

    qfli_json_skip_ws(parser);
    if (!qfli_json_at(parser, parser->pos, &byte)) {
        return 0;
    }
    if (byte == '{' || byte == '[') {
        qfli_json_kind kind = byte == '{' ? QFLI_JSON_OBJECT : QFLI_JSON_ARRAY;

        ++parser->pos;
        index = qfli_json_emit(parser, kind, parent);
        if (index == SIZE_MAX) {
            return -1;
        }
        status = qfli_json_open_frame(parser, kind, index);
        if (status != 1) {
            return status;
        }
        *out_index = index;
        return 1;
    }
    if (byte == '"') {
        const unsigned char *text;
        size_t length;
        size_t offset;

        status = qfli_json_scan_string(parser, &text, &length);
        if (status != 1) {
            return status;
        }
        status = qfli_json_pool_append(parser, text, length, &offset);
        if (status != 1) {
            return status;
        }
        index = qfli_json_emit(parser, QFLI_JSON_STRING, parent);
        if (index == SIZE_MAX) {
            return -1;
        }
        qfli_json_set_text(parser, index, offset, length);
        *out_index = index;
        return 1;
    }
    if (byte == 't') {
        return qfli_json_parse_literal(parser, QFLI_JSON_TRUE, "true", 4u,
                                       parent, out_index);
    }
    if (byte == 'f') {
        return qfli_json_parse_literal(parser, QFLI_JSON_FALSE, "false", 5u,
                                       parent, out_index);
    }
    if (byte == 'n') {
        return qfli_json_parse_literal(parser, QFLI_JSON_NULL, "null", 4u,
                                       parent, out_index);
    }
    if (byte == '-' || qfli_json_is_digit(byte)) {
        size_t start;
        size_t length;
        size_t offset;

        if (!qfli_json_scan_number(parser, &start, &length)) {
            return 0;
        }
        status = qfli_json_pool_append(parser, parser->raw + start, length,
                                       &offset);
        if (status != 1) {
            return status;
        }
        index = qfli_json_emit(parser, QFLI_JSON_NUMBER, parent);
        if (index == SIZE_MAX) {
            return -1;
        }
        qfli_json_set_text(parser, index, offset, length);
        *out_index = index;
        return 1;
    }
    return 0;
}

static int qfli_json_close_frame(qfli_json_parser *parser) {
    size_t top;
    size_t token;

    if (parser->frame_count == 0) {
        return 0;
    }
    top = parser->frame_count - 1u;
    token = parser->frames[top].token;
    parser->doc->tokens[token].end = parser->doc->token_count;
    parser->frame_count = top;
    return 1;
}

static int qfli_json_run_grammar(qfli_json_parser *parser) {
    size_t root;
    int status;

    status = qfli_json_parse_value(parser, SIZE_MAX, &root);
    (void)root;
    if (status != 1) {
        return status;
    }
    while (parser->frame_count != 0) {
        qfli_json_frame *frame = &parser->frames[parser->frame_count - 1u];
        unsigned char byte;

        qfli_json_skip_ws(parser);
        if (!qfli_json_at(parser, parser->pos, &byte)) {
            return 0;
        }
        switch (frame->state) {
        case QFLI_JSON_OBJECT_KEY_OR_END:
            if (byte == '}') {
                ++parser->pos;
                qfli_json_close_frame(parser);
            } else {
                if (byte != '"') {
                    return 0;
                }
                status = qfli_json_parse_key(parser, frame->token);
                if (status != 1) {
                    return status;
                }
                frame->state = QFLI_JSON_OBJECT_COLON;
            }
            break;
        case QFLI_JSON_OBJECT_KEY_AFTER_COMMA:
            if (byte != '"') {
                return 0;
            }
            status = qfli_json_parse_key(parser, frame->token);
            if (status != 1) {
                return status;
            }
            frame->state = QFLI_JSON_OBJECT_COLON;
            break;
        case QFLI_JSON_OBJECT_COLON:
            if (byte != ':') {
                return 0;
            }
            ++parser->pos;
            frame->state = QFLI_JSON_OBJECT_VALUE;
            break;
        case QFLI_JSON_OBJECT_VALUE: {
            size_t value;
            size_t parent_index = parser->frame_count - 1u;

            status = qfli_json_parse_value(parser, frame->token, &value);
            if (status != 1) {
                return status;
            }
            /* parse_value may grow/reallocate the frame array. */
            parser->frames[parent_index].state = QFLI_JSON_OBJECT_COMMA_OR_END;
            break;
        }
        case QFLI_JSON_OBJECT_COMMA_OR_END:
            if (byte == ',') {
                ++parser->pos;
                frame->state = QFLI_JSON_OBJECT_KEY_AFTER_COMMA;
            } else if (byte == '}') {
                ++parser->pos;
                qfli_json_close_frame(parser);
            } else {
                return 0;
            }
            break;
        case QFLI_JSON_ARRAY_VALUE_OR_END: {
            size_t value;
            size_t parent_index = parser->frame_count - 1u;

            if (byte == ']') {
                ++parser->pos;
                qfli_json_close_frame(parser);
                break;
            }
            status = qfli_json_parse_value(parser, frame->token, &value);
            if (status != 1) {
                return status;
            }
            parser->frames[parent_index].state = QFLI_JSON_ARRAY_COMMA_OR_END;
            break;
        }
        case QFLI_JSON_ARRAY_VALUE_AFTER_COMMA: {
            size_t value;
            size_t parent_index = parser->frame_count - 1u;

            if (byte == ']') {
                return 0;
            }
            status = qfli_json_parse_value(parser, frame->token, &value);
            if (status != 1) {
                return status;
            }
            parser->frames[parent_index].state = QFLI_JSON_ARRAY_COMMA_OR_END;
            break;
        }
        case QFLI_JSON_ARRAY_COMMA_OR_END:
            if (byte == ',') {
                ++parser->pos;
                frame->state = QFLI_JSON_ARRAY_VALUE_AFTER_COMMA;
            } else if (byte == ']') {
                ++parser->pos;
                qfli_json_close_frame(parser);
            } else {
                return 0;
            }
            break;
        default:
            return 0;
        }
    }
    qfli_json_skip_ws(parser);
    return parser->pos == parser->raw_length ? 1 : 0;
}

static void qfli_json_resolve_text(qfli_json_doc *doc) {
    size_t index;

    for (index = 0; index < doc->token_count; ++index) {
        qfli_json_token *token = &doc->tokens[index];

        if (token->kind == QFLI_JSON_STRING ||
            token->kind == QFLI_JSON_NUMBER) {
            token->text = doc->text_offsets[index] == SIZE_MAX
                              ? doc->pool + doc->pool_used
                              : doc->pool + doc->text_offsets[index];
        }
    }
}

/* ------------------------------------------------------------------ */
/* Public API                                                          */
/* ------------------------------------------------------------------ */

qfli_json_result qfli_json_parse(const unsigned char *raw, size_t raw_length,
                                 qfli_json_doc **out_doc) {
    qfli_json_parser parser;
    qfli_json_doc *doc;
    int status;

    if (out_doc == NULL) {
        return QFLI_JSON_INVALID;
    }
    *out_doc = NULL;
    if (raw == NULL || raw_length == 0) {
        return QFLI_JSON_INVALID;
    }
    if (raw_length > (size_t)QFLI_JSON_MAX_INPUT) {
        return QFLI_JSON_TOO_LARGE;
    }

    doc = (qfli_json_doc *)calloc(1, sizeof(*doc));
    if (doc == NULL) {
        return QFLI_JSON_NO_MEMORY;
    }
    memset(&parser, 0, sizeof(parser));
    parser.raw = raw;
    parser.raw_length = raw_length;
    parser.doc = doc;

    status = qfli_json_run_grammar(&parser);
    if (status == 1) {
        status = qfli_json_has_duplicate_keys(&parser);
    }
    if (status != 1) {
        qfli_json_parser_abort(&parser);
        return status < 0 ? QFLI_JSON_NO_MEMORY : QFLI_JSON_INVALID;
    }
    qfli_json_resolve_text(doc);
    qfli_json_parser_work_free(&parser);
    *out_doc = doc;
    return QFLI_JSON_OK;
}

void qfli_json_free(qfli_json_doc *doc) {
    if (doc == NULL) {
        return;
    }
    qfli_json_doc_contents_free(doc);
    free(doc);
}

size_t qfli_json_token_count(const qfli_json_doc *doc) {
    return doc == NULL ? 0u : doc->token_count;
}

const qfli_json_token *qfli_json_token_at(const qfli_json_doc *doc,
                                          size_t index) {
    if (doc == NULL || index >= doc->token_count) {
        return NULL;
    }
    return &doc->tokens[index];
}
