/* Test-only byte reports. This is not a driver or event-writer state machine. */
#include "../../native/toolchain/events/qfli_terminal_frame.h"
#include "../../native/toolchain/events/qfli_accepted_frame.h"
#include "../../native/toolchain/request/qfli_request_envelope.h"

#include <string.h>

#define SESSION "0123456789abcdef0123456789abcdef"
#define HASH SESSION SESSION

#if defined(__ANDROID__)

#if defined(__aarch64__) && !defined(__x86_64__)
#define PROBE_ABI "arm64-v8a"
#elif defined(__x86_64__) && !defined(__aarch64__)
#define PROBE_ABI "x86_64"
#else
#error "The terminal-frame Android probe requires actual arm64 or x86_64"
#endif

/* The same harness links both constructors and the unchanged production
 * parser/envelope/accepted encoder. CI does not execute this Android branch. */
static const unsigned char probe_request[] =
    "{\"protocol\":\"qfli-toolchain/1\",\"sessionId\":\"" SESSION "\","
    "\"lease\":{\"packageName\":\"a.b\",\"longVersionCode\":\"1\","
    "\"abi\":\"" PROBE_ABI "\",\"manifestSha256\":\"" HASH "\"}}";
static const unsigned char accepted_expected[] =
    "{\"protocol\":\"qfli-toolchain/1\",\"sessionId\":\"" SESSION "\","
    "\"seq\":1,\"event\":\"accepted\",\"lease\":{\"packageName\":\"a.b\","
    "\"longVersionCode\":\"1\",\"abi\":\"" PROBE_ABI "\","
    "\"manifestSha256\":\"" HASH "\"}}\n";
static const unsigned char done_expected[] =
    "{\"protocol\":\"qfli-toolchain/1\",\"sessionId\":\"" SESSION "\","
    "\"seq\":2,\"event\":\"done\",\"exitCode\":0,\"outputTruncated\":false}\n";
static const unsigned char error_expected[] =
    "{\"protocol\":\"qfli-toolchain/1\",\"sessionId\":\"" SESSION "\","
    "\"seq\":8192,\"event\":\"error\",\"code\":\"internal\","
    "\"text\":\"\\u0000\\n\xf0\x9f\x98\x80\",\"exitCode\":255,\"outputTruncated\":true}\n";

int main(void)
{
    static const unsigned char text[] = {0u, '\n', 0xf0u, 0x9fu, 0x98u, 0x80u};
    qfli_json_doc *doc = NULL;
    qfli_request_envelope envelope = {0};
    unsigned char accepted[sizeof(accepted_expected)];
    unsigned char done[sizeof(done_expected)];
    unsigned char error[sizeof(error_expected)];
    size_t accepted_written = SIZE_MAX;
    size_t done_written = SIZE_MAX;
    size_t error_written = SIZE_MAX;
    int correct;
    memset(accepted, 0xa5, sizeof(accepted));
    memset(done, 0xa5, sizeof(done));
    memset(error, 0xa5, sizeof(error));
    if (qfli_json_parse(probe_request, sizeof(probe_request) - 1u, &doc) != QFLI_JSON_OK)
        return 1;
    correct = qfli_request_envelope_check(doc, &envelope) == QFLI_REQUEST_ENVELOPE_OK &&
              envelope.abi != NULL && envelope.abi->length == sizeof(PROBE_ABI) - 1u &&
              memcmp(envelope.abi->text, PROBE_ABI, sizeof(PROBE_ABI) - 1u) == 0;
    correct = (qfli_accepted_frame_encode(doc, accepted, sizeof(accepted) - 1u,
               &accepted_written) == QFLI_ACCEPTED_FRAME_OK) && correct;
    correct = (qfli_terminal_frame_done(doc, 2u, 0u, 0, done, sizeof(done) - 1u,
               &done_written) == QFLI_TERMINAL_FRAME_OK) && correct;
    correct = (qfli_terminal_frame_error(doc, 8192u, QFLI_TERMINAL_INTERNAL,
               text, sizeof(text), 255u, 1, error, sizeof(error) - 1u,
               &error_written) == QFLI_TERMINAL_FRAME_OK) && correct;
    qfli_json_free(doc);
    correct = correct && accepted_written == sizeof(accepted_expected) - 1u &&
              done_written == sizeof(done_expected) - 1u &&
              error_written == sizeof(error_expected) - 1u &&
              memcmp(accepted, accepted_expected, accepted_written) == 0 &&
              memcmp(done, done_expected, done_written) == 0 &&
              memcmp(error, error_expected, error_written) == 0 &&
              accepted[sizeof(accepted) - 1u] == 0xa5u &&
              done[sizeof(done) - 1u] == 0xa5u && error[sizeof(error) - 1u] == 0xa5u;
    return correct ? 0 : 2;
}

#elif defined(__linux__) && defined(__x86_64__) && !defined(__aarch64__)

#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#define FRAME_BEGIN "QFLI_TERMINAL_FRAME_TEST/1\n"
#define FRAME_END "\nEND_QFLI_TERMINAL_FRAME_TEST/1\n"
#define FRAME_CAPACITY 32768u
#define GUARD 16u
#define STORAGE_SIZE (FRAME_CAPACITY + 2u * GUARD)
#define POISON 0xa5u

static int encoding;
static size_t allocation_calls;
static size_t parser_calls;
static size_t envelope_calls;
static size_t accepted_calls;
static size_t done_calls;
static size_t error_calls;

/* Link-only guards; no production preprocessing hooks or function remaps. */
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
        fprintf(stderr, "test terminal-frame harness: %s\n", message);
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
    unsigned char *storage;
    unsigned char *saved;
    size_t storage_length;
    const unsigned char *bytes;
    size_t length;
} text_fixture;

typedef struct {
    int error;
    uint32_t seq;
    unsigned int exit_code;
    int truncated;
    qfli_terminal_error_code code;
    const unsigned char *text;
    size_t text_length;
} terminal_input;

typedef struct {
    unsigned char storage[STORAGE_SIZE];
    size_t length;
} test_frame;

typedef struct {
    qfli_terminal_frame_result result;
    size_t capacity_checks;
    size_t null_checks;
    int envelope_ok;
} case_result;

static const qfli_terminal_error_code error_codes[] = {
    QFLI_TERMINAL_BAD_REQUEST, QFLI_TERMINAL_UNSUPPORTED_ACTION,
    QFLI_TERMINAL_UNSUPPORTED_LANGUAGE, QFLI_TERMINAL_MANIFEST_INVALID,
    QFLI_TERMINAL_SIGNATURE_MISMATCH, QFLI_TERMINAL_PACKAGE_CHANGED,
    QFLI_TERMINAL_ABI_UNSUPPORTED, QFLI_TERMINAL_TOOLCHAIN_UNAVAILABLE,
    QFLI_TERMINAL_BUSY, QFLI_TERMINAL_PAYLOAD_TOO_LARGE,
    QFLI_TERMINAL_PAYLOAD_INTEGRITY, QFLI_TERMINAL_INSUFFICIENT_SPACE,
    QFLI_TERMINAL_COMPILE_FAILED, QFLI_TERMINAL_RUN_FAILED,
    QFLI_TERMINAL_OUTPUT_LIMIT, QFLI_TERMINAL_PROTOCOL_ERROR,
    QFLI_TERMINAL_TIMEOUT, QFLI_TERMINAL_CANCELLED, QFLI_TERMINAL_INTERNAL
};

static void wipe(unsigned char *bytes, size_t length)
{
    volatile unsigned char *target = bytes;
    for (size_t i = 0u; i < length; ++i) target[i] = 0xd3u;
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

static qfli_json_doc *parse_copy(const unsigned char *bytes, size_t length)
{
    unsigned char *raw = malloc(length == 0u ? 1u : length);
    qfli_json_doc *doc = NULL;
    require(raw != NULL, "cannot allocate mutable parse input");
    if (length != 0u) memcpy(raw, bytes, length);
    require(parse_destroy(raw, length, &doc) == QFLI_JSON_OK, "self-check parse failed");
    return doc;
}

static saved_doc save_doc(const qfli_json_doc *doc)
{
    saved_doc saved = {qfli_json_token_count(doc), NULL};
    require(saved.count != 0u, "document has no root");
    saved.tokens = calloc(saved.count, sizeof(*saved.tokens));
    require(saved.tokens != NULL, "cannot snapshot tokens");
    for (size_t i = 0u; i < saved.count; ++i) {
        const qfli_json_token *token = qfli_json_token_at(doc, i);
        saved_token *item = &saved.tokens[i];
        require(token != NULL, "snapshot token absent");
        item->address = token;
        item->value = *token;
        if (token->length != 0u) {
            require(token->text != NULL, "nonempty token has no text");
            item->text = malloc(token->length);
            require(item->text != NULL, "cannot snapshot token bytes");
            memcpy(item->text, token->text, token->length);
        }
    }
    return saved;
}

static void same_doc(const qfli_json_doc *doc, const saved_doc *saved)
{
    require(qfli_json_token_count(doc) == saved->count, "token count changed");
    for (size_t i = 0u; i < saved->count; ++i) {
        const qfli_json_token *token = qfli_json_token_at(doc, i);
        const saved_token *item = &saved->tokens[i];
        require(token != NULL && token == item->address &&
                token->kind == item->value.kind && token->parent == item->value.parent &&
                token->end == item->value.end && token->text == item->value.text &&
                token->length == item->value.length, "document identity/metadata changed");
        if (token->length != 0u)
            require(memcmp(token->text, item->text, token->length) == 0,
                    "document bytes changed");
    }
}

static void release_saved(saved_doc *saved)
{
    for (size_t i = 0u; i < saved->count; ++i) free(saved->tokens[i].text);
    free(saved->tokens);
    saved->tokens = NULL;
    saved->count = 0u;
}

static text_fixture make_text(const unsigned char *bytes, size_t length)
{
    text_fixture fixture = {0};
    require(length <= 4097u, "text fixture exceeds bounded input");
    fixture.storage_length = length + 2u * GUARD + 1u;
    fixture.storage = malloc(fixture.storage_length);
    fixture.saved = malloc(fixture.storage_length);
    require(fixture.storage != NULL && fixture.saved != NULL, "cannot allocate text fixture");
    memset(fixture.storage, POISON, fixture.storage_length);
    if (length != 0u) memcpy(fixture.storage + GUARD, bytes, length);
    memcpy(fixture.saved, fixture.storage, fixture.storage_length);
    fixture.bytes = fixture.storage + GUARD;
    fixture.length = length;
    return fixture;
}

static void same_text(const text_fixture *fixture)
{
    if (fixture->storage != NULL)
        require(memcmp(fixture->storage, fixture->saved, fixture->storage_length) == 0,
                "text or its guards changed");
}

static void release_text(text_fixture *fixture)
{
    same_text(fixture);
    if (fixture->storage != NULL) wipe(fixture->storage, fixture->storage_length);
    free(fixture->storage);
    free(fixture->saved);
    fixture->storage = NULL;
    fixture->saved = NULL;
    fixture->bytes = NULL;
}

static void init_frame(test_frame *frame)
{
    memset(frame->storage, POISON, sizeof(frame->storage));
    frame->length = 0u;
}

static void frame_guards(const test_frame *frame, const unsigned char *poison)
{
    require(frame->length <= FRAME_CAPACITY, "frame exceeds storage");
    require(memcmp(frame->storage, poison, GUARD) == 0 &&
            memcmp(frame->storage + GUARD + frame->length, poison,
                   FRAME_CAPACITY + GUARD - frame->length) == 0,
            "output guard/tail changed or NUL terminator appended");
}

static void same_frame(const test_frame *frame, const test_frame *saved)
{
    require(frame->length == saved->length &&
            memcmp(frame->storage, saved->storage, sizeof(frame->storage)) == 0,
            "caller-owned output changed after repeat or input release");
}

static qfli_terminal_frame_result construct(const terminal_input *input,
    const qfli_json_doc *doc, unsigned char *buffer, size_t capacity, size_t *written)
{
    qfli_terminal_frame_result result;
    require(!encoding, "nested constructor invocation");
    encoding = 1;
    if (input->error) {
        ++error_calls;
        result = qfli_terminal_frame_error(doc, input->seq, input->code, input->text,
            input->text_length, input->exit_code, input->truncated, buffer, capacity, written);
    } else {
        ++done_calls;
        result = qfli_terminal_frame_done(doc, input->seq, input->exit_code,
            input->truncated, buffer, capacity, written);
    }
    encoding = 0;
    require(allocation_calls == 0u, "constructor allocated or freed memory");
    return result;
}

static void unchanged_failure(qfli_terminal_frame_result actual,
    qfli_terminal_frame_result expected, size_t written, const test_frame *frame,
    const unsigned char *poison)
{
    require(actual == expected && written == 0u, "failure status or written count changed");
    require(memcmp(frame->storage, poison, sizeof(frame->storage)) == 0,
            "failure changed any destination byte");
}

static void accepted_frame(const qfli_json_doc *doc, int valid, test_frame *frame,
                           const unsigned char *poison)
{
    qfli_accepted_frame_result result;
    size_t written = SIZE_MAX;
    init_frame(frame);
    ++accepted_calls;
    require(!encoding, "nested accepted encoding");
    encoding = 1;
    result = qfli_accepted_frame_encode(doc, frame->storage + GUARD, FRAME_CAPACITY, &written);
    encoding = 0;
    require(allocation_calls == 0u, "accepted constructor allocated or freed memory");
    if (valid) {
        require(result == QFLI_ACCEPTED_FRAME_OK && written > 0u &&
                written <= FRAME_CAPACITY, "real accepted constructor rejected envelope");
        frame->length = written;
        frame_guards(frame, poison);
    } else {
        require(result == QFLI_ACCEPTED_FRAME_PRE_REJECT && written == 0u &&
                memcmp(frame->storage, poison, sizeof(frame->storage)) == 0,
                "real accepted constructor did not reject envelope silently");
    }
}

static void null_arguments(const qfli_json_doc *doc, const saved_doc *saved,
    const terminal_input *input, const text_fixture *text, const unsigned char *poison)
{
    static const struct {
        int doc;
        int buffer;
        int written;
    } cases[] = {{1, 0, 1}, {1, 1, 0}, {1, 0, 0}, {0, 1, 1},
                 {0, 0, 1}, {0, 1, 0}, {0, 0, 0}};
    for (size_t i = 0u; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        test_frame output;
        size_t written = SIZE_MAX;
        qfli_terminal_frame_result result;
        qfli_terminal_frame_result expected =
            cases[i].buffer && cases[i].written ? QFLI_TERMINAL_FRAME_PRE_REJECT :
                                                 QFLI_TERMINAL_FRAME_INVALID_ARGUMENT;
        init_frame(&output);
        result = construct(input, cases[i].doc ? doc : NULL,
            cases[i].buffer ? output.storage + GUARD : NULL, FRAME_CAPACITY,
            cases[i].written ? &written : NULL);
        require(result == expected, "NULL output/document precedence changed");
        require(written == (cases[i].written ? 0u : SIZE_MAX), "NULL written handling changed");
        require(memcmp(output.storage, poison, sizeof(output.storage)) == 0,
                "NULL argument failure changed destination");
        same_doc(doc, saved);
        same_text(text);
    }
}

static case_result check_document(const qfli_json_doc *doc, const saved_doc *saved,
    const terminal_input *input, const text_fixture *text, int sweep,
    test_frame *frame, test_frame *accepted)
{
    unsigned char poison[STORAGE_SIZE];
    qfli_request_envelope envelope = {0};
    qfli_request_envelope_result checked;
    size_t written = SIZE_MAX;
    case_result result = {QFLI_TERMINAL_FRAME_INVALID_ARGUMENT, 0u, 7u, 0};
    memset(poison, POISON, sizeof(poison));
    ++envelope_calls;
    checked = qfli_request_envelope_check(doc, &envelope);
    require(checked == QFLI_REQUEST_ENVELOPE_OK || checked == QFLI_REQUEST_ENVELOPE_PRE_REJECT,
            "unknown envelope result");
    result.envelope_ok = checked == QFLI_REQUEST_ENVELOPE_OK;
    same_doc(doc, saved);
    accepted_frame(doc, result.envelope_ok, accepted, poison);
    same_doc(doc, saved);
    init_frame(frame);
    result.result = construct(input, doc, frame->storage + GUARD, FRAME_CAPACITY, &written);
    same_doc(doc, saved);
    same_text(text);
    if (result.result == QFLI_TERMINAL_FRAME_OK) {
        require(result.envelope_ok && written > 0u && written <= FRAME_CAPACITY,
                "terminal success without envelope or bounded bytes");
        frame->length = written;
        frame_guards(frame, poison);
        require(frame->storage[GUARD + written - 1u] == '\n' &&
                memchr(frame->storage + GUARD, 0, written) == NULL &&
                memchr(frame->storage + GUARD, '\n', written - 1u) == NULL,
                "terminal output is not one non-NUL LF-terminated record");
        result.capacity_checks = sweep ? frame->length + 1u : 4u;
    } else {
        require(result.result == QFLI_TERMINAL_FRAME_PRE_REJECT ||
                result.result == QFLI_TERMINAL_FRAME_INVALID_ARGUMENT,
                "full-sized baseline returned unexpected result");
        unchanged_failure(result.result, result.result, written, frame, poison);
        result.capacity_checks = 2u;
    }
    for (size_t i = 0u; i < result.capacity_checks; ++i) {
        test_frame output;
        size_t capacity;
        qfli_terminal_frame_result actual;
        if (result.result != QFLI_TERMINAL_FRAME_OK) capacity = i == 0u ? 0u : FRAME_CAPACITY;
        else if (sweep) capacity = i;
        else {
            const size_t boundaries[] = {0u, frame->length - 1u, frame->length, frame->length + 1u};
            capacity = boundaries[i];
        }
        init_frame(&output);
        written = SIZE_MAX;
        actual = construct(input, doc, output.storage + GUARD, capacity, &written);
        same_doc(doc, saved);
        same_text(text);
        if (result.result != QFLI_TERMINAL_FRAME_OK)
            unchanged_failure(actual, result.result, written, &output, poison);
        else if (capacity < frame->length)
            unchanged_failure(actual, QFLI_TERMINAL_FRAME_NO_SPACE, written, &output, poison);
        else {
            require(actual == QFLI_TERMINAL_FRAME_OK && written == frame->length,
                    "exact/ample capacity rejected or returned wrong length");
            output.length = written;
            frame_guards(&output, poison);
            same_frame(&output, frame);
        }
    }
    null_arguments(doc, saved, input, text, poison);
    return result;
}

static void repeat_frame(const qfli_json_doc *doc, const saved_doc *saved,
    const terminal_input *input, const text_fixture *text, const test_frame *expected)
{
    test_frame output;
    size_t written = SIZE_MAX;
    init_frame(&output);
    require(construct(input, doc, output.storage + GUARD, expected->length, &written) ==
            QFLI_TERMINAL_FRAME_OK, "repeat constructor rejected a retained document");
    output.length = written;
    same_doc(doc, saved);
    same_text(text);
    same_frame(&output, expected);
}

static void churn(void)
{
    unsigned char *bytes = malloc((size_t)QFLI_JSON_MAX_INPUT + 1u);
    require(bytes != NULL, "cannot churn freed input storage");
    wipe(bytes, (size_t)QFLI_JSON_MAX_INPUT + 1u);
    free(bytes);
}

static void self_check(void)
{
    static const unsigned char a[] =
        "{\"protocol\":\"qfli-toolchain/1\",\"sessionId\":\"" SESSION "\","
        "\"lease\":{\"packageName\":\"a.b\",\"longVersionCode\":\"1\","
        "\"abi\":\"x86_64\",\"manifestSha256\":\"" HASH "\"}}";
    static const unsigned char b[] =
        "{\"options\":{\"sessionId\":null},\"protocol\":\"qfli-toolchain/1\","
        "\"sessionId\":\"ffffffffffffffffffffffffffffffff\",\"lease\":{"
        "\"manifestSha256\":\"" HASH "\",\"abi\":\"x86_64\","
        "\"longVersionCode\":\"9223372036854775807\",\"packageName\":\"Com.Other_2.App\"}}";
    static const unsigned char words[] = {0u, '"', '\\', '\n', 0xf0u, 0x9fu, 0x98u, 0x80u};
    for (size_t order = 0u; order < 2u; ++order) {
        qfli_json_doc *docs[2] = {parse_copy(a, sizeof(a) - 1u), parse_copy(b, sizeof(b) - 1u)};
        saved_doc saved[2] = {save_doc(docs[0]), save_doc(docs[1])};
        text_fixture texts[2] = {make_text(words, sizeof(words)), make_text(words, sizeof(words))};
        text_fixture empty = {0};
        terminal_input done[2];
        terminal_input error[2];
        test_frame frames[2][3];
        test_frame copies[2][3];
        require(qfli_json_token_at(docs[0], 0u) != qfli_json_token_at(docs[1], 0u),
                "two live documents share tokens");
        for (size_t i = 0u; i < 2u; ++i) {
            test_frame duplicate_accepted;
            case_result checked;
            done[i] = (terminal_input){0, 2u, 0u, 0, QFLI_TERMINAL_BAD_REQUEST, NULL, 0u};
            error[i] = (terminal_input){1, 8192u, 255u, 1, QFLI_TERMINAL_INTERNAL,
                                      texts[i].bytes, texts[i].length};
            checked = check_document(docs[i], &saved[i], &done[i], &empty, 1,
                                     &frames[i][0], &frames[i][2]);
            require(checked.result == QFLI_TERMINAL_FRAME_OK, "self-check done failed");
            checked = check_document(docs[i], &saved[i], &error[i], &texts[i], 1,
                                     &frames[i][1], &duplicate_accepted);
            require(checked.result == QFLI_TERMINAL_FRAME_OK, "self-check error failed");
            same_frame(&frames[i][2], &duplicate_accepted);
            for (size_t kind = 0u; kind < 3u; ++kind) copies[i][kind] = frames[i][kind];
        }
        require(frames[0][0].length != frames[1][0].length ||
                memcmp(frames[0][0].storage, frames[1][0].storage,
                       sizeof(frames[0][0].storage)) != 0, "distinct session correlation lost");
        for (size_t iteration = 0u; iteration < 32u; ++iteration) {
            for (size_t i = 0u; i < 2u; ++i) {
                /* Reversing terminal kinds and jumping seq proves no hidden
                 * constructor state; it does not prove writer ordering. */
                repeat_frame(docs[i], &saved[i], &error[i], &texts[i], &frames[i][1]);
                repeat_frame(docs[i], &saved[i], &done[i], &empty, &frames[i][0]);
            }
        }
        release_saved(&saved[order]);
        qfli_json_free(docs[order]);
        release_text(&texts[order]);
        churn();
        for (size_t i = 0u; i < 2u; ++i)
            for (size_t kind = 0u; kind < 3u; ++kind) same_frame(&frames[i][kind], &copies[i][kind]);
        repeat_frame(docs[1u - order], &saved[1u - order], &error[1u - order],
                     &texts[1u - order], &frames[1u - order][1]);
        repeat_frame(docs[1u - order], &saved[1u - order], &done[1u - order], &empty,
                     &frames[1u - order][0]);
        release_text(&texts[1u - order]);
        release_saved(&saved[1u - order]);
        qfli_json_free(docs[1u - order]);
        churn();
        for (size_t i = 0u; i < 2u; ++i)
            for (size_t kind = 0u; kind < 3u; ++kind) same_frame(&frames[i][kind], &copies[i][kind]);
    }
    printf(FRAME_BEGIN "{\"self_check\":\"OK\",\"documents\":4,\"free_orders\":2,"
           "\"iterations\":32,\"constructors\":2,\"allocations\":%zu}" FRAME_END, allocation_calls);
}

static uintmax_t unsigned_argument(const char *text, uintmax_t maximum)
{
    uintmax_t result = 0u;
    require(*text != '\0', "empty integer argument");
    for (const char *p = text; *p != '\0'; ++p) {
        unsigned int digit;
        require(*p >= '0' && *p <= '9', "non-decimal integer argument");
        digit = (unsigned int)(*p - '0');
        require((uintmax_t)digit <= maximum && result <= (maximum - digit) / 10u,
                "integer argument outside harness bounds");
        result = result * 10u + digit;
    }
    return result;
}

static int signed_argument(const char *text)
{
    int negative = *text == '-';
    uintmax_t magnitude = unsigned_argument(text + negative,
        negative ? (uintmax_t)INT_MAX + 1u : (uintmax_t)INT_MAX);
    if (negative && magnitude == (uintmax_t)INT_MAX + 1u) return INT_MIN;
    return negative ? -(int)magnitude : (int)magnitude;
}

static unsigned int hex_digit(char character)
{
    if (character >= '0' && character <= '9') return (unsigned int)(character - '0');
    if (character >= 'a' && character <= 'f') return (unsigned int)(character - 'a') + 10u;
    require(0, "non-lowercase-hex fixture text");
    return 0u;
}

static text_fixture text_argument(const char *argument)
{
    size_t length;
    unsigned char bytes[4097u];
    if (strncmp(argument, "null:", 5u) == 0) {
        text_fixture fixture = {0};
        fixture.length = (size_t)unsigned_argument(argument + 5u, SIZE_MAX);
        return fixture;
    }
    length = strlen(argument);
    require(length <= 2u * sizeof(bytes) && length % 2u == 0u, "hex text fixture length");
    for (size_t i = 0u; i < length / 2u; ++i)
        bytes[i] = (unsigned char)(16u * hex_digit(argument[2u * i]) + hex_digit(argument[2u * i + 1u]));
    return make_text(bytes, length / 2u);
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

static const char *terminal_name(qfli_terminal_frame_result result)
{
    switch (result) {
    case QFLI_TERMINAL_FRAME_OK: return "OK";
    case QFLI_TERMINAL_FRAME_PRE_REJECT: return "PRE_REJECT";
    case QFLI_TERMINAL_FRAME_NO_SPACE: return "NO_SPACE";
    case QFLI_TERMINAL_FRAME_INVALID_ARGUMENT: return "INVALID_ARGUMENT";
    }
    require(0, "unknown terminal result");
    return "UNKNOWN";
}

static void print_hex(const test_frame *frame)
{
    for (size_t i = 0u; i < frame->length; ++i)
        printf("%02x", (unsigned int)frame->storage[GUARD + i]);
}

static void stdin_case(char **argv)
{
    size_t length = 0u;
    size_t limit = (size_t)QFLI_JSON_MAX_INPUT + 1u;
    unsigned char *raw = malloc(limit);
    qfli_json_doc *doc = NULL;
    qfli_json_result parsed;
    terminal_input input;
    text_fixture text = text_argument(argv[7]);
    int code = signed_argument(argv[6]);
    int sweep = (int)unsigned_argument(argv[8], 1u);
    test_frame frame;
    test_frame accepted;
    case_result result = {QFLI_TERMINAL_FRAME_INVALID_ARGUMENT, 0u, 0u, 0};
    require(strcmp(argv[2], "done") == 0 || strcmp(argv[2], "error") == 0, "unknown constructor");
    input = (terminal_input){strcmp(argv[2], "error") == 0,
        (uint32_t)unsigned_argument(argv[3], UINT32_MAX),
        (unsigned int)unsigned_argument(argv[4], UINT_MAX), signed_argument(argv[5]),
        code >= 0 && (size_t)code < sizeof(error_codes) / sizeof(error_codes[0]) ?
            error_codes[(size_t)code] : (qfli_terminal_error_code)code,
        text.bytes, text.length};
    require(raw != NULL, "cannot allocate bounded request input");
    while (length < limit) {
        size_t count = fread(raw + length, 1u, limit - length, stdin);
        length += count;
        if (count == 0u) {
            require(!ferror(stdin), "request input read failed");
            break;
        }
    }
    require(fgetc(stdin) == EOF && !ferror(stdin), "request fixture exceeds bounded input");
    init_frame(&frame);
    init_frame(&accepted);
    parsed = parse_destroy(raw, length, &doc);
    if (parsed == QFLI_JSON_OK) {
        saved_doc saved = save_doc(doc);
        test_frame frame_copy;
        test_frame accepted_copy;
        result = check_document(doc, &saved, &input, &text, sweep, &frame, &accepted);
        frame_copy = frame;
        accepted_copy = accepted;
        release_text(&text);
        churn();
        same_frame(&frame, &frame_copy);
        same_frame(&accepted, &accepted_copy);
        same_doc(doc, &saved);
        release_saved(&saved);
        qfli_json_free(doc);
        churn();
        same_frame(&frame, &frame_copy);
        same_frame(&accepted, &accepted_copy);
    } else release_text(&text);
    /* These are direct harness stage counts. The terminal object's required
     * real checker import is separately audited without hooks/remapping. */
    printf(FRAME_BEGIN "{\"parser\":\"%s\",\"envelope\":\"%s\",\"accepted\":\"%s\",\"terminal\":\"%s\","
           "\"calls\":{\"parser\":%zu,\"envelope\":%zu,\"accepted\":%zu,\"done\":%zu,\"error\":%zu},"
           "\"raw_destroyed\":true,\"document_checked\":%s,\"text_checked\":%s,"
           "\"lifetime_checked\":%s,\"allocations\":%zu,\"capacity_checks\":%zu,\"null_checks\":%zu,"
           "\"written\":%zu,\"accepted_hex\":\"",
           json_name(parsed), parsed != QFLI_JSON_OK ? "NOT_RUN" : result.envelope_ok ? "OK" : "PRE_REJECT",
           parsed != QFLI_JSON_OK ? "NOT_RUN" : result.envelope_ok ? "OK" : "PRE_REJECT",
           parsed != QFLI_JSON_OK ? "NOT_RUN" : terminal_name(result.result),
           parser_calls, envelope_calls, accepted_calls, done_calls, error_calls,
           parsed == QFLI_JSON_OK ? "true" : "false", parsed == QFLI_JSON_OK ? "true" : "false",
           parsed == QFLI_JSON_OK && result.result == QFLI_TERMINAL_FRAME_OK ? "true" : "false",
           allocation_calls, result.capacity_checks, result.null_checks, frame.length);
    print_hex(&accepted);
    printf("\",\"frame_hex\":\"");
    print_hex(&frame);
    printf("\"}" FRAME_END);
}

int main(int argc, char **argv)
{
    require(geteuid() != 0, "actual hosted non-root execution is mandatory");
    if (argc == 2 && strcmp(argv[1], "--self-check") == 0) self_check();
    else {
        require(argc == 9 && strcmp(argv[1], "--case") == 0,
                "use --self-check or --case KIND SEQ EXIT BOOL CODE TEXT_HEX_OR_null:N SWEEP");
        stdin_case(argv);
    }
    require(fflush(stdout) == 0 && !ferror(stdout), "test report write failed");
    return 0;
}

#else
#error "The terminal-frame harness supports actual Linux x86_64 or two Android ABIs"
#endif
