# Web implementation design

The December 4 field-view slice is specified in
`research/request-views-decision.md`. It checks six required STRING fields and
optional OBJECT options, returning borrowed tokens without content validation.
It is a separate POST prerequisite, not complete request admission.

The December 4 independent POST value slice is specified in
`research/request-values-decision.md`: only timeoutMs, stdinPresent and argv
host-ceiling checks, with later effective-limit and full-semantic admission
still required. This does not adopt any HTTP/startup proposal.

Contract: Next `b3c53351fd01cc3dd6996aa910e9bbbaa302098d` (amendment 6),
design blob `8d87159148ffc43ff8a2d9e93023e868bcd394f1`.
Earlier dated decisions retain the authority under which they were reviewed.
The exact review and independent hosted receipts are recorded in
`research/web-source-progress-20261204.md`. A6 changes JSON Android product
applicability only; it does not change the Web protocol or adopt HTTP drafts.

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

## Independent owned-request reader — December 3, 2026

Root approves the first part of the descriptor-boundary proposal against exact
Next `2ceb001003b4185b01544242116bb7fb0d07e1e4`, design sections 6.1,
6.1.1 and 6.3. The driver must obtain one caller-owned regular mode-0600 request
without following links before syntax/correlation validation. This slice reads
that file only. Project-root/entry opening, semantic checks, output/assets,
snapshot provenance, driver events and process/HTTP startup remain later work.

Files are `native/toolchain/files/qfli_request_files.h` and `.c`, plus a test-only
`test/native/toolchain_request_files_harness.c`, Python corpus
`test/native/test_toolchain_request_files.py`, and
`scripts/test_toolchain_request_files.sh`. Root owns native workflow/spec wiring.
p2 alone writes the library/header; p4 alone writes the three tests. The API is:

```c
typedef struct { unsigned char *data; size_t length; } qfli_request_bytes;
/* enum qfli_files_result: QFLI_FILES_OK, QFLI_FILES_INVALID,
 * QFLI_FILES_TOO_LARGE, QFLI_FILES_NO_MEMORY, QFLI_FILES_IO */
qfli_files_result qfli_request_read_owned(const unsigned char *path,
                                        size_t length,
                                        qfli_request_bytes *out);
void qfli_request_bytes_release(qfli_request_bytes *bytes);
```

The header includes stddef.h and conditional C++ linkage guards. The output
owns successful raw bytes; release accepts null and clears the structure.
Failures clear outputs and release every acquired descriptor/allocation. This
private API emits no diagnostic or JSONL. Unsafe acquisition will map to PRE
rejection in the future composed driver; a safe empty/invalid-UTF8 file is read
unchanged and left to the syntax/correlation layer.

Walk an absolute, component-canonical, NUL-free path using held directory
descriptors. Linux/Android intermediate opens use O_PATH, O_DIRECTORY,
O_NOFOLLOW and O_CLOEXEC, so search-only system ancestors remain traversable.
Do not require their ownership to equal the caller. Require the containing
directory and final file to belong to the actual process effective UID. Do not
read a caller UID from JSON, environment or an extension identity. Open the
leaf once with O_RDONLY, O_NOFOLLOW, O_CLOEXEC and O_NONBLOCK; fstat must prove
a regular file with permission/special bits exactly 0600 before any read.
Do not invent a session-name grammar or impose project-entry character rules.

Reject a stat size above 65536 before allocating the read buffer. Read and
probe EOF using at most 65537 bytes, handle short reads/EINTR, and reject size,
ownership, mode or integrity metadata changes observed on the same descriptor.
Never reopen the checked pathname or chmod/create/truncate a source file.
This does not establish malicious same-UID immutability or Next snapshot lease
provenance. Do not add a fallback that follows links or requires readable
intermediate directories.

Hosted non-root tests cover search-only ancestors, spaces/Unicode, exact raw
bytes including NUL, empty/65536/65537/sparse files, wrong modes/owners,
symlink leaf/parents, nonregular files and no leaks. Provision wrong-owner
fixtures on the hosted runner, then assert as the normal non-root user; do not
skip that gate. Test-only syscall/allocator remapping must exercise short read,
EINTR, mutation and failure cleanup without adding production hooks. A changed
path after fd acquisition may fail or continue on the original safe inode;
it must never read a replacement/outside file. Compile strict C11 with ASan
and UBSan and run through the existing pull_request Native workflow only.

The existing Android NDK 27.0.12077973/API-24 matrix must also compile and link
the reader with strict C11 warnings and no undefined symbols. Linux behavior
tests cannot establish Bionic header, stat-field or symbol compatibility. The
isolated link-check shared object is not a driver or shipped native payload.
Keep all existing matrix ABIs as compile coverage; this does not add armv7 to
the future two-ABI extension. Retain the compile log and source hashes. Actual
Android UID/search-only/SELinux/fdsan behavior remains a later runtime gate.

### Reader test interposition correction — December 4, 2026

Native run 47153425727 proved the command-line libc remaps were bypassed:
the reader object referenced `open`, `openat` and `__read_chk`, while close
referenced `qfli_test_close`. The first close had no recorded acquisitions.
Root approves one additional test-only header,
`test/native/toolchain_request_files_interpose.h`, loaded with `-include`
only for the reader object. It establishes the production feature macros,
loads all reader system headers, declares plain test wrappers, then remaps
calls. The harness and production builds retain their normal libc declarations.
Require all eight wrapper references and reject raw/redirected target-operation
symbols in the reader object before linking. Keep optimization, fortify,
sanitizers and the strict descriptor/allocation ledgers. No reader change is
needed for this test-build defect. p4 owns the test header and wrapper correction;
root owns records, review and hosted integration.

## Amendment 4 receipt — December 4, 2026

Read exact Next commit `bd9a9e5fd29ed2fbdaef3309efb719ea43fcbfcd`, design
blob `9ea3fe76c25afe3e007d338c06b15d4dd84892fc`, implement blob
`5c3356c780153bfdceb9601bffd610b63ce3fe75`, and review-receipt blob
`27c4f89bedd1c6d46b339a46710f60f7a3716728`. Decoded action engine,
Archive.id and delivered artifact.id must fullmatch `[\x21-\x7e]{1,64}`.
Count decoded bytes, preserve exact identity and never derive filesystem,
URI or shell syntax from these IDs. Punctuation is valid; whitespace,
controls, DEL, non-ASCII and more than 64 decoded bytes are invalid. Apply
hosted A45 vectors when each Web capability/asset/artifact boundary exists.

No request-envelope or PRE/POST rule changes. PackageName grammar remains
pending its separate Next clarification. Closed schemas, canonical escaping,
independent paths and advertised-engine membership remain unchanged. The
separately accepted classifier is `3ae0f5b7648df0f3585cbdbb6fb2243b135383d2`.
HTTP, preserved-binary acquisition and canonical ZIP/payload inventory drafts
remain unadopted. This documentation pin supplies no green Core/Next runtime
implementation, device or release evidence.

## Independent project file openers — December 4, 2026

Root approves the exact private API, canonical absolute-root spelling, bounded
relative-entry grammar, descriptor ownership and hosted gates in
`research/project-files-decision.md`. p2 owns the new project header/source,
p4 its four test files, p3 read-only review, and root workflow/spec integration.
The request reader and JSON parser remain unchanged. The new helper performs
post-accepted filesystem semantics only; no composed driver or snapshot/UID
acceptance follows from these unit gates. PackageName and HTTP decisions remain
pending their separate owners.

## Amendment 5 and private envelope decision — December 4, 2026

Authority at this receipt was Next `67b384e0be946af43796852ceb920f15ee0b5c42`,
design blob `40c81bc0e2da3c9339ecaab8c0069627d92c637a`, implement blob
`cc147c9026accc8ce5632305d81b9c73c28178cc`, receipt blob
`2a0be7a9317f6caf8ad8f40047a21e12ffec86a0`. Root inspected the exact Git
objects and confirmed the published contract branch points to that commit.
This supersedes the earlier pending-package statements without rewriting their
historical review evidence. Package syntax is decoded ASCII fullmatch
`[A-Za-z][A-Za-z0-9_]*(?:\.[A-Za-z][A-Za-z0-9_]*)+`, 3..223 bytes.
A valid different package remains correlatable and is echoed exactly; Next
owns catalog/installed-snapshot admission. HTTP and external runtime gates
remain unchanged and unaccepted.

Root approves the independent silent checker and hosted gate boundary in
`research/request-envelope-decision.md`. It consumes the existing opaque JSON
document and returns borrowed correlation token views. It validates only the
closed root/lease structure and correlation syntax, including the compiled ABI.
Semantic fields remain post-accepted work. No driver or event writer is added.
