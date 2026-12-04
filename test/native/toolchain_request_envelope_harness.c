/* Test-only Linux harness. This is not a request driver or event writer. */
#define _POSIX_C_SOURCE 200809L

#include "../../native/toolchain/request/qfli_request_envelope.h"
#include "../../native/toolchain/files/qfli_request_files.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#if !defined(__linux__) || !defined(__x86_64__) || defined(__aarch64__)
#error "Execute this sanitized harness only on actual Linux x86_64"
#endif

#define FRAME_BEGIN "QFLI_ENVELOPE_TEST/1\n"
#define FRAME_END "\nEND_QFLI_ENVELOPE_TEST/1\n"
#define SESSION_A "0123456789abcdef0123456789abcdef"
#define DIGEST_A SESSION_A SESSION_A
#define LEASE_A "\"packageName\":\"a.B\",\"longVersionCode\":\"9223372036854775807\"," \
                "\"abi\":\"x86_64\",\"manifestSha256\":\"" DIGEST_A "\""

static const unsigned char valid_a[] =
    "{\"protocol\":\"qfli-toolchain/1\",\"sessionId\":\"" SESSION_A "\","
    "\"options\":{\"sessionId\":null,\"lease\":[{\"packageName\":\"shadow\"}]},"
    "\"lease\":{" LEASE_A "},\"entry\":\"a\\u0000b\",\"timeoutMs\":1.25e+2}";
static const unsigned char valid_b[] =
    "{\"lease\":{\"manifestSha256\":\""
    "ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff\","
    "\"abi\":\"x86_64\",\"longVersionCode\":\"1\","
    "\"packageName\":\"com.azurekiln.qfli.sql.toolchain\"},"
    "\"sessionId\":\"ffffffffffffffffffffffffffffffff\","
    "\"protocol\":\"qfli-toolchain/1\"}";
static const unsigned char bad_envelope[] =
    "{\"protocol\":\"qfli-toolchain/1\",\"sessionId\":\"" SESSION_A "\","
    "\"lease\":{" LEASE_A "},\"unknown\":null}";
static const unsigned char bad_syntax[] =
    "{\"options\":[{\"packageName\":0,\"\\u0070ackageName\":1}]}";
static const qfli_json_token poison_token = {QFLI_JSON_NULL, 0u, 0u, NULL, 0u};

static int checking;
static size_t checker_allocation_calls;

/* The hosted linker wraps allocation only in the test executable. No source
 * remap, allocator hook or test flag reaches a production header/object. */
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
    if (checking) ++checker_allocation_calls;
    return __real_malloc(size);
}

void *__wrap_calloc(size_t count, size_t size)
{
    if (checking) ++checker_allocation_calls;
    return __real_calloc(count, size);
}

void *__wrap_realloc(void *pointer, size_t size)
{
    if (checking) ++checker_allocation_calls;
    return __real_realloc(pointer, size);
}

void __wrap_free(void *pointer)
{
    if (checking) ++checker_allocation_calls;
    __real_free(pointer);
}

void *__wrap_aligned_alloc(size_t alignment, size_t size)
{
    if (checking) ++checker_allocation_calls;
    return __real_aligned_alloc(alignment, size);
}

static void require(int condition, const char *message)
{
    if (!condition) {
        fprintf(stderr, "test envelope harness: %s\n", message);
        exit(1);
    }
}

static void seed(qfli_request_envelope *out, const qfli_json_token *token)
{
    out->protocol = token;
    out->session_id = token;
    out->package_name = token;
    out->long_version_code = token;
    out->abi = token;
    out->manifest_sha256 = token;
}

static void fields(const qfli_request_envelope *out,
                   const qfli_json_token *tokens[6])
{
    tokens[0] = out->protocol;
    tokens[1] = out->session_id;
    tokens[2] = out->package_name;
    tokens[3] = out->long_version_code;
    tokens[4] = out->abi;
    tokens[5] = out->manifest_sha256;
}

static int cleared(const qfli_request_envelope *out)
{
    const qfli_json_token *tokens[6];
    fields(out, tokens);
    for (size_t i = 0u; i < 6u; ++i) {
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

/* This helper locates only actual direct members. It never searches nested
 * text for a field, predicts grammar acceptance, or constructs fake tokens. */
static size_t member(const qfli_json_doc *doc, size_t parent, const char *name)
{
    const qfli_json_token *object = qfli_json_token_at(doc, parent);
    size_t index = parent + 1u;
    size_t length = strlen(name);
    require(object != NULL && object->kind == QFLI_JSON_OBJECT,
            "successful view parent is not an object");
    while (index < object->end) {
        const qfli_json_token *key = qfli_json_token_at(doc, index);
        const qfli_json_token *value = qfli_json_token_at(doc, index + 1u);
        require(key != NULL && value != NULL && key->kind == QFLI_JSON_STRING &&
                key->parent == parent && value->parent == parent &&
                key->end == index + 1u && value->end > index + 1u &&
                value->end <= object->end, "invalid direct member topology");
        if (key->length == length && memcmp(key->text, name, length) == 0)
            return index + 1u;
        index = value->end;
    }
    require(0, "successful view has no direct source member");
    return SIZE_MAX;
}

static void borrowed(const qfli_json_doc *doc, const qfli_request_envelope *out)
{
    static const char *const names[6] = {
        "protocol", "sessionId", "packageName", "longVersionCode", "abi", "manifestSha256"
    };
    const qfli_json_token *tokens[6];
    size_t lease = member(doc, 0u, "lease");
    fields(out, tokens);
    for (size_t i = 0u; i < 6u; ++i) {
        const qfli_json_token *actual = qfli_json_token_at(
            doc, member(doc, i < 2u ? 0u : lease, names[i]));
        require(tokens[i] == actual && actual->kind == QFLI_JSON_STRING &&
                actual->text != NULL, "result is not the actual borrowed STRING token");
    }
}

static qfli_request_envelope_result checked(const qfli_json_doc *doc,
                                           qfli_request_envelope *out)
{
    saved_doc before = save_doc(doc);
    qfli_request_envelope_result result;
    require(!checking, "nested checker invocation");
    checking = 1;
    result = qfli_request_envelope_check(doc, out);
    checking = 0;
    require(checker_allocation_calls == 0u, "checker allocated or freed storage");
    require(result == QFLI_REQUEST_ENVELOPE_OK ||
            result == QFLI_REQUEST_ENVELOPE_PRE_REJECT, "unknown checker result");
    same_doc(doc, &before);
    release_saved(&before);
    if (out == NULL || doc == NULL) {
        require(result == QFLI_REQUEST_ENVELOPE_PRE_REJECT, "NULL argument accepted");
    }
    if (out != NULL) {
        if (result == QFLI_REQUEST_ENVELOPE_OK) borrowed(doc, out);
        else require(cleared(out), "failure did not clear all six output pointers");
    }
    return result;
}

static void wipe(unsigned char *raw, size_t length)
{
    /* Volatile stores must happen before free; checking cannot read raw input. */
    volatile unsigned char *bytes = raw;
    for (size_t i = 0u; i < length; ++i) bytes[i] = 0xa5u;
}

static qfli_json_result parse_copy(const unsigned char *text, size_t length,
                                  qfli_json_doc **doc)
{
    unsigned char *raw = malloc(length == 0u ? 1u : length);
    qfli_json_result result;
    require(raw != NULL, "cannot allocate mutable parse input");
    if (length != 0u) memcpy(raw, text, length);
    result = qfli_json_parse(raw, length, doc);
    wipe(raw, length);
    free(raw);
    require((result == QFLI_JSON_OK) == (*doc != NULL), "parser output contract");
    return result;
}

static void same_fields(const qfli_request_envelope *left,
                        const qfli_request_envelope *right)
{
    const qfli_json_token *a[6];
    const qfli_json_token *b[6];
    fields(left, a);
    fields(right, b);
    for (size_t i = 0u; i < 6u; ++i)
        require(a[i] == b[i], "recheck changed borrowed token pointer");
}

static void self_check(void)
{
    qfli_json_doc *a = NULL;
    qfli_json_doc *b = NULL;
    qfli_request_envelope out;
    qfli_request_envelope view_a;
    saved_doc saved_a;
    size_t iterations = 0u;
    size_t free_orders = 0u;
    seed(&out, &poison_token);
    require(checked(NULL, &out) == QFLI_REQUEST_ENVELOPE_PRE_REJECT,
            "NULL document result");
    require(checked(NULL, NULL) == QFLI_REQUEST_ENVELOPE_PRE_REJECT,
            "two NULL arguments result");
    require(parse_copy(valid_a, sizeof(valid_a) - 1u, &a) == QFLI_JSON_OK,
            "self-check document A did not parse");
    saved_a = save_doc(a);
    require(checked(a, NULL) == QFLI_REQUEST_ENVELOPE_PRE_REJECT,
            "NULL output result");
    seed(&view_a, &poison_token);
    require(checked(a, &view_a) == QFLI_REQUEST_ENVELOPE_OK, "document A rejected");
    for (size_t i = 0u; i < 64u; ++i) {
        require(parse_copy(bad_envelope, sizeof(bad_envelope) - 1u, &b) == QFLI_JSON_OK,
                "bad envelope syntax fixture did not parse");
        out = view_a; /* Failures must also erase pointers into another live doc. */
        require(checked(b, &out) == QFLI_REQUEST_ENVELOPE_PRE_REJECT,
                "unknown root key accepted");
        same_doc(a, &saved_a);
        qfli_json_free(b);
        b = NULL;
        same_doc(a, &saved_a);
        require(parse_copy(bad_syntax, sizeof(bad_syntax) - 1u, &b) == QFLI_JSON_INVALID &&
                b == NULL, "decoded duplicate did not fail at syntax stage");
        same_doc(a, &saved_a);
        require(parse_copy(valid_b, sizeof(valid_b) - 1u, &b) == QFLI_JSON_OK,
                "self-check document B did not parse");
        seed(&out, &poison_token);
        require(checked(b, &out) == QFLI_REQUEST_ENVELOPE_OK, "document B rejected");
        require(out.protocol != view_a.protocol && out.session_id != view_a.session_id &&
                out.package_name != view_a.package_name && out.abi != view_a.abi &&
                out.long_version_code != view_a.long_version_code &&
                out.manifest_sha256 != view_a.manifest_sha256,
                "simultaneous documents share returned tokens");
        same_doc(a, &saved_a);
        qfli_json_free(b);
        b = NULL;
        /* Do not inspect B's view after freeing B. A is still live. */
        seed(&out, &poison_token);
        same_doc(a, &saved_a);
        require(checked(a, &out) == QFLI_REQUEST_ENVELOPE_OK, "retained A rejected");
        same_fields(&out, &view_a);
        ++iterations;
    }
    release_saved(&saved_a);
    qfli_json_free(a);
    a = NULL;
    seed(&out, NULL);
    seed(&view_a, NULL);
    ++free_orders; /* B before A was exercised above. */

    require(parse_copy(valid_a, sizeof(valid_a) - 1u, &a) == QFLI_JSON_OK &&
            parse_copy(valid_b, sizeof(valid_b) - 1u, &b) == QFLI_JSON_OK,
            "opposite free-order documents did not parse");
    {
        saved_doc saved_b = save_doc(b);
        qfli_request_envelope view_b;
        seed(&out, &poison_token);
        seed(&view_b, &poison_token);
        require(checked(a, &out) == QFLI_REQUEST_ENVELOPE_OK &&
                checked(b, &view_b) == QFLI_REQUEST_ENVELOPE_OK,
                "opposite free-order views rejected");
        qfli_json_free(a);
        a = NULL;
        seed(&out, &poison_token);
        same_doc(b, &saved_b);
        require(checked(b, &out) == QFLI_REQUEST_ENVELOPE_OK, "B changed after A freed");
        same_fields(&out, &view_b);
        release_saved(&saved_b);
        qfli_json_free(b);
        b = NULL;
        seed(&out, NULL);
        seed(&view_b, NULL);
        ++free_orders;
    }
    printf(FRAME_BEGIN "{\"self_check\":\"OK\",\"iterations\":%zu,"
           "\"free_orders\":%zu,\"null_checks\":3,\"allocations\":%zu}" FRAME_END,
           iterations, free_orders, checker_allocation_calls);
}

typedef struct {
    const char *reader;
    const char *parser;
    const char *checker;
    size_t reader_calls;
    size_t parser_calls;
    size_t checker_calls;
    int raw_destroyed;
    qfli_json_doc *doc;
    qfli_request_envelope view;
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

static void parse_then_check(pipeline *run, qfli_request_bytes *raw, int from_reader)
{
    qfli_json_result result;
    ++run->parser_calls;
    result = qfli_json_parse(raw->data, raw->length, &run->doc);
    run->parser = json_name(result);
    wipe(raw->data, raw->length);
    if (from_reader) qfli_request_bytes_release(raw);
    else {
        free(raw->data);
        raw->data = NULL;
        raw->length = 0u;
    }
    require(raw->data == NULL && raw->length == 0u, "raw input not released/cleared");
    run->raw_destroyed = 1;
    require((result == QFLI_JSON_OK) == (run->doc != NULL), "parser failure exposed doc");
    if (result != QFLI_JSON_OK) return;
    ++run->checker_calls;
    seed(&run->view, &poison_token);
    run->checker = checked(run->doc, &run->view) == QFLI_REQUEST_ENVELOPE_OK
                       ? "OK" : "PRE_REJECT";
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
    parse_then_check(run, &raw, 0);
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
    parse_then_check(run, &raw, 1);
}

static void report(const pipeline *run)
{
    static const char *const names[6] = {
        "protocol", "sessionId", "packageName", "longVersionCode", "abi", "manifestSha256"
    };
    const qfli_json_token *tokens[6];
    fields(&run->view, tokens);
    printf(FRAME_BEGIN "{\"reader\":\"%s\",\"parser\":\"%s\",\"checker\":\"%s\","
           "\"calls\":{\"reader\":%zu,\"parser\":%zu,\"checker\":%zu},"
           "\"raw_destroyed\":%s,\"cleared\":%s,\"allocations\":%zu,\"fields\":{",
           run->reader, run->parser, run->checker, run->reader_calls,
           run->parser_calls, run->checker_calls, run->raw_destroyed ? "true" : "false",
           cleared(&run->view) ? "true" : "false", checker_allocation_calls);
    if (!cleared(&run->view)) {
        for (size_t i = 0u; i < 6u; ++i) {
            const qfli_json_token *token = tokens[i];
            require(token != NULL, "partial result escaped checker");
            printf("%s\"%s\":{\"length\":%zu,\"hex\":\"", i == 0u ? "" : ",",
                   names[i], token->length);
            for (size_t j = 0u; j < token->length; ++j)
                printf("%02x", (unsigned int)token->text[j]);
            printf("\"}");
        }
    }
    printf("}}" FRAME_END);
}

int main(int argc, char **argv)
{
    pipeline run = {"NOT_RUN", "NOT_RUN", "NOT_RUN", 0u, 0u, 0u, 0, NULL, {0}};
    require(geteuid() != 0u, "real non-root execution is mandatory");
    if (argc == 2 && strcmp(argv[1], "--self-check") == 0) self_check();
    else {
        if (argc == 2 && strcmp(argv[1], "--stdin") == 0) stdin_pipeline(&run);
        else if (argc == 3 && strcmp(argv[1], "--file") == 0) file_pipeline(&run, argv[2]);
        else require(0, "usage: --stdin | --file PATH | --self-check (no ABI selector)");
        report(&run);
        qfli_json_free(run.doc);
        run.doc = NULL;
        seed(&run.view, NULL);
    }
    require(fflush(stdout) == 0 && !ferror(stdout), "test report write failed");
    return 0;
}
