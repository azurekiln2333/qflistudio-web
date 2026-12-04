# Pure accepted-frame encoding — December 4, 2026

Root approves this independent slice under the existing in-progress task.
Authority is Next A6 `b3c53351fd01cc3dd6996aa910e9bbbaa302098d`, design
blob `8d87159148ffc43ff8a2d9e93023e868bcd394f1`, section 6.3. Independent
p2 source review confirms accepted's six validated decoded string alphabets
contain no quote, backslash, control or non-ASCII bytes. No general string
escaping codec or unresolved preview option is needed to encode this frame.

## Boundary and API

Add only `native/toolchain/events/qfli_accepted_frame.h` and `.c`, plus
three dedicated tests and existing native workflow/spec integration. Root
owns the header, decisions, integration and Git. p2 owns the implementation;
p5 owns the harness/corpus/shell wrapper. Peers must preserve other changes.
After upstream Pi failures, root takes the implementation; native
accepted_tests takes the three tests and arkts_ci the workflow. p2/p4 now
review read-only. The API and scope above are unchanged.

`qfli_accepted_frame_encode(const qfli_json_doc *doc, unsigned char *buffer,
size_t capacity, size_t *written)` returns OK, PRE_REJECT, NO_SPACE or
INVALID_ARGUMENT. The encoder calls the real envelope checker itself; it
does not trust a caller-built envelope structure or repeat its grammar.
`buffer` and `written` must be non-NULL; otherwise INVALID_ARGUMENT. A NULL
document uses the existing checker and returns PRE_REJECT. A supplied
`written` is zero on all failures. Storage for doc, buffer and written must
not overlap. The buffer is caller-owned and remains byte-identical on every
failure. The document is never changed or freed.

On success, store precisely one complete UTF-8 JSONL frame, including its
one final LF, and report the byte count. Do not append a NUL terminator.
Use deterministic compact JSON with keys in this order:
protocol, sessionId, seq, event, lease; lease keys packageName,
longVersionCode, abi, manifestSha256. Fixed seq is 1 and event is accepted.
Copy the six actual validated decoded STRING values exactly. Different
syntactically valid package identities remain correlatable. Escaped input
spellings yield the same decoded frame. This local deterministic encoding
does not impose capability-document canonicalization on other event kinds.

Preflight the complete required length with checked arithmetic before any
buffer write. Exact capacity succeeds; one byte short and zero capacity
return NO_SPACE after a valid envelope. Successful output is independent of
the document lifetime once copied. No static mutable state, allocation, IO,
diagnostics, environment, callback, action semantics or side effects.

This function encodes bytes. It neither emits accepted to stdout nor owns a
session sequence/state machine. The future single event writer must enforce
first-event ordering, effective frame/transport limits, partial-write/error
handling, terminal rules and full semantic admission before action execution.
No driver, Next-UID, HTTP or preview acceptance follows from this slice.

## Hosted verification

Linux uses actual parser/envelope/encoder objects under strict C11, O1 and
ASan/UBSan. Test minimum and maximum valid correlation values, escaped keys
and values, distinct valid package identities, wrong compiled ABI, closed
root/lease rejection and opaque semantic values. Keep the existing full
syntax/envelope corpora separate. Parse the actual encoded bytes in Python
and compare the exact closed object and deterministic bytes. Tests must not
claim an actual driver accepted event; output is a test-only byte frame.

Assert every capacity from zero through exact size, guards beyond capacity,
unchanged output on failure, written zero on failures, NULL arguments, input
immutability, output survival after doc free and repeated/two-live-doc use.
Destroy raw input after parsing. Count parser/encoder stages in the harness
for syntax rejection. No reader fault matrix duplication is needed: this
API consumes only a parsed document. Object import audit allows the real
envelope checker and compiler memory/sanitizer support only; a link allocator
guard detects hidden allocation during encoding.

Actual NDK27/API24 arm64-v8a and x86_64 builds compile/link the unchanged
parser, envelope, encoder and narrow harness branch. Verify actual builtins,
ELF64 machine and nonzero PIE entry. No fake target defines, execution or
shipping outputs; v7 continues existing gates and skips this two-ABI probe.
All validation is GitHub-hosted. Local source inspection only.
