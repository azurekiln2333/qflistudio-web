# Pure terminal-frame encoding — December 5, 2026

Root selects this independent next slice while PR #12 waits for hosted Apple
capacity. Authority is Next A6 `b3c53351fd01cc3dd6996aa910e9bbbaa302098d`,
design blob `8d87159148ffc43ff8a2d9e93023e868bcd394f1`, section 6.3.
The existing accepted encoder produces bytes only. Add equivalent typed
constructors for the two terminal event shapes. p3 reviewed this decision and
the actual header against the exact A6 object and returned ACK without a
concrete contradiction. Root approves implementation within this boundary.
Event-writer API proposals remain proposals.

## Scope and ownership

Add `native/toolchain/events/qfli_terminal_frame.h` and `.c`, three dedicated
test files named `toolchain_terminal_frame_harness.c`,
`test_toolchain_terminal_frame.py`, and `test_toolchain_terminal_frame.sh`,
and Native workflow/spec integration. The C/Python tests live in test/native;
the shell wrapper lives in scripts. Root owns the header, decision, integration
and Git. p2 owns the production C implementation. p4 owns the three tests
and, after completing them, the Native workflow additions. p3 reviews
production source; the independent accepted_tests reviewer checks all tests.
Assigned workers own only named files and preserve other changes.
No change to the accepted encoder, parser, envelope, product dependency pins,
advertised capabilities, UI or HTTP behavior.

## Private API

The actual header declares two constructors, `qfli_terminal_frame_done` and
`qfli_terminal_frame_error`. Both consume a real opaque request document and
recheck it using the actual envelope checker. Both copy only its validated
protocol/sessionId into a caller-owned complete JSONL frame. No fabricated
correlation views or duplicate envelope grammar. Invalid correlation returns
PRE_REJECT. Known semantic fields remain opaque.

Caller supplies sequence 2..8192 inclusive; exitCode is 0..255 for done and
1..255 for error. outputTruncated is exactly 0 or 1. These are constructor
bounds, not proof of prior accepted, contiguous sequence or single terminal.
The error constructor accepts only the enum tokens corresponding exactly to
the 19 known section-6.3 error codes, plus explicit-length decoded UTF-8 text.
The text must be strict Unicode scalar UTF-8 of at most 4096 bytes. Empty text
is allowed; NULL text is valid only with zero length. NUL and other Unicode
controls are valid text and must be JSON escaped, unlike path/argv semantics.
Reject malformed/truncated/overlong UTF-8, surrogate encodings and values above
U+10FFFF; do not silently replace. Incremental program-byte replacement and
text truncation belong to later stream handling.

Canonical local byte order is protocol, sessionId, seq, event, then exitCode
and outputTruncated for done; error adds code and text before exitCode. Emit
compact JSON, one final LF, no NUL terminator. Escape quote/backslash and use
the short JSON escapes for backspace, form feed, LF, CR and TAB. Other C0 bytes
use lowercase six-byte `\u00xx`; preserve slash and valid non-ASCII UTF-8.
This deterministic local encoding adds no wire canonicalization requirement.

All inputs and destination/written storage must be nonoverlapping, and input
must remain unchanged for the call. NULL buffer/written yields
INVALID_ARGUMENT; supplied written becomes zero on every failure. Then check
the envelope, then other arguments. Invalid terminal arguments yield
INVALID_ARGUMENT. Preflight the entire length before touching destination;
NO_SPACE preserves its entire contents. Exact capacity succeeds. Successful
output remains valid after document/text release. No allocation, IO, global
mutable state, diagnostics, callbacks, sequence state or action effects.

This is encoding, not writing. A future single writer owns acceptance ordering,
effective package/host limits, total text and transport budgets, contiguous seq,
terminal state, partial writes, SIGPIPE, deadlines and process exit agreement.
No driver or Next-UID/runtime acceptance follows from the constructor tests.

## Hosted gates

Linux tests use actual parser/envelope/constructors, strict C11/O1/ASan/UBSan,
object dependency audit and link-only allocation guards. Independently decode
and byte-compare actual frames in Python. Cover both done exit boundaries and
booleans, all 19 error codes and invalid enum, seq 2/8192/0/1/8193/UINT32_MAX,
error exit 0/1/255/256, wrong booleans, empty/NUL/control/quotes/backslashes,
Unicode boundaries and malformed UTF-8 classes, exact 4096/4097 decoded bytes.
Do not confuse JSON escape length with text bytes. Include opaque request
semantics and a few real envelope/syntax rejects, keeping their large corpora
separate. Count stages; syntax rejection never invokes a constructor.

Exercise every capacity 0..exact for representative frames (including worst
escaping), guards, failure preservation, NULL pointer combinations, raw input
destruction, immutable doc/text, two live documents, repeated calls and output
lifetime across both free orders. Test-only reporting never represents driver
events. Require exact stdout framing and empty stderr.

The same harness has a narrow actual Android target branch. NDK27.0.12077973
API24 arm64-v8a and x86_64 compile/link actual parser/envelope/encoder/harness
with strict warnings, target builtins and ELF64/nonzero PIE-entry checks.
No fake defines or Android execution; v7 retains existing coverage and skips
this two-ABI probe. Probe outputs stay outside shipping artifacts. All builds,
tests, lint and validation run on GitHub-hosted runners only.
