# Release verification contracts

## 1. Scope / Trigger

Apply to Android/OHOS release builds, native integration tests and offline
store-readiness work. Product source stays in `qfli_web`; generic core defects
require a declared shared owner and a separate core commit.

## Cloud-only precedence — 2026-11-27

Run builds, tests, lint, package verification and installation only in GitHub
Actions. The historical local commands and cleanup guidance below do not
authorize local execution. Record actual run outcomes in the migration task.

Runs `45969409234`, `45969409276` and `45969409494` passed their native jobs
at Web SHA `ab12fa6313acee4cd2709796ee333561f8d0f8dd`. They do not prove app
checks or package success. Cloud-check run `45969407193` and app-packages run
`45969409158` failed workflow validation before jobs ran. The invalid
`runner.temp` reference in job-level `env` at cloud-check line 87 is assigned
to Pi p2. No test or app package has passed yet.

Keep Core at `b756b2eaf9fb941d6bdad30a7ba4262d7341e2ce` under the
2026-11-28 05:50 `qflistudio-web.md` targeted ruling. Do not change the pin independently.

## 2. Commands and interfaces

```text
flutter analyze --no-pub lib test integration_test tool
flutter test --no-pub --concurrency=1
flutter test -d <direct-adb-endpoint> integration_test/nginx_runtime_test.dart
flutter test -d <direct-adb-endpoint> integration_test/content_import_test.dart
flutter build apk --release
flutter build hap --release
```

## 3. Contracts

- Serialize platform builds and plugin-registry regeneration. In the installed
  Flutter OHOS toolchain, switching debug/integration to release with `--no-pub`
  leaves `GeneratedPluginRegistrant` referencing the dev-only integration-test
  plugin. Use pub-enabled builds on mode transitions; do not patch generated
  registrants or ship test-plugin dependencies as a workaround.
- The native test must propagate smoke exceptions into a failed test.
  `tester.runAsync` reports exceptions through the binding: assert
  `tester.takeException()` after awaiting it. Logging `FAIL` and returning is
  forbidden. Require the packaged native engine on every shipping mobile target.
- The recursive-watch capability probe owns an independent directory. Never
  register a duplicate watch on the live server root: Android's Dart inotify
  path can assert on that duplicate. Test SSE delivery when watching works;
  record a capability skip only when watching genuinely is unavailable.
- The new OHOS artifact is `ohos/entry/build/default/outputs/default/`.
  A historical `build/ohos/hap/*signed.hap` is not proof of the current build.
  Signing profiles must bind `com.azurekiln.qfli.webforge`. Do not substitute a
  sibling product's profile/bundle identity. Never commit private signing data.
- Resolve HDC local paths to real absolute Windows paths before file transfer.
  Use the direct ADB endpoint when an mDNS serial contains spaces. Never restart
  shared device services or install over a sibling app to fix connectivity.
- The installed official `hap-sign-tool.jar` can print `verify-app failed` and
  return exit code zero. Require an explicit `verify-app success` marker,
  exported certificate/profile, and successful `verify-profile`; also validate
  current profile validity and the exact product bundle. A cryptographically
  valid old HAP still fails current-source catalog byte/hash checks.
- The test-only ArkWeb harness and its source/catalog staging use the separate
  [Catalog Verification](./catalog-verification.md) contract. Full Hvigor ArkTS
  and ArkUI compilation is required; a standalone SDK type check with weaker
  nullability options does not prove the application's compilation contract.
- The installed Flutter OHOS builder defaults to arm64. Build release with
  `--target-platform ohos-arm64,ohos-x64` when verifying the x86_64 emulator;
  native CMake ABI filters alone do not add x86_64 `libapp.so`/`libflutter.so`.
  Inspect actual ELF runtime members for both ABIs before installation.
- This local x86_64 emulator accepts an ordinary unsigned `hdc install -r`.
  Use only the explicit, identity-checked catalog-driver emulator mode above.
  Report unsigned emulator acceptance separately from physical-device signing.

## 4. Validation and error matrix

| Condition | Required outcome |
| --- | --- |
| Mobile runtime missing | Integration test fails; no desktop-style skip |
| Smoke logs a failure | Exception propagates; test fails |
| OHOS Hvigor succeeds but no signature | Report unsigned build separately; Flutter wrapper may exit 1 |
| `bm install` reports 9568320 / no signature file | Record signing blocker; no device pass claim |
| Android release uses debug key | Validation APK only; store signing remains required |
| Phone installation requires manual confirmation | Report actual waiting/rejection; build success is separate |

## 5. Good / Base / Bad cases

- Good: tests pass, fresh archives contain product assets and correct native
  ABIs, then real device evidence is recorded with its exact limitations.
- Base: unsigned OHOS HAP builds, installation rejects missing signature, and
  that blocker is preserved in task results.
- Bad: copying an older signed HAP into the output location, calling a debug-key
  APK store-ready, or weakening native/content assertions to obtain a green run.

## 6. Required evidence

Record analyze/test totals, browser per-entry results, exact build paths and
hashes, bundle/application identities, native library entries, shared-core
revision and separate installation/runtime outcomes. Keep historical platform
evidence dated; it does not replace current-artifact testing.

## 7. Wrong vs correct

Wrong: `flutter build apk --release --no-pub` immediately after an integration
test, then editing the generated registry to silence the missing plugin error.

Correct: `flutter build apk --release` regenerates the mode-specific registry,
and a clean APK build verifies the resulting dependency selection.

## 8. Storage cleanup while preserving incremental builds

- Keep `build/app`, `.dart_tool`, `android/.gradle`, OHOS build/dependency
  directories and `build/native/nginx` when the user still needs fast Android
  and OHOS builds. A blanket `flutter clean` discards useful incremental work.
- Historical `build/native/platform-audit` exports and `build/native/validation`
  emulator data are independent of normal WebForge builds. Before removing
  such exports, archive their patches, source deltas, scripts and small test
  evidence; keep the original `.trellis/tasks` records and unrelated dirty work.
- Validate exact absolute targets inside this workspace, require no tracked
  files in them, and inspect links. Remove reparse points themselves without
  following SDK, global Pub Cache or sibling-workspace targets. Windows long
  paths and WSL symlinks require the same boundary check.
- After cleanup, run `flutter build apk --release` and then
  `flutter build hap --release`. Verify fresh output archives and preserve the
  signing distinction in section 4; unsigned OHOS packaging is not a signed
  release or a device pass. Record archive hashes and measured bytes freed.

## 9. WebForge rollout package contract — 2026-12-02

This `qfli_web` contract records rollout commits `90f3724`, `f31781f`,
`cfaf24b`, `cc25aaa`, `97daa6d` and `84fb4a1`. Cross-app packaging remains
research-only until its scope and contract are approved.

### Manifest and identities

`.github/release-artifacts.json` uses schema 1, targets `main`, and maps both
platforms to workflow `app-packages.yml`:

| Platform | Artifact | Files | Identity |
| --- | --- | --- | --- |
| Android | `app-package-android` | `*.apk` | applicationId `com.azurekiln.qfli.webforge` |
| OHOS | `app-package-ohos` | `*.hap`, `*.app` | bundleName `com.azurekiln.qfli.web` |

Keep the identities distinct. Android release APKs use the debug key; central
signing owns distribution keys. This supersedes the earlier section 3 OHOS
identity `com.azurekiln.qfli.webforge`: current OHOS HAP/APP metadata and
`pack.info` must use `com.azurekiln.qfli.web`. Preserve old evidence as dated
history.

### OHOS outputs, ABI and verification

`.github/workflows/app-packages.yml` requires empty `signingConfigs` and no
product `signingConfig`. Since commit `84fb4a1`, it builds the unsigned release
HAP and APP through one Flutter command:

```bash
flutter build app --release --target-platform ohos-arm64 --no-codesign \
  --dart-define="QFLI_GITHUB_CLIENT_ID=${QFLI_GITHUB_CLIENT_ID:-}"
```

`QFLI_GITHUB_CLIENT_ID` defaults to an empty value. At pinned Flutter commit
`244a0e8abb3085e8675589b13e219af8c41cb7aa`, `build_app.dart` supports the
`app` command, `codesign` flag and `target-platform` option. `buildApp` calls
`assembleApp` with the Flutter build inputs. Hvigor receives
`-p TARGET_PLATFORM=ohos-arm64` and the properties from
`BuildInfo.toEnvironmentConfig()`, including encoded `DART_DEFINES`. Preserve
these properties; do not follow the Flutter command with a bare `assembleApp`
that drops the target and build configuration.

The HAP is
`ohos/entry/build/default/outputs/default/entry-default-unsigned.hap`.
The raw APP is `ohos/build/outputs/default/ohos-default-unsigned.app`;
Flutter copies it to `build/ohos/app/ohos-default-unsigned.app`. The current
workflow verifies and stages the raw APP, not that final Flutter copy. It
requires exactly one `*-unsigned.hap` in the HAP directory and one `*.app` in
the raw APP directory. Both must be nonempty and have modification times at
or after the build-start marker. Uploaded filenames are
`qfli-webforge-<version>-ohos-arm64.hap` and
`qfli-webforge-<version>-ohos-arm64.app`.

The required HAP runtime is arm64-v8a. The workflow also restricts the runner
copy of entry-module `abiFilters` to arm64-v8a. Historical run `46787344986`,
before `84fb4a1`, built both outputs but its separate bare `assembleApp`
added x86_64 `libapp.so` and `libflutter.so` while module native ABI remained
arm64-v8a. The verifier rejected that partial runtime, as required. Those
outputs are not a valid package set. This records the earlier failure, not
current command behavior or a successful run of the corrected command.
Separate arm64-v8a and x86_64 native Nginx archives do not establish that the
HAP contains two Flutter runtimes.

`scripts/verify_app_package.py` requires the runtime ABI set to equal the
requested set. Each runtime ABI must contain `libapp.so`, `libflutter.so`,
`libqfli_nginx_napi.so`, `libqfli_web_syntax.so` and
`libqfli_web_cdp_transport.so`. Validate every packaged `libs/**/*.so` as
little-endian ELF64 DYN for its directory ABI. Require Nginx and QuickJS
markers. Reject process Nginx executables. Dependency-only ABI libraries must
still match their directory ABI. The package verifier does not check LOAD
alignment; native OHOS CI checks 16 KiB LOAD alignment on its arm64-v8a and
x86_64 libraries. Do not confuse those libraries with HAP runtime coverage.

For an APP, require exactly one nested HAP and no HSP. Recheck the nested HAP's
identity, members, ABI and ELF content. The verifier allows a standalone HAP
to omit `pack.info`. The complete nested member-name set must always equal
the standalone HAP set, including any `pack.info`. Require byte-identical payloads except regenerated
`pack.info`. Validate outer APP and available HAP `pack.info` metadata against
bundleName `com.azurekiln.qfli.web`, module version and the single `entry`
module. Reject added, missing or changed payload members.

### Android ABI and ELF

The Android APK is `qfli-webforge-<version>-android.apk`. It targets
`armeabi-v7a`, `arm64-v8a` and `x86_64`; require Flutter, Nginx and QuickJS
libraries for each ABI, plus manifest, DEX and Flutter asset manifest. Verify
Nginx and QuickJS markers per ABI. Before packaging, hosted Android CI checks
each fresh Nginx ELF's machine, DYN type and 16 KiB LOAD alignment. The package
verifier checks members and markers, not ELF headers of every Android library.

### Apple and Windows hosted build contracts

The macOS bundle scripts initialize signing arrays with mandatory
`--force --sign <identity>` arguments, then append timestamp/runtime options
only for non-ad-hoc identities. Keep arrays nonempty under Bash 3 with `set -u`.

The Windows job verifies the pinned Inno installer and runs its PowerShell
check with `powershell -File`. In historical run `46793226937`, Windows job
`143164080251` passed the Inno signature, product-version and SHA-256 checks,
then failed during dependency checkout with a long-filename error. Commit
`97daa6d` adds `git config --global core.longpaths true` as the first Windows
step in `.github/actions/setup-app-build/action.yml`, before the Core and
Flutter dependency checkouts. Preserve this checkout configuration; the fix
is not evidence of a successful Windows package run.

Before Inno installation, require all three markers: `PASS signature:`,
`PASS product version:` and `PASS SHA-256:`. Preserve the installer's `.exe`
source and install to the distinct `-compiler` target. Keep `ISCC.exe` on a
Unix path for Bash, use `cygpath -w` for `/DSourceDir` and `/DOutputDir`, and
set `MSYS_NO_PATHCONV=1` for commands with slash-prefixed Inno switches.

Historical run `46810573308`, Windows job `143229595648`, matched all 47
installed payload files to the built tree and observed exit 0 from the original
Inno uninstaller, but log cleanup failed with `WinError 32` while its TEMP
clone still held the log. Commit `6e1c924` makes
`scripts/verify_app_package.py` wait for the owned uninstaller process tree
through `Start-Process -Wait -PassThru -WindowStyle Hidden`, requires a
nonnull exit code of zero, and limits the wrapper to 300 seconds. Strict
cleanup shares one 30-second budget across the owned temporary directory,
installer log, uninstaller log and wait script. Retry only Windows sharing or
lock violations 32 and 33, attempt every owned path, and preserve any primary
verification error when reporting cleanup failures. Emit the uninstaller
`PASS` only after verification and cleanup succeed. Keep all payload equality
and uninstall assertions. The same run's Android, iOS, Linux, macOS and OHOS
package jobs succeeded, including both unsigned OHOS HAP and APP. Hosted
regression evidence from p5 remains pending; `6e1c924` does not establish a
new Windows package pass.

### Hosted regression gates

The OHOS job in `.github/workflows/app-packages.yml` runs
`python3 -B scripts/ci/test_verify_app_package.py` before tool downloads. Keep
regressions for identities, complete ABIs, ELF, member equality, regenerated
validated `pack.info`, and HAP/HSP rejection. Feature changes run through PR
checks; retain the `main` push trigger for exact published-source validation.
Historical run `46787344986` produced candidate HAP/APP outputs but failed
the package contract because of the partial x86_64 runtime. The corrections
in `84fb4a1` and `97daa6d` do not establish a new successful package run.
Package checks are not signing, installation or device acceptance.

### Main acceptance evidence — 2026-12-02

Hosted run `46880290872` (`App packages`) completed `success` for a `push` to
`main` at Web source `44b811ce8a1bd64e0586e8bbe82e6749db8f05ad`. The source
policy/workflow job `143457207042`, Flutter analysis/unit-test job
`143460729894`, and all six package jobs completed successfully. The release
job `143490510016` was skipped because this was not a version-tag run, so this
record claims package acceptance only and not GitHub Release publication.

The run recorded the exact shared inputs required by this contract:

- Core: `b756b2eaf9fb941d6bdad30a7ba4262d7341e2ce`
- Flutter tag: `3.41.10-ohos-1.0.0`
- Flutter peeled commit: `244a0e8abb3085e8675589b13e219af8c41cb7aa`

Windows job `143472947552` completed successfully. Its hosted regression step
ran `python -B scripts/ci/test_verify_app_package.py WindowsInstallerCleanupTests`
and logged `Ran 6 tests` followed by `OK`. The package verifier logged
`PASS payload: 47 file(s) of installed payload match built tree byte for byte`,
`PASS uninstaller: exit 0`, and the Windows package-content PASS. The installer
was explicitly `NotSigned`; this is unsigned package evidence, not
Authenticode or distribution-signing acceptance. Artifact `app-package-windows`
was finalized as artifact `15604593083` with final size `48551633` bytes.

OHOS job `143472947558` completed successfully. The hosted workflow used
`flutter build app --release --target-platform ohos-arm64 --no-codesign` and
verified empty signing configuration. It produced a fresh unsigned HAP of
`54008732` bytes and APP of `22457943` bytes. The verifier confirmed bundle
`com.azurekiln.qfli.web`, arm64-v8a application runtime, the nested APP HAP
payload, and `PASS payload: 53 file(s) of APP entry HAP match standalone HAP
byte for byte`. Artifact `app-package-ohos` was finalized as artifact
`15606281306` with final size `76468290` bytes. The HAP and APP remain unsigned
inputs for later central signing and are not device or store acceptance.

The Android job `143472947546` also completed successfully. Its verifier
recorded `CN=Android Debug`, passed the Android package checks, and uploaded
artifact `app-package-android` as artifact `15605432664` with final size
`43540045` bytes. This confirms the permitted debug-key boundary only. The
run's package results do not provide distribution signatures, provisioning,
notarization, device installation, or store acceptance. Earlier failed and
pending records in this section remain unchanged historical evidence.
