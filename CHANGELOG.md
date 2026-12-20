# Changelog

## Unreleased

## 0.2.0

### Features

- Added **Add from selection** in the Source Links dock to pre-populate a link (and capture aperture insets when aligned) from two selected visual sources in the current scene.
- Added an optional **Sync visibility** toggle in the link editor to propagate show/hide changes between linked items with independent echo suppression.
- Added **Detect opening** in the link editor to compute aperture insets from the largest enclosed transparent opening of an image frame.
- Added a **Border thickness** percentage control (`10%`-`400%`) in Aperture mode backed by a managed 9-slice GPU filter (`Source Link Border`), allowing static PNG or animated frame sources to scale their border thickness without distorting corners or resizing the content opening.

### Fixes

- Improved dock column header padding, alignment and sizing so column labels no longer crowd section dividers.

### CI & Build

- Disabled automatic GitHub Releases on tag push in the Push workflow.
- Relicensed original project code under GNU AGPLv3 (`AGPL-3.0-or-later`) while preserving upstream `obs-plugintemplate` notices.

### Docs

- Expanded `README.md` with a complete workflow guide, parameter reference tables, and illustrative visual examples.
- Added repository working rules in `AGENTS.md`.

## 0.1.0

- Added the Source Links dock for pairing existing visual scene items.
- Added content-driven, frame-driven and bidirectional alignment, including rotation and content crop.
- Added proportional aperture insets, capture from placement and fixed canvas-pixel outer margins.
- Saved links with scene collections and added pause, sync, duplicate configuration and explicit rebind controls.
- Added a standalone core test suite and a Windows OBS integration probe.
