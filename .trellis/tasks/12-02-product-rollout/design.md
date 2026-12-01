# Design

Keep source changes scoped to Web. Reuse the app-packages workflow and
existing cloud setup/verification scripts. Android release output uses the
debug key or remains unsigned; no distribution credentials enter this repo.
OHOS packages flow from Hvigor to package verification and artifact upload.
The manifest binds those exact workflow/artifact names to the central
signing consumer. HAP and APP must both exist before OHOS acceptance.

Preserve existing validation assertions and pinned dependencies. Investigate
failed package jobs against their actual hosted logs; do not count skipped
jobs or suppress checks to claim success. The last observed base cd4d155 has
Cloud checks 46247987845 successful and App packages 46247987821 failed.

The 2026-12-02 PR requirement replaces the historical main-only publication
sequence for code/workflow changes. Resolve the gate mechanism against this
requirement before publication. Root alone stages, commits and publishes;
workers own disjoint files and report completed changes for immediate commit.

The rollout lead explicitly confirmed the user-rule precedence on 2026-12-02:
direct GitHub feature-branch pushes and PR creation are authorized from the E
clone. Documentation/Trellis-only commits may push to main. The old D-drive
gate is superseded and must not handle this task. Delete merged local/remote
branch refs after green PR merge; detach and recycle temporary worktrees.

Section 5 was added by the user: write English README.md and matching
docs/README.zh-CN.md and docs/README.zh-TW.md, using actual UI product name.
Move developer material without information loss into docs/development.md.
Use the ste-zh skill in 中文-顺 mode. Commit each document separately.

Initial untracked icon/QFLIWebForge.png belongs to the user. Initial generated
.codex files, three skill files and .template-hashes.json require provenance
review. Do not include the icon or runtime pointers in publication.

Rollback uses a new reviewed revert commit through the same PR checks, never
history rewriting. Temporary worktrees use the approved Temp root, then detach
and move to ARecyclerBin after merge. Existing primary workspace remains put.
