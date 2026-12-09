# Native Nginx Runtime

> Contract for building, packaging and running the retained upstream Nginx
> engine across platforms. Apply when changing `scripts/`, `vendor/nginx/`,
> `native/nginx/`, the Nginx host classes or platform runners.

---

## Scope

`qfli_web` ships upstream Nginx 1.31.6 in two shapes:

- **Process engine** — a standalone `nginx` binary executed by
  `ProcessNginxHost` (desktop; historically Android/OHOS).
- **Embedded engine** — the same sources compiled in-process behind the
  `qfli_nginx_version/start/poll/stop/release` C ABI, delivered as a shared
  library or static archive and driven by `EmbeddedNginxHost`
  (`qfli_studio_core` channel `qflistudio/nginx`). The embedded build omits
  `ngx_process.c`, `ngx_process_cycle.c`, `ngx_daemon.c` and
  `ngx_setproctitle.c`, so it never forks/execs.

Both run under `NginxSession` (`lib/services/nginx_session.dart`), which owns the
public loopback listener while a private `WebDevServer` middleware keeps static
protection, SPA, proxies, SSE and diagnostics.

## Build Contracts

All builders resolve paths from the repo root and share the retained source at
`vendor/nginx/nginx-1.31.6.tar.gz`, verified against
`vendor/nginx/HASHES.sha256` (SHA-256
`974ed5298a5e398e008704ed5db284e655fc270c596493dbccada452448fc9f1`).

| Target | Script | Output |
|--------|--------|--------|
| Windows (prebuilt) | recorded in `vendor/nginx/SOURCE.json` | `assets/runtime/nginx/windows/nginx.exe` |
| Linux / macOS | `scripts/build_nginx_desktop.sh <platform>` | `assets/runtime/nginx/<platform>/nginx` |
| Android | `scripts/build_nginx_android.sh <abi> <NDK> [OUTPUT_DIR]` | `<OUTPUT_DIR>/libnginx_exec.so`, default `android/.../jniLibs/<abi>/libnginx_exec.so` |
| OHOS (embedded, shipped) | `scripts/build_nginx_embedded.sh ohos <out> <sdk-native-root> <abi>` → linked by `ohos/entry/src/main/cpp/CMakeLists.txt` | `libs/<abi>/libqfli_nginx_napi.so` |
| OHOS (process, obsolete) | `scripts/build_nginx_ohos.sh <abi> <SDK>` | `libnginx_exec.so` — no longer shipped |
| Linux / iOS / OHOS (embedded) | `scripts/build_nginx_embedded.sh <platform> <output> ...` | `libqfli_nginx.a` + `libqfli_nginx.so` |
| iOS bundle | `scripts/bundle_nginx_ios.sh` | Runner static archive |
| macOS bundle | `scripts/bundle_nginx_macos.sh` | `Contents/Helpers/nginx` |

Rules:

- Android's optional output directory is resolved from the caller's working
  directory before the builder changes directory. Two-argument application
  calls retain the default per-ABI destination. Hosted native CI exercises a
  relative destination containing a space, checks the nonempty output and
  compares the staged bytes before existing ELF gates. Dynamic-section logs
  are dependency-review evidence, not a DT_NEEDED allowlist assertion.
- Android and OHOS process builds require `-Wl,-z,max-page-size=16384` and the
  `ohos_socket_compat.h` / Android socket compat patches.
- The embedded build's forbidden-symbol gate (`fork`, `exec*`, `posix_spawn`,
  `kill`, `setproctitle`, `exit`, ...) is a hard fail. Do not weaken it.
- The HarmonyOS native SDK ships a Windows `clang.exe`. Under WSL the build tree
  must sit on a Windows-visible mount, so set `QFLI_NGINX_BUILD_ROOT=/mnt/<drive>/...`;
  a WSL-only path such as `/tmp` makes configure fail with a bare
  "C compiler ... is not found". The OHOS branch of the script now rejects it early.
- Retained upstream source, patches and packaged binaries are covered by
  `HASHES.sha256`; update `SOURCE.json` and the hash file together when inputs
  change.

## Platform Rules

- **HarmonyOS ships the embedded NAPI engine, never a process executable.**
  `module.executableBinaryPaths` makes `bm install` fail
  (`9568449 ERR_INSTALL_CHECK_BIN_FILE_FAILED`) on a HarmonyOS 7.0 phone even
  though the ELF is valid. The shipped HAP instead carries
  `libs/<abi>/libqfli_nginx_napi.so`, built from the per-ABI `libqfli_nginx.a`
  embedded archive via `externalNativeOptions`; the NAPI exports
  `version/start/poll/stop/release` over `qfli_nginx_*` and backs the
  `qflistudio/nginx` channel. Do not reintroduce `executableBinaryPaths`.
- **Do not package host executables.** A cross-built runner must not ship a
  host-architecture binary. Missing native delivery on a shipping mobile target
  fails its integration gate; only unsupported desktop development hosts may skip.
- **Android** packages PIE executables under `jniLibs/<abi>/` with legacy
  library extraction; `nginxPath` returns `applicationInfo.nativeLibraryDir`.
- **iOS** links a static archive (no `fork`); every object must match the
  device/simulator platform before linking. Apple build/sign/runtime gates stay
  separate from Linux compilation. Cross-target compile-only feature probes
  cannot detect Darwin's unimplemented unnamed POSIX semaphores. The iOS
  builder sets `NGX_HAVE_POSIX_SEM=0` and `NGX_HAVE_PWRITEV=0`; the latter keeps
  the upstream `writev()`/`lseek()` fallback because the iOS 13 SDK declares
  `pwritev()` as iOS 14-only. Keep `-Werror` and all forbidden-symbol gates.
- Keep engine evidence distinct per platform; a Linux embedded pass does not
  prove an Apple or Android pass.

## Verification Commands

```bash
sha256sum --check vendor/nginx/HASHES.sha256
bash scripts/build_nginx_embedded.sh linux /abs/output   # builds .so + lifecycle test
bash scripts/test_nginx_embedded.sh /abs/output          # real-library lifecycle cases
bash native/nginx/embedded/run_access_log_regression.sh /abs/output/libqfli_nginx.so   # -t/serve/stop/serve access log
# device gate (propagates smoke exceptions into real test failures):
flutter test -d <device> integration_test/nginx_runtime_test.dart
```

`tool/nginx_smoke.dart` must be run on real hardware/emulator and print its PASS
marker; shell `nginx -V` and an APK/HAP build alone are not execution evidence.

## Status Notes (do not overstate)

- Linux embedded: real-library lifecycle cases verified.
- Windows: native transport/lifecycle tests pass; the full GUI build lacks VS C++
  tools.
- Android x86_64: application smoke PASS on an API 37 / 16 KiB emulator.
- Apple (iOS/macOS): source/build integration exists; no build/sign/device pass
  is claimed without Xcode and Apple hardware.
- HarmonyOS: the embedded NAPI engine is built for arm64-v8a and x86_64, both
  archives pass the forbidden-symbol gate, and the signed dual-ABI HAP installs
  on a HarmonyOS 7.0 phone with no `executableBinaryPaths`. The on-device
  `tool/nginx_smoke.dart` run passes HTML/CSS/404, native HTTP and WebSocket
  proxying, diagnostics, the native access log, port-conflict, stop, restart and
  `engine: auto`; only live reload is skipped because the OHOS sandbox delivers
  no recursive filesystem watch events. A general embedded defect it exposed is
  fixed: a configuration check (`-t`) before the server left `ngx_time()` at 0,
  so the access-log handler treated the line as a disk-full duplicate and skipped
  it. `ngx_time_init()` repoints `ngx_cached_time` at slot 0 without resetting
  the static slot cursor, and `ngx_time_update()`'s same-second early return did
  not repoint the pointer; the fix repoints `ngx_cached_time` in that early
  return (`vendor/nginx/patches/embedded-time-cache.patch`). Regression:
  `native/nginx/embedded/access_log_probe.py` and
  `native/nginx/embedded/run_access_log_regression.sh` cover server-only,
  `-t`-then-server, server-then-server and `-t`/serve/stop/serve.

See [Web Runtime](./web-runtime.md) for the full engine/session contract and
`vendor/nginx/VALIDATION.md` for the evidence log.

The HarmonyOS device evidence above is historical (2026-10-12). The fresh
2026-10-15 release HAP is unsigned because no WebForge-bound signing profile is
available; installation rejects it with 9568320 (no signature file). Do not use
the old signed artifact as evidence for the new release. Follow
[Release Verification](./release-verification.md) for current-artifact gates.

## Hosted native build contract

### 1. Scope / Trigger

Changes to native builders, retained sources or CI packaging use
`.github/workflows/native-build.yml`, `native-ohos-build.yml` and
`native-apple-build.yml`. Deliver only Android, OHOS, iOS and macOS native artifacts.
Linux is a host regression target with logs only. Compilers/SDKs are installed
toolchains, not source-built deliverables.

### 2. Signatures

```text
python3 scripts/package_native_artifacts.py --platform android --abi ABI --input build/ci/android/ABI
python3 scripts/package_native_artifacts.py --platform ohos --abi ABI --input build/ci/ohos/ABI
python3 scripts/package_native_artifacts.py --platform ios --abi ARCH --apple-sdk SDK --input build/ci/ios/SDK/ARCH
python3 scripts/package_native_artifacts.py --platform macos --abi ARCH --apple-sdk macosx --input build/ci/macos/ARCH
```

### 3. Contracts

- Linux runs syntax, embedded lifecycle, access-log and portable CDP behavior tests.
- iOS publishes device ARM64 and simulator ARM64/x86_64 separately. SDK names are
  included in archive labels; never use a device ARM64 archive in a simulator.
- macOS publishes ARM64 and x86_64 libraries from matching hosted architectures.
  Native artifacts target macOS 11.0, consistent with the existing syntax builder.
  This does not change the Flutter application's deployment target or prove it
  works on an older OS. Set the syntax dylib ID to `@rpath/libqfli_web_syntax.dylib`.
- Apple archives require Mach-O platform/architecture checks. macOS runs its own
  syntax and Nginx HTTP smoke; Linux `/proc`-based lifecycle tests are not Apple
  runtime evidence. iOS library compilation/linking is separate from device use.
- Scope Apple deployment-target environment variables to their matching job.
  Do not expose `IPHONEOS_DEPLOYMENT_TARGET` to macOS compiler feature probes.
- Android uses NDK `27.0.12077973`. Invoke
  `$ANDROID_HOME/cmdline-tools/latest/bin/sdkmanager`; do not assume PATH contains it.
- OHOS uses the public Linux native SDK `6.1.0.31` / API 23 with a pinned archive
  SHA-256. This differs from the local Windows SDK `6.1.0.32`.
- `ohos_cc.sh` converts paths only for Windows `.exe` under WSL. Native Linux
  compiler paths remain Unix paths. The OHOS embedded branch respects `AR` and
  `NM`, which CI points to SDK LLVM tools.
- Every run compiles new libraries. OHOS replaces checkout prebuilt archives with
  that run's archives before CMake links NAPI. Do not publish stale tracked outputs.
- Archives contain only required binaries, public headers, licenses, evidence,
  a commit/run manifest and relative SHA-256 checksums. A tar.gz preserves mode
  bits inside the Actions ZIP. Artifact retention is 14 days.
- Cloud compilation does not clean local caches or bypass app-native compilation.
  APK/HAP/IPA, app signing and device acceptance remain separate.

### 4. Validation & Error Matrix

| Condition | Result |
| --- | --- |
| SDK/source checksum mismatch | Fail before compilation |
| Missing/empty required binary | Packaging fails |
| Wrong mobile ELF ABI or LOAD alignment below 16 KiB | Verification fails |
| Missing OHOS C ABI/NAPI registration | Verification fails |
| Build or test fails | Keep failure; upload diagnostic logs |
| Hosted build passes | Claim compilation and named host tests only |

### 5. Good / Base / Bad Cases

Good: fresh dual-ABI OHOS archives feed CMake, ELF/symbol gates pass and artifacts
upload. Base: native libraries compile without a signed application. Bad: upload
an old prebuilt library after a failed compile or call a native archive an installer.

### 6. Tests Required

Run actionlint, Python syntax checks, the hosted Linux behavior tests and mobile
ELF gates. Shell wrapper checks must retain spaces and compiler exit codes.
Inspect artifact membership and SHA-256 manifests. Use the actual run SHA when
recording evidence; historical builds cannot prove a later source revision.

### 7. Wrong vs Correct

Wrong: unconditionally call `wslpath` for a Linux SDK, hardcode host `nm`, or assume
`sdkmanager` is on PATH. Correct: choose path conversion by compiler/host, honor
`AR`/`NM`, and use the installed Android command-line-tools path.

### 8. Hosted Android repository throttling

The APK job invokes `scripts/ci/run_android_build.py --log PATH -- COMMAND...`
with the unchanged Flutter argv. Only a same-line Gradle GET/HEAD failure for
`repo.maven.apache.org/maven2/` or `plugins.gradle.org/m2/`, explicitly followed
by HTTP status 429, enables retry. Use three total attempts with 30 and 90
second delays. Every attempt must independently qualify; a later compiler
failure stops immediately. Exhaustion returns the last build's exit code.

Keep streamed combined output, separate attempt logs and the aggregate log in
the hosted logs artifact. `scripts/ci/test_run_android_build.py` runs before
the APK build and checks classification, backoff/exhaustion, per-attempt state,
argv preservation and a real child's stdout/stderr and failed exit. These
regressions do not establish an APK pass; the full build/verifier still must
succeed. Repository throttling never justifies changing dependency pins.

### 9. Independent toolchain JSON syntax

`native/toolchain/json/qfli_json.h` exposes a C11 syntax library with conditional
C++ linkage guards. `qfli_json_parse` accepts at most 65536 raw bytes and exactly
one JSON value surrounded only by JSON whitespace. It checks UTF-8, escapes,
surrogate pairs and duplicate decoded object keys at every depth. Number tokens
retain their original lexemes. Escaped NUL stays length-aware decoded text.
Envelope, correlation, lease and action semantics belong to later validators.

The document owns flat preorder tokens and text independently of the input.
Tokens carry `kind`, `parent` (`SIZE_MAX` at the root), exclusive subtree `end`,
`text` and byte `length`. Object children alternate key strings and value
subtrees. Every failed parse clears the output and releases partial allocations;
allocation failure returns NO_MEMORY. Freeing null is valid; null-document
counts are zero and null/out-of-range token lookups return null.

Keep grammar traversal and duplicate-key sorting iterative, with input-bounded
storage and no arbitrary lower nesting/key-count cap. Avoid quadratic scans of
all earlier object keys. Separate document storage from parser scratch so a
later parse or freeing another document cannot change live tokens/text.

The Linux Native build job invokes `scripts/test_toolchain_json.sh` with an
explicit output path, including spaces. Strict C11 warnings, ASan and UBSan
apply to the library and test-only stdin harness. Tests cover token topology,
Unicode/numeric syntax, decoded duplicates, NUL, deep/wide input, raw-byte caps,
independent document lifetimes and deterministic allocation-failure cleanup.
Allocator remapping belongs only to the test build, with no production hooks.
Retain the suite log and require its actual hosted success before acceptance.
This suite establishes no driver, APK, Next-UID, preview or OHOS receiver proof.

### 10. Owned toolchain request file

`native/toolchain/files/qfli_request_files.h` exposes the private Linux/Android
`qfli_request_read_owned` and null-safe `qfli_request_bytes_release` functions.
The reader takes an explicit-length absolute component-canonical path, walks
held O_PATH directory descriptors with no-follow/CLOEXEC flags, and opens the
leaf once read-only/no-follow/nonblocking. Search-only system ancestors need
not belong to the caller. The containing directory and regular exact-mode-0600
file must belong to the actual process effective UID.

Reject an oversized stat before read-buffer allocation, then read at most
65537 bytes to enforce the 65536-byte cap including an EOF probe. Preserve raw
bytes and safe empty input. Handle short reads and EINTR; compare the same
file's identity, mode/owners, size, link count, mtime/ctime and actual bytes
before publishing the result. Recheck the held parent and effective UID.
Close each acquired fd once, including error paths; never retry Linux close
after EINTR. Failure clears output and releases partial allocations. The
caller owns successful bytes and must release them before reusing the result.

Do not parse JSON or emit driver events here. Caller-owned modes/descriptors
do not prove Next snapshot provenance or malicious same-UID immutability.
No arbitrary ancestor mode, session-name grammar or project-entry restrictions
belong to request acquisition. Project entry, assets and output paths have
their own later contracts.

The hosted native Linux gate compiles strict C11 with ASan/UBSan and runs real
non-root fixtures, including privileged setup of wrong-owner objects and
root-owned search-only ancestors inside its explicit output directory. These
fixtures are mandatory. Test-object-only remapping injects syscall/allocation
failure, EINTR, short reads and observed metadata changes. Real mutation and
pathname replacement cases require either failure or the original safe inode,
with no reopened path, leaked fd/allocation or exposed bytes on failure.
This helper gate does not establish Android UID or composed PRE/POST behavior.

The existing Android matrix separately compiles/links this reader against the
pinned NDK 27.0.12077973, API 24, without host test remapping or execution.
Strict warnings and undefined symbols fail the step. Its isolated link-check
DSO stays outside the explicit shipped native payload; keep only its diagnostic
log/source hashes as evidence. This covers Bionic compile/link compatibility,
not on-device ownership, search-only traversal, SELinux or fdsan behavior.

### 11. Hosted libc fault-injection boundary

Scope: the owned-request test object only. The command remains
`bash scripts/test_toolchain_request_files.sh OUTPUT_DIR`; its library compile
uses `-include test/native/toolchain_request_files_interpose.h` with an absolute
quoted path. The normally compiled harness supplies `qfli_test_open`,
`qfli_test_openat`, `qfli_test_fstat`, `qfli_test_read`, `qfli_test_close`,
`qfli_test_geteuid`, `qfli_test_malloc` and `qfli_test_free`.

The forced header must establish `_GNU_SOURCE` before any system header, load
the reader's complete system-header inventory, declare wrappers without libc
asm redirects or optimizer attributes, then define the call-name remaps.
Do not put remaps in shared compiler flags or instrument the harness itself.
Do not disable fortify, optimization or sanitizers to make interception work.
Review the preinclude inventory whenever the production TU gains an include.

| Hosted condition | Required result |
| --- | --- |
| Any required wrapper symbol absent from the reader object | Fail before link |
| Raw or redirected targeted libc operation remains | Fail before link |
| Close receives an untracked descriptor | Print fd/count/ledger and fail |
| All symbols bind correctly | Continue actual fixtures and fault sweeps |

Good: the reader object references all eight wrappers and the harness invokes
real libc. Base: production and Android compile probes use no test preinclude.
Bad: a macro dump shows `open` renamed while an asm alias still binds libc.
Native run 47153425727 observed exactly this mismatch for `open`, `openat`
and `__read_chk` with `_FORTIFY_SOURCE=3`; it was not a reader double-close.

Inspect `nm -u` on the reader object before linking, then require the existing
non-root fixtures, observed ordinal sweeps, retained-byte/allocation checks,
actual fd counts and ASan/UBSan suite. The final executable intentionally has
real libc references from its harness, so it is the wrong object for this gate.
Wrong: trust command-line macro spelling as interception proof. Correct: load
libc declarations before remapping source calls and check actual object symbols.

### 12. Confined project input descriptors

`native/toolchain/files/qfli_project_files.h` is a separate private Linux/Android
API. The caller supplies already-valid decoded UTF-8 slices after envelope
acceptance. The helper validates path bytes and opens descriptors; it neither
decodes JSON nor emits protocol events or proves snapshot provenance.

`qfli_project_root_open` accepts an absolute canonical path up to 4096 bytes,
with one leading slash, no repeated/trailing slash or dot/dot-dot components.
`/` is lexical input subject to the same owned/readable-directory checks.
Root spelling has no entry-character or 64-component restriction. Traverse
component-wise using no-follow O_PATH intermediates so long absolute paths
and search-only system ancestors work. The final caller-owned root is a
readable O_RDONLY directory with CLOEXEC and actual effective-UID ownership.

`qfli_project_entry_open` borrows that live root and never closes or changes
it. Require fstat directory/effective-UID checks and F_GETFL O_RDONLY without
O_PATH. Entry is at most 240 UTF-8 bytes and 64 components; reject absolute,
colon, backslash, NUL/C0/DEL, empty/dot/dot-dot and symlink components. Preserve
valid Unicode/spaces and ordinary leading-dot filenames. The returned owned
fd is O_RDONLY|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK, regular and effective-UID owned.
There is no request-file 64-KiB content ceiling, exact 0600/0700 mode or
single-hard-link requirement. All failures leave output -1 and retire newly
acquired fds exactly once; Linux close errors never trigger close retry.

The Linux hosted harness uses real non-root fixtures, mandatory wrong-owner
and root-owned 0111 setup, exact byte/component limits, descriptor identity,
readability, lifetime and deterministic fault/replacement checks. Keep its
post-libc-header interposition confined to the library object and audit its
actual symbols. Run strict C11 with ASan/UBSan through the pull_request Native
job. Existing Android matrix rows compile/link the same production source at
NDK 27.0.12077973/API 24; the isolated probe is not shipped or executed. These
gates do not establish real Android UID, SELinux/fdsan or composed PRE/POST
event behavior. Retain the independent Next snapshot lease requirement.

### 13. Request correlation envelope

`native/toolchain/request/qfli_request_envelope.h` checks a real opaque JSON
document without allocation, IO or mutation. It returns OK/PRE_REJECT and six
borrowed STRING token pointers, valid only while their document lives. Clear
every supplied pointer on failure; null input/output rejects. Walk direct pairs
by parent/end and compare complete decoded keys; nested names cannot supply
correlation fields. Keep the root's 13-key set and four-key lease closed.

Only protocol, sessionId and lease are required at this stage. Known semantic
fields may be missing, wrongly typed, fractional/exponent numbers or contain
decoded NUL. Their rejection belongs after accepted in a future caller. Keep
JSON/Unicode/duplicate-key rejection in the existing syntax parser.

Next amendment 5 requires decoded packageName fullmatch
`[A-Za-z][A-Za-z0-9_]*(?:\.[A-Za-z][A-Za-z0-9_]*)+`, 3..223 ASCII bytes.
No Web-only identity, catalog membership, folding, locale classes or separate
segment ceiling. Preserve exact positive decimal-string version up to signed
64-bit max, lowercase session/digest hex, and exact compiled ABI. The source
selects arm64-v8a/x86_64 only from actual compiler builtins; unsupported or
ambiguous targets fail compilation. No request/environment/test ABI selector.

The Linux gate uses the actual parser/checker and owned-reader composition,
strict C11/ASan/UBSan, A46 vectors, exact stage counts, output clearing, raw-input
release before checking, and two live document lifetimes. Test reports do not
simulate a driver JSONL protocol. Keep all commands hosted and bounded.
Actual NDK arm64/x64 compilation additionally checks compiler builtins, the
preprocessed production ABI constant and ELF class/machine. Probe outputs stay
outside shipped payloads. Those probes do not prove Android runtime matching;
no helper test establishes accepted ordering, snapshot identity or preview.

### 14. POST request value host ceilings

`native/toolchain/request/qfli_request_values.h` checks only timeoutMs,
stdinPresent and argv in a real strict JSON document. Its caller first validates
the envelope and emits accepted. This helper is silent, allocation-free and
IO-free; tests report stage outcomes rather than driver events. Other semantic
fields and smaller package limits require later checks before execution.

Require an integer NUMBER lexeme in 1000..120000, a native JSON boolean and an
ARRAY of at most 64 STRINGs. Reject fractional/exponent timeouts without
coercion. Count decoded UTF-8 argv bytes: at most 4096 per argument and 16384 in
total, excluding separators and terminators. Reject decoded NUL; preserve empty
strings, other controls, Unicode and order. Check bounds before arithmetic.

Return scalars and at most 64 actual borrowed STRING token pointers. Every
failure zeroes every scalar and pointer. Traverse direct members only, retain
document immutability and never access a view after its document is freed.
Do not infer stdinPresent from input bytes or select an action's stdinPolicy.
Effective limits remain min(package,host), including smaller/zero argv caps.

The hosted Linux suite uses real reader/parser/envelope/value composition,
strict C11/ASan/UBSan, exact stage counts, raw-input destruction, decoded byte
boundaries, independent document lifetimes and an object import audit. Android
arm64/x64 compiles and links the same production objects and a narrow actual
target harness branch with NDK27/API24; it never executes that branch. Keep
Linux allocator guards and sanitizers out of the Android probe. Neither gate
establishes full semantic admission, Android runtime or preview readiness.

### Pure accepted-frame encoding

`native/toolchain/events/qfli_accepted_frame.h` encodes a complete accepted
JSONL frame into caller-owned bytes. The encoder itself calls the actual
envelope checker; it does not accept fabricated token views or duplicate the
correlation grammar. Known semantic fields remain opaque. Copy exact decoded
ASCII correlation values, fixed seq 1 and a final LF, without a NUL terminator.
The six validated alphabets require no general JSON string escaping.

Preflight every part against remaining capacity before any write. Exact
capacity succeeds; failure preserves all destination bytes and zeroes supplied
written length. NULL buffer/written is INVALID_ARGUMENT; NULL document is
PRE_REJECT. Doc, buffer and length storage must not overlap. No allocation,
IO, diagnostics or mutable global state. Output survives document release.

The hosted Linux gate checks real parser/envelope/encoder composition, exact
bytes and decoded objects, all capacities through exact fit, guarded memory,
failure clearing, input immutability and independent lifetimes under strict
C11/O1/ASan/UBSan. An object import audit and allocation guard enforce the
private dependency boundary. Actual NDK27/API24 arm64/x64 probes compile/link
the same source with real builtins and verify ELF identity/nonzero PIE entry.
They never execute or enter shipped payloads. A pure frame does not establish
stdout emission, event sequence/terminal state, effective transport limits,
driver admission, Android UID or preview readiness.

### Pure terminal-frame encoding

`native/toolchain/events/qfli_terminal_frame.h` constructs done/error frames
from the actual rechecked envelope and typed terminal arguments. Require seq
2..8192, done exitCode 0..255, error exitCode 1..255 and an exact 0/1 truncation
flag. Error codes are the 19 frozen protocol tokens. Strict UTF-8 text is
explicit-length and at most 4096 decoded bytes; empty/embedded-NUL/control
text is encoded with JSON escaping. Malformed Unicode rejects without
replacement. No argv/path content policy applies to diagnostic text.

Preflight complete compact bytes before any destination change. Failure
clears supplied written and preserves the destination. NULL buffer/written
rejects before envelope validation, which precedes terminal argument checks.
Success ends in LF without NUL and survives source release. Inputs and output
storage must not overlap. Keep the encoder allocation-free and IO-free.
It never proves prior accepted delivery, contiguous sequence, single terminal,
effective budgets, process exit or admission. Those belong to the later writer.

Hosted Linux tests compare independent exact bytes/closed objects, validate
UTF-8 boundaries and malformed classes, all codes/scalars, capacity sweeps,
unchanged failures, immutable inputs, NULL precedence and document/output
lifetimes. Audit the terminal object and guard allocations at link. Actual
NDK27/API24 arm64/x64 probes compile/link the same source and narrow harness
branch and verify builtins/ELF; v7 skips this probe. Outputs never join packages.

### 15. Owned output directory acquisition

`native/toolchain/files/qfli_output_dir.h` acquires an existing directory from
an explicit-length decoded UTF-8 path. Require canonical absolute spelling,
no decoded NUL, an actual effective-UID-owned directory and exact 0700 permission
and special bits. The path has no borrowed projectRoot/entry length limit or
component-count/character restrictions. Reject SIZE_MAX before scanning or
adding the terminator, then allocate the validated path copy with checked size.

Walk no-follow O_PATH directory descriptors through search-only system ancestors;
the final fd is O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC. Recheck effective UID
before publication. Return a caller-owned held descriptor, clear output on any
failure and retire each acquired fd before exactly one close. No retry of close,
directory creation, chmod, write, pathname reopen or session-identity claim.
The future caller performs this semantic operation after real accepted.

The hosted Linux gate verifies real non-root owner/mode fixtures, long paths,
descriptor retention and failure/EINTR/allocation/cleanup ledgers under strict
C11/ASan/UBSan. Library-only post-libc remapping and actual object-symbol audit
must prove interception. Two-ABI NDK27/API24 compilation links production source
with strict warnings and undefined-symbol failure and checks ELF class/machine.
The isolated DSO is diagnostic only. These checks do not establish actual Android
Next UID, SELinux/fdsan, session ownership or composed preview acceptance.

### 16. POST request field views

`native/toolchain/request/qfli_request_views.h` checks six required direct-root
STRING fields and optional OBJECT options in a strict-parser document. It
returns actual borrowed tokens for action, language, projectRoot, entry,
outputDir, assetsRoot and options; absent options is NULL. All supplied pointers
are cleared on failure. The helper is silent and performs no allocation, IO or
document mutation. Token/text lifetime ends when the owning document is freed.

Content remains opaque at this layer. Empty strings, decoded NUL, unknown
selector spellings and arbitrary options descendants may pass the type check.
Later selectors, paths, assets provenance and closed options checks must still
admit the request. The real caller validates the envelope and emits accepted
before semantic checks. Tests count real stages without simulating that event.

The hosted Linux gate composes the actual reader/parser/envelope/views, destroys
raw input before checking, audits object imports and checks borrowed identities,
failure clearing, immutability and independent document lifetimes. Actual
NDK27/API24 arm64/x64 probes compile and link a narrow harness branch without
executing it. No probe joins a shipping payload; v7 keeps its existing coverage.

### Private pipe frame sink

`native/toolchain/events/qfli_frame_sink.h` transports one already-validated
frame into a private pipe. It is transport only. Constructors still build bytes
and never write. No driver, sequence tracker or terminal arbiter exists yet.

Init borrows an existing `O_WRONLY|O_NONBLOCK` FIFO and never creates, closes,
duplicates or retunes it. It clears `fd=-1`/`ready=0` first, then checks
`fstat` `S_ISFIFO`, `F_GETFL` access mode and nonblocking flag, and queries the
SIGPIPE disposition. It installs no handler and changes no mask or pending set.
An unsuitable descriptor returns BAD_FD, a nonignored SIGPIPE returns
SIGPIPE_UNSAFE, and syscall failure returns IO. Metadata EINTR fails closed.
Only full success stores the fd and sets `ready=1`. Reinitializing a failed
stream to resume output is a contract violation; retire it and open a new
channel.

Write takes one immutable, nonoverlapping frame of 2..65536 bytes ending in a
single LF, with no interior raw LF and no NUL, plus an absolute normalized
nonnegative `CLOCK_MONOTONIC` deadline. Supplied written storage is zeroed first.
Null arguments reject. A nonready sink returns POISONED before any syscall.
Length, framing or deadline defects return INVALID_ARGUMENT and leave readiness
intact. JSON, UTF-8 and event semantics stay the caller's responsibility.

Each write call rechecks descriptor properties and SIGPIPE once before its first
write syscall. The single caller owns the stream and keeps fd identity, open-file
description flags and disposition stable for the whole channel lifetime,
including between calls, and prevents alternate writers, close and fd reuse.
Thread cancellation, nonlocal exit and reentrant calls are forbidden during init
and write. Sample `CLOCK_MONOTONIC` freshly before every write attempt, retry and
poll. An already expired deadline returns TIMEOUT even when the pipe is writable.
Positive writes advance the emitted prefix. Short writes continue and write
EINTR retries after a new sample. EAGAIN/EWOULDBLOCK polls POLLOUT with remaining
time rounded up to whole milliseconds and clamped to INT_MAX without overflow.
Poll EINTR and timeout recompute remaining time against the same absolute
deadline, and readiness never extends it. POLLERR/POLLHUP/POLLNVAL, readiness
without POLLOUT, a zero write, EPIPE and other IO errors fail closed.

Every transport, precondition and clock failure plus TIMEOUT sets `ready=0`,
even when written is zero. Later calls return POISONED and emit nothing. A failed
frame is never replayed, and no terminal frame may follow its partial prefix on
the same stream. Success means the last write accepted every byte, with no
post-completion clock sample; it does not prove peer receipt or terminal state.
This sink buffers nothing, allocates nothing, writes no diagnostics, transfers
no fd ownership and enforces no aggregate frame or text budget. A future writer
owns ordering, effective limits, terminal decisions and process exit.

The hosted Linux gate uses real nonblocking pipes with actual production source,
strict C11/O1/ASan/UBSan, exact emitted bytes, a full 65536-byte frame drained
concurrently, constructor composition, expired deadlines, peer closure and
SIGPIPE survival, invalid descriptor kinds, access modes, flags and dispositions,
unchanged borrowed flags, input immutability and permanent poison. Library-only
post-libc interposition covers short writes, EINTR, EAGAIN, poll/clock/metadata
failures, zero write and partial-prefix errors; positive injected writes emit
their reported bytes, and an object undefined-symbol audit rejects raw, fortified
or redirected bypasses. Actual NDK27/API24 arm64/x64 probes compile and link the
unchanged source with a narrow target harness branch, without remaps, sanitizers
or execution, and verify builtins, ELF class/machine and nonzero PIE entry. v7
keeps its prior coverage and skips this probe. Probe outputs never join shipping
payloads. Source review alone establishes no hosted, driver or device acceptance.

### Serialized toolchain event writer

`native/toolchain/events/qfli_toolchain_events.h` is the bounded
accepted-plus-one-terminal composition over the real constructors and the
private sink. It owns ordering and terminal single-shot only, for exactly one
accepted frame followed by exactly one terminal frame. It is not a general
event writer, not a driver and not driver completion. It performs no request
parsing, semantic admission, action execution, process exit or peer
confirmation. Caller state is one `qfli_toolchain_events` value, initialized
once per channel; the writer holds a borrowed sink pointer and copies the
documents it needs. Never reinitialize a poisoned writer to resume output on
the same channel.

Init clears state, requires an already ready sink (`fd >= 0` and `ready`),
rejects an uninitialized or poisoned sink as INVALID_STATE, and records the
exact 32-byte lowercase sessionId proven by `qfli_request_envelope_check`.
Sequence 1 is always accepted and the counter starts at 2. `write_accepted`
requires that recorded session, encodes through the real accepted constructor
and is not repeatable. A short write, deadline, descriptor or clock failure
reports TRANSPORT and permanently poisons both the writer and the borrowed
sink; a poisoned writer returns TRANSPORT without syscalls whatever arguments
follow.

The writer includes `qfli_accepted_frame.h` directly instead of reaching the
accepted constructor through an intermediate header. `write_done` and
`write_error` require sequence equality with the writer's counter, then call
the real terminal constructor, then recheck the recorded session with
`same_session` before any transport call. A frame built from another session's
document is demoted to `QFLI_TERMINAL_FRAME_PRE_REJECT` and reports FRAME_REJECT.
The terminal flag is set only after the transport call returns OK.

Error text is bounded to 4096 decoded bytes before encoding. Unknown error
codes, out-of-range exit codes, invalid truncation flags and constructor rejects
return INVALID_TERMINAL and leave the channel usable. NO_SPACE is a preflight
result: the sink is not touched and the writer does not poison, so nothing was
written and the caller may retry with a fitting frame. An entry check also fails
closed with TRANSPORT and poisons the writer when the borrowed sink's `ready`
flag is already clear, keeping writer state consistent with shared sink poison.
One successful terminal frame sets the terminal flag: every later event, and
accepted itself, returns INVALID_STATE and emits nothing. `release` never writes
and never closes the borrowed descriptor. The writer allocates nothing and keeps
no static mutable state; the caller serializes calls.

Hosted Linux will compose the writer with real parser, envelope, both constructors
and the real sink under strict C11/O1/ASan/UBSan and compare complete two-frame
streams byte for byte. It covers pre-accept terminal rejection, another
session's document, repeated accepted, skipped sequence, the 4096/4097 text
boundary, terminal single-shot, unchanged failed preflight, expired deadlines,
a full-pipe failure that keeps its exact partial prefix, unbound writers and
link-only allocation guards. An object undefined-symbol audit requires the real
envelope, accepted, done, error and sink imports and rejects every other
dependency. Actual NDK27/API24 arm64/x64 probes compile and link the writer and
a narrow probe branch without execution, remaps or sanitizers. v7 keeps prior
coverage and skips the probe. These tests never prove stdout emission, request
admission, driver startup, Android/OHOS runtime, Next-UID, preview availability
or release acceptance.

Status on 2026-12-06: root approved this bounded accepted-plus-one-terminal
composition, the `.github/workflows/native-build.yml` step and its two path
triggers are wired to `scripts/test_toolchain_events.sh`, and all three test
files exist. Hosted validation is pending: the Linux and Android writer steps
are wired with existing inputs but have not been executed, so no result is
recorded for this layer. Do not describe these gates as passed. Do not add
writer probes to the terminal-frame harness or wrapper: the merged
terminal-frame slice stays unchanged.

Ownership: `wA4:p4` (`newapi/gpt-6.1-sol`, `max`) is the sole production owner
of the header and source and holds the sink-pointer and terminal-session
revision. `wA4:p5` (`newapi/deepseek-v4.1-flash`, `max`) owns the three test
files. `wA4:p6` reviews production and CI. `wA4:p7`
(`newapi/deepseek-v4.1-flash`, `max`) owns this section, the workflow wiring and
the task records. Align this section to a new production revision only after
`wA4:p4` reports READY.
