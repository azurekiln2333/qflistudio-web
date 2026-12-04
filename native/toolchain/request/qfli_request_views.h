#ifndef QFLI_REQUEST_VIEWS_H
#define QFLI_REQUEST_VIEWS_H

#include "../json/qfli_json.h"

typedef enum {
    QFLI_REQUEST_VIEWS_OK = 0,
    QFLI_REQUEST_VIEWS_BAD_REQUEST
} qfli_request_views_result;

typedef struct {
    const qfli_json_token *action;
    const qfli_json_token *language;
    const qfli_json_token *project_root;
    const qfli_json_token *entry;
    const qfli_json_token *output_dir;
    const qfli_json_token *assets_root;
    const qfli_json_token *options;
} qfli_request_views;

#ifdef __cplusplus
extern "C" {
#endif

/* Check only the presence and types of the request field views in a strict
 * parser document whose root is an OBJECT. Direct root key/value pairs are
 * walked with parent/end bounds and full decoded key bytes. action, language,
 * projectRoot, entry, outputDir and assetsRoot are required STRINGs. options
 * is optional: absent yields NULL, present must be an OBJECT. Content stays
 * opaque; empty, NUL-bearing, control, Unicode and unknown selector spellings
 * pass, as does arbitrary valid object content, leaving every later semantic
 * rule to its own gate. The caller must validate the envelope and emit
 * accepted first. No allocation, IO, document mutation, document release,
 * event or diagnostic occurs. NULL arguments reject. Every failure clears all
 * seven supplied pointers. Success borrows the actual tokens and their text;
 * they remain valid only until doc is freed. timeoutMs, stdinPresent and argv
 * stay owned by the values helper. Helper success is not admission. */
qfli_request_views_result qfli_request_views_check(
    const qfli_json_doc *doc, qfli_request_views *out);

#ifdef __cplusplus
}
#endif

#endif
