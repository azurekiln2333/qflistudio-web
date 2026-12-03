# Web cross-app preview

The user approved this follow-on task after product rollout. The authoritative
Next contract is revision 1 amendment 2, commit
`9e74ae678acf87573700161c38bc83e4aa09334f`, design blob
`e791debc8f9518009ba3b412461cce8ca1244cae`. It supersedes the Android
parser/snapshot boundaries in amendment 1 (`a22773e`); OHOS, capability and
release-record rules remain unchanged. Read the exact Git object, not a moving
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
release eligibility. Finish the current rollout acceptance records first.
