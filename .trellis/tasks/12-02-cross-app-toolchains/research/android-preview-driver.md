# Android preview driver — bounded research correction

Status: **READY for root review**. This is a contract-alignment note, not
implementation or hosted acceptance evidence. No source, workflow or tests were
changed; no build, test, analyzer, install or download ran.

Authority: frozen contract commit
`2ceb001003b4185b01544242116bb7fb0d07e1e4`; design blob
`8117175f49c174d190b340e29d4851a4bc8dba34`. Amendment 3 is authoritative for
canonical capability bytes and request-parser changes. Contract sections below
remain subject to their stated hosted gates. Root owns integration and Git.

## Android driver and preview boundary

- Next/Core owns the staged project snapshot, bridge, session tokens, listeners,
  URL policy and teardown. The Web extension supplies the PIE driver and
  inventoried Nginx runtime. Advertise `preview` only, not general JavaScript.
- The driver must launch Nginx itself, verify its bind and health response, and
  own stopping/reaping the Nginx process tree. Merely probing an externally
  started or ready listener does not satisfy driver ownership.
- Next supplies the read-only, session-owned Nginx config and selected loopback
  port. The driver does not rewrite project config, choose ports or accept an
  alternate upstream. Nginx must proxy only to the supplied bridge.
- Package `libnginx_exec.so` as a real PIE for both `arm64-v8a` and `x86_64`.
  Include both ABI copies in the driver/runtime inventory with correct `pie`
  kind, ABI, size and digest; validate the packaged files with the driver.
  Existing source evidence: `scripts/build_nginx_android.sh:1-88`,
  `android/app/build.gradle.kts:8`.
- HTTP ownership proof remains unfrozen. Proposal `0e3f184` exposed a token
  to an unproven listener. Revised draft `f13ef071` proposes challenge proofs
  but retains the hostile rebind gate. Next is reviewing a held listener;
  no HTTP draft has been adopted.
- Existing build uses `--without-http_rewrite_module`; any health config must
  use directives available in this build. Changing module flags is a separate
  decision across the shared Nginx build scripts.

## Request validation boundary

- Validate the closed request envelope and lease before correlation. A
  malformed/missing lease, invalid lease field type or value—including an
  invalid `longVersionCode` string—or a lease ABI unequal to the driver's
  compiled ABI is **preaccept**. Emit empty stdout, one fixed stderr message of
  at most 4096 bytes, and exit 2. Do not emit JSONL or perform side effects.
- Keep lease `longVersionCode` a string. Accept only
  `^[1-9][0-9]{0,18}$`, numerically at most `9223372036854775807`; reject zero,
  leading zero, sign, whitespace, decimal/exponent form and overflow.
- After a valid envelope and lease, emit `accepted` before semantic checks.
  Preserve valid fractional and exponent JSON number lexemes in the parser;
  integer-only fields reject non-integer lexical tokens and out-of-range values
  as correlated `bad_request`. In particular, `timeoutMs` errors occur after
  `accepted`.
- Valid escaped NUL in semantic `entry` or `argv` strings also survives parsing
  and fails as correlated `bad_request` after `accepted`. Invalid JSON syntax
  remains preaccept. Do not coerce numbers or strings to bypass validation.
- Unknown action and language use correlated `unsupported_action` and
  `unsupported_language` errors. Semantic type and path failures use
  `bad_request`. Do not launch work until all semantic checks pass.
- `entry` is a canonical **relative** project path with the contract's length,
  separator, control-character, segment and no-link checks. `projectRoot` is an
  absolute canonical readable staged directory; `outputDir` is an absolute,
  canonical Next-owned mode-0700 session directory; `assetsRoot` is the exact
  verified leased layout root. These absolute/ownership rules are not entry
  path rules. Reject wrong types or ownership/path violations after acceptance.

## Installed metadata and package selector

The Android manifest declares these seven metadata suffixes under
`com.azurekiln.qfli.toolchain.`:

`protocol`, `language`, `version`, `actions`, `commands`, `assetsVersion`,
`manifest`.

The extension contains no activity, service, receiver or provider component.
Its merged manifest contains no permission, MAIN or LAUNCHER declaration.

The future `.github/release-artifacts.json` `androidToolchain` entry must have
exactly four fields: `workflow: app-packages.yml`,
`artifact: qfli-toolchain-web-android`,
`files: [packages/qfli-toolchain-web-*-android-arm64-x64.apk]`, and
`applicationId: com.azurekiln.qfli.web.toolchain`. Preserve this as the
separate extension selector; it is not the product APK.

## Bounded acceptance notes

- Validate both ABI driver and Nginx PIE inventory, package identity, merged
  manifest and APK alignment in hosted gates. A package declaration alone is
  not runtime evidence.
- Exercise real driver-owned Nginx launch, bind/health behavior, bridge
  ownership, session cleanup and stale-URL rejection on hosted Android gates.
  Do not count a foreign ready process as a passing launch test.
- Keep preview unavailable until the HTTP ownership proof, real package and
  hosted runtime gates are reviewed and pass. This research correction asserts
  none of those results.

READY: bounded corrections recorded for root review; no broader research or
implementation is proposed.
