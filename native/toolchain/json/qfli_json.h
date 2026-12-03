#ifndef QFLI_JSON_H
#define QFLI_JSON_H

#include <stddef.h>
#include <stdint.h>

#define QFLI_JSON_MAX_INPUT 65536u

typedef enum {
    QFLI_JSON_OK = 0,
    QFLI_JSON_INVALID,
    QFLI_JSON_TOO_LARGE,
    QFLI_JSON_NO_MEMORY
} qfli_json_result;

typedef enum {
    QFLI_JSON_OBJECT,
    QFLI_JSON_ARRAY,
    QFLI_JSON_STRING,
    QFLI_JSON_NUMBER,
    QFLI_JSON_TRUE,
    QFLI_JSON_FALSE,
    QFLI_JSON_NULL
} qfli_json_kind;

typedef struct {
    qfli_json_kind kind;
    size_t parent;       /* SIZE_MAX for the root. */
    size_t end;          /* Exclusive subtree-end token index. */
    const unsigned char *text; /* Decoded STRING or exact NUMBER lexeme. */
    size_t length;       /* Byte length, including embedded decoded NUL. */
} qfli_json_token;

typedef struct qfli_json_doc qfli_json_doc;

#ifdef __cplusplus
extern "C" {
#endif

/* The returned document owns its tokens/text independently of input storage.
 * Every failure leaves *out == NULL. Object children alternate key tokens and
 * value subtrees. All token/text pointers live until qfli_json_free(doc). */
qfli_json_result qfli_json_parse(const unsigned char *raw, size_t length,
                                 qfli_json_doc **out);
void qfli_json_free(qfli_json_doc *doc); /* NULL is accepted. */
size_t qfli_json_token_count(const qfli_json_doc *doc); /* NULL returns zero. */
const qfli_json_token *qfli_json_token_at(const qfli_json_doc *doc, size_t index);
/* token_at returns NULL for a null document or an out-of-range index. */

#ifdef __cplusplus
}
#endif

#endif
