# Implementation plan

- [x] Read amendment 2 exact Git diff and verify design blob.
- [x] Read amendment 3 exact objects, review receipt and canonical vectors.
- [x] Archive rollout acceptance and its immutable main package receipt.
- [ ] Complete rollout bookkeeping and final main checks.
- [ ] Persist Android driver, OHOS receiver and producer research.
- [ ] Resolve section 10 handoff details with Next owner.
- [ ] Review bounded implementation files and hosted tests.
- [ ] Merge the reviewed Android Nginx output-directory PR after hosted checks.
- [ ] Implement independent Android extension packaging and driver via PR.
- [ ] Receive green Core codec/catalog/receiver source pin.
- [ ] Integrate canonical capabilities and OHOS receiver adapter.
- [ ] Receive green Next UID gate/action/verifier/test pins.
- [ ] Wire candidate/gate/promotion and prove actual declared capabilities.
- [ ] Merge exact-head green PRs, recycle worktrees and close branch refs.
- [ ] Verify final main workflows and record immutable evidence.

Research ownership: p3 Android handoff; p4 OHOS adapter; p5 producer gates.
No source implementation begins before root reviews the relevant research and
explicitly assigns files. Missing external pins do not block independent
research or reviewed wrapper work, but block dependent integration/acceptance.

Independent slice ownership: p4 implements only the builder and native-build
workflow described in design.md. Root reviews, commits, publishes the PR and
tracks its exact-head checks. p2 reviews HTTP proof primitives; p3 and p5 finish
the Android driver and producer research respectively. No local product
validation runs.
