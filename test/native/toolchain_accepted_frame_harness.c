/* Test-only framing. This program never emits a driver accepted event. */
#include "../../native/toolchain/events/qfli_accepted_frame.h"
#include "../../native/toolchain/request/qfli_request_envelope.h"

#include <string.h>

#define SESSION "0123456789abcdef0123456789abcdef"
#define HASH SESSION SESSION

#if defined(__ANDROID__)

/* The unchanged harness is an NDK compile/link probe on these actual targets.
 * It has no Linux IO, allocation interposition or fake ABI selector. */
#if defined(__aarch64__) && !defined(__x86_64__)
#define PROBE_ABI "arm64-v8a"
#elif defined(__x86_64__) && !defined(__aarch64__)
#define PROBE_ABI "x86_64"
#else
#error "The accepted-frame Android probe requires actual arm64 or x86_64"
#endif

static const unsigned char probe_request[] =
    "{\"protocol\":\"qfli-toolchain/1\",\"sessionId\":\"" SESSION "\","
    "\"lease\":{\"packageName\":\"a.b\",\"longVersionCode\":\"1\","
    "\"abi\":\"" PROBE_ABI "\",\"manifestSha256\":\"" HASH "\"}}";
static const unsigned char probe_expected[] =
    "{\"protocol\":\"qfli-toolchain/1\",\"sessionId\":\"" SESSION "\","
    "\"seq\":1,\"event\":\"accepted\",\"lease\":{\"packageName\":\"a.b\","
    "\"longVersionCode\":\"1\",\"abi\":\"" PROBE_ABI "\","
    "\"manifestSha256\":\"" HASH "\"}}\n";

int main(void)
{
    qfli_json_doc *doc = NULL;
    qfli_request_envelope envelope = {0};
    unsigned char output[sizeof(probe_expected)];
    size_t written = SIZE_MAX;
    int correct;
    memset(output, 0xa5, sizeof(output));
    if (qfli_json_parse(probe_request, sizeof(probe_request) - 1u, &doc) != QFLI_JSON_OK)
        return 1;
    correct = qfli_request_envelope_check(doc, &envelope) == QFLI_REQUEST_ENVELOPE_OK &&
              envelope.abi != NULL && envelope.abi->kind == QFLI_JSON_STRING &&
              envelope.abi->length == sizeof(PROBE_ABI) - 1u &&
              memcmp(envelope.abi->text, PROBE_ABI, sizeof(PROBE_ABI) - 1u) == 0;
    correct = qfli_accepted_frame_encode(doc, output, sizeof(probe_expected) - 1u,
                                        &written) == QFLI_ACCEPTED_FRAME_OK && correct;
    qfli_json_free(doc);
    correct = correct && written == sizeof(probe_expected) - 1u &&
              memcmp(output, probe_expected, sizeof(probe_expected) - 1u) == 0 &&
              output[sizeof(probe_expected) - 1u] == 0xa5u;
    return correct ? 0 : 2;
}

#elif defined(__linux__) && defined(__x86_64__) && !defined(__aarch64__)

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#define FRAME_BEGIN "QFLI_ACCEPTED_FRAME_TEST/1\n"
#define FRAME_END "\nEND_QFLI_ACCEPTED_FRAME_TEST/1\n"
#define TEST_CAPACITY 1024u
#define GUARD 16u
#define POISON 0xa5u

static int encoding;
static size_t allocation_calls;
static size_t parser_calls;
static size_t envelope_calls;
static size_t encoder_calls;

/* Link-only test guards. All production objects retain their real imports. */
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
    if (encoding) ++allocation_calls;
    return __real_malloc(size);
}

void *__wrap_calloc(size_t count, size_t size)
{
    if (encoding) ++allocation_calls;
    return __real_calloc(count, size);
}

void *__wrap_realloc(void *pointer, size_t size)
{
    if (encoding) ++allocation_calls;
    return __real_realloc(pointer, size);
}

void __wrap_free(void *pointer)
{
    if (encoding) ++allocation_calls;
    __real_free(pointer);
}

void *__wrap_aligned_alloc(size_t alignment, size_t size)
{
    if (encoding) ++allocation_calls;
    return __real_aligned_alloc(alignment, size);
}

static void require(int condition, const char *message)
{
    if (!condition) {
        fprintf(stderr, "test accepted-frame harness: %s\n", message);
        exit(1);
    }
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

typedef struct {
    unsigned char bytes[TEST_CAPACITY];
    size_t length;
} test_frame;

static saved_doc save_doc(const qfli_json_doc *doc)
{
    saved_doc saved = {qfli_json_token_count(doc), NULL};
    require(saved.count != 0u, "parsed document has no root");
    saved.tokens = calloc(saved.count, sizeof(*saved.tokens));
    require(saved.tokens != NULL, "cannot snapshot document");
    for (size_t i = 0u; i < saved.count; ++i) {
        const qfli_json_token *token = qfli_json_token_at(doc, i);
        saved_token *item = &saved.tokens[i];
        require(token != NULL, "snapshot token absent");
        item->address = token;
        item->value = *token;
        if (token->length != 0u) {
            require(token->text != NULL, "nonempty token text absent");
            item->text = malloc(token->length);
            require(item->text != NULL, "cannot snapshot token bytes");
            memcpy(item->text, token->text, token->length);
        }
    }
    return saved;
}

static void same_doc(const qfli_json_doc *doc, const saved_doc *saved)
{
    require(qfli_json_token_count(doc) == saved->count, "document token count changed");
    for (size_t i = 0u; i < saved->count; ++i) {
        const qfli_json_token *token = qfli_json_token_at(doc, i);
        const saved_token *item = &saved->tokens[i];
        require(token != NULL && token == item->address &&
                token->kind == item->value.kind && token->parent == item->value.parent &&
                token->end == item->value.end && token->text == item->value.text &&
                token->length == item->value.length, "document identity/metadata changed");
        if (token->length != 0u)
            require(memcmp(token->text, item->text, token->length) == 0,
                    "document token bytes changed");
    }
}

static void release_saved(saved_doc *saved)
{
    for (size_t i = 0u; i < saved->count; ++i) free(saved->tokens[i].text);
    free(saved->tokens);
    saved->tokens = NULL;
    saved->count = 0u;
}

static void wipe(unsigned char *raw, size_t length)
{
    volatile unsigned char *bytes = raw;
    for (size_t i = 0u; i < length; ++i) bytes[i] = 0xd3u;
}

static qfli_json_result parse_destroy(unsigned char *raw, size_t length,
                                      qfli_json_doc **doc)
{
    qfli_json_result result;
    ++parser_calls;
    result = qfli_json_parse(raw, length, doc);
    wipe(raw, length);
    free(raw);
    require((result == QFLI_JSON_OK) == (*doc != NULL), "parser document contract");
    return result;
}

static qfli_json_doc *parse_copy(const unsigned char *source, size_t length)
{
    qfli_json_doc *doc = NULL;
    unsigned char *raw = malloc(length == 0u ? 1u : length);
    require(raw != NULL, "cannot allocate mutable parse input");
    if (length != 0u) memcpy(raw, source, length);
    require(parse_destroy(raw, length, &doc) == QFLI_JSON_OK, "lifetime input rejected");
    return doc;
}

static qfli_accepted_frame_result guarded_encode(const qfli_json_doc *doc,
    unsigned char *buffer, size_t capacity, size_t *written)
{
    qfli_accepted_frame_result result;
    require(!encoding, "nested encoder invocation");
    ++encoder_calls;
    encoding = 1;
    result = qfli_accepted_frame_encode(doc, buffer, capacity, written);
    encoding = 0;
    require(allocation_calls == 0u, "encoder allocated or freed storage");
    return result;
}

static int all_poison(const unsigned char *bytes, size_t length)
{
    for (size_t i = 0u; i < length; ++i) {
        if (bytes[i] != POISON) return 0;
    }
    return 1;
}

static void unchanged_failure(qfli_accepted_frame_result result,
    qfli_accepted_frame_result expected, size_t written, const unsigned char *storage)
{
    require(result == expected && written == 0u, "failure result or written count");
    require(all_poison(storage, TEST_CAPACITY + 2u * GUARD), "failure changed destination");
}

static void successful_bytes(const unsigned char *storage, size_t written,
                              const test_frame *frame)
{
    require(written == frame->length && memcmp(storage + GUARD, frame->bytes, written) == 0,
            "repeated/capacity encoding changed frame bytes");
    require(all_poison(storage, GUARD) &&
            all_poison(storage + GUARD + written, TEST_CAPACITY + GUARD - written),
            "encoder wrote outside output, including a NUL terminator");
}

static void null_arguments(const qfli_json_doc *doc, const saved_doc *saved)
{
    static const struct {
        int document;
        int buffer;
        int written;
        qfli_accepted_frame_result expected;
    } cases[] = {
        {1, 0, 1, QFLI_ACCEPTED_FRAME_INVALID_ARGUMENT},
        {1, 1, 0, QFLI_ACCEPTED_FRAME_INVALID_ARGUMENT},
        {1, 0, 0, QFLI_ACCEPTED_FRAME_INVALID_ARGUMENT},
        {0, 1, 1, QFLI_ACCEPTED_FRAME_PRE_REJECT},
        {0, 0, 1, QFLI_ACCEPTED_FRAME_INVALID_ARGUMENT},
        {0, 1, 0, QFLI_ACCEPTED_FRAME_INVALID_ARGUMENT},
        {0, 0, 0, QFLI_ACCEPTED_FRAME_INVALID_ARGUMENT}
    };
    for (size_t i = 0u; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        unsigned char storage[TEST_CAPACITY + 2u * GUARD];
        size_t written = SIZE_MAX;
        qfli_accepted_frame_result result;
        memset(storage, POISON, sizeof(storage));
        result = guarded_encode(cases[i].document ? doc : NULL,
            cases[i].buffer ? storage + GUARD : NULL, TEST_CAPACITY,
            cases[i].written ? &written : NULL);
        require(result == cases[i].expected, "NULL argument result/precedence");
        require(written == (cases[i].written ? 0u : SIZE_MAX), "NULL argument written count");
        require(all_poison(storage, sizeof(storage)), "NULL argument changed destination");
        same_doc(doc, saved);
    }
}

static int check_document(const qfli_json_doc *doc, const saved_doc *saved, test_frame *frame)
{
    qfli_request_envelope envelope = {0};
    qfli_request_envelope_result envelope_result;
    unsigned char storage[TEST_CAPACITY + 2u * GUARD];
    size_t written = SIZE_MAX;
    qfli_accepted_frame_result result;
    int valid;
    ++envelope_calls;
    envelope_result = qfli_request_envelope_check(doc, &envelope);
    require(envelope_result == QFLI_REQUEST_ENVELOPE_OK ||
            envelope_result == QFLI_REQUEST_ENVELOPE_PRE_REJECT, "unknown envelope result");
    valid = envelope_result == QFLI_REQUEST_ENVELOPE_OK;
    same_doc(doc, saved);
    memset(frame, 0, sizeof(*frame));
    memset(frame->bytes, POISON, sizeof(frame->bytes));
    memset(storage, POISON, sizeof(storage));
    /* Retain the actual destination, rather than a copy of encoded bytes,
     * across more encodes and document destruction in the lifetime checks. */
    result = guarded_encode(doc, valid ? frame->bytes : storage + GUARD,
                            TEST_CAPACITY, &written);
    same_doc(doc, saved);
    if (valid) {
        require(result == QFLI_ACCEPTED_FRAME_OK && written > 0u && written <= TEST_CAPACITY,
                "valid baseline encoding failed");
        frame->length = written;
        require(all_poison(frame->bytes + written, TEST_CAPACITY - written),
                "baseline encoder changed destination tail or appended NUL");
        require(frame->bytes[written - 1u] == '\n' &&
                memchr(frame->bytes, 0, written) == NULL &&
                memchr(frame->bytes, '\n', written - 1u) == NULL,
                "frame is not one LF-terminated non-NUL record");
    } else {
        unchanged_failure(result, QFLI_ACCEPTED_FRAME_PRE_REJECT, written, storage);
    }
    /* Includes zero, one byte short and exact capacity for every valid frame.
     * A parsed bad envelope still calls the encoder to prove its own recheck. */
    for (size_t capacity = 0u; capacity <= frame->length; ++capacity) {
        memset(storage, POISON, sizeof(storage));
        written = SIZE_MAX;
        result = guarded_encode(doc, storage + GUARD, capacity, &written);
        same_doc(doc, saved);
        if (!valid) unchanged_failure(result, QFLI_ACCEPTED_FRAME_PRE_REJECT, written, storage);
        else if (capacity < frame->length)
            unchanged_failure(result, QFLI_ACCEPTED_FRAME_NO_SPACE, written, storage);
        else {
            require(result == QFLI_ACCEPTED_FRAME_OK, "exact capacity rejected");
            successful_bytes(storage, written, frame);
        }
    }
    null_arguments(doc, saved);
    return valid;
}

static void repeat_frame(const qfli_json_doc *doc, const saved_doc *saved,
                           const test_frame *frame)
{
    unsigned char storage[TEST_CAPACITY + 2u * GUARD];
    size_t written = SIZE_MAX;
    memset(storage, POISON, sizeof(storage));
    require(guarded_encode(doc, storage + GUARD, frame->length, &written) ==
            QFLI_ACCEPTED_FRAME_OK, "retained document rejected");
    same_doc(doc, saved);
    successful_bytes(storage, written, frame);
}

static void churn(void)
{
    unsigned char *bytes = malloc((size_t)QFLI_JSON_MAX_INPUT + 1u);
    require(bytes != NULL, "cannot churn freed parser storage");
    wipe(bytes, (size_t)QFLI_JSON_MAX_INPUT + 1u);
    free(bytes);
}

static void same_frame(const test_frame *frame, const test_frame *saved)
{
    require(frame->length == saved->length &&
            memcmp(frame->bytes, saved->bytes, saved->length) == 0,
            "caller-owned output changed after document free or another encoding");
}

static void self_check(void)
{
    static const unsigned char a[] =
        "{\"protocol\":\"qfli-toolchain/1\",\"sessionId\":\"" SESSION "\","
        "\"lease\":{\"packageName\":\"a.b\",\"longVersionCode\":\"1\","
        "\"abi\":\"x86_64\",\"manifestSha256\":\"" HASH "\"}}";
    static const unsigned char b[] =
        "{\"options\":{\"lease\":null},\"protocol\":\"qfli-toolchain/1\","
        "\"sessionId\":\"ffffffffffffffffffffffffffffffff\",\"lease\":{"
        "\"manifestSha256\":\"" HASH "\",\"abi\":\"x86_64\","
        "\"longVersionCode\":\"9223372036854775807\",\"packageName\":\"Com.Other_2.App\"}}";
    for (size_t order = 0u; order < 2u; ++order) {
        qfli_json_doc *docs[2] = {parse_copy(a, sizeof(a) - 1u), parse_copy(b, sizeof(b) - 1u)};
        saved_doc saved[2] = {save_doc(docs[0]), save_doc(docs[1])};
        test_frame frames[2];
        test_frame copies[2];
        require(qfli_json_token_at(docs[0], 0u) != qfli_json_token_at(docs[1], 0u),
                "two live documents share token storage");
        require(check_document(docs[0], &saved[0], &frames[0]) &&
                check_document(docs[1], &saved[1], &frames[1]), "lifetime envelope rejected");
        copies[0] = frames[0];
        copies[1] = frames[1];
        require(frames[0].length != frames[1].length ||
                memcmp(frames[0].bytes, frames[1].bytes, frames[0].length) != 0,
                "different correlation fixtures produced the same frame");
        for (size_t iteration = 0u; iteration < 32u; ++iteration) {
            repeat_frame(docs[0], &saved[0], &frames[0]);
            repeat_frame(docs[1], &saved[1], &frames[1]);
            same_doc(docs[0], &saved[0]);
            same_doc(docs[1], &saved[1]);
        }
        qfli_json_free(docs[order]);
        docs[order] = NULL;
        release_saved(&saved[order]);
        churn();
        same_frame(&frames[0], &copies[0]);
        same_frame(&frames[1], &copies[1]);
        repeat_frame(docs[1u - order], &saved[1u - order], &frames[1u - order]);
        release_saved(&saved[1u - order]);
        qfli_json_free(docs[1u - order]);
        churn();
        same_frame(&frames[0], &copies[0]);
        same_frame(&frames[1], &copies[1]);
    }
    printf(FRAME_BEGIN "{\"self_check\":\"OK\",\"iterations\":32,\"free_orders\":2,"
           "\"documents\":4,\"null_checks_per_document\":7,\"allocations\":%zu}" FRAME_END,
           allocation_calls);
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

static void stdin_case(void)
{
    size_t length = 0u;
    size_t capacity = (size_t)QFLI_JSON_MAX_INPUT + 1u;
    unsigned char *raw = malloc(capacity);
    qfli_json_doc *doc = NULL;
    qfli_json_result parsed;
    test_frame frame = {{0}, 0u};
    int valid = 0;
    require(raw != NULL, "cannot allocate stdin buffer");
    while (length < capacity) {
        size_t count = fread(raw + length, 1u, capacity - length, stdin);
        length += count;
        if (count == 0u) {
            require(!ferror(stdin), "stdin read failed");
            break;
        }
    }
    require(fgetc(stdin) == EOF && !ferror(stdin), "fixture exceeds bounded harness input");
    parsed = parse_destroy(raw, length, &doc);
    if (parsed == QFLI_JSON_OK) {
        saved_doc saved = save_doc(doc);
        test_frame copy;
        valid = check_document(doc, &saved, &frame);
        copy = frame;
        release_saved(&saved);
        qfli_json_free(doc);
        churn();
        same_frame(&frame, &copy);
    }
    /* Calls count direct harness invocations, excluding the encoder's internal
     * checker call. The object import audit requires that real checker import. */
    printf(FRAME_BEGIN "{\"parser\":\"%s\",\"envelope\":\"%s\",\"encoder\":\"%s\","
           "\"calls\":{\"parser\":%zu,\"envelope\":%zu,\"encoder\":%zu},"
           "\"raw_destroyed\":true,\"document_checked\":%s,\"lifetime_checked\":%s,"
           "\"allocations\":%zu,\"capacity_checks\":%zu,\"null_checks\":%u,"
           "\"written\":%zu,\"frame_hex\":\"",
           json_name(parsed), parsed != QFLI_JSON_OK ? "NOT_RUN" : valid ? "OK" : "PRE_REJECT",
           parsed != QFLI_JSON_OK ? "NOT_RUN" : valid ? "OK" : "PRE_REJECT",
           parser_calls, envelope_calls, encoder_calls, parsed == QFLI_JSON_OK ? "true" : "false",
           valid ? "true" : "false", allocation_calls,
           parsed == QFLI_JSON_OK ? frame.length + 1u : 0u, parsed == QFLI_JSON_OK ? 7u : 0u,
           frame.length);
    for (size_t i = 0u; i < frame.length; ++i) printf("%02x", (unsigned int)frame.bytes[i]);
    printf("\"}" FRAME_END);
}

int main(int argc, char **argv)
{
    require(geteuid() != 0, "actual hosted non-root execution is mandatory");
    require(argc == 2, "use --stdin or --self-check");
    if (strcmp(argv[1], "--stdin") == 0) stdin_case();
    else if (strcmp(argv[1], "--self-check") == 0) self_check();
    else require(0, "unknown harness mode");
    require(fflush(stdout) == 0 && !ferror(stdout), "test report write failed");
    return 0;
}

#else
#error "Run on actual hosted Linux x86_64 or compile with the actual Android NDK"
#endif
