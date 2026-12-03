# Private request envelope decision — December 4, 2026

Root approves this independent prerequisite against Next amendment 5,
`67b384e0be946af43796852ceb920f15ee0b5c42`, design blob
`40c81bc0e2da3c9339ecaab8c0069627d92c637a`, implement blob
`cc147c9026accc8ce5632305d81b9c73c28178cc`, and receipt blob
`2a0be7a9317f6caf8ad8f40047a21e12ffec86a0`. The ACKed proposal was
`7e6dacc838b65684c2ccd0f4798c0a7558431b9f`. This source decision supplies
no Core/Next implementation pin or device acceptance.

## Scope and API

Add only `native/toolchain/request/qfli_request_envelope.h` and `.c` for the
production boundary. Consume `qfli_json_doc` from the existing syntax parser;
do not parse raw bytes or duplicate Unicode/JSON/duplicate-key validation.
The checker is silent and allocation-free. No IO, events, callbacks, registry,
environment selection, semantic path checks, lease source or HTTP startup.

```c
typedef enum {
    QFLI_REQUEST_ENVELOPE_OK = 0,
    QFLI_REQUEST_ENVELOPE_PRE_REJECT
} qfli_request_envelope_result;
typedef struct {
    const qfli_json_token *protocol;
    const qfli_json_token *session_id;
    const qfli_json_token *package_name;
    const qfli_json_token *long_version_code;
    const qfli_json_token *abi;
    const qfli_json_token *manifest_sha256;
} qfli_request_envelope;
qfli_request_envelope_result qfli_request_envelope_check(
    const qfli_json_doc *doc, qfli_request_envelope *out);
```

The public header includes the existing JSON header and C++ linkage guards.
Null arguments reject. Every failure clears all supplied output pointers.
Successful fields are the owning document's actual STRING tokens, including
decoded byte lengths; they remain valid only until that document is freed.
The checker neither frees nor mutates a document. No new external wire API.

## Exact validation

The document root must be OBJECT. Walk direct object pairs using token parent
and exclusive subtree end, comparing decoded key bytes and lengths. Nested
key names cannot supply root/lease fields. The closed root allows exactly
protocol, sessionId, action, language, projectRoot, entry, outputDir, assetsRoot,
timeoutMs, stdinPresent, argv, lease and options. Only protocol/sessionId/lease
are required and type-checked at this stage. All other known keys may be absent
or hold any syntactically valid JSON value, including nested objects/arrays,
fractional/exponent numbers and decoded NUL. Unknown root keys reject.

Protocol is STRING `qfli-toolchain/1`; sessionId is 32 lowercase hex bytes.
Lease is a closed OBJECT with exactly four required STRING values:

- packageName: complete decoded ASCII grammar
  `[A-Za-z][A-Za-z0-9_]*(?:\.[A-Za-z][A-Za-z0-9_]*)+`, length 3..223.
  No folding, trimming, normalization, locale classes, keyword/DNS/per-segment
  limits, host-app exclusion or Web-package equality. Valid other-package names
  pass and retain their exact decoded spelling.
- longVersionCode: 1..19 ASCII digits, first 1..9, at most
  `9223372036854775807`. Preserve the string; no number conversion/coercion.
- abi: exactly the compiled target, `arm64-v8a` for actual `__aarch64__` or
  `x86_64` for actual `__x86_64__`. Derive solely in implementation from compiler
  builtins; unsupported or ambiguous targets fail compilation. No caller,
  environment, test override or production header selector.
- manifestSha256: exactly 64 lowercase hex bytes.

Composition is owned request read -> JSON parse -> envelope check. Each stage
calls the next only after success. The future caller emits accepted only after
all three succeed, then performs semantic validation. This checker emits no
accepted/error/diagnostic or process exit. Tests report stage outcomes, not a
fake driver protocol. Actual PRE diagnostics and PRE/POST event ordering remain
future composed-driver gates. Next separately owns snapshot identity/admission.

## Hosted checks

Use a dedicated C harness, Python corpus and shell wrapper. Linux executes
the real parser/checker with strict C11, Werror, ASan and UBSan; subprocesses,
compilation and suites have explicit timeouts and quoted output paths. Require
GitHub-hosted Linux non-root execution. Do not duplicate reader fault injection
or the syntax parser's complete corpus, and add no production hooks.

Check every unknown/missing/wrong-type correlation key, decoded escaped aliases,
NUL-suffixed keys, nested shadowing, session/digest boundaries, version min/max
and overflow/lexical distinctions. Minimal correlation-only input passes; every
known semantic field may be omitted or wrongly typed without envelope rejection.
NUL entry/argv, decimal/exponent timeout and unknown nested options pass this
phase. Duplicate decoded keys at any depth remain syntax rejection.

Implement A46 package vectors at the envelope boundary: 3/222/223/224/256-byte
cases, fully escaped 223/224-byte names, case/underscore/keyword positives,
all eleven frozen extension IDs and a valid other package, malformed starts,
segments, punctuation, whitespace/control/DEL/NUL and non-ASCII negatives.
Case variants stay distinct; escape equivalents preserve the same decoded text.
Lease lengths 201..223 pass without importing the release testApk 200 limit.

Test actual owned-0600 file -> reader -> parser -> checker. Safe empty/invalid
UTF-8 bytes reach syntax rejection; unsafe file failure never invokes parser or
checker. Count stage calls. Overwrite/release raw input after parsing and before
checking, proving the parser owns returned views. Repeat success/failure with
doc A live while doc B fails/frees; verify all failure outputs clear and A's
tokens remain unchanged. Never access a token after its document is freed.
Require production stdout/stderr silence with exact test-only output framing.

Native Linux runs the actual x86_64 branch: x86_64 lease passes and arm64-v8a
fails. Bogus/opposite ABI environment values cannot select a branch; harness
arguments have no ABI selector. Never fake ARM using builtin macro overrides.

Root adds compile/link-only probes on actual NDK27.0.12077973/API24 arm64-v8a
and x86_64 targets in the existing Android workflow. Inspect real compiler
target builtins, the actual checker preprocessing and ELF class/machine.
Production inputs and selectors stay unchanged; no host sanitizer/interposition
flags. Test-only expected ABI assertions cannot select production behavior.
The existing app's armeabi-v7a support is unchanged; that ABI is outside this
envelope's two-ABI extension boundary. Cross-compilation does not pass arm64
runtime comparison, Android Next-UID, SELinux, launch or preview acceptance.

## Ownership

p2 owns only the two production envelope files and publishes the exact header
before p4 consumes it. p4 owns only
`test/native/toolchain_request_envelope_harness.c`,
`test/native/test_toolchain_request_envelope.py`,
`test/native/toolchain_request_envelope_abi_probe.c` and
`scripts/test_toolchain_request_envelope.sh`. Root owns workflow/spec/task
records, Git, publication and merge. p3 reviews source read-only. All agents
preserve each other's changes and implement only this approved scope. No local
builds/tests/analyzers/dependency installs or artifact downloads. PR checks must
all succeed before merge; no package/driver availability is claimed here.
