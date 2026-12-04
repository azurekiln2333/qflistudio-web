# Web source progress — December 4, 2026

The parent task remains in progress. This receipt records independent source
gates and merged changes, not a functioning cross-app preview extension.
The latest merged source at this receipt is
`f984a1bd22af106923e515ea27b6024b44017277`. PR #9 is still open at
`932bc1ab391a2e881a0cb727e234e913a6fb7176`.

### Update at 16:21 UTC

PR #9 subsequently passed all five exact-head workflow families. App
`47337017042` attempt 1 succeeded, with all eight source/package jobs
executed and release publication skipped. Apple `47337016975` attempt 2
succeeded: macOS arm64 job `145124469083` executed from 16:16:31 to
16:17:18 UTC. The other four Apple successes are carried from attempt 1.
Native `47337017208`, OHOS `47337017116` and Cloud `47337016995` also
remain successful at the same head. Root verified each run separately
before merging at 16:21:26 UTC as
`82c172b87c33b050bb88e711573341dc5ad83ffd`.

That merge triggered all five main workflows: Native `47375014458`, OHOS
`47375014857`, Cloud `47375014856`, Apple `47375014426` and App
`47375014545`. Their exact-main acceptance is pending. The earlier pending
statements below describe the initial receipt, not the current PR status.
The parent task remains in progress.

## Amendment 6 authority

Exact Next freeze `b3c53351fd01cc3dd6996aa910e9bbbaa302098d` binds
design blob `8d87159148ffc43ff8a2d9e93023e868bcd394f1`, implementation
plan blob `88575bbfaa3d04c2020fc71dec1141a6c0ca446d` and receipt blob
`eb6dbb709275c87c5fcb6392c9c5f7c52b7e25aa`. Supplement commit
`b91bb35453c80ff8230e06beace015b331564306` retains those design and
implementation blobs; its receipt blob is
`8b1c0303077b861d245f04c0b4e5f0b79eefcc40`.

Independent p4 exact-object review ACKed Web scope. A6 adds the JSON Android
product-route exception and retained-surface parity requirements. It leaves
Web capabilities, request/envelope/package syntax, preview and OHOS wire
rules unchanged. In the exact design, sections 3, 6 and 10–12 retain the A5
rules; implementation lines 759–772 and 839–842 bound the new exception.
The supplemental receipt lines 75–90 and 145–154 add the JSON audit without
changing Web. Root adopts this contract pin for subsequent work. It is not an
implementation or runtime receipt. HTTP, acquisition and ZIP proposals remain
unadopted.

## PR #8 output-directory helper

Exact head `876241b2451ed315040417310d8c51e7b0fcb853` passed all five PR
workflows: Native `47314820712`, OHOS `47314820695`, Cloud `47314820690`,
App `47314820715` and Apple `47314820927`. All five Apple jobs and all
eight App source/package jobs executed successfully. The non-tag release
publication job was skipped. Merge commit is
`bdeae623e787ae1cbea89971c6a2edd9b0e3c775`, merged at 12:02:03 UTC.

At that merge, Native `47330507299`, OHOS `47330507249`, Cloud
`47330507201` and App `47330507301` succeeded. App attempt 1 exhausted
Maven Central HTTP429 retries while retrieving Kotlin 2.0.21; it did not
establish an application compiler defect. Attempt 2 Android job
`145069132535` passed. The other successful App jobs were carried from
attempt 1. Apple `47330507379` was still queued at the last observation;
that old-main gate is not recorded as passed.

## PR #9 field views

Native `47337017208`, OHOS `47337017116` and Cloud `47337016995`
succeeded at head `932bc1ab391a2e881a0cb727e234e913a6fb7176`. Linux
job `145054878244` passed 407 bounded real field-view harness invocations
and the object-symbol gate. Android arm64 job `145054878687` and x86_64
job `145054878714` passed the actual API24 compile/link-only probes.
The v7 job passed existing coverage and intentionally skipped this probe.
All three inspected jobs checked out synthetic merge
`a0a3588059e70397c24eb48d000148e850fa34be` into base
`bdeae623e787ae1cbea89971c6a2edd9b0e3c775`, not the raw PR head.

Android logs show actual `aarch64-linux-android24` and
`x86_64-linux-android24` targets from NDK27.0.12077973, strict C11 with
Werror, O1 and fPIE. All parser/envelope/views/harness objects and linked
executables have the expected ELF64 machine. PIE links reject undefined
symbols and use the 16384-byte maximum page-size setting. Actual compiler
builtins select Android plus the corresponding target. Nonzero entries were
0x4E1C and 0x4F70; executable SHA-256 values were respectively
`16170e052e79d70e84df657e56e3c48382256ef6548866d215154cb31192f317`
and `5d47ed52bb5ebb3e30d2074b07bc631f1b0803316c8e1df6b09cd2ffcf206f08`.
These probes did not execute on Android.

The helper returns six required STRING views and optional OBJECT options.
Contents remain opaque, including empty strings, decoded NUL and unknown
selector values. The tests check document-owned borrows and failure clearing;
they do not emit or claim production accepted events. App `47337017042`
and Apple `47337016975` remain pending. Apple's attempt-1 macOS arm64
job did not acquire a hosted runner; attempt 2 retries that job and carries
the other four successful executions. No merge or full PR acceptance is
recorded yet.

## PR #10 accepted Core receiver under API24

Head `b12d98016f1779f7aab3f23faae39a1c6baed0d8` passed Cloud
`47344155474` and App `47344155511`. All eight App source/package jobs
executed successfully; non-tag release job `145122306927` was skipped.
PR #10 merged at 15:09:57 UTC as
`ff1df349a905a697d6d696c6cb2638e85a9c3ce5`.

OHOS job `145081822312` checked out synthetic PR merge
`22f72870b15d127124f61a81a3eeb9d7da9e14b4`. It synchronized accepted
Core `97cad7ed134f6f9f3f1dae00a1a4a51586b4a524` into the isolated real
receiver compile fixture and checked synchronization before and after the
build. The module manifest digest was
`075d71ab737c731414a804c094583484210efeb0ddd045df2e9f045a68c497de`.

Actual toolchain: SDK 6.1.1.125/API24, Node v18.20.1 and Hvigor/plugin
6.24.2. The tools archive matched
`3d37eb5a3a81358a9731c35265f4f29d8ecf1028b0bbbb777f2928cd6990aa83`.
The 230158-byte fixture HAP had SHA-256
`5887949960208c5628f8bd5469f56eba569b0967a0366810a5fa946899955ccb`.
Package inspection verified compileSdkVersion 6.1.1.125, minAPIVersion
50100018, targetAPIVersion 60101024 and nonempty bytecode. This establishes
source compatibility with Web's pinned API24 SDK. Real Web caller identity,
URI grants, runtime ports, UI lifecycle and device behavior remain open.
The fixture stays outside production packages.

## PR #11 canonical capability staging

Head `d5f6090c1355bff3e4a4adab7fa1a79157a79739` passed Cloud
`47350488518` and App `47350488477`. All eight App source/package jobs
executed successfully; non-tag release publication was skipped. PR #11
merged at 15:12:54 UTC as
`f984a1bd22af106923e515ea27b6024b44017277`.

Cloud Linux job `145102477558` ran the accepted Core catalog and Dart
canonicalizer against `toolchain/capabilities.json` in isolated hosted
staging. Android and OHOS each produced 305 canonical bytes, SHA-256
`ea37575d74eb916ebe87211845a84c77488608e429705ffaa9b85b35ce87f99f`.
Each digest resource contains exactly 64 lowercase ASCII hex bytes with
no LF. The catalog identity is product `qflistudio-web`, language `web`,
Android package `com.azurekiln.qfli.web.toolchain` and OHOS bundle
`com.azurekiln.qfli.web`. Both profiles deliberately declare no actions or
commands, delivery `none` and nestedPath false. No preview availability is
advertised. Generated resources stay in hosted staging; packaging them is
later integration work.

## Remaining gates

Current-main Cloud `47362322381` and App `47362322374` are in progress at
this receipt. Their conclusions must be recorded before exact-main closure.
PR #9 and old-main Apple remain separate pending evidence.

Web's production Core pin remains
`b756b2eaf9fb941d6bdad30a7ba4262d7341e2ce`; Flutter remains peeled commit
`244a0e8abb3085e8675589b13e219af8c41cb7aa`. Isolated Core97cad7e gates
do not upgrade the product dependency. No accepted actual Next-UID harness,
uploader, verifier, attestation or API29/actual-16KiB two-APK runtime receipts
have been delivered. Next owns those implementation gates. Web still owns
its independent extension/driver, complete semantic composition, real OHOS
ports and resource packaging. Release owners retain signing and provenance
acceptance. Full task closure remains unchecked.
