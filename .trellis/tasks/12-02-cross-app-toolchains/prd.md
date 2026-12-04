# Web cross-app preview

The user approved this follow-on task after product rollout. The authoritative
Next contract is revision 1 amendment 6, commit
`b3c53351fd01cc3dd6996aa910e9bbbaa302098d`, design blob
`8d87159148ffc43ff8a2d9e93023e868bcd394f1`. Its JSON Android product-route
exception leaves Web request, preview, capability and OHOS transport rules
unchanged. Amendment 5's decoded ASCII lease packageName grammar and
3..223-byte range remain, as do amendment 4's opaque ASCII
engine/archive/artifact IDs. Amendment 3's canonical capability string
bytes, queryModes, compiled-ABI equality and semantic-NUL validation remain.
Amendment 2 (`9e74ae6`) snapshot/lease rules and the OHOS/release-record
boundaries remain unchanged. Read the exact Git object, not a moving
working copy. Contract source lives in the Next repository under
`.trellis/tasks/12-02-cross-app-toolchains/`.

## Owned scope

- A separate pure Android extension `com.azurekiln.qfli.web.toolchain`, with
  real PIE driver and Nginx runtime, in one arm64-v8a + x86_64 APK.
- Web `preview` only. Keep the existing three-ABI Web application separate.
- One canonical full capability document for Android and OHOS.
- OHOS authenticated receiver and receiver-owned preview UI/session adapter
  for `com.azurekiln.qfli.web`, using the exact accepted Core receiver source.
- Producer candidate/gate/promotion integration with the four-field
  `androidToolchain` manifest entry. Final artifact is
  `qfli-toolchain-web-android`; selector is
  `packages/qfli-toolchain-web-*-android-arm64-x64.apk`.

## Acceptance

- Exact frozen protocol, request parsing, lease, resource and lifecycle rules.
- Real Next-UID execution, current signer-set equality, Android package/ABI/ELF
  checks, cancel/cleanup proof, and authenticated same-run/attempt provenance.
- Exact green Core and Next gate implementation pins before integration or
  availability claims. Those pins have not been supplied at task creation.
- All code/workflow changes use PRs with successful exact-head CI before merge.
  Final main workflows succeed, no open PR or feature branch remains.
- Cloud-only validation. Preserve the user icon and other agents' changes.

Unspecified wire behavior or schema conflicts go to Next owner `w6D:p1` before
implementation. This research phase does not enable capabilities or claim
release eligibility. Rollout source acceptance is archived at
`../archive/2026-12/12-02-product-rollout/`; later main commits require their
own hosted checks.
