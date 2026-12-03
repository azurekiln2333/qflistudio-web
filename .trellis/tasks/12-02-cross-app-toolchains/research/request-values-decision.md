# Private request value checks — December 4, 2026

Root approves this independent POST prerequisite under Next amendment 5,
`67b384e0be946af43796852ceb920f15ee0b5c42`, design blob
`40c81bc0e2da3c9339ecaab8c0069627d92c637a`. The relevant immutable clauses are
design lines 486-503, 600-620 and 781-816. This work is stacked on PR #6 and
does not change its reader, parser, envelope or project-file helpers.

## Boundary

Add `native/toolchain/request/qfli_request_values.h` and `.c`. The function
checks only timeoutMs, stdinPresent and argv in an existing strict JSON doc.
The real caller must first validate the envelope and emit accepted. This
silent helper emits no event, diagnostic or exit and performs no IO/allocation.
It does not call the envelope checker or claim that accepted was emitted.

These are the protocol host ceilings, not complete effective limits. Later
composition must enforce min(package,host), including smaller or zero argv
limits, and the selected action's stdinPolicy before execution. This helper
has no package/lease/manifest lookup, external limit source, policy callback,
environment selector, filesystem check, stdin read or startup behavior.
Action/language, all path fields and options are outside this three-field
slice; they remain mandatory or optional according to their own clauses.

## Private API

```c
#define QFLI_REQUEST_VALUES_MAX_ARGS 64u
typedef enum {
    QFLI_REQUEST_VALUES_OK = 0,
    QFLI_REQUEST_VALUES_BAD_REQUEST
} qfli_request_values_result;
typedef struct {
    uint32_t timeout_ms;
    int stdin_present;
    size_t argc;
    size_t argv_bytes;
    const qfli_json_token *argv[QFLI_REQUEST_VALUES_MAX_ARGS];
} qfli_request_values;
qfli_request_values_result qfli_request_values_check(
    const qfli_json_doc *doc, qfli_request_values *out);
```

Include the existing JSON header and C++ linkage guards. Null arguments reject.
Every failure clears all supplied scalar fields and all 64 pointers. Success
returns the actual document's argv STRING token pointers in array order. They
remain valid only until that document is freed. Do not mutate/free the doc.
The function consumes a strict-parser OBJECT. Find only direct root members
using parent/end topology and complete decoded key bytes; nested names cannot
substitute missing fields. Other members are ignored at this layer. Envelope
validation owns closed-root, correlation, duplicate and Unicode rules.

## Exact value checks

- timeoutMs is required NUMBER with an integer lexeme and value 1000..120000.
  Check ASCII digits and bounds before arithmetic. No floating conversion,
  truncation, exponent handling or string coercion; 1000.0 and 1e3 reject.
- stdinPresent is required TRUE or FALSE. Return 1 or 0 respectively. Never
  infer it from stdin or argv, and accept either with an empty argument list.
- argv is required ARRAY with at most 64 direct STRING members. Each decoded
  string has at most 4096 UTF-8 bytes and contains no NUL. Sum decoded argument
  byte lengths, excluding JSON spelling, separators and C terminators, into
  argv_bytes; reject totals above 16384 before addition. Empty strings and
  argv=[] pass. Preserve order, exact Unicode bytes, punctuation and other
  controls. Do not interpret program arguments as driver flags or shell text.

The byte sum is root's explicit local accounting decision for this private
implementation of the frozen UTF-8-byte ceiling. No new wire field, lower cap
or capability grammar is introduced. Valid UTF-8 comes from the strict parser.

## Hosted validation

p4 owns only `test/native/toolchain_request_values_harness.c`,
`test/native/test_toolchain_request_values.py` and
`scripts/test_toolchain_request_values.sh`. Consume the actual production
header. Use real reader/parser/envelope/value objects; count stages and assert
that earlier failures never call later stages. Destroy raw input before value
checks. Test output uses exact test-only framing, never fake driver events.

Linux x86_64 executes strict C11/Werror/ASan/UBSan with explicit quoted output
paths and bounded compiler, child and suite deadlines. Cover all missing and
wrong types for the three fields, decoded-key aliases and nested shadows;
timeout 1000/120000, 999/120001, huge integers, signs/fractions/exponents;
both booleans; argv 0/64/65, every nonstring element, 4096/4097 per argument,
16384/16385 total, UTF-8 byte boundaries, escape spelling, NUL and exact order.
Use literal bytes for aggregate fixtures that must remain inside the 65536-byte
raw JSON cap. Keep existing low-level fault and full parser/envelope corpora
separate. Verify zeroed failures, null arguments, immutable documents, true
borrowed pointers and two live documents with both free orders. Audit the value
object's imports and guard allocations only in the test executable.

Root wires the Linux step plus actual NDK27/API24 arm64-v8a and x86_64
compile/link-only probes in the existing matrix. Link the same value object
with the real parser and narrow test harness without executing it on Android;
verify actual target macros and ELF class/machine. No fake target macros,
production hooks, shipping payload or new ABI/platform is added. This proves
no Android behavior, accepted/error ordering, installed identity or readiness.

## Ownership and acceptance

p2 owns only the production header/source and first publishes the exact header
for p4. p3 reviews read-only. Root owns workflow/spec/task records and Git/CI.
All workers preserve other agents' work and stay inside assigned paths. No
local builds/tests/analyzers/dependency installation or artifact downloads.
PR #5/#6 stay frozen while this separate branch proceeds. Every code PR must
pass all exact-head workflows before merge. Actual preview, OHOS receiver,
Next-UID and promotion remain behind their distinct external acceptance pins.
