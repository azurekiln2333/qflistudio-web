# Web product rollout

## Authorization and scope

The user approved implementation on 2026-12-02. Apply sections 0, 1 and 2
of qflistudio-next/.trellis/tasks/12-02-product-rollout/prd.md, including
the PR policy at f40393c and recycling policy at b0cd70c. This supersedes
the earlier migration freeze for this work. The central signing repository
is outside this task.

## Requirements

- Persist the exact approved collaboration rules in AGENTS.md, including
  PowerShell or MSYS_NO_PATHCONV=1 for Herdr slash commands.
- Review and commit the existing Trellis 0.6.17 generated configuration.
- Audit UI and localization for defensive coverage wording; preserve
  tutorial facts and change translated pairs together where needed.
- Produce release Android APKs with debug signing or without signing.
- Produce unsigned OHOS HAP and APP with empty signingConfigs. Keep
  bundleName com.azurekiln.qfli.web. Central signing owns distribution keys.
- Provide .github/release-artifacts.json for the central signing consumer.
- Run all product validation on GitHub-hosted runners. Build/test workflows
  must trigger on pull_request. Code and workflow changes require a PR
  whose checks all succeed before merging. Documentation and Trellis
  records may publish directly to main.
- Reconcile branches, worktrees and PRs. Preserve obsolete work with remote
  archive tags. Move completed temporary material to ARecyclerBin instead
  of deleting files. Worktrees outside the approved Temp root are report-only.

## Acceptance

- Latest main workflows all conclude success with recorded immutable SHA,
  run IDs, job conclusions and actual artifact metadata.
- Android APK and OHOS HAP/APP artifact names match the consumer manifest.
- Only main and origin/main remain; no open PRs remain.
- User icon sources stay untracked and preserved. Runtime state, secrets,
  caches, artifacts and private signing material stay outside commits.
- Core b756b2eaf9fb941d6bdad30a7ba4262d7341e2ce and Flutter
  244a0e8abb3085e8675589b13e219af8c41cb7aa remain pinned.

## User documentation addition

The user added parent section 5 on 2026-12-02. Provide README.md in English,
docs/README.zh-CN.md in Simplified Chinese and docs/README.zh-TW.md in Taiwan
Traditional Chinese. Each has matching facts and sections, 40-100 lines,
the actual UI product name and links between languages. Cover user features,
platforms, getting started, privacy, limitations, related projects and license.
Move all developer details into docs/development.md without losing evidence.
Use the approved ste-zh skill in 中文-顺 mode. Commit each document separately.
