# Working rules

- Follow the user's instructions over this file. Communicate concisely in Romanian when
  the user writes in Romanian; write code, documentation, changelog entries and commit
  messages in English.
- Use conventional commit titles and a body explaining what changed, why, and how it was
  checked. Keep each commit focused on one coherent change; split mixed work into separate
  commits.
- Update `CHANGELOG.md` under `Unreleased` in the same commit: one short, user-facing line
  in `Features`, `Fixes`, `Refactors`, `Docs`, or `CI & Build`. Describe the user-visible
  effect rather than internals. Keep released entries unchanged.
- Reserve `Fixes` and `Refactors` for behavior or code that shipped in a published release.
  When correcting unreleased work, update its existing `Features` entry instead. Check
  `git show <last tag>:<path>` when unsure.
- Use plain text without emoji in documentation, release notes and UI copy.
- Do not create automatic releases, bump versions, create release tags, publish releases,
  rewrite history or replace published tags unless the user explicitly asks for it.
- Prefer rebase-and-merge for pull requests with several focused commits so conventional
  commit intent reaches `master`; squash only single-change pull requests.
- Keep `src/core` completely free of libobs and Qt. Use the pinned OBS public interfaces
  from `buildspec.json` for integration in `src/obs`, and keep Qt dock/dialog UI in
  `src/ui`.
- Follow `IMPLEMENTATION_PLAN.md` and record executed checks in
  `docs/IMPLEMENTATION_STATUS.md`. Keep current documentation in one living file per topic
  and delete superseded plans or audits instead of adding dated QA logs.
- No legacy support, compatibility layers, deprecated aliases or dead code. Reject
  unsupported persisted collection data versions visibly without overwriting user data.
- Keep original project code licensed under GNU AGPLv3 (`AGPL-3.0-or-later`) while
  preserving upstream `obs-plugintemplate` notices and build infrastructure attributions.
- Never modify the user's OBS profiles or scene collections during tests; use isolated
  fixtures and disposable portable OBS instances. Keep scratch files, logs, build
  directories and captures out of Git.
- Before pushing, run the relevant checks:
  - Core tests: `ctest --test-dir build-core -C Debug --output-on-failure`
  - Windows x64 plugin build & tests: `cmake --build --preset windows-x64` and
    `ctest --test-dir build_x64 -C RelWithDebInfo --output-on-failure`
  - Formatting: `clang-format` on modified C/C++ files and `gersemi --check` on modified
    CMake files.
  Report failures and limitations honestly; never weaken assertions to obtain green CI.

## Token efficiency

- Search with `rg` before reading; read only relevant slices and inspect changes with
  `git diff` instead of re-reading whole files.
- Keep tool output short; never dump large files, logs or directories.
- Run focused tests first; broaden verification when changes, failures or risks justify it.
- Preserve important findings across context compaction.
