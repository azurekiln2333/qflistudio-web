# Web implementation design

Contract: Next `2ceb001003b4185b01544242116bb7fb0d07e1e4` (amendment 3).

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
