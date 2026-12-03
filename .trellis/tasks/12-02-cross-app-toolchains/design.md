# Web implementation design

Contract: Next `2ceb001003b4185b01544242116bb7fb0d07e1e4` (amendment 3).

The Android extension is separate from the Flutter Web app. The extension
owns a real preview PIE driver and inventoried Nginx runtime. Next owns the
installed snapshot, project snapshot, leases, supervisor, source policy,
listeners, browser routing, tokens and watchers specified in section 10.

The OHOS receiver owns its preview UI and copied-project session lifetime.
Reuse the embedded Nginx implementation through a reviewed adapter, after the
green Core receiver implementation is available. The existing external-browser
launcher is not the receiver implementation.

Research must resolve exact command handoff, health probing, output ownership,
receiver lifecycle and hosted packaging gates before source changes. Do not
replace missing implementation pins with contract SHAs or synthetic examples.

Root owns task records, Git refs, commits, PRs and CI dispatch. Workers own
disjoint reviewed paths; tests run only on GitHub-hosted runners.

## Reviewed independent slice — December 3, 2026

The existing Android Nginx builder writes only to the Flutter application's
jniLibs directory. Add an optional third output-directory argument in
`scripts/build_nginx_android.sh`, resolving a relative path before the script
changes directory. Keep the current two-argument output and binary name.

In `.github/workflows/native-build.yml`, build to an explicit per-ABI staging
directory, require a nonempty binary, and compare its copied artifact bytes.
Retain the machine, ET_DYN, executable-entry and 16 KiB LOAD gates. Capture the
dynamic section for subsequent dependency review; this slice adds no guessed
DT_NEEDED allowlist. Existing app packaging exercises the default destination.
These two code/workflow files form one PR. No runtime/module/ABI/pin change is
needed. This enables isolated extension staging without enabling a capability.

The HTTP proposal at Next `0e3f184` remains unfrozen. The Next owner accepted
the foreign-listener spoofing blocker and is revising a challenge-only proof.
Current application-only health routes stay unchanged. Core S3 and Next gate
implementation pins remain absent; neither is replaced by the contract SHA.

## Android hosted build retry — December 3, 2026

PR #2 App packages run 47039961907 failed twice at head
`4c683067a67b33cfd538eb7bf04e570a3ae04f8a`. Android jobs
144033969757 and 144043211139 received Maven Central HTTP 429 while resolving
Flutter's Gradle plugin dependencies, before application compilation. Flutter's
100 ms retry also failed. The source and dependency pins do not change.

Root approved a bounded wrapper around only the hosted APK build. It streams
combined output to the existing aggregate log and separate attempt logs. It
retries only an explicit trusted Maven download diagnostic with status 429,
using at most three attempts and 30/90 second delays. Other errors fail
immediately, and exhaustion returns the last failed invocation's exit code.

`scripts/ci/run_android_build.py` owns this behavior, with hosted regression
coverage in `scripts/ci/test_run_android_build.py`. The Android job invokes
both; the original Flutter command and ABI list remain exact. Root owns
workflow wiring and publication. Hosted checks remain required before merge.

## Independent JSON syntax library — December 3, 2026

After PR #2, root approves a Web-owned C11 JSON syntax library and an explicitly
test-only harness. This implements the frozen request syntax prerequisite;
it does not add a driver, capability document, APK, correlation validation,
filesystem policy or HTTP startup behavior. No external implementation is copied.

Files: `native/toolchain/json/qfli_json.h` and `qfli_json.c` hold the library.
`test/native/toolchain_json_harness.c` and `test_toolchain_json.py` provide
hosted behavioral coverage. `scripts/test_toolchain_json.sh` compiles/runs
them in the existing Linux native job. Root owns workflow/spec integration.

The parser accepts at most 65536 raw bytes and exactly one JSON value, with
only JSON whitespace around it. It validates UTF-8, escapes and surrogate
pairs, rejects duplicate decoded keys in every object, and preserves numeric
lexemes without floating conversion. Valid escaped NUL remains a length-aware
string value. Syntax acceptance is independent of capability canonicalization.
Root-object, envelope, lease and semantic validation belong to later layers.

Parsing must be iterative and bound token/stack/string storage by input length;
do not add an arbitrary lower depth limit or recurse on caller-controlled input.
Duplicate detection must avoid an unbounded quadratic key scan. Every parse
failure releases allocations and returns a null document; cleanup accepts null.

The header exposes `QFLI_JSON_MAX_INPUT`, opaque `qfli_json_doc`, result enum
OK/INVALID/TOO_LARGE/NO_MEMORY and kind enum OBJECT/ARRAY/STRING/NUMBER/TRUE/FALSE/NULL.
API: `qfli_json_parse(const unsigned char *, size_t, qfli_json_doc **)`,
`qfli_json_free`, `qfli_json_token_count`, and `qfli_json_token_at`.
Tokens contain kind, parent index (`SIZE_MAX` for root), exclusive subtree-end
index, text pointer and byte length. STRING text is decoded bytes; NUMBER text
is the exact lexeme. Other kinds have null text/zero length. Object children
alternate key-string and value subtrees. Token/text lifetime is the document's.

The test harness reads stdin and reports token kinds/parents/subtree ends and
hex-encoded text. It has no toolchain request argv or production JSONL events.
Hosted tests exercise valid/invalid syntax, Unicode, nested duplicate aliases,
NUL, preserved numbers, deep nesting, exact byte limits and repeated parses.
Compile with strict warnings and ASan/UBSan on the hosted Linux runner. Parser
tests do not count as Android UID, package, receiver or preview acceptance.

### Root API decision — December 3, 2026

The public token field is `end`, the exclusive subtree-end index. The test
report maps it to `subtree_end`. The public header includes `<stddef.h>` and
`<stdint.h>` and wraps function declarations in conditional C++ `extern "C"`
guards. Earlier worker handoffs using a C field named `subtree_end` are superseded.
All existing result/kind enums, signatures, null accessors and document-owned
text lifetimes stay as described above.

p3 is the sole writer of `qfli_json.h` and `qfli_json.c`; p4 owns the three test
files; p2/p5 review without editing. Root owns workflow/spec/task integration
and commits. The source-review snapshot is header SHA-256
`42924f5750aa4345ddf35da7b2b2abdbe889df7bcc395b54b5c8034059672e29`
and implementation SHA-256
`2b22d456195a597d26e1ded9fceecbff55c7b0720b7f621d20a1506ae3c341eb`.
These identify review inputs, not a hosted acceptance result.

Hosted tests also inject failure at every observed allocation ordinal through
allocator-name remapping confined to the test library object. The production
header has no allocator hook. Require NO_MEMORY, null output, exact retained
allocation-set preservation, and no outstanding allocations after cleanup.
Keep two nonempty documents alive across more parses and both free orders,
checking all token metadata and text. Cover exact raw-byte limits with both
ASCII and multibyte UTF-8. Native build runs this suite under ASan/UBSan before
the existing Linux native regressions, with logs retained by the same job.
