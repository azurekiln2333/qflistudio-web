#include "qfli_request_views.h"

#include <string.h>

static int key_is(const qfli_json_token *key, const char *text, size_t length)
{
    return key != NULL && key->kind == QFLI_JSON_STRING &&
           key->text != NULL && key->length == length &&
           memcmp(key->text, text, length) == 0;
}

#define KEY_IS(key, literal) key_is((key), (literal), sizeof(literal) - 1u)

/* Only qfli_json constructs doc. Each walk still bounds every pair to a direct
 * child of the decoded root so a nested subtree cannot supply a root field. */
static int root_pair(const qfli_json_doc *doc, size_t index, size_t end,
                     const qfli_json_token **key,
                     const qfli_json_token **value)
{
    if (index >= end || end - index < 2u) return 0;
    *key = qfli_json_token_at(doc, index);
    *value = qfli_json_token_at(doc, index + 1u);
    return *key != NULL && *value != NULL &&
           (*key)->kind == QFLI_JSON_STRING && (*key)->parent == 0u &&
           (*key)->end == index + 1u && (*value)->parent == 0u &&
           (*value)->end > index + 1u && (*value)->end <= end;
}

static int required_string(const qfli_json_token *token)
{
    return token != NULL && token->kind == QFLI_JSON_STRING &&
           token->text != NULL;
}

qfli_request_views_result qfli_request_views_check(
    const qfli_json_doc *doc, qfli_request_views *out)
{
    qfli_request_views result = {0};
    const qfli_json_token *root;
    const qfli_json_token *options_key = NULL;
    size_t index = 1u;
    if (out == NULL) return QFLI_REQUEST_VIEWS_BAD_REQUEST;
    *out = result;
    root = qfli_json_token_at(doc, 0u);
    if (root == NULL || root->kind != QFLI_JSON_OBJECT ||
        root->parent != SIZE_MAX || root->end != qfli_json_token_count(doc))
        return QFLI_REQUEST_VIEWS_BAD_REQUEST;
    while (index < root->end) {
        const qfli_json_token *key;
        const qfli_json_token *value;
        /* Walk direct root pairs, skipping every unselected value subtree. */
        if (!root_pair(doc, index, root->end, &key, &value))
            return QFLI_REQUEST_VIEWS_BAD_REQUEST;
        if (KEY_IS(key, "action")) result.action = value;
        else if (KEY_IS(key, "language")) result.language = value;
        else if (KEY_IS(key, "projectRoot")) result.project_root = value;
        else if (KEY_IS(key, "entry")) result.entry = value;
        else if (KEY_IS(key, "outputDir")) result.output_dir = value;
        else if (KEY_IS(key, "assetsRoot")) result.assets_root = value;
        else if (KEY_IS(key, "options")) {
            options_key = key;
            result.options = value;
        }
        index = value->end;
    }
    if (!required_string(result.action) || !required_string(result.language) ||
        !required_string(result.project_root) || !required_string(result.entry) ||
        !required_string(result.output_dir) ||
        !required_string(result.assets_root) ||
        (options_key != NULL && result.options->kind != QFLI_JSON_OBJECT))
        return QFLI_REQUEST_VIEWS_BAD_REQUEST;
    *out = result;
    return QFLI_REQUEST_VIEWS_OK;
}
