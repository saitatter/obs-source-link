# Changelog

## Unreleased

## 0.3.0

### Features

- Added a collapsible **Quick placement** interactive 2D canvas pad in the Source Links dock to snap a linked pair to the 8 cardinal points or center, click and drag freely anywhere between them with an optional canvas edge margin (flush with the solid edge of the frame, so soft edge pixels leave no gap), and resize uniformly or non-uniformly (**W**/**H** sliders with **Lock ratio**, smart cover-crop on Content, and crisp 9-slice border corners). The pad grows with the dock.
- Added an **Edge overlap** setting in Aperture mode (default `1.5` canvas px) that controls how far the content extends under the border.
- Added **Corner radius** to straighten or round the outer corners of a border, and **Fill corners at canvas edges** to straighten only the corners that touch a canvas edge.

### Fixes

- Fixed a thin line of background showing between the content and the inner edge of the frame. Existing Aperture links pick up the default overlap automatically.
- The managed border filter no longer changes how soft and semi-transparent border edges blend.
- The Source Links dock can now be made much smaller; its buttons rearrange to the available width and the rest scrolls.

### Refactors

- Reduced idle work: unchanged border filters are no longer updated, a hidden dock skips placement updates, and checking a frame no longer locks its scene.
- Image frames with a managed border are drawn directly instead of through an intermediate texture.

### Docs

- Reorganized the README around a quick start and examples rendered by OBS for every setting.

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
