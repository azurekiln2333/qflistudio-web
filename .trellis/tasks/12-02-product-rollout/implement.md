# Implementation

- [x] Read global/project/workflow instructions and current rollout plan.
- [x] Confirm main gpt-6-astra ultra and all four Pi gpt-6.1-sol max.
- [x] Capture baseline branch/PR/worktree and CI metadata.
- [x] Append exact approved collaboration block; commit the completed change.
- [x] Review Trellis 0.6.17 generated files and commit accepted files.
- [x] Audit UI/localization and commit required changes.
- [x] Add unsigned OHOS APP output, Android release contract and manifest.
- [x] Ensure build/test pull_request triggers and cancel superseded runs.
- [ ] Verify all package repairs on the final PR candidate.
- [x] Publish coherent implementation commits through PR 1; keep fixes incremental.
- [ ] Review and track all PR jobs to success, then merge.
- [ ] Reconcile branches, worktrees and PRs; recycle temporary material.
- [ ] Verify latest main workflows and record final evidence and specification.
- [x] Rewrite three user READMEs and move developer notes; commit each file.

## Ownership

- Root: AGENTS, task artifacts, Git writes, publication, integration.
- p2 implement: app-packages workflow, package setup/scripts, Android/OHOS
  packaging and release-artifacts manifest; coordinate script ownership.
- p3 implement: UI/localization audit and necessary paired wording fixes.
- p4 research: generated Trellis 0.6.17 provenance and configuration review.
- p5 research: hosted CI failure inventory and independent package review.

All workers read applicable specs. No local product execution, installs,
artifact downloads, file deletion, Git mutation or nested worker dispatch.
Root handles completed changes individually with Conventional Commits.

## Validation

Local checks are text/Git metadata only. Use gh run list, gh run view
--log-failed and GitHub job/artifact metadata for hosted evidence. No local
build/test/lint/analyzer commands. Final acceptance requires successful jobs,
both OHOS outputs, release APK, no open PRs and main-only branch refs.
