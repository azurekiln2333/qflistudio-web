/* Test-only value boundary harness, never a request driver or event writer. */
#define _POSIX_C_SOURCE 200809L

#include "../../native/toolchain/request/qfli_request_envelope.h"
#include "../../native/toolchain/request/qfli_request_values.h"

_Static_assert(QFLI_REQUEST_VALUES_MAX_ARGS == 64u, "frozen host argument count");

#if defined(__ANDROID__)

/* Root compiles/links this branch with real NDK API24 objects, never executes
 * it. No reader, Linux runtime, linker-wrap allocator or API28 aligned_alloc
 * reference is compiled here. Target identity comes only from builtins. */
#if defined(__aarch64__) && !defined(__x86_64__)
#define VALUES_PROBE_ABI "arm64-v8a"
#elif defined(__x86_64__) && !defined(__aarch64__)
#define VALUES_PROBE_ABI "x86_64"
#else
#error "Use an actual Android arm64-v8a or x86_64 compiler target"
#endif

static const unsigned char probe_request[] =
    "{\"protocol\":\"qfli-toolchain/1\","
    "\"sessionId\":\"0123456789abcdef0123456789abcdef\","
    "\"lease\":{\"packageName\":\"a.b\",\"longVersionCode\":\"1\","
    "\"abi\":\"" VALUES_PROBE_ABI "\",\"manifestSha256\":\""
    "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\"},"
    "\"timeoutMs\":120000,\"stdinPresent\":true,\"argv\":[\"\",\"--flag\"]}";

int main(void)
{
    qfli_json_doc *doc = NULL;
    qfli_request_envelope envelope = {0};
    qfli_request_values values = {0};
    int correct = 0;
    if (qfli_json_parse(probe_request, sizeof(probe_request) - 1u, &doc) != QFLI_JSON_OK)
        return 1;
    if (qfli_request_envelope_check(doc, &envelope) == QFLI_REQUEST_ENVELOPE_OK &&
        qfli_request_values_check(doc, &values) == QFLI_REQUEST_VALUES_OK) {
        correct = qfli_json_token_count(doc) != 0u &&
                  qfli_json_token_at(doc, 0u) != NULL && envelope.abi != NULL &&
                  values.timeout_ms == 120000u && values.stdin_present == 1 &&
                  values.argc == 2u && values.argv_bytes == 6u &&
                  values.argv[0] != NULL && values.argv[1] != NULL &&
                  values.argv[0]->kind == QFLI_JSON_STRING &&
                  values.argv[0]->length == 0u && values.argv[1]->length == 6u &&
                  values.argv[2] == NULL;
    }
    qfli_json_free(doc);
    return correct ? 0 : 2;
}

#elif defined(__linux__) && defined(__x86_64__) && !defined(__aarch64__)

#include "../../native/toolchain/files/qfli_request_files.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define FRAME_BEGIN "QFLI_VALUES_TEST/1\n"
#define FRAME_END "\nEND_QFLI_VALUES_TEST/1\n"
#define SESSION "0123456789abcdef0123456789abcdef"
#define CORRELATION "\"protocol\":\"qfli-toolchain/1\",\"sessionId\":\"" SESSION "\"," \
                    "\"lease\":{\"packageName\":\"a.b\",\"longVersionCode\":\"1\"," \
                    "\"abi\":\"x86_64\",\"manifestSha256\":\"" SESSION SESSION "\"},"

static const unsigned char valid_a[] =
    "{" CORRELATION "\"timeoutMs\":1000,\"stdinPresent\":false,"
    "\"argv\":[\"same\",\"same\",\"\",\"-o\",\"a\\nb\",\"\\u4e2d\\ud83d\\ude00\"],"
    "\"options\":{\"timeoutMs\":null,\"stdinPresent\":[],\"argv\":[null]}}";
static const unsigned char valid_b[] =
    "{" CORRELATION "\"argv\":[\"other\",\"\",\"$(not-a-command)\"],"
    "\"stdinPresent\":true,\"timeoutMs\":120000}";
static const unsigned char bad_values[] =
    "{" CORRELATION "\"timeoutMs\":1000,\"stdinPresent\":true,"
    "\"argv\":[\"prefix\",null]}";
static const qfli_json_token poison_token = {QFLI_JSON_NULL, 0u, 0u, NULL, 0u};

static int checking;
static size_t value_allocation_calls;

/* Allocation interposition is confined to this hosted test executable. The
 * production object has no remaps, preinclude, hook or test target selector. */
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
    if (checking) ++value_allocation_calls;
    return __real_malloc(size);
}

void *__wrap_calloc(size_t count, size_t size)
{
    if (checking) ++value_allocation_calls;
    return __real_calloc(count, size);
}

void *__wrap_realloc(void *pointer, size_t size)
{
    if (checking) ++value_allocation_calls;
    return __real_realloc(pointer, size);
}

void __wrap_free(void *pointer)
{
    if (checking) ++value_allocation_calls;
    __real_free(pointer);
}

void *__wrap_aligned_alloc(size_t alignment, size_t size)
{
    if (checking) ++value_allocation_calls;
    return __real_aligned_alloc(alignment, size);
}

static void require(int condition, const char *message)
{
    if (!condition) {
        fprintf(stderr, "test values harness: %s\n", message);
        exit(1);
    }
}

static void seed(qfli_request_values *out, const qfli_json_token *pointer)
{
    out->timeout_ms = UINT32_MAX;
    out->stdin_present = -7;
    out->argc = SIZE_MAX;
    out->argv_bytes = SIZE_MAX;
    for (size_t i = 0u; i < QFLI_REQUEST_VALUES_MAX_ARGS; ++i) out->argv[i] = pointer;
}

static int cleared(const qfli_request_values *out)
{
    if (out->timeout_ms != 0u || out->stdin_present != 0 || out->argc != 0u ||
        out->argv_bytes != 0u) return 0;
    for (size_t i = 0u; i < QFLI_REQUEST_VALUES_MAX_ARGS; ++i) {
        if (out->argv[i] != NULL) return 0;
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

/* Locate the source ARRAY only to check borrowed identity. This is not a
 * second value validator and never predicts a field's grammar acceptance. */
static size_t argv_member(const qfli_json_doc *doc)
{
    const qfli_json_token *root = qfli_json_token_at(doc, 0u);
    size_t index = 1u;
    require(root != NULL && root->kind == QFLI_JSON_OBJECT,
            "successful view root is not an OBJECT");
    while (index < root->end) {
        const qfli_json_token *key = qfli_json_token_at(doc, index);
        const qfli_json_token *value = qfli_json_token_at(doc, index + 1u);
        require(key != NULL && value != NULL && key->kind == QFLI_JSON_STRING &&
                key->parent == 0u && value->parent == 0u && key->end == index + 1u &&
                value->end > index + 1u && value->end <= root->end,
                "invalid direct root member topology");
        if (key->length == 4u && memcmp(key->text, "argv", 4u) == 0) return index + 1u;
        index = value->end;
    }
    require(0, "successful view has no direct source argv");
    return SIZE_MAX;
}

static void borrowed(const qfli_json_doc *doc, const qfli_request_values *out)
{
    size_t array_index = argv_member(doc);
    const qfli_json_token *array = qfli_json_token_at(doc, array_index);
    size_t count = 0u;
    size_t bytes = 0u;
    require(array != NULL && array->kind == QFLI_JSON_ARRAY,
            "successful argv source is not an ARRAY");
    require(out->argc <= QFLI_REQUEST_VALUES_MAX_ARGS, "invalid successful argument count");
    require(out->stdin_present == 0 || out->stdin_present == 1, "noncanonical boolean output");
    for (size_t index = array_index + 1u; index < array->end; ++index) {
        const qfli_json_token *argument = qfli_json_token_at(doc, index);
        require(count < out->argc && argument != NULL && out->argv[count] == argument &&
                argument->kind == QFLI_JSON_STRING && argument->parent == array_index &&
                argument->end == index + 1u && argument->text != NULL,
                "result is not the actual ordered borrowed STRING token");
        bytes += argument->length;
        ++count;
    }
    require(count == out->argc && bytes == out->argv_bytes,
            "successful count/byte sum differs from actual source tokens");
    for (size_t i = count; i < QFLI_REQUEST_VALUES_MAX_ARGS; ++i)
        require(out->argv[i] == NULL, "successful result retained an unused argv pointer");
}

static qfli_request_values_result checked(const qfli_json_doc *doc,
                                         qfli_request_values *out)
{
    saved_doc before = save_doc(doc);
    qfli_request_values_result result;
    require(!checking, "nested value invocation");
    checking = 1;
    result = qfli_request_values_check(doc, out);
    checking = 0;
    require(value_allocation_calls == 0u, "value helper allocated or freed storage");
    require(result == QFLI_REQUEST_VALUES_OK || result == QFLI_REQUEST_VALUES_BAD_REQUEST,
            "unknown value result");
    same_doc(doc, &before);
    release_saved(&before);
    if (doc == NULL || out == NULL)
        require(result == QFLI_REQUEST_VALUES_BAD_REQUEST, "NULL argument accepted");
    if (out != NULL) {
        if (result == QFLI_REQUEST_VALUES_OK) borrowed(doc, out);
        else require(cleared(out), "failure did not clear every scalar and all 64 pointers");
    }
    return result;
}

static void wipe(unsigned char *raw, size_t length)
{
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
            "lifetime fixture failed real envelope");
}

static void same_view(const qfli_request_values *left, const qfli_request_values *right)
{
    require(left->timeout_ms == right->timeout_ms &&
            left->stdin_present == right->stdin_present && left->argc == right->argc &&
            left->argv_bytes == right->argv_bytes, "recheck changed value scalars");
    for (size_t i = 0u; i < QFLI_REQUEST_VALUES_MAX_ARGS; ++i)
        require(left->argv[i] == right->argv[i], "recheck changed borrowed token pointer");
}

static void self_check(void)
{
    qfli_json_doc *a = NULL;
    qfli_json_doc *b = NULL;
    qfli_request_values out;
    qfli_request_values view_a;
    size_t iterations = 0u;
    size_t free_orders = 0u;
    saved_doc saved_a;
    seed(&out, &poison_token);
    require(checked(NULL, &out) == QFLI_REQUEST_VALUES_BAD_REQUEST, "NULL document result");
    require(checked(NULL, NULL) == QFLI_REQUEST_VALUES_BAD_REQUEST, "two NULL arguments");
    require(parse_copy(valid_a, sizeof(valid_a) - 1u, &a) == QFLI_JSON_OK,
            "document A did not parse");
    saved_a = save_doc(a);
    require_envelope(a);
    require(checked(a, NULL) == QFLI_REQUEST_VALUES_BAD_REQUEST, "NULL output result");
    seed(&view_a, &poison_token);
    require(checked(a, &view_a) == QFLI_REQUEST_VALUES_OK, "document A values rejected");
    for (size_t iteration = 0u; iteration < 32u; ++iteration) {
        require(parse_copy(bad_values, sizeof(bad_values) - 1u, &b) == QFLI_JSON_OK,
                "bad value fixture did not parse");
        require_envelope(b);
        out = view_a; /* A failure must erase even pointers into another live doc. */
        require(checked(b, &out) == QFLI_REQUEST_VALUES_BAD_REQUEST,
                "nonstring argument accepted");
        same_doc(a, &saved_a);
        qfli_json_free(b);
        b = NULL;
        same_doc(a, &saved_a);
        require(parse_copy(valid_b, sizeof(valid_b) - 1u, &b) == QFLI_JSON_OK,
                "document B did not parse");
        require_envelope(b);
        seed(&out, &poison_token);
        require(checked(b, &out) == QFLI_REQUEST_VALUES_OK, "document B values rejected");
        for (size_t i = 0u; i < view_a.argc; ++i) {
            for (size_t j = 0u; j < out.argc; ++j)
                require(view_a.argv[i] != out.argv[j], "live documents share returned tokens");
        }
        same_doc(a, &saved_a);
        qfli_json_free(b);
        b = NULL;
        seed(&out, &poison_token); /* Never inspect a view after its doc is freed. */
        same_doc(a, &saved_a);
        require(checked(a, &out) == QFLI_REQUEST_VALUES_OK, "retained A rejected");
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
        qfli_request_values view_b;
        require_envelope(a);
        require_envelope(b);
        seed(&out, &poison_token);
        seed(&view_b, &poison_token);
        require(checked(a, &out) == QFLI_REQUEST_VALUES_OK &&
                checked(b, &view_b) == QFLI_REQUEST_VALUES_OK, "opposite free-order values");
        qfli_json_free(a);
        a = NULL;
        seed(&out, &poison_token);
        same_doc(b, &saved_b);
        require(checked(b, &out) == QFLI_REQUEST_VALUES_OK, "B changed after A freed");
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
           iterations, free_orders, value_allocation_calls);
}

typedef struct {
    const char *reader;
    const char *parser;
    const char *envelope;
    const char *values;
    size_t reader_calls;
    size_t parser_calls;
    size_t envelope_calls;
    size_t values_calls;
    int raw_destroyed;
    qfli_json_doc *doc;
    qfli_request_values view;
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

static void parse_then_check(pipeline *run, qfli_request_bytes *raw, int values_only)
{
    qfli_json_result result;
    ++run->parser_calls;
    result = qfli_json_parse(raw->data, raw->length, &run->doc);
    run->parser = json_name(result);
    wipe(raw->data, raw->length);
    qfli_request_bytes_release(raw);
    require(raw->data == NULL && raw->length == 0u, "raw input not released/cleared");
    run->raw_destroyed = 1;
    require((result == QFLI_JSON_OK) == (run->doc != NULL), "parser failure exposed doc");
    if (result != QFLI_JSON_OK) return;
    if (!values_only) {
        qfli_request_envelope envelope = {0};
        qfli_request_envelope_result envelope_result;
        ++run->envelope_calls;
        envelope_result = qfli_request_envelope_check(run->doc, &envelope);
        require(envelope_result == QFLI_REQUEST_ENVELOPE_OK ||
                envelope_result == QFLI_REQUEST_ENVELOPE_PRE_REJECT, "unknown envelope result");
        run->envelope = envelope_result == QFLI_REQUEST_ENVELOPE_OK ? "OK" : "PRE_REJECT";
        if (envelope_result != QFLI_REQUEST_ENVELOPE_OK) return;
    }
    /* No accepted/error events are simulated. This tests function composition
     * only, not the future caller's required accepted-before-values ordering. */
    require(run->raw_destroyed, "values reached before raw input destruction");
    ++run->values_calls;
    seed(&run->view, &poison_token);
    run->values = checked(run->doc, &run->view) == QFLI_REQUEST_VALUES_OK
                      ? "OK" : "BAD_REQUEST";
}

static void stdin_pipeline(pipeline *run, int values_only)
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
    parse_then_check(run, &raw, values_only);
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
    parse_then_check(run, &raw, 0);
}

static void report(const pipeline *run)
{
    printf(FRAME_BEGIN "{\"reader\":\"%s\",\"parser\":\"%s\",\"envelope\":\"%s\","
           "\"values\":\"%s\",\"calls\":{\"reader\":%zu,\"parser\":%zu,\"envelope\":%zu,"
           "\"values\":%zu},\"raw_destroyed\":%s,\"cleared\":%s,\"allocations\":%zu,"
           "\"value\":{\"timeout_ms\":%" PRIu32 ",\"stdin_present\":%d,\"argc\":%zu,"
           "\"argv_bytes\":%zu,\"argv\":[",
           run->reader, run->parser, run->envelope, run->values, run->reader_calls,
           run->parser_calls, run->envelope_calls, run->values_calls,
           run->raw_destroyed ? "true" : "false", cleared(&run->view) ? "true" : "false",
           value_allocation_calls, run->view.timeout_ms, run->view.stdin_present,
           run->view.argc, run->view.argv_bytes);
    for (size_t i = 0u; i < run->view.argc; ++i) {
        const qfli_json_token *argument = run->view.argv[i];
        require(argument != NULL, "partial value result escaped helper");
        printf("%s{\"length\":%zu,\"hex\":\"", i == 0u ? "" : ",", argument->length);
        for (size_t j = 0u; j < argument->length; ++j)
            printf("%02x", (unsigned int)argument->text[j]);
        printf("\"}");
    }
    printf("]}}" FRAME_END);
}

int main(int argc, char **argv)
{
    pipeline run = {"NOT_RUN", "NOT_RUN", "NOT_RUN", "NOT_RUN",
                    0u, 0u, 0u, 0u, 0, NULL, {0}};
    require(geteuid() != 0u, "real non-root execution is mandatory");
    if (argc == 2 && strcmp(argv[1], "--self-check") == 0) self_check();
    else {
        if (argc == 2 && strcmp(argv[1], "--stdin") == 0) stdin_pipeline(&run, 0);
        else if (argc == 2 && strcmp(argv[1], "--values-only") == 0) stdin_pipeline(&run, 1);
        else if (argc == 3 && strcmp(argv[1], "--file") == 0) file_pipeline(&run, argv[2]);
        else require(0, "usage: --stdin | --values-only | --file PATH | --self-check");
        report(&run);
        qfli_json_free(run.doc);
        run.doc = NULL;
        seed(&run.view, NULL);
    }
    require(fflush(stdout) == 0 && !ferror(stdout), "test report write failed");
    return 0;
}

#else
#error "Execute on actual Linux x86_64 or compile/link only for actual Android arm64/x64"
#endif
