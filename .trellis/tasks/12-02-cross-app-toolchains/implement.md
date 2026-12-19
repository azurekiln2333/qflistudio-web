# Implementation plan

Current source progress and the amendment-6 review are recorded in
`research/web-source-progress-20261204.md`. PR #9 merged as `82c172b` after
all five exact-head workflows succeeded; PR #10 and PR #11 are also merged.
The dated receipts below retain their original scope.

The next independent slice is the pure accepted-frame encoder specified in
`research/accepted-frame-decision.md`. It consumes the actual parsed envelope
and copies a complete frame into caller storage. Root owns production after
Pi provider interruptions; native agents own tests/workflow and independent
review. This does not implement stdout transport or start a preview action.
Its own exact-head hosted validation remains pending.

- [x] Read amendment 2 exact Git diff and verify design blob.
- [x] Read amendment 3 exact objects, review receipt and canonical vectors.
- [x] Read amendment 4 exact design, implement and review-receipt objects.
- [x] Review amendment 5 package syntax and amendment 6 Web scope.
- [x] Archive rollout acceptance and its immutable main package receipt.
- [x] Complete rollout bookkeeping and final main checks at rollout source.
- [x] Persist Android driver, OHOS receiver and producer research.
- [ ] Resolve section 10 handoff details with Next owner.
- [x] Review source and hosted tests for the merged foundation slices.
- [x] Merge the reviewed Android Nginx output-directory PR after hosted checks.
- [x] Merge the independent JSON syntax library after exact-head hosted checks.
- [x] Merge the owned-request reader after exact-head hosted checks.
- [ ] Implement independent Android extension packaging and driver via PR.
- [x] Receive green Core codec/catalog/receiver source pin `97cad7ed`.
- [x] Compile the accepted Core receiver with Web's API24 SDK in PR #10.
- [x] Stage and verify the canonical disabled Web profiles in PR #11.
- [ ] Integrate canonical capabilities and OHOS receiver adapter.
- [ ] Receive green Next UID gate/action/verifier/test pins.
- [ ] Wire candidate/gate/promotion and prove actual declared capabilities.
- [x] Merge foundation PRs, recycle their worktrees and close their branch refs.
- [x] Record the named green main workflows at `a48b9e7` and `2aa2f66`.
- [ ] Complete the full task, merge its remaining PRs and verify final main CI.

## Output directory slice — December 4, 2026

Root approves `research/output-dir-decision.md` on the separate
`feat/toolchain-output-dir-20261204` branch from main `5341716`. p5 owns the
two new production files and p4 owns the four tests. Root owns workflow/spec
integration, review and hosted acceptance. This slice acquires a held owned
0700 directory without creating output or asserting Next session provenance.

The journal ordering repair restores Sessions 1–3 exactly from `a48b9e7`.
Session 1's historical signing next step was displaced by the first Session 4
insertion; it belongs to Session 1 and is retained. The Core acceptance in
Session 5 supersedes earlier missing-source statements, without changing the
Web dependency pin. Full task completion remains unchecked.

Research ownership: p3 Android handoff; p4 OHOS adapter; p5 producer gates.
No source implementation begins before root reviews the relevant research and
explicitly assigns files. Missing external pins do not block independent
research or reviewed wrapper work, but block dependent integration/acceptance.

Independent slice ownership: p4 implements only the builder and native-build
workflow described in design.md. Root reviews, commits, publishes the PR and
tracks its exact-head checks. p2 reviews HTTP proof primitives; p3 and p5 finish
the Android driver and producer research respectively. No local product
validation runs.

## Current slice — December 3, 2026

PR #2 merged as `21baeac622a5dc2dcfe41e8a8725703fceb70fa9` after successful
Cloud 47056344722, Native 47056344899 and App packages 47056345013 at head
`d0fd17bf780fa416aa9cd2870d1d82c31ce8b5c6`. Its branch refs were removed and
the detached worktree moved to
`E:/MyNewProjects/Temp/ARecyclerBin/qflistudio-web-nginx-output-20261203`.

Main evidence at that exact merge SHA: Cloud 47064773224 attempt 1, Native
47064773381 attempt 1, Native OHOS 47069897703 attempt 1, Native Apple
47069910306 attempt 1, and App packages 47064773406 attempt 2 all succeeded.
App attempt 1 could not acquire a macOS arm64 hosted runner; the job had no
steps. Attempt 2 acquired runner 1000011225, built and verified the DMG in
job 144221115809, and uploaded artifact 15714257017. Other successful package
jobs were carried from attempt 1. In particular Android original job
144114179441 (attempt-2 API id 144221118567) ran nine wrapper regression tests
successfully and built the APK on wrapper attempt 1 with exit 0. It was not
rebuilt during the Actions rerun. The non-tag Release job remained skipped.
These results establish this source's named hosted gates, not cross-app or
distribution-signing acceptance.

The current branch is `feat/toolchain-json-20261203`. p3 owns the two JSON
library files, p4 the three tests, and root the native workflow/spec/task
integration. The design's dated API decision supersedes older worker messages.
No local validation ran. The new parser's hosted source, sanitizer and behavior
checks are pending; this slice enables no cross-app capability.

## Owned-request implementation — December 3, 2026

The next branch is `feat/toolchain-request-files-20261203`, based on the JSON
candidate `51dfac5cbe07eccfd045fd72416a0acaaeb9d877`. PR #3's Linux native
job 144275717101 in run 47112799030 passed strict compilation/sanitizers and
the JSON corpus, including 40 allocation-failure ordinals. Its actual PR merge
checkout was `c6af20b21bccc0a9d1a06c256c86b10ec7c79c47`, with base `21baeac`.
This is PR evidence, not a new main acceptance record. App packaging at that
candidate still awaits the hosted macOS capacity gate before merge.

p2 supplied only the reader/header; p4 supplied only the three tests. Root and
independent reviewers found no blocking source defect. Root wired the native
Linux test step and spec. Readiness snapshots: header SHA-256
`a6089756787aa07a4d89b7fd6cd41d49fc1412d6a2bb4dc50e74949aad3cdaaf`,
implementation `3f390ae3a9259d5b5e096a5946be7e46d1d0b72ed9cc34b2846a8e1a7206afbb`,
harness `cd773141a68c5e55881730969a738858e53487c1e24cf18af532f628028837ee`,
Python `6ee85fe15e6daed692cb282d1918050f96d0cd18066d243342e28392dd1d86c1`,
and shell `dc64d699071360d777d8cddaaeaf0548d72d4db5600b045fbfa4882cdd212d97`.
These identify review inputs; hosted validation is pending. No local validation
ran. Project/lease/driver/HTTP/Android-UID acceptance remains outside this slice.

## Reader hosted diagnosis — December 4, 2026

Native run 47135915811 at PR #4 head `903c1c6` failed in Linux job
144357844470 on the first empty-file fixture. The reader test harness reported
an unowned descriptor at close; source tracing found no production double-close.
Root approved diagnostics in the test harness and wrapper: print the failing
descriptor and acquisition ledger, the library object's undefined symbols,
and compiler/header feature macros on the hosted runner. Preserve the fatal
assertion, optimization and sanitizers. No library change is justified before
this evidence distinguishes wrapper bypass from incorrect descriptor cleanup.
All three Android reader compile/link probes passed at that same head; they
do not establish Linux behavior or Android runtime acceptance.

The diagnostic run 47153425727 at head
`b520e24ecbd42be359c2e269404a3c422c26de88`, Linux job 144420829928,
reported Ubuntu GCC 13.3 and `_FORTIFY_SOURCE=3`. Its reader object referenced
raw `open`, `openat` and `__read_chk` despite the macro dump naming wrappers.
The first close reported fd 3, open/openat counts 0 and an empty ledger.
This establishes test-interposition bypass. Root approved the test-only
preinclude and object-symbol gate described in design.md; hosted verification
of that correction is pending. Production reader files remain unchanged.

## JSON merge receipt — December 4, 2026

PR #3 head `51dfac5cbe07eccfd045fd72416a0acaaeb9d877` passed Cloud
47112804476, Native 47112799030, OHOS 47112798950, Apple 47112798940
and App 47112799048 attempt 3. The actual PR merge checkout was
`c6af20b21bccc0a9d1a06c256c86b10ec7c79c47`. App attempt 3 macOS job
144348526090 acquired runner 1000011792, verified ad-hoc signing, validated
the DMG checksum and compared 76 mounted payload files. Other successful jobs
were carried from attempt 1. Release publication was skipped for this non-tag
run. Root merged as `c1dea4ae2fee6c6311b71ea1724351b0af71fee2`, removed
both JSON branch refs, and moved its detached worktree into ARecyclerBin.

At that new main, Cloud 47151625115, Native 47151625068 and OHOS
47151625189 passed. App 47151625337 remains incomplete: Android job
144417963144 exhausted all three explicit Maven-429 attempts; Apple package
jobs awaited runners. Native Apple was dispatched as 47156997666. Main
acceptance is pending, independently of the successful PR gates. PR #4 now
includes this main through a normal merge, without rewriting branch history.

Next acknowledged that lease.packageName syntax needs a separate reviewed
clarification. Do not substitute exact Web package equality for the missing
grammar. At this receipt's review time, frozen authority was `2ceb001`;
the amendment-4 receipt below supersedes that documentation pin. HTTP/startup
drafts and Core/Next implementation acceptance remain pending.

At corrected head `550534a7b2f1cee2d43976462a83923949d8d47b`, Native
47163323737 Linux job 144456497489 stopped in the symbol audit before
harness link/execution. It emitted no symbol lines and reported every wrapper
missing after about ten seconds. The pipeline did not expose nm's exit status,
so this is not evidence of eight missing compiled references. Root separates
bounded nm execution from parsing, prints its exact status/raw output, and
allows 60 seconds. The eight required references and bypass rejection remain
unchanged; hosted confirmation remains pending.

Native run 47166007314 at head `3b4c71a`, Linux job 144466160951,
passed all eight wrapper-symbol checks and the reader's 34 measured failure
ordinals, 32 EINTR ordinals and 64 read/release cycles. The next fixture setup
failed its exact mode-4600 assertion. Python wrote through a buffered stream,
set the special mode, then flushed on close; the later write cleared setuid.
Flush before fchmod so the requested mode is set after all data writes. Keep
the exact stat assertion and unsafe-mode rejection; the full suite is pending.

Amendment 4 supersedes the current documentation authority with Next `bd9a9e5`.
Its A45 engine/archive/artifact checks belong to future implemented boundaries;
they do not change this reader or the pending envelope packageName grammar.
No new implementation acceptance follows from the contract receipt.

## Reader hosted behavior receipt — December 4, 2026

Exact PR #4 head `ad59c369cd6184b9affd7618044476ddec37b59f` passed
Native run 47169652974. Linux job 144479386237 passed all eight required
interposition-symbol checks, 34 measured syscall/allocation failure ordinals,
32 EINTR ordinals, short reads, 64 read/release cycles, mandatory real non-root
owner/mode/search-only fixtures, mutation/replacement checks and the complete
reader/release suite under strict C11 and ASan/UBSan. The JSON corpus also
passed. Android jobs 144479385577, 144479385963 and 144479386377 passed the
reader compile/link probes for arm64-v8a, armeabi-v7a and x86_64 respectively.
Those are Bionic compilation gates, not Android runtime/UID acceptance.
PR #4 merge remains gated by all exact-head workflows.

At main `c1dea4ae2fee6c6311b71ea1724351b0af71fee2`, App 47151625337
attempt 2 and dispatched Native Apple 47156997666 have now succeeded, joining
Cloud 47151625115, Native 47151625068 and OHOS 47151625189. The earlier
cancelled Apple push run remains historical. App's failed Android job was
rerun; successful jobs retained from attempt 1 were not rebuilt in attempt 2.
This closes the pending named main gates in the earlier JSON merge receipt.

## Next independent slice — December 4, 2026

Root created `feat/toolchain-project-files-20261204` from reviewed reader head
`ad59c369`. The approved decision is `research/project-files-decision.md`.
Its production/test file ownership is disjoint; root alone edits workflows,
specs and task records. Complete source review and hosted Linux/Android gates
before merging. Reader PR #4 must merge first. No envelope, HTTP, Core or Next
implementation acceptance is added by this slice.

Earlier research documents use their dated input revisions: amendment 3 in
`android-preview-driver.md`, `native-listener-proposal-review.md` and
`nginx-inherited-listener.md`; amendment 2 in `ohos-preview-receiver.md`.
Their present-tense authority wording describes the original review time,
not a replacement for the current amendment-4 PRD/design/task pin.
The `request-parser-corpus.md` malformed-packageName row is a pending category,
not an executable spelling predicate; Next must supply the exact grammar.

## Reader merge and project source receipt — December 4, 2026

PR #4 head `ad59c369cd6184b9affd7618044476ddec37b59f` passed all five
workflows: Cloud 47169652862, Native 47169652974, OHOS 47169652926,
App 47169653179 attempt 1 and Apple 47169652976 attempt 2. Apple's first
attempt could not acquire a macOS arm64 runner; job 144479191285 had runner
0 and no steps. Attempt 2 job 144555564914 acquired runner 1000012720 and
passed every step at 20:06:51–20:07:38 UTC on December 3. The other four
successful Apple jobs were carried from attempt 1. App's eight source/package
jobs executed successfully; its non-tag release publication remained skipped.

Root merged as `8d5cac3651e7417e1ce1bd878bb02784e7b5eec8`, deleted both
reader branch refs and moved its detached worktree into ARecyclerBin. All five
main workflows triggered automatically: Cloud 47193441209, Native 47193440875,
OHOS 47193441198, Apple 47193441197 and App 47193441189. They are pending;
PR success is not substituted for final-main results.

Project-files draft PR #5 now targets main. After p2's upstream interruption,
root took ownership of its production header/source, committed as `d105ae4`.
p2 and p3 review read-only; p4 still owns the four test files. This supersedes
the initial implementation ownership in the decision document, without changing
the approved API. Root merged main normally; no pushed history was rewritten.

Root and p2 reviewed the new project source and workflow by inspection. No
blocking source defect was found; actual hosted compilation and behavior are
still required. The p4 corpus uses six object-only syscall remaps, measured
error/EINTR and paired cleanup injection, actual process-fd accounting and
retained descriptor/content checks. Mandatory fixtures cover exact path limits,
real ownership/readability, search-only ancestors, special files, and held-inode
replacement. No local build/test/analyzer ran.

## Package grammar proposal review — December 4, 2026

Root and p2 ACK reviewed proposal
`7e6dacc838b65684c2ccd0f4798c0a7558431b9f`, draft blob
`b5b1e9b17f6ff60d460edea6b973b03b731ac970`. Its complete decoded ASCII
segment grammar and explicit 3..223-byte ceiling preserve the frozen syntax,
snapshot-identity and accepted-lease correlation split. A syntactically valid
other package remains correlatable and is echoed exactly; catalog/installed
binding is Next's separate check. The proposed ceiling is not treated as a
universal Android API-29 fact or the release-record testApk limit. ACK was sent
to Next w6D:p1. A4 remains current until an immutable amendment is frozen; this
review authorizes no implementation or acceptance claim.

PR #5 Native 47196852906, Linux job 144577287634, compiled the new helper and
harness and passed the six-wrapper symbol audit at `aa1df26`. Python fixture
fingerprinting then passed a bytes path to pathlib.Path, which rejects bytes.
Use the built-in binary open, which preserves the bytes pathname, to read the
fixture checksum. No production behavior or assertion is changed. The reader
and JSON gates passed earlier in that same job; project runtime acceptance is
still pending.

## Amendment 5 adoption and envelope assignment — December 4, 2026

Next delivered frozen/pushed `67b384e0be946af43796852ceb920f15ee0b5c42`.
Root and p3 read its exact design `40c81bc0e2da3c9339ecaab8c0069627d92c637a`,
implement `cc147c9026accc8ce5632305d81b9c73c28178cc`, and receipt
`2a0be7a9317f6caf8ad8f40047a21e12ffec86a0`. Both ACK package grammar and
PRE/identity/correlation/POST consistency with the previously reviewed proposal.
The earlier package-grammar blocker is resolved. No Core S3 or actual Next-UID,
harness, uploader or verifier accepted green implementation pin was delivered.
Next's source materializer and its native checks are not device acceptance.

Root created `feat/toolchain-request-envelope-20261204` from PR #5's frozen
`400836c`. The approved boundary is `research/request-envelope-decision.md`.
p2 owns only the production envelope header/source; p4 the four listed tests;
p3 reviews read-only. Root owns task/spec/workflow integration and Git/CI.
Use the actual p2 header for tests. No alternative API freeze or parser change.
PR #5 remains frozen and must finish its own exact-head checks before merge.

At main `8d5cac3651e7417e1ce1bd878bb02784e7b5eec8`, Cloud 47193441209,
Native 47193440875, OHOS 47193441198, Apple 47193441197 and App 47193441189
all succeeded. App's eight source/package jobs executed; its non-tag release
job was skipped and supplies no publication proof.

At PR #5 head `400836c66430521f8c2c022a8bf68fe9afbf2ee7`, Native
47201055572 succeeded. Linux job 144592494034 passed strict C11, ASan/UBSan,
all six wrapper references, exact root/entry limits, mandatory real owner and
readability fixtures, 48 failure ordinals, 48 EINTR ordinals, 120 paired/invalid
cleanup failures, 64 retained-fd lifetimes and deterministic path replacement.
The prior bytes-path fixture defect is resolved; JSON and request-reader
regressions also passed. Android jobs 144592493718, 144592494138 and
144592494189 passed the real project probes on arm64-v8a, armeabi-v7a and
x86_64 with NDK27.0.12077973/API24. Source hashes match across all three:
header `a1468bb8cae9d940ff4ebdb99faf82f28d9f3c7e2e0aebf65bbfecae0875a886`,
implementation `497b578906863173c6de3ce05a7552224a830168c30cb2ed61bc6a77cc924f4f`.
Actual PR checkout was `bb4d37aad18dbd0c832d1ada29b7e4a956496fcb`, merging
400836c into main 8d5cac3, not a raw-head checkout. Cloud 47201055542 and OHOS
47201055550 also passed; Apple 47201055736 and App 47201055564 remain pending.
No helper or cross-compile result establishes Android runtime or event ordering.

The envelope slice is draft PR #6, stacked on PR #5 until its merge. After p2's
provider interruption, root took ownership of the production header/source;
p2 reviews read-only. p4 consumes the actual root-written header and retains
only the four test paths. This supersedes the initial production assignment
without changing the approved API. No local validation or source acceptance
was substituted for hosted tests.

## Envelope source review and hosted gate — December 4, 2026

p4 delivered the four assigned test files. Root reviewed the complete source;
p2 ACKed the Python corpus and shell wrapper, and p3 ACKed the C harness and
actual-target Android probe. No concrete source blocker was found. The harness
uses the real reader/parser/checker, destroys raw input before checking, counts
stage calls, verifies exact borrowed token identities and independent document
lifetimes, and detects library output through exact test-only framing. A46
decoded package boundaries and correlation/semantic separation remain distinct
from installed identity and future driver events.

Root wires the Linux strict-C11/ASan/UBSan suite and actual NDK27/API24 arm64-v8a
and x86_64 compile/link probes. The latter verify compiler builtins, the actual
checker's preprocessed ABI constant and ELF class/machine without execution or
shipping their outputs. No production test hook or selector is added. The
previous production-only PR #6 checks do not cover these new tests. Exact-head
hosted validation of this integration remains pending; no local build, test or
analyzer ran.

## Envelope hosted evidence and next value slice — December 4, 2026

At PR #6 head `658210494c8f1221c94e309542b82a8c08ad8d2f`, Native
47227623282 attempt 1 succeeded. All four jobs checked out synthetic merge
`89aa840bf94d1f9dfe292a9b70760934f66e9232` into PR #5 head `400836c`, not
the raw PR head. Linux job 144686003255 passed 706 bounded real envelope
invocations under strict C11/ASan/UBSan. Android arm64 job 144686003542 and
x86_64 job 144686003647 passed actual NDK27/API24 envelope compilation,
preprocessed target selection and ELF class/machine checks. The v7 job passed
its existing gates and intentionally skipped the two-ABI envelope probe.
No Android execution or composed driver acceptance follows from these probes.

Cloud 47227623279 and OHOS 47227623374 also succeeded. App 47227623295
Android job 144688768953 failed before application compilation: Maven Central
returned HTTP 429 for Kotlin 2.0.21 dependencies through all three bounded
attempts. Apple and other App jobs remain pending; PR #6 is not all green.
Root retains unchanged-SHA retry/merge ownership. PR #5 App 47201055564 has
passed; its Apple 47201055736 still has two queued iOS simulator jobs.

Root approved p3's independent three-field recommendation in
`research/request-values-decision.md`. The separate value worktree starts at
PR #6 head `6582104`, leaving existing CI candidates frozen. p2 owns its two
production files; p4 owns the three tests; p3 reviews; root owns integration.
The helper checks host ceilings only. Smaller package limits and complete
action/path/options semantics remain later admission work.

## Final main receipt — December 4, 2026

Main reached `a48b9e793d60c01f1c6086df12b58ca286f090c8`. All five required
push workflows for that exact SHA completed successfully: Cloud checks
`47264911784`, Native build `47264911785`, Native OHOS build `47264911919`,
App packages `47264911914`, and Native Apple build `47264911738`.

Native Apple initially waited on the iOS device arm64 hosted runner. Its final
job `144813069043` executed at `05:25:02Z` and completed successfully at
`05:25:47Z`; the other four Apple jobs also completed successfully. App
packages produced all eight source/package checks successfully; its non-tag
`Publish GitHub Release` job `144823770957` was skipped and supplies no
publication evidence.

The three independent toolchain slices are merged and covered by hosted Linux
and Android checks. Full Android extension packaging, OHOS receiver
integration, section 10 handoff, and runtime acceptance remain open because
the Next gate implementation pin and dependent Web runtime evidence are still
absent.

## Core acceptance correction — December 4, 2026

Core accepted implementation `97cad7ed134f6f9f3f1dae00a1a4a51586b4a524`.
The immutable receipt is at Core commit `0fff0893c8faee2d2a6f72d5c703d5d9acdbe74a`,
blob `2adbaa469ba2178c3a903ff133572d4a7ddf1ad5`. Core run `47254204593`
passed all nine jobs, including generation/synchronization and the receiver
contract suite. Consumer run `47254204633` passed both official and OHOS
consumer jobs.

The accepted ArkTS fixture compiled the exact merge with SDK `26.0.0.105`,
API 26 and tools `26.0.0.821`. Web remains on its pinned Core SHA
`b756b2eaf9fb941d6bdad30a7ba4262d7341e2ce` and its OHOS workflow uses API
24. Core acceptance removes the missing-source blocker but does not prove
Web API24 integration, caller identity, URI grants, runtime behavior,
signing or release promotion. Before the Web-only receiver update, map
`ReceiverPorts` and `ReceiverPreparationControl`, synchronize the accepted
sources, and compile them under the Web-pinned API24 hosted toolchain.

## Exact-main CI closure — December 4, 2026

Main commit `2aa2f6663ecf2dc4de950137976f0457788b1bcb` passed the five
required workflow families. Cloud `47275416208`, Native `47279699046`,
Native OHOS `47279699064`, Native Apple `47279699100` and App packages
`47279767850` all completed successfully. Apple job `144862000242` was
the final queued job and completed at `07:34:08Z`. App jobs produced all
six platform packages; `Publish GitHub Release` job `144886316157` was
skipped for the non-tag run.

## Output directory source review and hosted integration — December 4, 2026

PR #8 adds the private acquisition API approved in
`research/output-dir-decision.md`. Production header SHA-256 is
`7596d77855ea7f797b6db59dd437f85189f19211776ffc9af98aedbcc6a623de`;
source SHA-256 is
`53a9412548290d8621abf41540069d4449ad65a29b0631d3b36d2aa4c479aba3`.
p4 explicitly bound the tests to this published header. Root corrected the
test-only fault counting, close-EINTR expectations and report fields after
source review. Production source remains unchanged. Independent final reviews
found no remaining concrete C harness or Python/shell gate defect.

The hosted Linux suite covers real non-root directory fixtures, unbounded
component-wise paths, exact owner/mode/flags, no-follow traversal, retained
inode replacement, silence, input preservation and independent fd lifetimes.
Fault counts derive from observed wrapper calls at the actual fixture depth;
open/openat/fstat retry EINTR, while every close error retires once and returns
IO. Paired cleanup failures start after the primary failure. The test object
must reference all seven wrappers and contain no raw targeted libc bypass.
NDK27/API24 arm64-v8a and x86_64 compile/link checks stay outside shipped
payloads. All validation remains hosted; no local tests or analyzers ran.
Earlier PR8 production-only checks do not cover this new integration.

Main `53417163f81cd18e5550a47b1878403d5e64cf91` completed all five workflow
families: Cloud push `47292677437`, Native dispatch `47296182195`, OHOS
dispatch `47296194603`, Apple dispatch `47293488001`, and App dispatch
`47296210368`. Apple executed all five jobs in attempt 1; final simulator
arm64 job `144907292943` succeeded at `09:37:32Z`. This is prior-main evidence,
not output-directory acceptance. Flutter remains
`244a0e8abb3085e8675589b13e219af8c41cb7aa`; Web's pinned Core remains
`b756b2eaf9fb941d6bdad30a7ba4262d7341e2ce`.

## Core receipt archival location — December 4, 2026

The current receipt is Core archive commit
`d45a0415cc66f6a1a6b455c81235efbbeb464103`, path
`.trellis/tasks/archive/2026-12/12-03-cross-app-toolchains/research/accepted-merge-receipt.md`,
blob `5da314cd7c215c78ec9eb5e05e557833b28ea54f`. Exact local object review
confirmed the accepted implementation remains
`97cad7ed134f6f9f3f1dae00a1a4a51586b4a524`. Producer source blob
`a9f3e0142a5f57e4af02c98962518e3eb7b9d5dd` emits exactly 64 lowercase
ASCII hex bytes with no LF; the separate `CORE-SOURCE.sha256` has LF.
The archive preserves actual Core API26 evidence and the outstanding Web
OHOS API24, runtime/device and signing gates. Documentation CI does not
replace the immutable implementation receipt. No Web dependency pin changes.

## Output-directory hosted receipt — December 4, 2026

PR #8 head `876241b2451ed315040417310d8c51e7b0fcb853` passed Native
`47314820712`, Cloud `47314820690`, OHOS `47314820695` and App
`47314820715`, all attempt 1. Native checked out synthetic merge
`2319518ae634e85d7bfad9e243f029c3d615951b` into main `5341716`, not
the raw head. Linux job `144979046228` passed the output-directory suite
with 36 measured failure ordinals, 35 EINTR ordinals and 92 paired cleanup
faults. The production hashes match the source-review record above.

Actual NDK27/API24 arm64 job `144979046823` and x86_64 job
`144979046996` compiled and linked the isolated helper DSOs and checked
ELF64 machine identity. DSO SHA-256 values were respectively
`3ca60be460003be94d4f6ea1b42d46cc73063ff03bbee693a73e7d8005565c24`
and `b21b860f2868e6a34fc67f1f4cd9d80f59feac07ac16cf46e4bc608479a36ddf`.
v7 job `144979046716` passed existing coverage and intentionally skipped
this two-ABI probe. No Android execution or shipping payload follows.

App executed all eight source/package jobs successfully. Non-tag release job
`144992065063` was skipped. Apple `47314820927` completed successfully in
attempt 1 after simulator x86_64 job `144979053309` passed. All five Apple
jobs ran. PR #8 merged into main as `bdeae623e787ae1cbea89971c6a2edd9b0e3c775`
at 12:02:03 UTC on December 4 after all five PR workflows succeeded.

## Request field-view implementation — December 4, 2026

Root approved `research/request-views-decision.md` after independent p2/p5
source reviews. p2 implemented the private header and source in `397bfa5`.
p4 verified both against the decision. p5 supplied the three hosted test
files. Root corrected the absent-options, NULL-document and JSON-report
checks and the Python stage fixtures. A second source review matched the
harness and corpus expectations. The branch starts from PR #8 head `876241b`.

The Linux gate exercises six required STRING views and optional OBJECT options
after the real envelope succeeds. It checks borrowed token identity, output
clearing, decoded bytes and document lifetime. Android probes compile and
link the actual API24 arm64-v8a and x86_64 targets. Hosted acceptance for
these changes and the external launch/device gates remain open.

## Terminal-frame constructors — December 5, 2026

Root approves the independent pure done/error byte constructors in
`research/terminal-frame-decision.md`, after p3 reviewed the actual header
against frozen A6 section 6.3. p2 owns the C implementation, p4 the three
tests and Native workflow additions, and root the header/records/spec/Git.
The helper rechecks the actual envelope, validates typed terminal parameters
and strict UTF-8 error text, then preflights complete deterministic JSONL bytes.
It has no fd writes, event-state machine, action admission or runtime effects.

The independent test review ACKs harness SHA-256
`68d2d4350f15691e1cd36382f631c3798b3391dd0336beefe0bd3f46278d5cc7`,
Python `8257fc83f48938421a8953fb05bb6a5ba83fe807f3e1bf134c99bb497170187f`
and shell `79c372782fabd0503d2ee55029115df4ee8f9e21e9b782e04885878079ebb7a7`.
Hosted execution remains the acceptance gate. PR #12 stays at exact head
`d0c5d0b757b266ca7a4df31c573c2b189f7eec2f` while this branch proceeds from it.

## Terminal-frame hosted closure — December 5, 2026

PR13 head `5f8221ac09837268c39987cdefdfa017befeb21c` passed all required PR
workflow families and merged into main as
`4469b8ce1336b37709502e413f23a7e7aa5c9499`. The exact main push runs all
completed successfully: Cloud checks `47431921168`, Native OHOS build
`47431921229`, App packages `47431921334`, Native build `47431921420`, and
Native Apple build `47431921266`. Native jobs `145387127064`,
`145387127453`, `145387127879`, and `145387127928` passed. Apple jobs
`145387127046`, `145387127565`, `145387127596`, `145387127577`, and
`145387127561` passed. App package jobs `145392556658`, `145392556650`,
`145392556740`, `145392556626`, `145392556554`, and `145392557771` passed.
The non-tag release job `145425345768` was skipped and supplies no publication
evidence.

The terminal-frame and accepted-frame worktrees moved to
`E:/MyNewProjects/Temp/ARecyclerBin/`; their local and remote branch refs were
removed. No open PR remains. The task stays `in_progress` because the immutable
Next gate implementation, NextUID/harness, uploader/verifier/attestation,
API29/16KiB APK receipts, and Web runtime/device and signing evidence remain
outside this source slice.

## Serialized event writer source readiness — December 6, 2026

PR #14 head `15b4db83567ea120515cd6aa94e4627d839c2303` merged as
`dcd1d444015d93c946007bbe3470c4ed9a082d32` at 13:24:41 UTC on December 5.
All five exact-main push runs for that SHA completed successfully: Cloud
`47524864763`, Native `47524864887`, Native OHOS `47524864815`, App packages
`47524864881` and Native Apple `47524864841`. App and Apple each took about
an hour; their package jobs executed and the non-tag release job stayed
skipped. These conclusions close the frame-sink main gate only. They are not
event-writer evidence.

Branch `feat/toolchain-manifest-sink-20261206` starts at that main. Root
reviewed and approved the bounded accepted-plus-one-terminal writer composition
on 2026-12-06. The approval covers this slice only; it does not retroactively
approve earlier drafts and is not a hosted result.

Ownership for this slice is fixed as follows. `wA4:p4`
(`newapi/gpt-6.1-sol`, `max`) is the sole production owner of
`native/toolchain/events/qfli_toolchain_events.h` and `.c`. `wA4:p5`
(`newapi/deepseek-v4.1-flash`, `max`) owns
`test/native/toolchain_events_writer.c`,
`test/native/toolchain_events_probe.c` and `scripts/test_toolchain_events.sh`.
`wA4:p6` (`newapi/deepseek-v4.1-flash`, `max`) is the independent reviewer of
production and CI source without authorship. `wA4:p7`
(`newapi/deepseek-v4.1-flash`, `max`) owns the
`.github/workflows/native-build.yml` wiring, the
`Serialized toolchain event writer` section in
`.trellis/spec/backend/native-runtime.md` and these task records. The watchdog
is separate and holds no implementation assignment.

Commit, push and PR authority changed on 2026-12-06. By explicit user
instruction, `wA4:p4` now holds sole commit, push and PR ownership for branch
`feat/toolchain-manifest-sink-20261206`. Root's earlier staging and merge
reservation is superseded for this branch. `wA4:p7` therefore does not commit
or push its records; it reports READY paths to `wA4:p4`.

`wA4:p7` does not edit the production header or source, and does not edit
`wA4:p5`'s test files. All three `wA4:p5` test files exist in the worktree.

## `wA4:p4` production receipt — 2026-12-06

`wA4:p4` committed the production pair as `473e561`
(`feat(toolchain): serialize accepted and terminal events`):
`native/toolchain/events/qfli_toolchain_events.c` (242 lines) and
`qfli_toolchain_events.h` (90 lines). This record verified each claim below
against that revision by reading the source; the verification is a source
read, not a hosted or review result.

- The writer retains the borrowed sink pointer (`events->sink = sink`) rather
  than copying the sink, so a transport failure clears the shared sink's flags.
- The translation unit includes `qfli_accepted_frame.h` directly.
- `write_done` and `write_error` check sequence, call the real terminal
  constructor, then recheck the recorded session with `same_session` before the
  transport call. A valid construction from another session is demoted to
  `QFLI_TERMINAL_FRAME_PRE_REJECT` and reports FRAME_REJECT.
- The terminal flag is set only after the transport call returns OK.
- The entry check fails closed with TRANSPORT and poisons the writer when the
  borrowed sink's `ready` flag is already clear, keeping writer state consistent
  with shared sink poison.
- NO_SPACE is preflight only. The sink is untouched and the writer does not
  poison, so nothing was written and the caller may retry with a fitting frame.

The merged terminal-frame gate is unchanged and carries no writer probe;
former terminal-frame harness and wrapper edits were withdrawn and the peer
files are pristine.

`scripts/verify_app_package.py`, `scripts/ci/test_verify_app_package.py` and
`icon/QFLIWebForge.png` are outside this assignment and stay unclaimed. They
are not part of any writer commit.

Hosted validation is pending. The Linux and Android writer steps are wired and
their inputs exist, but no run has covered them, so the task keeps
`in_progress`. No event-writer, driver, preview, HTTP, OHOS receiver, signing or
release claim follows. Full task completion, section 10 handoff, the Next gate
implementation pin, Next-UID/harness, uploader, verifier, attestation and
device receipts all stay open.

## Bounded pipe frame transport — December 5, 2026

Root approves `research/frame-sink-decision.md` on main `a5112d0` under frozen
Next A6. The existing constructors have no transport; this slice adds a
borrowed nonblocking pipe sink with exact prefix accounting, absolute monotonic
deadlines and permanent poison after any transport failure. The caller keeps
SIGPIPE ignored and owns fd lifetime. The helper queries those preconditions
without changing process signal state or descriptor flags.

p2 implements production C and its spec section. p3 implements a separate
real-constructor composition harness. p4 implements real-pipe/fault tests and
the library-only interposition header. p5 implements the hosted shell wrapper
and Native workflow integration. Root owns the API/decision, integration, Git
and hosted acceptance. All four are ordinary Pi; watchdog `w6V:p6` is excluded.

Independent source review ACKs production SHA-256
`764f25256f9632b3b682f79b974b1e90b171920859b9e4bd15d61704f90be94c`.
The reviewed code uses fresh monotonic samples before each write and poll,
clamps deadline arithmetic before multiplication/addition, and prohibits
further writes after failure. Hosted tests and Android compile/link probes
remain pending. This helper does not supply the full event state machine,
driver, semantic admission, runtime/device gates or release acceptance.

## Cross-agent coordination policy — December 6, 2026

The user mandates the following operational policy for this task. It governs
how agents in this task execute and coordinate. It records working rules only:
it is not a claim that any provider configuration was changed for Codex,
Claude, Pi or Herdr, and no provider setting in this repository is modified by
it.

### Execution boundary

- Every build, test, analysis, lint, dependency install, dependency restore,
  package and emulator run happens on GitHub-hosted Actions runners. Read the
  result with `gh`, using the run ID, job ID and exact head SHA.
- No agent invokes a local compiler, packager, emulator, analyzer or package
  manager, directly or through WSL, Docker or a sibling directory.
- Local work is limited to source text, Git object and metadata inspection, and
  this task's records.

### Temporary material

- Temporary files, checkouts and worktrees exist only under
  `E:/MyNewProjects/Temp/`. Never create them inside the repository, its parents
  or a sibling product repository.
- Temporary material never enters a commit. Reviewed material moves out of Temp
  only through the normal commit path.

### Fixed execution roster

- Execution stays inside exactly these four existing panes.

| Pane | Provider / model / thinking | Assignment |
| --- | --- | --- |
| `wA4:p4` | `newapi/gpt-6.1-sol` / `max` | Sole production owner of `native/toolchain/events/qfli_toolchain_events.h` and `.c` |
| `wA4:p5` | `newapi/deepseek-v4.1-flash` / `max` | The three writer test files |
| `wA4:p6` | `newapi/deepseek-v4.1-flash` / `max` | Production and CI source review |
| `wA4:p7` | `newapi/deepseek-v4.1-flash` / `max` | Workflow, spec and task records only |

- No agent creates, spawns or recruits another agent, pane or provider
  session, and no agent broadcasts recursively to other panes.
- The watchdog stays a separate session and takes no implementation
  assignment.
- A missing or interrupted owner is reported to root. Work does not silently
  transfer to a new pane, and root records any reassignment before the new
  owner edits the file.
- `wA4:p7` does not edit the production header or source and does not edit
  `wA4:p5`'s test files.

### Retry ceiling

- An operation may be repeated at most 100 attempts in total.
- Inspect the actual outcome of an attempt before repeating any mutation. Read
  the `gh` run or job conclusion, the job log, or the Git object and ref state,
  and confirm whether the previous attempt changed anything.
- A mutation is any push, re-dispatch, branch update, file rewrite or
  workflow-triggering commit. Never repeat one whose effect is unknown.
- Reaching the ceiling is a blocker reported to root, not a reason to press
  harder.

### Scope

- Each owner edits only its assigned paths and keeps every peer change.
- No scope expansion, no unrequested refactor and no change to another
  product's repository from this task.
- Work outside an owner's assignment is reported, not implemented.


