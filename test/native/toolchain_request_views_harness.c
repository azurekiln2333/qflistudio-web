/* Test-only field-view harness. It is not a request driver or event writer. */
#define _POSIX_C_SOURCE 200809L

#include "../../native/toolchain/request/qfli_request_envelope.h"
#include "../../native/toolchain/request/qfli_request_views.h"

#if defined(__ANDROID__)

/* Root compiles and links this branch with actual NDK API24 objects. CI never
 * executes it. No reader, Linux runtime, linker-wrap allocator, API28
 * aligned_alloc or host sanitizer reference is compiled here. The target
 * identity comes only from actual compiler builtins. */
#if defined(__aarch64__) && !defined(__x86_64__)
#define VIEWS_PROBE_ABI "arm64-v8a"
#elif defined(__x86_64__) && !defined(__aarch64__)
#define VIEWS_PROBE_ABI "x86_64"
#else
#error "Use an actual Android arm64-v8a or x86_64 compiler target"
#endif

static const unsigned char probe_request[] =
    "{\"protocol\":\"qfli-toolchain/1\","
    "\"sessionId\":\"0123456789abcdef0123456789abcdef\","
    "\"lease\":{\"packageName\":\"a.b\",\"longVersionCode\":\"1\","
    "\"abi\":\"" VIEWS_PROBE_ABI "\",\"manifestSha256\":\""
    "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\"},"
    "\"action\":\"\",\"language\":\"a\\u0000b\",\"projectRoot\":\"/\","
    "\"entry\":\"index.html\",\"outputDir\":\"out\","
    "\"assetsRoot\":\"assets\",\"options\":{\"unknown\":[null,{},\"\"]}}";

int main(void)
{
    qfli_json_doc *doc = NULL;
    qfli_request_envelope envelope = {0};
    qfli_request_views views = {0};
    int correct = 0;
    if (qfli_json_parse(probe_request, sizeof(probe_request) - 1u, &doc) != QFLI_JSON_OK)
        return 1;
    if (qfli_request_envelope_check(doc, &envelope) == QFLI_REQUEST_ENVELOPE_OK &&
        qfli_request_views_check(doc, &views) == QFLI_REQUEST_VIEWS_OK) {
        correct = envelope.abi != NULL && views.action != NULL &&
                  views.language != NULL && views.project_root != NULL &&
                  views.entry != NULL && views.output_dir != NULL &&
                  views.assets_root != NULL && views.options != NULL &&
                  views.action->kind == QFLI_JSON_STRING &&
                  views.action->length == 0u &&
                  views.language->length == 3u &&
                  views.project_root->length == 1u &&
                  views.entry->length == 10u &&
                  views.options->kind == QFLI_JSON_OBJECT;
    }
    qfli_json_free(doc);
    return correct ? 0 : 2;
}

#elif defined(__linux__) && defined(__x86_64__) && !defined(__aarch64__)

#include "../../native/toolchain/files/qfli_request_files.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define FRAME_BEGIN "QFLI_VIEWS_TEST/1\n"
#define FRAME_END "\nEND_QFLI_VIEWS_TEST/1\n"
#define VIEW_COUNT 7u
#define SESSION "0123456789abcdef0123456789abcdef"
#define CORRELATION "\"protocol\":\"qfli-toolchain/1\",\"sessionId\":\"" SESSION "\"," \
                    "\"lease\":{\"packageName\":\"a.b\",\"longVersionCode\":\"1\"," \
                    "\"abi\":\"x86_64\",\"manifestSha256\":\"" SESSION SESSION "\"},"
/* Every field of the frozen request shape is present in the baseline. */
static const unsigned char valid_a[] =
    "{" CORRELATION "\"action\":\"preview\",\"language\":\"en-US\","
    "\"projectRoot\":\"/srv/app\",\"entry\":\"index.html\","
    "\"outputDir\":\"/srv/app/out\",\"assetsRoot\":\"assets\","
    "\"timeoutMs\":1000,\"stdinPresent\":false,\"argv\":[],"
    "\"options\":{\"target\":\"web\",\"nested\":{\"key\":[1,2.5,null,true]}}}";
static const unsigned char valid_b[] =
    "{" CORRELATION "\"options\":{},\"assetsRoot\":\"a\\u0000b/c\","
    "\"outputDir\":\"\\u4e2d\\ud83d\\ude00\",\"entry\":\"\","
    "\"projectRoot\":\"/\",\"language\":\"\\u00e9\",\"action\":\"unverified\"}";
static const unsigned char bad_views[] =
    "{" CORRELATION "\"action\":\"preview\",\"language\":\"en-US\","
    "\"projectRoot\":null,\"entry\":\"index.html\",\"outputDir\":\"out\","
    "\"assetsRoot\":\"assets\",\"options\":{}}";
static const unsigned char no_options[] =
    "{" CORRELATION "\"action\":\"preview\",\"language\":\"en-US\","
    "\"projectRoot\":\"/srv\",\"entry\":\"a.html\",\"outputDir\":\"out\","
    "\"assetsRoot\":\"assets\",\"timeoutMs\":1000,\"stdinPresent\":true,"
    "\"argv\":[\"\"]}";
static const qfli_json_token poison_token = {QFLI_JSON_NULL, 0u, 0u, NULL, 0u};

static const char *const view_names[VIEW_COUNT] = {
    "action", "language", "projectRoot", "entry", "outputDir", "assetsRoot", "options"
};

static int checking;
static size_t view_allocation_calls;

/* Allocation interposition lives only in this hosted test executable. The
 * production object has no remap, preinclude, hook or test selector. */
void *__real_malloc(size_t size);
void *__real_calloc(size_t count, size_t size);
void *__real_realloc(void *pointer, size_t size);
void __real_free(void *pointer);
void *__real_aligned_alloc(size_t alignment, size_t size);
void *__wrap_malloc(size_t size);
void *__wrap_calloc(size_t count, size_t size);
void *__wrap_realloc(void *pointer, size_t size);
void __wrap_free(void *pointer);
void *__wrap_aligned_alloc(size_t alignment, size_t size);

void *__wrap_malloc(size_t size)
{
    if (checking) ++view_allocation_calls;
    return __real_malloc(size);
}

void *__wrap_calloc(size_t count, size_t size)
{
    if (checking) ++view_allocation_calls;
    return __real_calloc(count, size);
}

void *__wrap_realloc(void *pointer, size_t size)
{
    if (checking) ++view_allocation_calls;
    return __real_realloc(pointer, size);
}

void __wrap_free(void *pointer)
{
    if (checking) ++view_allocation_calls;
    __real_free(pointer);
}

void *__wrap_aligned_alloc(size_t alignment, size_t size)
{
    if (checking) ++view_allocation_calls;
    return __real_aligned_alloc(alignment, size);
}

static void require(int condition, const char *message)
{
    if (!condition) {
        fprintf(stderr, "test views harness: %s\n", message);
        exit(1);
    }
}

static void seed(qfli_request_views *out, const qfli_json_token *pointer)
{
    out->action = pointer;
    out->language = pointer;
    out->project_root = pointer;
    out->entry = pointer;
    out->output_dir = pointer;
    out->assets_root = pointer;
    out->options = pointer;
}

static void fields(const qfli_request_views *out, const qfli_json_token *tokens[VIEW_COUNT])
{
    tokens[0] = out->action;
    tokens[1] = out->language;
    tokens[2] = out->project_root;
    tokens[3] = out->entry;
    tokens[4] = out->output_dir;
    tokens[5] = out->assets_root;
    tokens[6] = out->options;
}

static int cleared(const qfli_request_views *out)
{
    const qfli_json_token *tokens[VIEW_COUNT];
    fields(out, tokens);
    for (size_t i = 0u; i < VIEW_COUNT; ++i) {
        if (tokens[i] != NULL) return 0;
    }
    return 1;
}

typedef struct {
    const qfli_json_token *address;
    qfli_json_token value;
    unsigned char *text;
} saved_token;

typedef struct {
    size_t count;
    saved_token *tokens;
} saved_doc;

static saved_doc save_doc(const qfli_json_doc *doc)
{
    saved_doc saved = {qfli_json_token_count(doc), NULL};
    if (saved.count == 0u) return saved;
    saved.tokens = calloc(saved.count, sizeof(*saved.tokens));
    require(saved.tokens != NULL, "cannot snapshot document");
    for (size_t i = 0u; i < saved.count; ++i) {
        const qfli_json_token *token = qfli_json_token_at(doc, i);
        saved_token *item = &saved.tokens[i];
        require(token != NULL, "missing token in snapshot");
        item->address = token;
        item->value = *token;
        if (token->length != 0u) {
            require(token->text != NULL, "nonempty token has no text");
            item->text = malloc(token->length);
            require(item->text != NULL, "cannot snapshot token text");
            memcpy(item->text, token->text, token->length);
        }
    }
    return saved;
}

static void same_doc(const qfli_json_doc *doc, const saved_doc *saved)
{
    require(qfli_json_token_count(doc) == saved->count, "document count changed");
    for (size_t i = 0u; i < saved->count; ++i) {
        const qfli_json_token *token = qfli_json_token_at(doc, i);
        const saved_token *item = &saved->tokens[i];
        const qfli_json_token *before = &item->value;
        require(token == item->address && token->kind == before->kind &&
                token->parent == before->parent && token->end == before->end &&
                token->text == before->text && token->length == before->length,
                "live token identity/metadata changed");
        if (token->length != 0u) {
            require(memcmp(token->text, item->text, token->length) == 0,
                    "live decoded token bytes changed");
        }
    }
}

static void release_saved(saved_doc *saved)
{
    for (size_t i = 0u; i < saved->count; ++i) free(saved->tokens[i].text);
    free(saved->tokens);
    saved->tokens = NULL;
    saved->count = 0u;
}

/* Locate only actual direct root members, solely to confirm borrowed identity.
 * This is not a second view validator and never predicts type acceptance. */
static size_t member(const qfli_json_doc *doc, const char *name)
{
    const qfli_json_token *root = qfli_json_token_at(doc, 0u);
    size_t index = 1u;
    size_t length = strlen(name);
    require(root != NULL && root->kind == QFLI_JSON_OBJECT,
            "successful view root is not an OBJECT");
    while (index < root->end) {
        const qfli_json_token *key = qfli_json_token_at(doc, index);
        const qfli_json_token *value = qfli_json_token_at(doc, index + 1u);
        require(key != NULL && value != NULL && key->kind == QFLI_JSON_STRING &&
                key->parent == 0u && value->parent == 0u && key->end == index + 1u &&
                value->end > index + 1u && value->end <= root->end,
                "invalid direct root member topology");
        if (key->length == length && memcmp(key->text, name, length) == 0)
            return index + 1u;
        index = value->end;
    }
    return SIZE_MAX;
}

static void borrowed(const qfli_json_doc *doc, const qfli_request_views *out)
{
    const qfli_json_token *tokens[VIEW_COUNT];
    fields(out, tokens);
    for (size_t i = 0u; i < VIEW_COUNT; ++i) {
        const qfli_json_token *actual = qfli_json_token_at(doc, member(doc, view_names[i]));
        require(tokens[i] == actual, "result is not the actual borrowed token");
        if (i < VIEW_COUNT - 1u) {
            require(actual != NULL && actual->kind == QFLI_JSON_STRING && actual->text != NULL,
                    "required view is not an actual STRING token");
        } else if (actual != NULL) {
            require(actual->kind == QFLI_JSON_OBJECT,
                    "present options is not an actual OBJECT token");
        }
    }
}

static qfli_request_views_result checked(const qfli_json_doc *doc, qfli_request_views *out)
{
    saved_doc before = save_doc(doc);
    qfli_request_views_result result;
    require(!checking, "nested view invocation");
    checking = 1;
    result = qfli_request_views_check(doc, out);
    checking = 0;
    require(view_allocation_calls == 0u, "view helper allocated or freed storage");
    require(result == QFLI_REQUEST_VIEWS_OK || result == QFLI_REQUEST_VIEWS_BAD_REQUEST,
            "unknown view result");
    same_doc(doc, &before);
    release_saved(&before);
    if (doc == NULL || out == NULL) {
        require(result == QFLI_REQUEST_VIEWS_BAD_REQUEST, "NULL argument accepted");
    }
    if (result == QFLI_REQUEST_VIEWS_BAD_REQUEST) {
        if (out != NULL)
            require(cleared(out), "failure did not clear all seven output pointers");
    } else {
        borrowed(doc, out);
    }
    return result;
}

static void wipe(unsigned char *raw, size_t length)
{
    /* Volatile stores prove the parser owns its decoded text, not this buffer. */
    volatile unsigned char *bytes = raw;
    for (size_t i = 0u; i < length; ++i) bytes[i] = 0xa5u;
}

static qfli_json_result parse_copy(const unsigned char *source, size_t length,
                                  qfli_json_doc **doc)
{
    unsigned char *raw = malloc(length == 0u ? 1u : length);
    qfli_json_result result;
    require(raw != NULL, "cannot allocate mutable parse input");
    if (length != 0u) memcpy(raw, source, length);
    result = qfli_json_parse(raw, length, doc);
    wipe(raw, length);
    free(raw);
    require((result == QFLI_JSON_OK) == (*doc != NULL), "parser output contract");
    return result;
}

static void require_envelope(const qfli_json_doc *doc)
{
    qfli_request_envelope out = {0};
    require(qfli_request_envelope_check(doc, &out) == QFLI_REQUEST_ENVELOPE_OK,
            "lifetime fixture failed the real envelope");
}

static void same_view(const qfli_request_views *left, const qfli_request_views *right)
{
    const qfli_json_token *a[VIEW_COUNT];
    const qfli_json_token *b[VIEW_COUNT];
    fields(left, a);
    fields(right, b);
    for (size_t i = 0u; i < VIEW_COUNT; ++i) {
        require(a[i] == b[i], "recheck changed a borrowed token pointer");
        if (a[i] != NULL) {
            require(a[i]->kind == b[i]->kind && a[i]->length == b[i]->length,
                    "recheck changed a borrowed token shape");
        }
    }
}

static void self_check(void)
{
    qfli_json_doc *a = NULL;
    qfli_json_doc *b = NULL;
    qfli_request_views out;
    qfli_request_views view_a;
    saved_doc saved_a;
    size_t iterations = 0u;
    size_t free_orders = 0u;
    seed(&out, &poison_token);
    require(checked(NULL, &out) == QFLI_REQUEST_VIEWS_BAD_REQUEST, "NULL document result");
    require(checked(NULL, NULL) == QFLI_REQUEST_VIEWS_BAD_REQUEST, "two NULL arguments");
    require(parse_copy(no_options, sizeof(no_options) - 1u, &b) == QFLI_JSON_OK,
            "absent-options fixture did not parse");
    require_envelope(b);
    seed(&out, &poison_token);
    require(checked(b, &out) == QFLI_REQUEST_VIEWS_OK && out.options == NULL,
            "absent options must return a NULL view");
    qfli_json_free(b);
    b = NULL;
    seed(&out, NULL);
    require(parse_copy(valid_a, sizeof(valid_a) - 1u, &a) == QFLI_JSON_OK,
            "self-check document A did not parse");
    saved_a = save_doc(a);
    require_envelope(a);
    require(checked(a, NULL) == QFLI_REQUEST_VIEWS_BAD_REQUEST, "NULL output result");
    seed(&view_a, &poison_token);
    require(checked(a, &view_a) == QFLI_REQUEST_VIEWS_OK, "document A views rejected");
    for (size_t iteration = 0u; iteration < 32u; ++iteration) {
        require(parse_copy(bad_views, sizeof(bad_views) - 1u, &b) == QFLI_JSON_OK,
                "bad view fixture did not parse");
        require_envelope(b);
        out = view_a; /* A failure must erase even pointers into another live doc. */
        require(checked(b, &out) == QFLI_REQUEST_VIEWS_BAD_REQUEST,
                "non-STRING projectRoot accepted");
        same_doc(a, &saved_a);
        qfli_json_free(b);
        b = NULL;
        same_doc(a, &saved_a);
        require(parse_copy(valid_b, sizeof(valid_b) - 1u, &b) == QFLI_JSON_OK,
                "document B did not parse");
        require_envelope(b);
        seed(&out, &poison_token);
        require(checked(b, &out) == QFLI_REQUEST_VIEWS_OK, "document B views rejected");
        {
            const qfli_json_token *tokens_a[VIEW_COUNT];
            const qfli_json_token *tokens_b[VIEW_COUNT];
            fields(&view_a, tokens_a);
            fields(&out, tokens_b);
            for (size_t i = 0u; i < VIEW_COUNT; ++i)
                require(tokens_a[i] != tokens_b[i],
                        "simultaneous documents share returned tokens");
        }
        same_doc(a, &saved_a);
        qfli_json_free(b);
        b = NULL;
        seed(&out, &poison_token); /* Never inspect a view after its doc is freed. */
        same_doc(a, &saved_a);
        require(checked(a, &out) == QFLI_REQUEST_VIEWS_OK, "retained A rejected");
        same_view(&view_a, &out);
        ++iterations;
    }
    release_saved(&saved_a);
    qfli_json_free(a);
    a = NULL;
    seed(&out, NULL);
    seed(&view_a, NULL);
    ++free_orders;

    require(parse_copy(valid_a, sizeof(valid_a) - 1u, &a) == QFLI_JSON_OK &&
            parse_copy(valid_b, sizeof(valid_b) - 1u, &b) == QFLI_JSON_OK,
            "opposite free-order documents did not parse");
    {
        saved_doc saved_b = save_doc(b);
        qfli_request_views view_b;
        require_envelope(a);
        require_envelope(b);
        seed(&out, &poison_token);
        seed(&view_b, &poison_token);
        require(checked(a, &out) == QFLI_REQUEST_VIEWS_OK &&
                checked(b, &view_b) == QFLI_REQUEST_VIEWS_OK,
                "opposite free-order views rejected");
        qfli_json_free(a);
        a = NULL;
        seed(&out, &poison_token);
        same_doc(b, &saved_b);
        require(checked(b, &out) == QFLI_REQUEST_VIEWS_OK, "B changed after A freed");
        same_view(&view_b, &out);
        release_saved(&saved_b);
        qfli_json_free(b);
        b = NULL;
        seed(&out, NULL);
        seed(&view_b, NULL);
        ++free_orders;
    }
    printf(FRAME_BEGIN "{\"self_check\":\"OK\",\"iterations\":%zu,\"free_orders\":%zu,"
           "\"null_checks\":3,\"allocations\":%zu}" FRAME_END,
           iterations, free_orders, view_allocation_calls);
}

typedef struct {
    const char *reader;
    const char *parser;
    const char *envelope;
    const char *views;
    size_t reader_calls;
    size_t parser_calls;
    size_t envelope_calls;
    size_t views_calls;
    int raw_destroyed;
    qfli_json_doc *doc;
    qfli_request_views view;
} pipeline;

static const char *files_name(qfli_files_result result)
{
    switch (result) {
    case QFLI_FILES_OK: return "OK";
    case QFLI_FILES_INVALID: return "INVALID";
    case QFLI_FILES_TOO_LARGE: return "TOO_LARGE";
    case QFLI_FILES_NO_MEMORY: return "NO_MEMORY";
    case QFLI_FILES_IO: return "IO";
    }
    require(0, "unknown reader result");
    return "UNKNOWN";
}

static const char *json_name(qfli_json_result result)
{
    switch (result) {
    case QFLI_JSON_OK: return "OK";
    case QFLI_JSON_INVALID: return "INVALID";
    case QFLI_JSON_TOO_LARGE: return "TOO_LARGE";
    case QFLI_JSON_NO_MEMORY: return "NO_MEMORY";
    }
    require(0, "unknown parser result");
    return "UNKNOWN";
}

/* Counts are taken before each call, so a failure can never invoke a later
 * stage: reader -> parser -> envelope -> views, each only after success. */
static void parse_then_check(pipeline *run, qfli_request_bytes *raw)
{
    qfli_json_result result;
    qfli_request_envelope envelope = {0};
    qfli_request_envelope_result envelope_result;
    ++run->parser_calls;
    result = qfli_json_parse(raw->data, raw->length, &run->doc);
    run->parser = json_name(result);
    wipe(raw->data, raw->length);
    qfli_request_bytes_release(raw);
    require(raw->data == NULL && raw->length == 0u, "raw input not released/cleared");
    run->raw_destroyed = 1;
    require((result == QFLI_JSON_OK) == (run->doc != NULL), "parser failure exposed doc");
    if (result != QFLI_JSON_OK) return;
    ++run->envelope_calls;
    envelope_result = qfli_request_envelope_check(run->doc, &envelope);
    require(envelope_result == QFLI_REQUEST_ENVELOPE_OK ||
            envelope_result == QFLI_REQUEST_ENVELOPE_PRE_REJECT, "unknown envelope result");
    run->envelope = envelope_result == QFLI_REQUEST_ENVELOPE_OK ? "OK" : "PRE_REJECT";
    if (envelope_result != QFLI_REQUEST_ENVELOPE_OK) return;
    /* No accepted/error event is simulated. The future caller still owns the
     * required accepted-before-semantics ordering. */
    require(run->raw_destroyed, "views reached before raw input destruction");
    ++run->views_calls;
    seed(&run->view, &poison_token);
    run->views = checked(run->doc, &run->view) == QFLI_REQUEST_VIEWS_OK
                     ? "OK" : "BAD_REQUEST";
}

static void stdin_pipeline(pipeline *run)
{
    qfli_request_bytes raw = {NULL, 0u};
    size_t capacity = (size_t)QFLI_JSON_MAX_INPUT + 1u;
    raw.data = malloc(capacity);
    require(raw.data != NULL, "cannot allocate stdin input");
    while (raw.length < capacity) {
        size_t count = fread(raw.data + raw.length, 1u, capacity - raw.length, stdin);
        raw.length += count;
        if (count == 0u) {
            require(!ferror(stdin), "stdin read failed");
            break;
        }
    }
    parse_then_check(run, &raw);
}

static void file_pipeline(pipeline *run, const char *path)
{
    qfli_request_bytes raw = {NULL, 0u};
    qfli_files_result result;
    ++run->reader_calls;
    result = qfli_request_read_owned((const unsigned char *)path, strlen(path), &raw);
    run->reader = files_name(result);
    if (result != QFLI_FILES_OK) {
        require(raw.data == NULL && raw.length == 0u, "reader failure exposed bytes");
        return;
    }
    require(raw.data != NULL, "successful reader returned no owned storage");
    parse_then_check(run, &raw);
}

static void print_string_image(const qfli_json_token *token)
{
    printf("\"length\":%zu,\"hex\":\"", token->length);
    for (size_t j = 0u; j < token->length; ++j)
        printf("%02x", (unsigned int)token->text[j]);
}

/* STRING views report their exact decoded bytes. An OBJECT view has no text or
 * length by the JSON API; it reports presence of the borrowed parsed subtree. */
static void print_token_fields(const qfli_json_doc *doc, const qfli_request_views *view)
{
    const qfli_json_token *tokens[VIEW_COUNT];
    fields(view, tokens);
    for (size_t i = 0u; i < VIEW_COUNT; ++i) {
        const qfli_json_token *token = tokens[i];
        printf("%s\"%s\":", i == 0u ? "" : ",", view_names[i]);
        if (token == NULL) {
            printf("null");
            continue;
        }
        if (token->kind == QFLI_JSON_STRING) {
            require(token->text != NULL, "required STRING view has no text");
            printf("{\"kind\":\"STRING\",");
            print_string_image(token);
            printf("\"}");
        } else {
            require(token->kind == QFLI_JSON_OBJECT && token->text == NULL &&
                    token->length == 0u && token->end <= qfli_json_token_count(doc),
                    "options view is not the actual parsed OBJECT token");
            printf("{\"kind\":\"OBJECT\",\"text\":null,\"length\":0}");
        }
    }
}

static void report(const pipeline *run)
{
    printf(FRAME_BEGIN "{\"reader\":\"%s\",\"parser\":\"%s\",\"envelope\":\"%s\","
           "\"views\":\"%s\",\"calls\":{\"reader\":%zu,\"parser\":%zu,\"envelope\":%zu,"
           "\"views\":%zu},\"raw_destroyed\":%s,\"cleared\":%s,\"allocations\":%zu,"
           "\"fields\":",
           run->reader, run->parser, run->envelope, run->views, run->reader_calls,
           run->parser_calls, run->envelope_calls, run->views_calls,
           run->raw_destroyed ? "true" : "false", cleared(&run->view) ? "true" : "false",
           view_allocation_calls);
    printf("{");
    print_token_fields(run->doc, &run->view);
    printf("}");
    printf("}" FRAME_END);
}

int main(int argc, char **argv)
{
    pipeline run = {"NOT_RUN", "NOT_RUN", "NOT_RUN", "NOT_RUN",
                    0u, 0u, 0u, 0u, 0, NULL, {0}};
    require(geteuid() != 0u, "real non-root execution is mandatory");
    if (argc == 2 && strcmp(argv[1], "--self-check") == 0) self_check();
    else {
        if (argc == 2 && strcmp(argv[1], "--stdin") == 0) stdin_pipeline(&run);
        else if (argc == 3 && strcmp(argv[1], "--file") == 0) file_pipeline(&run, argv[2]);
        else require(0, "usage: --stdin | --file PATH | --self-check");
        report(&run);
        qfli_json_free(run.doc);
        run.doc = NULL;
        seed(&run.view, NULL);
    }
    require(fflush(stdout) == 0 && !ferror(stdout), "test report write failed");
    return 0;
}

#else
#error "Execute on actual Linux x86_64 or compile/link only for actual Android"
#endif
