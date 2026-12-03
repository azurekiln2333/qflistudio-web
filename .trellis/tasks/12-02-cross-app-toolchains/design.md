# Web implementation design

Contract: Next `9e74ae678acf87573700161c38bc83e4aa09334f`.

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
