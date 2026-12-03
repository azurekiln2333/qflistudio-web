/* Test-only stdin/token reporter. This is not the toolchain driver or JSONL API. */
#include "qfli_json.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fail(const char *message) {
    fprintf(stderr, "toolchain JSON harness: %s\n", message);
    return 1;
}

/* Only the library object has allocator names remapped by the test build.
 * The harness is compiled normally, so these functions call the real libc.
 * Their declarations stay private to this test, never in qfli_json.h. */
void *qfli_test_malloc(size_t size);
void *qfli_test_calloc(size_t count, size_t size);
void *qfli_test_realloc(void *pointer, size_t size);
void qfli_test_free(void *pointer);

typedef struct {
    void *pointer;
    size_t size;
    size_t serial;
} allocation_record;

static allocation_record allocations[QFLI_JSON_MAX_INPUT + 16u];
static size_t allocation_count;
static size_t allocation_bytes;
static size_t allocation_serial;
static size_t allocation_attempts;
static size_t allocation_fail_at;
static size_t allocation_failure_hits;

static _Noreturn void allocation_error(const char *message) {
    (void)fail(message);
    exit(EXIT_FAILURE);
}

static size_t allocation_find(const void *pointer) {
    for (size_t index = 0; index < allocation_count; ++index) {
        if (allocations[index].pointer == pointer) {
            return index;
        }
    }
    return SIZE_MAX;
}

static size_t allocation_next_serial(void) {
    if (allocation_serial == SIZE_MAX) {
        allocation_error("test allocator serial overflow");
    }
    return ++allocation_serial;
}

static void allocation_add(void *pointer, size_t size) {
    if (pointer == NULL) {
        return;
    }
    if (allocation_count == sizeof(allocations) / sizeof(allocations[0]) ||
        allocation_find(pointer) != SIZE_MAX || size > SIZE_MAX - allocation_bytes) {
        allocation_error("test allocator ledger overflow or duplicate pointer");
    }
    allocations[allocation_count].pointer = pointer;
    allocations[allocation_count].size = size;
    allocations[allocation_count].serial = allocation_next_serial();
    ++allocation_count;
    allocation_bytes += size;
}

static int allocation_should_fail(void) {
    if (allocation_attempts == SIZE_MAX) {
        allocation_error("test allocation ordinal overflow");
    }
    ++allocation_attempts;
    if (allocation_fail_at != 0 && allocation_attempts == allocation_fail_at) {
        ++allocation_failure_hits;
        return 1;
    }
    return 0;
}

static void allocation_begin(size_t fail_at) {
    allocation_attempts = 0;
    allocation_fail_at = fail_at;
    allocation_failure_hits = 0;
}

void *qfli_test_malloc(size_t size) {
    if (allocation_should_fail()) {
        return NULL;
    }
    void *pointer = malloc(size);
    allocation_add(pointer, size);
    return pointer;
}

void *qfli_test_calloc(size_t count, size_t size) {
    if (allocation_should_fail() || (size != 0 && count > SIZE_MAX / size)) {
        return NULL;
    }
    void *pointer = calloc(count, size);
    allocation_add(pointer, count * size);
    return pointer;
}

void qfli_test_free(void *pointer) {
    if (pointer == NULL) {
        return;
    }
    size_t index = allocation_find(pointer);
    if (index == SIZE_MAX) {
        allocation_error("library freed an untracked or already-freed allocation");
    }
    allocation_bytes -= allocations[index].size;
    --allocation_count;
    allocations[index] = allocations[allocation_count];
    free(pointer);
}

void *qfli_test_realloc(void *pointer, size_t size) {
    size_t index = pointer == NULL ? SIZE_MAX : allocation_find(pointer);
    if (pointer != NULL && index == SIZE_MAX) {
        allocation_error("library reallocated an untracked allocation");
    }
    if (allocation_should_fail()) {
        return NULL; /* Failed realloc preserves the original tracked block. */
    }
    if (size == 0) {
        /* C11 permits realloc(p, 0) to free p and return null. */
        qfli_test_free(pointer);
        return NULL;
    }
    void *resized = realloc(pointer, size);
    if (resized == NULL) {
        return NULL;
    }
    if (index == SIZE_MAX) {
        allocation_add(resized, size);
    } else {
        allocation_bytes -= allocations[index].size;
        if (size > SIZE_MAX - allocation_bytes) {
            allocation_error("test realloc byte-count overflow");
        }
        allocation_bytes += size;
        allocations[index].pointer = resized;
        allocations[index].size = size;
        allocations[index].serial = allocation_next_serial();
    }
    return resized;
}

/* Compare the exact baseline set, not just its count: freeing a retained
 * block and leaking a new block of the same size must still fail. */
static int allocation_set_matches(const allocation_record *baseline, size_t count,
                                   size_t bytes) {
    if (allocation_count != count || allocation_bytes != bytes) {
        return fail("parse changed the baseline outstanding allocation totals");
    }
    for (size_t index = 0; index < count; ++index) {
        size_t current = allocation_find(baseline[index].pointer);
        if (current == SIZE_MAX || allocations[current].size != baseline[index].size ||
            allocations[current].serial != baseline[index].serial) {
            return fail("parse changed a retained allocation or leaked a replacement");
        }
    }
    return 0;
}

static const char *result_name(qfli_json_result result) {
    switch (result) {
        case QFLI_JSON_OK: return "OK";
        case QFLI_JSON_INVALID: return "INVALID";
        case QFLI_JSON_TOO_LARGE: return "TOO_LARGE";
        case QFLI_JSON_NO_MEMORY: return "NO_MEMORY";
    }
    return NULL;
}

static const char *kind_name(qfli_json_kind kind) {
    switch (kind) {
        case QFLI_JSON_OBJECT: return "OBJECT";
        case QFLI_JSON_ARRAY: return "ARRAY";
        case QFLI_JSON_STRING: return "STRING";
        case QFLI_JSON_NUMBER: return "NUMBER";
        case QFLI_JSON_TRUE: return "TRUE";
        case QFLI_JSON_FALSE: return "FALSE";
        case QFLI_JSON_NULL: return "NULL";
    }
    return NULL;
}

static int check_tokens(const qfli_json_doc *doc, size_t raw_length) {
    size_t count = qfli_json_token_count(doc);
    if (count == 0 || count > raw_length) {
        return fail("successful parse has an invalid token count");
    }
    if (qfli_json_token_at(doc, count) != NULL ||
        qfli_json_token_at(doc, SIZE_MAX) != NULL) {
        return fail("out-of-range token lookup is not null");
    }
    for (size_t index = 0; index < count; ++index) {
        const qfli_json_token *token = qfli_json_token_at(doc, index);
        if (token == NULL || kind_name(token->kind) == NULL) {
            return fail("missing token or unknown token kind");
        }
        if (token->end <= index || token->end > count) {
            return fail("subtree end is outside the token array");
        }
        if ((index == 0 && (token->parent != SIZE_MAX || token->end != count)) ||
            (index != 0 && token->parent >= index)) {
            return fail("invalid root or parent index");
        }
        if (token->kind == QFLI_JSON_STRING || token->kind == QFLI_JSON_NUMBER) {
            if (token->text == NULL || token->length > raw_length ||
                (token->kind == QFLI_JSON_NUMBER && token->length == 0)) {
                return fail("invalid length-aware string/number storage");
            }
        } else if (token->text != NULL || token->length != 0) {
            return fail("non-text token has text storage");
        }
        if (token->kind != QFLI_JSON_OBJECT && token->kind != QFLI_JSON_ARRAY &&
            token->end != index + 1) {
            return fail("scalar token has descendants");
        }
    }
    return 0;
}

typedef struct {
    const qfli_json_token *address;
    qfli_json_token token;
    size_t text_offset;
} token_snapshot;

typedef struct {
    token_snapshot *tokens;
    unsigned char *text;
    size_t count;
} document_snapshot;

static void snapshot_free(document_snapshot *snapshot) {
    free(snapshot->tokens);
    free(snapshot->text);
    memset(snapshot, 0, sizeof(*snapshot));
}

static int snapshot_take(const qfli_json_doc *doc, document_snapshot *snapshot) {
    size_t count = qfli_json_token_count(doc);
    size_t text_length = 0;
    if (count == 0 || count > QFLI_JSON_MAX_INPUT) {
        return fail("cannot snapshot an empty or oversized token array");
    }
    for (size_t index = 0; index < count; ++index) {
        const qfli_json_token *token = qfli_json_token_at(doc, index);
        if (token == NULL || token->length > (size_t)QFLI_JSON_MAX_INPUT - text_length) {
            return fail("snapshot text exceeds input storage bound");
        }
        text_length += token->length;
    }
    snapshot->tokens = calloc(count, sizeof(*snapshot->tokens));
    snapshot->text = malloc(text_length == 0 ? 1 : text_length);
    if (snapshot->tokens == NULL || snapshot->text == NULL) {
        snapshot_free(snapshot);
        return fail("snapshot allocation failed");
    }
    snapshot->count = count;
    size_t offset = 0;
    for (size_t index = 0; index < count; ++index) {
        const qfli_json_token *token = qfli_json_token_at(doc, index);
        snapshot->tokens[index].address = token;
        snapshot->tokens[index].token = *token;
        snapshot->tokens[index].text_offset = offset;
        if (token->length != 0) {
            memcpy(snapshot->text + offset, token->text, token->length);
            offset += token->length;
        }
    }
    return 0;
}

static int snapshot_matches(const qfli_json_doc *doc,
                             const document_snapshot *snapshot) {
    if (qfli_json_token_count(doc) != snapshot->count) {
        return fail("another parse changed the retained document token count");
    }
    for (size_t index = 0; index < snapshot->count; ++index) {
        const token_snapshot *saved = &snapshot->tokens[index];
        const qfli_json_token *token = qfli_json_token_at(doc, index);
        if (token == NULL || token != saved->address || token->kind != saved->token.kind ||
            token->parent != saved->token.parent || token->end != saved->token.end ||
            token->length != saved->token.length || token->text != saved->token.text ||
            (token->length != 0 &&
             memcmp(token->text, snapshot->text + saved->text_offset, token->length) != 0)) {
            return fail("another parse or free changed retained token metadata/text");
        }
    }
    return 0;
}

static void emit_tokens(const qfli_json_doc *doc) {
    static const char hex[] = "0123456789abcdef";
    size_t count = qfli_json_token_count(doc);
    fputs("[", stdout);
    for (size_t index = 0; index < count; ++index) {
        const qfli_json_token *token = qfli_json_token_at(doc, index);
        if (index != 0) {
            fputs(",", stdout);
        }
        printf("{\"kind\":\"%s\",\"parent\":", kind_name(token->kind));
        if (token->parent == SIZE_MAX) {
            fputs("null", stdout);
        } else {
            printf("%zu", token->parent);
        }
        printf(",\"subtree_end\":%zu,\"length\":%zu,\"hextext\":", token->end, token->length);
        if (token->text == NULL) {
            fputs("null", stdout);
        } else {
            fputs("\"", stdout);
            for (size_t byte = 0; byte < token->length; ++byte) {
                unsigned char value = token->text[byte];
                putchar(hex[value >> 4]);
                putchar(hex[value & 15u]);
            }
            fputs("\"", stdout);
        }
        fputs("}", stdout);
    }
    fputs("]", stdout);
}

/* Seed failure output with a real live document, not an invalid pointer.
 * The seed remains separately owned: parse must clear the output, not free it. */
static int expect_failure(const unsigned char *raw, size_t length,
                          qfli_json_result expected) {
    qfli_json_doc *seed = NULL;
    if (qfli_json_parse((const unsigned char *)"null", 4, &seed) != QFLI_JSON_OK ||
        seed == NULL) {
        qfli_json_free(seed);
        return fail("cannot prepare failure-output sentinel");
    }
    qfli_json_doc *out = seed;
    qfli_json_result result = qfli_json_parse(raw, length, &out);
    int ok = result == expected && out == NULL;
    if (out != NULL && out != seed) {
        qfli_json_free(out);
    }
    qfli_json_free(seed);
    qfli_json_free(NULL);
    return ok ? 0 : fail("failure did not return its result and null document");
}

static int owned_text_check(void) {
    /* Includes an empty string, a decoded NUL, UTF-8 and an exact number lexeme. */
    static const unsigned char source[] = "[\"\",\"a\\u0000b\",\"\\uD83D\\uDE00\",-0.50E+02]";
    static const unsigned char nul_text[] = {'a', 0, 'b'};
    static const unsigned char emoji[] = {0xf0, 0x9f, 0x98, 0x80};
    static const unsigned char number[] = "-0.50E+02";
    size_t length = sizeof(source) - 1;
    unsigned char *raw = malloc(length); /* No spare terminator to mask a read. */
    qfli_json_doc *doc = NULL;
    if (raw == NULL) {
        return fail("self-check input allocation failed");
    }
    memcpy(raw, source, length);
    qfli_json_result result = qfli_json_parse(raw, length, &doc);
    memset(raw, 0xa5, length);
    free(raw);
    if (result != QFLI_JSON_OK || doc == NULL) {
        qfli_json_free(doc);
        return fail("owned-text parse failed");
    }
    int ok = check_tokens(doc, length) == 0 && qfli_json_token_count(doc) == 5;
    if (ok) {
        const qfli_json_token *empty = qfli_json_token_at(doc, 1);
        const qfli_json_token *nul = qfli_json_token_at(doc, 2);
        const qfli_json_token *unicode = qfli_json_token_at(doc, 3);
        const qfli_json_token *numeric = qfli_json_token_at(doc, 4);
        ok = empty->kind == QFLI_JSON_STRING && empty->length == 0 &&
             empty->text != NULL && nul->kind == QFLI_JSON_STRING &&
             nul->length == sizeof(nul_text) &&
             memcmp(nul->text, nul_text, sizeof(nul_text)) == 0 &&
             unicode->kind == QFLI_JSON_STRING && unicode->length == sizeof(emoji) &&
             memcmp(unicode->text, emoji, sizeof(emoji)) == 0 &&
             numeric->kind == QFLI_JSON_NUMBER && numeric->length == sizeof(number) - 1 &&
             memcmp(numeric->text, number, sizeof(number) - 1) == 0;
    }
    qfli_json_free(doc);
    return ok ? 0 : fail("document retained or changed caller-owned text");
}

static int live_documents_check(void) {
    static const unsigned char first[] =
        "{\"first\":\"alpha\\u0000omega\",\"number\":-17.250e+003,"
        "\"nested\":[\"left\",true,{}]}";
    static const unsigned char second[] =
        "[{\"second\":\"beta\\uD83D\\uDE00\",\"number\":29.625E-004},"
        "false,[\"right\",null]]";
    static const unsigned char third[] =
        "{\"third\":[{\"new\":\"gamma\\u0000delta\",\"n\":30e-2}],"
        "\"long\":\"independent scratch and decoded text storage\"}";
    static const unsigned char invalid[] =
        "{\"third\":[\"different\",987.625e+01],\"bad\":{\"k\":0,\"\\u006b\":1}}";

    for (size_t order = 0; order < 2; ++order) {
        qfli_json_doc *docs[2] = {NULL, NULL};
        qfli_json_doc *other = NULL;
        document_snapshot snapshots[2] = {{0}, {0}};
        int status = 1;
        if (qfli_json_parse(first, sizeof(first) - 1, &docs[0]) != QFLI_JSON_OK ||
            docs[0] == NULL || check_tokens(docs[0], sizeof(first) - 1) != 0 ||
            snapshot_take(docs[0], &snapshots[0]) != 0) {
            (void)fail("cannot prepare first nonempty live document");
            goto cleanup;
        }
        if (qfli_json_parse(second, sizeof(second) - 1, &docs[1]) != QFLI_JSON_OK ||
            docs[1] == NULL || snapshot_matches(docs[0], &snapshots[0]) != 0 ||
            check_tokens(docs[1], sizeof(second) - 1) != 0 ||
            snapshot_take(docs[1], &snapshots[1]) != 0) {
            (void)fail("second successful parse damaged the first live document");
            goto cleanup;
        }
        if (qfli_json_parse(third, sizeof(third) - 1, &other) != QFLI_JSON_OK ||
            other == NULL || snapshot_matches(docs[0], &snapshots[0]) != 0 ||
            snapshot_matches(docs[1], &snapshots[1]) != 0) {
            (void)fail("third successful parse damaged a retained document");
            goto cleanup;
        }
        qfli_json_free(other);
        other = NULL;
        if (snapshot_matches(docs[0], &snapshots[0]) != 0 ||
            snapshot_matches(docs[1], &snapshots[1]) != 0 ||
            expect_failure(invalid, sizeof(invalid) - 1, QFLI_JSON_INVALID) != 0 ||
            snapshot_matches(docs[0], &snapshots[0]) != 0 ||
            snapshot_matches(docs[1], &snapshots[1]) != 0) {
            goto cleanup;
        }
        /* Repeat with opposite creation/free order. The survivor is checked
         * byte-for-byte both immediately and after more success/failure work. */
        qfli_json_free(docs[order]);
        docs[order] = NULL;
        size_t survivor = 1u - order;
        if (snapshot_matches(docs[survivor], &snapshots[survivor]) != 0 ||
            qfli_json_parse(third, sizeof(third) - 1, &other) != QFLI_JSON_OK ||
            other == NULL ||
            snapshot_matches(docs[survivor], &snapshots[survivor]) != 0) {
            (void)fail("free order damaged the surviving document");
            goto cleanup;
        }
        qfli_json_free(other);
        other = NULL;
        if (snapshot_matches(docs[survivor], &snapshots[survivor]) != 0 ||
            expect_failure(invalid, sizeof(invalid) - 1, QFLI_JSON_INVALID) != 0 ||
            snapshot_matches(docs[survivor], &snapshots[survivor]) != 0) {
            goto cleanup;
        }
        status = 0;
cleanup:
        qfli_json_free(other);
        qfli_json_free(docs[0]);
        qfli_json_free(docs[1]);
        snapshot_free(&snapshots[0]);
        snapshot_free(&snapshots[1]);
        if (status != 0 || allocation_count != 0 || allocation_bytes != 0) {
            return fail("live-document isolation or cleanup check failed");
        }
    }
    return 0;
}

static int fixture_append(unsigned char *raw, size_t *length,
                           const unsigned char *text, size_t count) {
    if (count > (size_t)QFLI_JSON_MAX_INPUT - *length) {
        return fail("allocation-growth fixture exceeds the raw input limit");
    }
    memcpy(raw + *length, text, count);
    *length += count;
    return 0;
}

static int allocation_growth_fixture(unsigned char *raw, size_t *length) {
    /* Deep containers, many unique keys, and nonempty strings/numbers form a
     * representative real parse. Measure its actual allocation ordinals;
     * do not require any allocator kind, count, or internal growth strategy. */
    enum { DEPTH = 96, MEMBERS = 160, TEXT_LENGTH = 320 };
    static const unsigned char suffix[] = "\",-123456789.0625e+007]";
    unsigned char text[TEXT_LENGTH];
    memset(text, 'g', sizeof(text));
    *length = 0;
    for (size_t depth = 0; depth < DEPTH; ++depth) {
        if (fixture_append(raw, length, (const unsigned char *)"[", 1) != 0) {
            return 1;
        }
    }
    if (fixture_append(raw, length, (const unsigned char *)"{", 1) != 0) {
        return 1;
    }
    for (size_t member = 0; member < MEMBERS; ++member) {
        char prefix[64];
        int written = snprintf(prefix, sizeof(prefix), "%s\"key%03zu\":[\"",
                               member == 0 ? "" : ",", member);
        if (written < 0 || (size_t)written >= sizeof(prefix) ||
            fixture_append(raw, length, (const unsigned char *)prefix,
                           (size_t)written) != 0 ||
            fixture_append(raw, length, text, sizeof(text)) != 0 ||
            fixture_append(raw, length, suffix, sizeof(suffix) - 1) != 0) {
            return fail("cannot construct allocation-growth object member");
        }
    }
    if (fixture_append(raw, length, (const unsigned char *)"}", 1) != 0) {
        return 1;
    }
    for (size_t depth = 0; depth < DEPTH; ++depth) {
        if (fixture_append(raw, length, (const unsigned char *)"]", 1) != 0) {
            return 1;
        }
    }
    return 0;
}

static int allocation_check(void) {
    static const unsigned char retained[] =
        "{\"keep\":\"survivor\\u0000text\\uD83D\\uDE00\",\"n\":-9.875e+004,"
        "\"child\":[\"persistent\",73.125E-02]}";
    qfli_json_doc *keep = NULL;
    qfli_json_doc *candidate = NULL;
    document_snapshot snapshot = {0};
    allocation_record *baseline = NULL;
    unsigned char *raw = NULL;
    size_t baseline_count = 0;
    size_t baseline_bytes = 0;
    size_t length = 0;
    size_t ordinals = 0;
    int status = 1;

    allocation_begin(0);
    if (allocation_count != 0 || allocation_bytes != 0 ||
        qfli_json_parse(retained, sizeof(retained) - 1, &keep) != QFLI_JSON_OK ||
        keep == NULL || check_tokens(keep, sizeof(retained) - 1) != 0 ||
        snapshot_take(keep, &snapshot) != 0) {
        (void)fail("cannot prepare retained document for allocation faults");
        goto cleanup;
    }
    baseline_count = allocation_count;
    baseline_bytes = allocation_bytes;
    baseline = malloc(baseline_count * sizeof(*baseline));
    raw = malloc(QFLI_JSON_MAX_INPUT);
    if (baseline == NULL || raw == NULL) {
        (void)fail("allocation-fault fixture allocation failed");
        goto cleanup;
    }
    memcpy(baseline, allocations, baseline_count * sizeof(*baseline));
    if (allocation_growth_fixture(raw, &length) != 0) {
        goto cleanup;
    }

    allocation_begin(0);
    qfli_json_result result = qfli_json_parse(raw, length, &candidate);
    ordinals = allocation_attempts;
    if (result != QFLI_JSON_OK || candidate == NULL || ordinals == 0 ||
        check_tokens(candidate, length) != 0 || snapshot_matches(keep, &snapshot) != 0) {
        (void)fail("representative parse failed or observed no library allocations");
        goto cleanup;
    }
    qfli_json_free(candidate);
    candidate = NULL;
    if (allocation_set_matches(baseline, baseline_count, baseline_bytes) != 0 ||
        snapshot_matches(keep, &snapshot) != 0) {
        goto cleanup;
    }

    for (size_t ordinal = 1; ordinal <= ordinals; ++ordinal) {
        allocation_begin(ordinal);
        candidate = keep; /* Every non-OK result must overwrite this with null. */
        result = qfli_json_parse(raw, length, &candidate);
        size_t failures = allocation_failure_hits;
        allocation_fail_at = 0;
        if (result != QFLI_JSON_NO_MEMORY || candidate != NULL || failures != 1) {
            fprintf(stderr, "allocation ordinal %zu/%zu: result=%d, injected=%zu\n",
                    ordinal, ordinals, (int)result, failures);
            if (candidate == keep) {
                candidate = NULL; /* The retained document has its own owner. */
            }
            (void)fail("injected allocation failure did not return NO_MEMORY/null");
            goto cleanup;
        }
        if (allocation_set_matches(baseline, baseline_count, baseline_bytes) != 0 ||
            snapshot_matches(keep, &snapshot) != 0) {
            fprintf(stderr, "retained document/cleanup failure at allocation ordinal %zu\n",
                    ordinal);
            goto cleanup;
        }
    }
    /* One ordinal beyond the measured last allocation must not fire. This
     * also proves normal parsing recovers after every injected failure. */
    allocation_begin(ordinals + 1u);
    result = qfli_json_parse(raw, length, &candidate);
    allocation_fail_at = 0;
    if (result != QFLI_JSON_OK || candidate == NULL || allocation_failure_hits != 0 ||
        allocation_attempts != ordinals || check_tokens(candidate, length) != 0 ||
        snapshot_matches(keep, &snapshot) != 0) {
        (void)fail("parse did not recover after allocation-failure sweep");
        goto cleanup;
    }
    qfli_json_free(candidate);
    candidate = NULL;
    if (allocation_set_matches(baseline, baseline_count, baseline_bytes) != 0 ||
        snapshot_matches(keep, &snapshot) != 0) {
        goto cleanup;
    }
    status = 0;
cleanup:
    allocation_fail_at = 0;
    qfli_json_free(candidate);
    qfli_json_free(keep);
    snapshot_free(&snapshot);
    free(baseline);
    free(raw);
    if (status != 0 || allocation_count != 0 || allocation_bytes != 0) {
        return fail("allocation-failure sweep or final outstanding-allocation check failed");
    }
    printf("{\"allocation_check\":\"OK\",\"ordinals\":%zu,\"outstanding\":0}\n", ordinals);
    return ferror(stdout) ? fail("stdout error") : 0;
}

static int self_check(void) {
    static const unsigned char *const valid[] = {
        (const unsigned char *)"null",
        (const unsigned char *)"[]",
        (const unsigned char *)"{\"x\":[{},true,false,\"a\\u0000b\",1e-2]}",
        (const unsigned char *)"-0"
    };
    static const unsigned char *const invalid[] = {
        (const unsigned char *)"[0,]",
        (const unsigned char *)"{\"x\":1,\"\\u0078\":2}",
        (const unsigned char *)"\"\\uD800\"",
        (const unsigned char *)"1e+"
    };
    qfli_json_free(NULL);
    if (QFLI_JSON_MAX_INPUT != 65536u || qfli_json_token_count(NULL) != 0 ||
        qfli_json_token_at(NULL, 0) != NULL ||
        qfli_json_token_at(NULL, SIZE_MAX) != NULL) {
        return fail("null accessor or input-limit contract");
    }
    if (qfli_json_parse((const unsigned char *)"null", 4, NULL) != QFLI_JSON_INVALID ||
        expect_failure(NULL, 0, QFLI_JSON_INVALID) != 0 ||
        expect_failure(NULL, 1, QFLI_JSON_INVALID) != 0 ||
        expect_failure((const unsigned char *)"", 0, QFLI_JSON_INVALID) != 0) {
        return fail("null/empty argument contract");
    }
    /* The advertised over-limit length must be rejected before reading even
     * one extra byte from this deliberately one-byte heap allocation. */
    unsigned char *one = malloc(1);
    if (one == NULL) {
        return fail("boundary self-check allocation failed");
    }
    one[0] = '[';
    int oversized = expect_failure(one, (size_t)QFLI_JSON_MAX_INPUT + 1,
                                   QFLI_JSON_TOO_LARGE);
    free(one);
    if (oversized != 0 || owned_text_check() != 0 || live_documents_check() != 0) {
        return 1;
    }
    for (size_t iteration = 0; iteration < 256; ++iteration) {
        size_t index = iteration % (sizeof(valid) / sizeof(valid[0]));
        qfli_json_doc *doc = NULL;
        size_t length = strlen((const char *)valid[index]);
        if (qfli_json_parse(valid[index], length, &doc) != QFLI_JSON_OK ||
            doc == NULL || check_tokens(doc, length) != 0) {
            qfli_json_free(doc);
            return fail("repeated valid parse failed");
        }
        /* A failed parse and a second live document must not invalidate doc. */
        index = iteration % (sizeof(invalid) / sizeof(invalid[0]));
        if (expect_failure(invalid[index], strlen((const char *)invalid[index]),
                           QFLI_JSON_INVALID) != 0 ||
            check_tokens(doc, length) != 0) {
            qfli_json_free(doc);
            return fail("repeated failure damaged a live document");
        }
        qfli_json_free(doc);
        qfli_json_free(NULL);
    }
    if (allocation_count != 0 || allocation_bytes != 0) {
        return fail("repeated parses leaked tracked library allocations");
    }
    puts("{\"self_check\":\"OK\",\"iterations\":256,\"live_document_orders\":2}");
    return ferror(stdout) ? fail("stdout error") : 0;
}

int main(int argc, char **argv) {
    if (argc == 2 && strcmp(argv[1], "--self-check") == 0) {
        return self_check();
    }
    if (argc == 2 && strcmp(argv[1], "--allocator-check") == 0) {
        return allocation_check();
    }
    if (argc != 1) {
        return fail("expected stdin or a test-only --self-check/--allocator-check argument");
    }
    size_t capacity = (size_t)QFLI_JSON_MAX_INPUT + 1;
    unsigned char *input = malloc(capacity);
    if (input == NULL) {
        return fail("input allocation failed");
    }
    size_t length = 0;
    while (length < capacity) {
        size_t count = fread(input + length, 1, capacity - length, stdin);
        length += count;
        if (count == 0) {
            if (ferror(stdin)) {
                free(input);
                return fail("stdin read failed");
            }
            break;
        }
    }
    /* Give the parser an exact-size allocation, including for invalid inputs,
     * so ASan can detect reads past raw_length instead of into spare capacity. */
    unsigned char *raw = malloc(length == 0 ? 1 : length);
    if (raw == NULL) {
        free(input);
        return fail("exact-size input allocation failed");
    }
    memcpy(raw, input, length);
    free(input);
    qfli_json_doc *doc = NULL;
    qfli_json_result result = qfli_json_parse(raw, length, &doc);
    memset(raw, 0xa5, length);
    free(raw);
    const char *name = result_name(result);
    if (name == NULL || (result == QFLI_JSON_OK && doc == NULL) ||
        (result != QFLI_JSON_OK && doc != NULL)) {
        qfli_json_free(doc);
        return fail("result/document invariant");
    }
    if (result == QFLI_JSON_OK && check_tokens(doc, length) != 0) {
        qfli_json_free(doc);
        return 1;
    }
    printf("{\"result\":\"%s\",\"tokens\":", name);
    emit_tokens(doc);
    qfli_json_free(doc);
    if (allocation_count != 0 || allocation_bytes != 0) {
        return fail("stdin parse leaked tracked library allocations");
    }
    puts("}");
    return ferror(stdout) ? fail("stdout error") : 0;
}
