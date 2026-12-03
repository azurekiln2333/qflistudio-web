# Web producer gates — research

Status: READY for root review. Text only: no build, test, validator, push,
dispatch, download or product command ran. No capability or eligibility claim.
## 1. Authority and inputs

Revision 1 amendment 3, commit `2ceb001003b4185b01544242116bb7fb0d07e1e4`;
`design.md` blob `8117175f49c174d190b340e29d4851a4bc8dba34` (107009 B);
predecessor amendment 2 `9e74ae678acf87573700161c38bc83e4aa09334f`. Release
records unchanged: draft `63d5e5dc`, schema `6a26e4ee`, receipt `b35fe86b`,
provenance `38853ba6`, promotion `4e4a1aed`. Canonical vectors
`research/capability-canonical-vectors.json` blob `e0829601`, fixture
`qfli-capability-canonical-strings/1`, are normative (35/27/48/41 bytes). Web
source `c33d2076476a89c8d47ebc5fab61c61e93a0638c`.

- `scripts/build_nginx_android.sh:1-88` builds upstream 1.31.6 per ABI to
  `android/app/src/main/jniLibs/<abi>/libnginx_exec.so`, 16 KiB aligned; product
  path only. `vendor/nginx/HASHES.sha256` pins archive `974ed529…`, license, 9
  patches and `android-glob/glob.c` `d9c04df5…`.
- `build_nginx_android.sh:73-74` passes `--without-http_rewrite_module` and
  `--without-http_auth_basic_module`. Only `if`, `return`, `set`, `rewrite` and
  `auth_basic` are removed. Proxy directives remain; map literal keys are
  case-insensitive and this build has no PCRE. No HTTP proof follows.
  Draft `0e3f1840bbf9…` is unfrozen; Next `w6D:p1` owns its revision.
- `android/app/build.gradle.kts:1-58` and `android/settings.gradle.kts:21-26`
  are product-only (Flutter plugin, NDK `27.0.12077973`,
  `useLegacyPackaging=true`). `native/web_syntax` is the editor bridge;
  `nginx_session.dart` and `nginx_host.dart` are Dart, unusable in a PIE. No
  `libqfli_toolchain`, `--qfli-request`, `qfli-toolchain/1`, capability
  document, PIE `main` or `androidToolchain` entry exists here.
## 2. Names the contract fixes

Assets `assets/qfli-toolchain/{manifest,capabilities}.json` and `data/`.
Driver member `lib/<abi>/libqfli_toolchain.so`; manifest `driver` exactly
`{file:"libqfli_toolchain.so",kind:"pie"}`; Android metadata prefix
`com.azurekiln.qfli.toolchain.` with `protocol`, `language`, `version`,
`actions`, `commands`, `assetsVersion`, `manifest`. APK member
`packages/qfli-toolchain-web-<version>-android-arm64-x64.apk`; archive members
`toolchain-provenance.json`, `SHA256SUMS`; gate members include inventoried evidence,
`next-gate-receipt.json`, `next-gate-receipt.sigstore.json`, `SHA256SUMS`;
promotion members `toolchain-promotion.json`,
`toolchain-promotion.sigstore.json`, `SHA256SUMS`. Selector
`qfli-toolchain-web-android`, `applicationId com.azurekiln.qfli.web.toolchain`,
`toolchainId`/suffix `web`, version `[0-9][A-Za-z0-9._-]{0,63}`, ABIs
`["arm64-v8a","x86_64"]`, `longVersionCode` a canonical positive decimal
string of at most `9223372036854775807`.

The Nginx runtime basename is defined by the manifest `nativeFiles` inventory,
one `pie` record per ABI. No capability profile carries a runtime filename; the
driver is the action entry point. Web advertises no public command.

## 3. Gates, jobs and direct outputs

Caller `app-packages.yml` has `toolchain_candidate`, `toolchain_gate`,
`toolchain_promote`; Next reusable has `package_checks`, `probe_api29`,
`probe_16k`, `receipt` — three evidence gates and one receipt writer, not five
gates. The recurring "five" is output fields: `receipt_artifact_id`,
`receipt_artifact_sha256`, `receipt_subject_sha256`, `receipt_writer_job_id`,
`receipt_run_attempt`.

Plain `actions/upload-artifact` exposes `artifact-id`, `artifact-url` and
`artifact-digest` only; it has no `subject-sha256`, `job-id` or `run-attempt`,
and the REST artifact object carries no uploader job or attempt. The draft
requires a reviewed `upload_candidate` wrapper that freezes staging, hashes the
exact APK and emits `artifact-id`, `artifact-digest`, `subject-sha256`,
`job-id`, `run-attempt`, feeding `candidate_artifact_id`,
`candidate_artifact_sha256`, `candidate_apk_sha256`, `candidate_job_id`,
`candidate_run_attempt` one-to-one. `upload_package_checks` and
`upload_probe_report` emit the parallel `report_*` five; `upload_gate_evidence`
the receipt five; `upload_final` supplies its own IDs. Gate needs candidate
only; both probes need `package_checks`; `receipt.needs` is `package_checks`,
`probe_api29`, `probe_16k`; promote needs candidate and gate, resting on the
signed record, reviewed YAML and attempt-scoped job API results.

## 4. Checksums and record fields

`SHA256SUMS` holds one line per other regular member: lowercase hex, two
spaces, canonical relative path, LF, sorted by path, never a hash of itself.
The example's 214-byte count is not a universal length. `evidenceFiles` excludes
receipt, bundle and checksums. Web writes provenance and the full promotion
record after verifying Next's gate receipt. `manifestSha256` is the raw
manifest member, `capabilitiesSha256` the canonical document, `payloadSha256`
the canonical `apk-entry-inventory/1` array of `{path,size,sha256}` over every
non-signature member, not an APK hash. Each `runtimeInputs[]` entry needs `id`,
`source`, `buildInputs`, `producer`, `outputs[]`.

## 5. Frozen driver and capability duties

The driver launches and owns the real Nginx process tree; §10 fixes start, stop,
the three bind retries and the ready gate, so this is not an owner choice. It
advertises `preview` only with `delivery:"jsonl"`, `presentation:"caller"` and
`commands:{}`; `queryModes` is forbidden there. An escaped NUL in `entry` or
`argv` parses and then fails as correlated `bad_request`. The lease `abi` must
equal the compiled driver ABI. Web chooses the module path, Gradle wiring, the
`nativeFiles` basename, `<version>` with matching `longVersionCode`, capability
`revision`, driver source layout and verifier design, recording each before
upload.

## 6. Blockers

External: green Core SHA with the `qfli-toolchain/1` codec, amendment-3
canonicalizer vectors, catalog and request vectors; green Next SHA with the gate
workflow, generated execution plan, test catalog, probes and receipt writer; a
pinned attestation action and verifier profile preserving reusable signer
commit, caller config and attempt; and the §10 health-trust wire. Repository:
Core pin `b756b2eaf9fb941d6bdad30a7ba4262d7341e2ce` (`cloud-check.yml:104`),
no `nextSha`, product ABIs unchanged.

## 7. Boundary

Root owns refs, commits, PRs, pushes, dispatch. The producer slice may be
assigned only `android/toolchain/**`, `assets/qfli-toolchain/**`,
`scripts/verify_toolchain_package.py`, the `androidToolchain` entry in
`.github/release-artifacts.json`, and additive `app-packages.yml` jobs. Do not
touch `android/app/**`, p4 receiver files, Core/Next sources, product version
or product ABI. Checks needing no external pin: manifest with zero
`uses-permission`/`MAIN`/`LAUNCHER`, both-ABI `NativeFile` inventory, PIE entry
and `PT_LOAD` >= 16 KiB, `zipalign -c -P 16 4`, canonical vector parity, the
16 KiB cap, metadata agreement, checksum form, provenance equality, driver
parser and JSONL corpus.
