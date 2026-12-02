# Preflight evidence — 2026-12-02

## Baseline and ownership

Primary E-drive workspace started on main cd4d1559ef0148def50c4f4942d3c68406d22a2a.
Origin fetch and push both use the sole GitHub qflistudio-web repository.
No open PRs or extra worktrees existed before rollout. Fetch discovered the
historical origin/ci/app-packages ref at 1a05b08117dc69cc8aa160d88f5dc18f0b8d7231;
it is an ancestor of accepted main and has no unique commits to preserve.

Root w6V:p1 is gpt-6-astra ultra. Pi p2-p5 footers confirmed newapi/gpt-6.1-sol
with max thinking. Disconnected sessions are restarted before reassignment.
Only root writes Git refs, stages or commits. Source worker ownership lives in
implement.md. User icon/QFLIWebForge.png is preserved and excluded.

## Trellis provenance

Pi p4 compared 11 new Codex integration files against installed Trellis and
trellis-core 0.6.17 templates. LF-normalized current hashes match the rendered
templates and manifest records 327-337. The package and .trellis/.version all
identify 0.6.17. The reviewed files contain no private runtime/session values.
Commit cc1ba64 includes those exact files and .template-hashes.json.

The generated hooks.json wires UserPromptSubmit and SubagentStart. It does not
wire SessionStart. User-level hook activation was not inspected or changed.

## Hosted baseline

- Cloud checks 46247987845 at cd4d155: success.
- App packages 46247987821: Android and iOS succeed; Linux, Windows, macOS and
  OHOS fail. This is historical evidence, not current rollout acceptance.
- Linux job 141300779965 lacks libsecret-1 development headers. Add the build
  dependency and the corresponding DEB runtime dependency.
- Windows job 141300779962 verifies the installer digest, then Bash fails to
  execute its Windows-style path. Normalize that invocation to a POSIX path.
- macOS job 141300779953 encounters empty signing option arrays under Bash 3
  with nounset. Keep mandatory signing arguments in the arrays.
- OHOS job 141300780040 produces arm64 application libraries and supplemental
  x86_64 dependency libraries. Require complete requested/runtime-bearing ABI
  sets and validate all ELF machines; do not claim a dependency-only ABI ships
  a complete application. Add APP/HAP byte correspondence verification.

## Publication decision

The rollout lead relayed the explicit user-rule precedence: direct GitHub
publication from the E clone is authorized. Code/workflows require a green PR.
Docs/Trellis may push main. The old D-drive main-only gate is superseded.
Historical migration receipts remain unchanged. PR 1 owns the rollout code.

## Documentation ownership

The user authorized an isolated README worktree. Root created
E:/MyNewProjects/Temp/qflistudio-web-readme-20261202 on
docs/user-readmes-20261202. Pi p4 owns documentation there. Root moved the
existing English/Chinese files with git mv before editing. After acceptance,
detach this worktree and move it into ARecyclerBin; retain its files.

## Hosted rollout evidence — 2026-12-02

Commit 90f3724f412ae9bc84762ba119a9c3b45b0bcbed passed Cloud checks
46787345013 and Native Apple build 46787345011. App packages 46787344986
passed source policy, Flutter analysis/tests, Android, iOS, Linux and macOS.
Windows and OHOS failed; this commit is not accepted for merge.

Windows job 143145589018 verified the installer digest, then exited 127
because its downloaded executable had disappeared. The extensionless install
directory shared the installer's basename. MSYS resolves an implicit .exe
suffix during removal, so cleanup deleted the installer. Commit f31781f uses
a distinct compiler directory, checks installer existence after cleanup and
preserves native slash arguments through MSYS_NO_PATHCONV=1. A separate
signature/version execution review remains in progress.

OHOS job 143145588860 passed the hosted verifier regression suite and built
fresh HAP and APP files. Verification rejected an incomplete x86_64 runtime:
libapp.so and libflutter.so were present, but the three Web bridges were
missing. The project-level assembleApp invocation needs the same Flutter
target properties as the preceding HAP build. Keep the exact runtime ABI
assertion; do not remove archive members or weaken package checks.

README commits are 03e3070 (English), 743029e (Simplified Chinese) and
3adc190 (Traditional Chinese). The documentation branch's Cloud checks run
46787339944 passed. Developer-note preservation and link review remain open.
The icon source remains untracked and preserved.

The coordinator identified the ENOBUFS/EADDRINUSE/ECONNREFUSED incident as
local connection exhaustion from WeChat, then reported recovery. These errors
do not trigger a model fallback. All four Pi resumed their bounded ownership.

## Integrated repair evidence — 2026-12-02

Commit cfaf24b moves the installer assertions into a runner-local PowerShell
file and requires three completed PASS markers. App packages run 46793226937,
Windows job 143164080251, passed signature, product-version and pinned SHA-256
checks. Its later dependency checkout failed with a long filename in the
pinned qflistudio-git history. Commit 97daa6d enables Git core.longpaths on
Windows before setup checkouts and package resolution. Dependency pins and
preserved dependency files remain unchanged.

Commit 84fb4a1 replaces the two OHOS build commands with the pinned Flutter
APP wrapper:

```sh
flutter build app --release --target-platform ohos-arm64 --no-codesign \
  --dart-define="QFLI_GITHUB_CLIENT_ID=${QFLI_GITHUB_CLIENT_ID:-}"
```

Root and p4 reviewed Flutter source at exact commit
244a0e8abb3085e8675589b13e219af8c41cb7aa. build_app.dart registers the app
command, target-platform and codesign options. OhosBuildInfo reaches buildApp
and assembleApp. The Hvigor command receives TARGET_PLATFORM=ohos-arm64 and
BuildInfo environment properties, including encoded DART_DEFINES. The raw
APP is ohos/build/outputs/default/ohos-default-unsigned.app. Flutter copies
it to build/ohos/app/ohos-default-unsigned.app. The workflow selects the fresh
raw APP and entry HAP, then verifies and stages them without archive changes.
The new command still requires hosted package acceptance.

At 84fb4a1aa9b59b5e9900875f47d4bcf2afeb2e05, Cloud checks 46799163072,
Native build 46799163299 and Native OHOS build 46799163077 concluded success.
App packages 46799163100 and Native Apple build 46799163159 remained pending
at this snapshot. Superseded queued Native Apple runs 46797270392,
46796316374, 46796171649 and 46793226890 were cancelled by root.

README integration commit 06cf98f preserves the separate English 03e3070,
Simplified Chinese 743029e and Traditional Chinese 3adc190 commits. Developer
notes are in 8e19093, with link and sentence corrections through 2273b75.
p2 reviewed factual parity, relative links and local anchors with no findings.
The three guides contain user-facing content and share the QFLIWebForge title.
The reviewed temporary worktree remains preserved until main acceptance.

The remaining closure inventory is the rollout feature branch, the merged
README branch, the README worktree and the two approved temporary directories
qflistudio-web-ohos-research-20261202 and qflistudio-web-rollout-20261202.
Only root will reconcile refs and move accepted temporary material to
ARecyclerBin. The user icon remains untouched. Cross-app implementation awaits
an explicit contract freeze from the next coordinator.
