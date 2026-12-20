# OBS Source Link — Implementation Plan

**Project:** `obs-source-link`  
**Artifact:** Native OBS Studio plugin  
**Language:** C++20 / Qt 6 / CMake  
**Status:** Proposed specification for implementation by Codex; not yet implemented  
**Target:** Windows x64 first; Linux and macOS after the core is validated  
**Revision:** 2026-11-17

## 0. Instructions for Codex

This document is the product specification, architecture contract, implementation sequence, and acceptance checklist. Implement the actual plugin, not merely a prototype description. Treat normative statements (MUST, MUST NOT, SHOULD) as requirements; work through the milestones in order.

1. Inspect the repository (`git status`, existing `AGENTS.md`, build files, dependency pins, license, CI). Preserve existing compatible code and user changes. If empty, initialize from the upstream OBS plugin template, retaining its notices and build infrastructure. Do not create nested repositories or replace an existing working build blindly.
2. Verify APIs and transform behavior against the actual pinned OBS SDK headers and source, not just the latest documentation. Record the SDK version, template commit, toolchain, and assumptions in `docs/decisions/0001-obs-compatibility.md`. Never invent an OBS function, event, CMake preset, or dependency hash.
3. Implement in small, reviewable milestones. At each milestone, build and run the available tests; update `docs/IMPLEMENTATION_STATUS.md` with commands, results, limitations, and remaining tasks. Do not mark tasks complete on the basis of a stub or an unexecuted test.
4. Keep pure geometry and link-policy code independent of OBS and Qt. Use real libobs public APIs through an adapter; never modify OBS Studio itself or depend on private OBS structures or frontend classes.
5. Prioritize the camera/border workflow. Generalize the underlying model, but do not introduce a constraint engine, shader system, WebSocket service, or external dependencies before the MVP works.
6. Where this document offers a proposed API or pseudo-code, implement equivalent behavior idiomatically rather than copying it blindly. If a requirement conflicts with the verified SDK, document the discrepancy, implement the safest supported behavior, and add a regression test. Do not silently weaken the product behavior.
7. Never report that the plugin loads, works in the preview, or is compatible with a platform unless that behavior was actually tested. If the environment cannot run OBS, finish all feasible automated work and supply the exact manual steps still required. Do not publish releases, push changes, or alter licensing without authorization.

## 1. Product objective

OBS scene items can be positioned and resized independently. Users often place a webcam and a transparent PNG overlay together. Whenever they resize the webcam, they must manually reposition and resize the overlay. Grouping may preserve an existing layout when resizing the whole group, but does not enforce the relationship when editing an individual member or changing its crop/aspect ratio.

OBS Source Link adds persistent relationships between existing scene items. A webcam must remain inside its decorative frame as the user drags, resizes, or rotates either item in the native OBS preview. The plugin should also be usable with other visual sources, including images, browser sources, media sources, and display capture, without modifying their source settings.

### 1.1 Primary workflow

1. Add a webcam and transparent overlay image to an OBS scene; place the overlay above the webcam in the source list.
2. Open **Docks > Source Links**.
3. Choose the webcam as **Content (A)** and the overlay as **Frame (B)**.
4. Configure the rectangle inside the overlay where the camera must fit (the aperture). Optionally capture it from the current placement or enter normalized/pixel insets.
5. Choose **Content drives frame**, **Frame drives content**, or **Bidirectional**.
6. Click **Create link**. The user previews which item will move before applying.
7. Continue editing normally in OBS. The dependent item follows without further interaction.
8. Save the scene collection and restart OBS; the same link and configuration are restored.

### 1.2 Terminology

- **Source:** an `obs_source_t` (shared media/capture object); not a placement.
- **Scene item:** an `obs_sceneitem_t` (a particular placement of a source in a scene). Links operate on scene items only.
- **Content / A:** item intended to occupy the aperture; usually a camera.
- **Frame / B:** item with an aperture; usually an alpha-enabled image.
- **Driver:** the item whose external edit determines the update.
- **Follower:** the item to be updated by the plugin.
- **Aperture:** rectangular opening of the frame, specified in its own local coordinates, not guessed from transparency.
- **Pose:** oriented rectangle in scene coordinates (origin, axes, width, height).
- **Scene coordinates:** OBS base canvas pixels for a top-level scene, not output-resolution pixels or Qt logical screen pixels.

## 2. Scope and release requirements

| Capability | v0.1 (MVP) | v0.2 | v0.3+ |
|---|---|---|---|
| Native OBS dock, create/edit/remove/pause links | Required | Improve | Improve |
| Existing sources, same top-level scene | Required | Required | Required |
| Content → frame, frame → content, bidirectional | Required | Required | Required |
| Movement, independent X/Y resizing, rotation | Required | Required | Required |
| Normalized aperture / original-image pixel insets | Required | Required | Required |
| Capture aperture from existing placement | Required | Improve | Improve |
| Manual camera crop, unbounded items | Required | Required | Required |
| Source-dimension changes, deferred readiness | Required | Improve | Improve |
| Fixed canvas-pixel outer margins | Required (see §5.5) | Improve | Improve |
| OBS bounding-box modes, flips | Detect/suspend unsupported cases | Support incrementally | Required for generalized links |
| Visibility sync and managed follower lock | Optional after MVP gates | Required | Required |
| One-to-many and dependency chains | Explicitly reject | Directed acyclic graph | Extend |
| Groups and nested scene coordinate conversion | Explicitly reject cross-space links | Same-parent group support | Cross-space support |
| Relative position/size/rotation links | Roadmap | Required | Extend |
| Native joint undo/redo and multi-selection behavior | Document limitations; test convergence | Improve | Improve |
| Frame fit/cover/stretch policies | Stretch only for exact aperture | Fit and cover | Extend |
| Generated frames / 9-slice / circular masks | Out of scope | Design | Implement |

**MVP exclusions:** arbitrary nonrectangular holes, automatic image alpha analysis, arbitrary shear, network interfaces, filter-chain alpha analysis, changing source resolutions or device settings, automated z-order changes, full Figma-like layout solving, and perfect integration with every third-party transform writer. No hidden source creation or grouping. No custom OBS fork.

### 2.1 Proposed technical decisions

- Work with the official [OBS plugin template](https://github.com/obsproject/obs-plugintemplate). The inspected upstream `buildspec.json` pins OBS 31.1.1 and associated dependencies; use that as the initial known build baseline if compatible with the checked-out template. Do not assume this is the latest OBS. Verify pins locally; test on that baseline and the 32.x/33.x releases available to the developer before claiming compatibility. Do not switch dependency versions without updating the matching artifact hashes and CI configuration.
- C++20, Qt 6 Widgets, CMake, libobs and obs-frontend-api; follow upstream compiler/platform conventions. Default to no network access, telemetry, or runtime dependencies beyond OBS/Qt.
- Release packaging on Windows x64 first. Do not claim macOS/Linux support until native builds and smoke tests succeed. Retain upstream platform workflows where possible.
- Working identifiers: module `obs-source-link`, dock `obs-source-link.dock`, display name `Source Links`, collection data key `obs-source-link`. These are stable after the first public release.
- Preserve upstream license and dependency notices. If starting a new repository, use a license compatible with the OBS/template distribution obligations; propose GPL-2.0-or-later only after inspecting upstream licensing and confirming with the project owner. Do not silently relicense existing code.

## 3. UX specification

### 3.1 Dock

Use native Qt widgets and OBS theme/palette. No hard-coded light/dark colors. All text goes through localization keys (`data/locale/en-US.ini`). The UI should be usable at narrow dock widths and with keyboard navigation.

```text
+--------------------------------------------------+
| Source Links                          [?]        |
| Scene: [ Current preview scene             v ]   |
|                                                  |
| Enabled  Content          Frame          Mode    |
| [x]      Webcam           Overlay        A -> B  |
| [x]      Capture          Frame 2         A <-> B |
|          Status: Active                          |
|                                                  |
| [Add] [Edit] [Duplicate config] [Remove]          |
| [Pause all] [Sync now...]                         |
+--------------------------------------------------+
```

- Default scene selection follows the edited scene: preview in Studio Mode, current scene otherwise. An optional manual scene selector can edit another scene without activating it. Never switch the program scene or toggle Studio Mode automatically.
- The controller still observes all linked scenes in the active collection, including inactive scenes. Changing the dock selection must not disable links.
- List rows include enabled state, source names, direction, status, and diagnostic. Sort predictably; do not rely on source names as identity.
- Status values: `Active`, `Paused`, `Waiting for source dimensions`, `Missing endpoint`, `Unsupported transform`, `Conflict`, `Update failed`, `Collection loading`. Show a concise actionable explanation. Avoid modal errors for transient conditions.
- Rename refreshes labels. Source removal marks the link unresolved and preserves configuration; never silently rebind by name. Provide explicit rebind/remove actions.
- Duplicate configuration creates a draft editor populated from an existing link; it cannot be enabled with conflicting endpoints.

### 3.2 Link editor

```text
Content (A):  [ Webcam                       v ]
Frame (B):    [ Webcam overlay               v ]
Direction:   (o) Content -> Frame
             ( ) Frame -> Content
             ( ) Bidirectional
Geometry:    [ Aperture (recommended)        v ]
Aperture:    [ Normalized | Source pixels ]
             Left [0.05]  Top    [0.08]
             Right[0.05]  Bottom [0.08]
             [Capture current placement] [Reset]
Initial driver: [ Content                   v ]
[ ] Sync visibility (when implemented)
[Preview geometry]                 [Cancel] [Apply]
```

- Select from direct, visual scene items in the selected scene. Include same-named placements with disambiguating item IDs. Reject self-links, audio-only items, group items, and nested scene items in MVP. Unknown zero-size visual sources may be selected but remain waiting.
- Default: A drives B, normalized aperture, zero insets, position/size/rotation linked together, no visibility changes, no automatic locking.
- Aperture values mean **insets from each side**, not absolute corners. Display computed inner width and height. Validation: finite, nonnegative; left+right < 1 and top+bottom < 1; guard a configurable minimum aperture extent (e.g. 1 source pixel and 1e-6 normalized units). Disallow cropping the frame in MVP to keep the aperture reference unambiguous.
- For pixel entry, divide horizontal values by the uncropped frame source width and vertical values by its height. Persist the normalized result; pixel values are input/display convenience, not an independent constant-width border policy. If dimensions are unavailable, disable pixel editing.
- In fixed-margin mode, label controls `Canvas pixels`, not `Source pixels`; display limitation of stretched PNG artwork (see §5.5).
- `Capture current placement` calculates the content's rectangle expressed in frame-local coordinates if the two oriented axes agree and the content lies within the frame. If capture cannot be represented as rectangular insets, explain why and leave the previous configuration unchanged. Do not move either item on capture.
- `Preview geometry` is read-only: show a small schematic or text with predicted position/size, not a destructive live mutation. Apply is the only action that saves and aligns; cancel does nothing.
- The initial driver defaults to the permitted driver in one-way modes and A for bidirectional; let the user choose A or B when bidirectional. Use an explicit initial driver also when direction changes or link resumes. Apply changes are validated before any scene mutation.
- MVP geometry is atomic: position, size and rotation are solved as a single relationship. Do not expose individual synchronization toggles in aperture mode until their underconstrained behavior is specified. Add independent property masks in relative-transform mode later.

### 3.3 Semantics of editing

| Situation | Required result |
|---|---|
| A drives B; user edits A | B follows. |
| A drives B; user edits B | Reconcile B back to its constrained pose; indicate that B is a follower. |
| B drives A; user edits B | A follows. |
| B drives A; user edits A | Reconcile A back to its constrained pose. |
| Bidirectional; user edits either | Most recent valid external geometry edit wins for that processing batch; propagate once to the other. |
| Link paused/disabled | Leave both items untouched; no automatic writes. |
| Resume | Validate; sync from explicitly selected or permitted driver. |
| Remove link | Leave current scene transforms unchanged. |
| Source temporarily unavailable | Suspend writes until geometry is valid; retain configuration. |
| Follower locked in OBS | Native lock is an editor lock, not a plugin pause. Verify libobs permits programmatic writes; if not, report status rather than unlocking it. |

Multi-selection is not equivalent to a single driver edit. If OBS transforms both endpoints in one coalesced batch, first test whether the relationship already holds. If it does, do nothing (avoid double movement). Otherwise use one-way authority or latest valid external event in bidirectional mode, with stable A preference for indistinguishable ties. Document that native OBS undo may restore only one item at a time; do not promise atomic native undo in the MVP.

## 4. Architecture

```mermaid
flowchart TD
    UI[Qt Source Links dock] --> C[Plugin controller / UI thread]
    Life[OBS frontend lifecycle and persistence] --> C
    Sig[OBS scene item signals] --> Q[Thread-safe event ingress]
    Q --> C
    C --> M[Link manager / policy]
    M --> S[Pure transform solver]
    C --> A[OBS scene adapter]
    A --> OBS[libobs scene item reads / writes]
    C --> P[Collection storage adapter]
    M --> UI
```

### 4.1 Repository layout

```text
obs-source-link/
├── AGENTS.md                     # preserve existing rules; add concise project notes if absent
├── IMPLEMENTATION_PLAN.md        # this document
├── CMakeLists.txt
├── CMakePresets.json             # preserve template presets
├── buildspec.json                # pinned OBS / Qt / dependency artifacts
├── .github/workflows/            # upstream CI + tests
├── src/
│   ├── plugin-main.cpp           # module entry points only
│   ├── core/
│   │   ├── types.hpp
│   │   ├── geometry.hpp/.cpp
│   │   ├── transform-solver.hpp/.cpp
│   │   ├── link-model.hpp/.cpp
│   │   ├── link-manager.hpp/.cpp
│   │   └── update-policy.hpp/.cpp
│   ├── obs/
│   │   ├── obs-raii.hpp
│   │   ├── scene-adapter.hpp/.cpp
│   │   ├── scene-observer.hpp/.cpp
│   │   ├── event-ingress.hpp/.cpp
│   │   ├── frontend-controller.hpp/.cpp
│   │   └── collection-storage.hpp/.cpp
│   └── ui/
│       ├── source-links-dock.hpp/.cpp
│       ├── links-table-model.hpp/.cpp
│       └── link-editor-dialog.hpp/.cpp
├── data/locale/en-US.ini
├── tests/
│   ├── CMakeLists.txt
│   ├── test_geometry.cpp
│   ├── test_solver.cpp
│   ├── test_update_policy.cpp
│   ├── test_link_manager.cpp
│   ├── test_storage.cpp
│   └── fixtures/                 # original generated frame PNGs / JSON
├── docs/
│   ├── decisions/
│   ├── IMPLEMENTATION_STATUS.md
│   └── MANUAL_TESTS.md
└── README.md
```

Use separate compilation targets: `source-link-core` (static library, PIC where necessary, pure C++), plugin module (adapter/controller/UI), and tests linked to the core. CTest with a small in-repo assert/test harness or an already-approved, version-pinned test framework. Do not fetch unpinned test dependencies at configure time. A standalone core build must be possible without OBS/Qt installed (e.g. `SOURCE_LINK_BUILD_PLUGIN=OFF`, `BUILD_TESTING=ON`); document real tested commands. If the template unconditionally bootstraps dependencies, use a small standalone core/test CMake entrypoint instead.

### 4.2 Core contracts (illustrative C++; adapt types without changing semantics)

```cpp
struct Vec2 { double x, y; };
struct Pose {
    Vec2 origin;                  // local top-left in parent coordinates
    Vec2 xAxis, yAxis;             // unit axes, canvas y down
    double width, height;         // positive lengths in scene pixels
};
struct Insets { double left, top, right, bottom; };
struct ItemKey {
    std::string sceneUuid;        // immediate parent scene source UUID
    int64_t itemId;
    std::string sourceUuid;       // identity verification, not placement identity
};
enum class Direction { ContentToFrame, FrameToContent, Bidirectional };
enum class GeometryMode { Aperture, FixedMargins };
enum class Endpoint { Content, Frame };
struct LinkConfig {
    std::string linkId;
    ItemKey content, frame;
    Direction direction;
    GeometryMode mode;
    Insets aperture;              // normalized
    Insets margins;               // scene pixels
    bool enabled;
    Endpoint initialDriver;
};
struct GeometrySnapshot {
    Pose pose;
    uint32_t sourceWidth, sourceHeight;
    int cropLeft, cropTop, cropRight, cropBottom;
    // adapter also captures alignment, bounds mode, angles and raw scales
    // as a normalized fingerprint, not a raw memcmp of OBS structs
};
```

Define result/error types (e.g., `std::variant` or a custom result type; do not use C++23 `std::expected` on a C++20 build). Explicitly distinguish invalid input, unsupported geometry, missing objects, temporary source readiness, and failed writes. Validate all persisted and UI-input numbers (including NaN/infinity and integer overflow).

**Dependency boundaries:** solver receives immutable snapshots and returns a desired `Pose`; it has no OBS access. Adapter turns OBS state into snapshots and desired poses into valid OBS transform writes. Link manager owns config, endpoint indexes, dirty state, status and authority decisions. Runtime state is not serialized. Controller is the only writer of OBS transforms and manager state, on the frontend/UI thread. Signal ingress does not touch the manager, Qt widgets, or storage directly.

## 5. Transform mathematics

### 5.1 Coordinate conventions and pose extraction

Use double precision in the pure solver and convert to OBS floats only in the adapter. OBS scene coordinates increase rightwards and downwards. Do not confuse scene-item scale with displayed dimensions. Two items can have different source resolutions, manual crop, or aspect ratios.

For MVP accept direct scene items with `OBS_BOUNDS_NONE`, positive X/Y scales, finite rotation, nonzero source dimensions, positive effective dimensions after manual crop, and no shear. Frame crop must be zero. Content crop is allowed and preserved. No group/nested scene placement. Reject unsupported inputs without modifying them. Do not normalize or strip user bounds/crop/flip configuration silently.

Read `obs_sceneitem_get_box_transform()`; validate its mapping against OBS source and native preview on the pinned SDK. Transform the unit square points `(0,0)`, `(1,0)`, `(0,1)`, `(1,1)` into scene space as `p00`, `p10`, `p01`, `p11`. In common OBS usage, this matrix maps the unit box used by the editor. Use libobs matrix/vector helpers with the correct convention; do not reinterpret memory or assume generic row/column-major semantics. Compare with the uncropped/cropped source geometry and `obs_sceneitem_get_draw_transform()` in the integration probe. For unbounded positive-scale items the editor box must represent the content rectangle; for bounded modes that assumption does not hold generally, hence the MVP exclusion.

```text
O = p00
X = p10 - p00;    W = length(X);    ex = X / W
Y = p01 - p00;    H = length(Y);    ey = Y / H
p11 ~= O + X + Y
```

Check widths/heights > epsilon, unit axes, orthogonality, parallelogram residual, and positive orientation (`cross(ex,ey) > 0`). Reject flips or inconsistent axes in MVP; raw scale checks plus handedness are needed because two flips can preserve handedness. Avoid AABB calculations: rotated frames should fit in the rotated local axes, not their enclosing world-aligned rectangle.

### 5.2 Aperture definition

Let `l,t,r,b` be normalized insets of frame B, measured from each edge in the **uncropped frame texture**. Define:

```text
u = 1 - l - r
v = 1 - t - b
0 < u <= 1, 0 < v <= 1
```

Frame B has pose `(OB, ex, ey, WB, HB)`. Content A must occupy its aperture. Both share axes in MVP, so nonzero rotation is supported without changing the invariant.

```text
Frame-local coordinates (normalized)
(0,0) +---------------------------------------+ (1,0)
      |               top t                   |
      |    +-----------------------------+    |
      | l  |       Content / Camera      | r  |
      |    |          aperture           |    |
      |    +-----------------------------+    |
      |              bottom b                 |
(0,1) +---------------------------------------+ (1,1)
```

### 5.3 B drives A (frame to content)

```text
WA = u * WB
HA = v * HB
OA = OB + ex * (l * WB) + ey * (t * HB)
exA = exB; eyA = eyB
```

### 5.4 A drives B (content to frame)

```text
WB = WA / u
HB = HA / v
OB = OA - ex * (l * WB) - ey * (t * HB)
exB = exA; eyB = eyA
```

Always solve from the authoritative current pose and configured insets, never incrementally from the previous follower state. The two mappings must be mathematical inverses to floating-point tolerance. The same configuration is valid in both directions; switching direction never swaps A/B roles.

**Example:** 500 x 300 camera at `(100,200)`, rotation 0; aperture insets `(0.1,0.1,0.1,0.1)`. Frame becomes `625 x 375` at `(37.5,162.5)`. Doubling the camera yields `1250 x 750`; the frame artwork scales proportionally. With asymmetric insets, the centers need not coincide.

### 5.5 Fixed canvas margins (alternative geometry mode)

Use `L,T,R,B` in scene pixels, independent of source scale. Nonnegative finite values with sane upper limits. With shared axes:

```text
A -> B:
    WB = WA + L + R; HB = HA + T + B
    OB = OA - ex*L - ey*T
B -> A:
    WA = WB - L - R; HA = HB - T - B
    OA = OB + ex*L + ey*T
```

Reject the reverse result if either dimension is nonpositive. This constrains outer rectangles only. A normal PNG with a fixed proportional transparent hole cannot, in general, satisfy both fixed canvas margins and its actual aperture as it stretches. Label this mode accordingly; recommend normalized aperture for decorative PNGs. True constant-thickness decorative borders require a generated frame or 9-slice rendering in v0.3. Do not claim fixed artwork thickness in v0.1.

### 5.6 Capture aperture from current placement

Given valid poses A and B, first verify that their axes agree within an angular tolerance; reject mismatched rotation, flips or shear. Project A's top-left into B's basis:

```text
x = dot(OA - OB, exB)
y = dot(OA - OB, eyB)
l = x / WB; t = y / HB
r = 1 - (x + WA) / WB
b = 1 - (y + HA) / HB
```

Check containment and validate insets. Clamp only very small negative numerical noise to zero. Capture neither resizes nor moves the source; report precise validation errors if the configuration is impossible.

### 5.7 Writing desired poses to OBS

Read the follower's current `obs_transform_info` via `obs_sceneitem_get_info2()` and its crop via `obs_sceneitem_get_crop()`. Preserve metadata/settings except required geometry fields. For the supported unbounded case:

```text
CW = sourceWidth  - cropLeft - cropRight
CH = sourceHeight - cropTop  - cropBottom
scaleX = desiredWidth  / CW
scaleY = desiredHeight / CH
rotationDegrees = atan2(ex.y, ex.x) * 180 / pi
```

Derive anchor fractions `(ax, ay)` from native item alignment flags: left/top = 0, center = 0.5, right/bottom = 1, according to the SDK's actual convention. The proposed position formula is:

```text
position = desiredOrigin + ex*(ax*desiredWidth) + ey*(ay*desiredHeight)
```

Confirm this formula on all nine alignments with manual crop and rotations against the pinned libobs implementation. Correct any discrepancy in the adapter; the pure solver must remain unchanged. Preserve the original alignment; do not force center/top-left alignment merely to simplify math. Use current OBS logical scene-item position getters/setters, not internal relative-position fields.

Update desired position, rotation, and scale together via `obs_sceneitem_set_info2()` where supported. Batch additional setters with `obs_sceneitem_defer_update_begin/end` only when necessary and use RAII to guarantee a balanced pair. Read back geometry after OBS has processed the update; do not assume a draw/box matrix is immediately current if OBS defers it. Compare actual and desired corners; permit one bounded corrective pass only if verified necessary. If persistent disagreement, suspend with `Update failed`, do not spin.

Never copy raw scale or position from the driver. Do not use `obs_source_update()` or resize capture devices. Do not set crop on either item for aperture stretch. Output aspect ratio may stretch if user changes the frame to an incompatible aspect ratio; exact aperture is the MVP contract. Fit/cover become explicit later policies (see §12).

### 5.8 Numerical policy

- Use `std::isfinite` before arithmetic and after conversion to float. Reject nonrepresentable scales/positions rather than clamping unexpectedly. Reject source crop covering the full width/height (use signed/widened arithmetic).
- Suggested initial tolerances: corner displacement <= 0.25 scene px, raw scale relative tolerance 1e-5, angle tolerance 0.01 degrees, normalized inset validation epsilon 1e-6. Measure and tune with actual OBS readback. The same policy must be used for change suppression and invariant evaluation where appropriate.
- Use normalized angles modulo 360 for comparisons. Preserve an equivalent angle nearest the prior rotation if that reduces discontinuity.
- Configurable sanity cap for absurd desired dimensions/positions (start with 1e6 scene pixels; reject, do not silently clamp). Document the cap.
- Round only for human display; never round scene geometry to integer pixels in the solver.

## 6. OBS integration and identity

### 6.1 Public API map

Consult pinned headers for signatures and ownership. Relevant confirmed public API names include:

| Purpose | API |
|---|---|
| Enumerate scenes | `obs_frontend_get_scenes`, `obs_frontend_source_list_free` |
| Edited scene | `obs_frontend_get_current_scene`, `obs_frontend_get_current_preview_scene`, `obs_frontend_preview_program_mode_active` |
| Obtain scene | `obs_scene_from_source`, `obs_scene_get_source` |
| Enumerate items | `obs_scene_enum_items` |
| Placement identity | `obs_sceneitem_get_id`, `obs_scene_find_sceneitem_by_id`, `obs_sceneitem_get_source`, `obs_source_get_uuid`, `obs_get_source_by_uuid` |
| Geometry | `obs_sceneitem_get_box_transform`, `obs_sceneitem_get_draw_transform`, `obs_sceneitem_get_info2`, `obs_sceneitem_set_info2` |
| Crop and dimensions | `obs_sceneitem_get_crop`, `obs_source_get_width`, `obs_source_get_height` |
| Signals | `obs_source_get_signal_handler`, `signal_handler_connect`, `signal_handler_disconnect` |
| Lifecycle | `obs_frontend_add_event_callback`, `obs_frontend_remove_event_callback` |
| Collection persistence | `obs_frontend_add_save_callback`, `obs_frontend_remove_save_callback`, `obs_frontend_save` |
| Dock | `obs_frontend_add_dock_by_id`, `obs_frontend_remove_dock` |
| References | `obs_sceneitem_addref`, `obs_sceneitem_release`, `obs_source_get_ref`, `obs_source_release`, `obs_data_release` |

`get_info2`/`set_info2` include crop-to-bounds support (introduced in OBS 30.1); MVP expects newer SDK. Final compatibility claims require native testing. Consult source before relying on optional APIs like undo callbacks or relative coordinate handling.

### 6.2 Scene-item resolution

Key items by `(parentSceneUuid, int64 itemId)` and validate the resolved source UUID matches the stored source UUID. Source UUID alone is insufficient because multiple placements can refer to the same source; names are display-only. Treat copied/duplicated placements as different items. Same-source placements are allowed if distinct and supported, but the UI should warn if this is likely unintended.

Resolution algorithm on the controller thread:

1. Resolve parent scene source by UUID (or use a validated current-collection scene index).
2. Verify it is a top-level scene in the current collection; obtain `obs_scene_t`.
3. Look up `itemId` in that immediate scene, not recursively. Verify actual parent and source UUID.
4. Retain item/source references for the operation according to the API contract. Release promptly.
5. Return `Missing endpoint` on any mismatch. Never fall back to source name or first instance. On removal, mark the key invalidated; require explicit user rebind when an ID is reused, unless restoration identity can be verified safely. No links implicitly copied to duplicated scenes.

Use RAII wrappers for ref-counted handles and frontend source lists. A scene source reference obtained from `obs_frontend_get_scenes` is owned by the returned list until freed. `obs_scene_enum_items` callback items and scene item/source getters may return borrowed references; never release borrowed handles. Retain only when required. Use one release counterpart per owned reference. Document ownership at each adapter boundary and test teardown.

### 6.3 Observer and thread safety

Subscribe on relevant scene source signal handlers (not the camera source handler): `item_transform`, `item_add`, `item_remove`; also handle rename and scene topology changes using verified callbacks/signals. `item_visible` is optional. A scene's transform notification can occur as part of an update or rendering-related path; it is not a user-input event and does not identify the author of an edit. There is no guarantee of exactly one signal per drag or immediate emission after every setter.

- Callback payload: obtain the relevant `item` and `scene` from `calldata_t`; verify callback contract. Copy only safe identifying state under a narrowly scoped ingress guard (e.g. retain the scene item for the pending event and attach observer epoch). Do not queue raw borrowed pointers or access them after callback return without refs. Do not mutate OBS, query Qt UI, take scene locks, do heavy work, block on the UI thread, or save configuration in callbacks.
- Use a thread-safe queue/mailbox and a queued Qt dispatch (`Qt::QueuedConnection`, with lifetime-safe receiver) to the frontend thread. Event ingestion must tolerate signals from multiple threads. Assign monotonic sequence numbers under the ingress lock. Avoid custom worker threads for scene mutation.
- Batch/coalesce by endpoint and event kind while preserving last sequence and removal ordering. Use a bounded queue or endpoint mailbox, with a full reconciliation flag on overflow. Schedule at most one queued drain; if events arrive during drain, schedule another. Do not hold an ingress mutex while calling OBS setters, getters that acquire locks, or waiting for any thread. Use RAII for every retained event reference, including dropped/stale events.
- Scope every event to a collection generation (epoch). On collection changes, increment generation, invalidate old pending writes, disconnect observers, discard old events, and release refs. A previously queued Qt callback must safely no-op if its receiver is gone or its epoch is stale.
- Keep controller state on the UI thread. Register/unregister signals with a stable context and explicitly prove callback lifetime/teardown requirements against the SDK. Disconnect first, stop accepting new events, and ensure callbacks cannot access freed contexts; if disconnection does not guarantee quiescence, use guarded lifetime tokens and verified safe quiescence without blocking a thread that needs the UI.
- Do not install a permanent video-frame tick for every source. Event-driven updates are the primary mechanism. A low-rate watchdog (e.g. 250 ms while links exist, only for linked/pending endpoints) can detect source size/readiness changes or missing notifications; it must inspect snapshots, not write every tick. Use geometry-only comparisons to avoid pointless work. Stop it when no active links or while loading/shutting down.

## 7. Synchronization and feedback prevention

### 7.1 Runtime state

Per link keep the last observed geometry fingerprints, last committed expected follower pose/raw transform, pending write (endpoint, desired geometry, generation, transaction ID, verification deadline, attempt count), last authority, status, and revision. Maintain an endpoint-to-link index. Use one active link per endpoint in v0.1; disabled links may be retained but cannot be enabled if either endpoint is already occupied. Reject self-links and duplicate pairs. This eliminates graph cycles and competing authority for the MVP; a two-way link is a single relationship, not two independently scheduled edges.

### 7.2 Event processing algorithm

```mermaid
flowchart TD
    E[Scene event or watchdog observation] --> Q[Coalesce by endpoint / epoch]
    Q --> V{Current generation and valid endpoints?}
    V -- No --> X[Discard or mark suspended]
    V -- Yes --> R[Read latest snapshots on UI thread]
    R --> P{Expected internal change or no-op?}
    P -- Yes --> A[Record / acknowledge; no reverse update]
    P -- No --> C{Relationship already satisfied?}
    C -- Yes --> A
    C -- No --> D[Select authoritative endpoint]
    D --> S[Pure solver]
    S --> W{Valid desired geometry and meaningful change?}
    W -- No --> X
    W -- Yes --> T[Register pending write before OBS call]
    T --> U[Apply follower transform]
    U --> F[Read back / deferred verification]
    F --> Q
```

Implementation outline:

```text
onEvent(callback):
    retain/copy safe event identity + generation + sequence
    enqueue; schedule one UI drain; return immediately

processBatch(generation):
    discard stale events; process topology/removals first
    resolve dirty links; read current A and B snapshots
    for each dirty active link in stable link-ID order:
        if invalid: set status; do not mutate either endpoint; continue
        classify each changed snapshot:
            unchanged vs last observed (within tolerance) => no edit
            matches pending/expected internal write => acknowledge, not external
            genuinely different => external observation
        if both poses already satisfy the configured relation: record and continue
        choose driver according to direction and valid external event order
        if no external edit, act only for explicit sync, recovery, or verified drift
        solve desired follower pose from current authoritative pose
        if invalid: set diagnostic; continue
        if follower already matches: record and continue
        store expected write BEFORE calling adapter
        apply once; schedule bounded verification; record resulting snapshot/status
```

### 7.3 Mandatory feedback-loop defenses

A boolean `isUpdating` scoped to the setter is insufficient because notifications may be delayed. Use **both** an in-flight synchronous guard (to recognize reentrant callbacks; never use it to discard unclassified legitimate external events) and a durable expected-state mechanism.

- Before writing, register a transaction and target fingerprint including expected transform fields, desired pose, observed crop/dimensions, endpoint identity and generation. On later observation, compare fresh state with target, not just the endpoint ID or a wall-clock suppression window. Match within tolerance; mark as internal/no-op. Do not ignore all edits for N milliseconds.
- Use a bounded short history of committed expectations if needed for multiple in-flight writes. Never treat a historical expectation as internal merely because its coordinates match: require correlation to the pending transaction, event revision/order and latest observed state. If attribution is ambiguous, prefer avoiding a reverse write when the geometric invariant is already satisfied; otherwise treat genuine divergence according to the documented authority policy. OBS supplies no actor ID; perfect attribution under arbitrary simultaneous external writers is not guaranteed.
- Do not infer an external change merely from receiving an `item_transform` event. Compare raw normalized fields and geometric snapshot; dimensions/crop can legitimately change. A setter may emit multiple signals or none until the next update. Coalesce writes and acknowledge delayed echoes without oscillation.
- Defer matrix-based verification until consistent with actual OBS update timing (probe in milestone M1). Distinguish old cached matrix plus new raw fields from an actual external edit. If a newer external transform arrives before verification, invalidate/recompute the expectation instead of overwriting it blindly. In one-way mode, the allowed driver always wins; in bidirectional mode external event sequence selects the latest valid edit.
- No-op checks compare desired vs actual geometry before writing. A normal link should reach quiescence after at most the necessary follower write plus its acknowledgment. Bound retries: one corrective write per transaction (if still valid), then `Update failed` and user-triggered retry or meaningful new edit. Never self-enqueue infinite corrections. For uncooperative external plugins that continuously fight the link, use an explicit rate/conflict guard (e.g. repeated divergent reversals within a short interval suspend the link and report a conflict; tune to distinguish normal dragging). Test with a fake competing writer.
- If the follower's intrinsic source size changes in one-way mode, recompute it using the leader's current pose and the follower's new dimensions. In bidirectional mode, distinguish intrinsic dimension changes from raw user transforms: preserve previous authority for size-only changes by default; if both become ready simultaneously, fall back to configured initial driver. A change to a manually edited camera crop counts as external geometry change. If that conflicts with one-way authority, preserve crop but adjust scene-item scale to fit.

### 7.4 Performance and responsiveness

Target typical preview updates during drag within one or two UI/render frames after notification (not a hard real-time guarantee); settle within 100 ms after final ordinary edit on a reference machine. Choose immediate queued drain or a short coalescing time slice (~0–16 ms, measured) rather than debounce-until-drag-end. A watchdog recovering missed signal may need its full interval. Idle links should do zero transform writes. Support at least 20 independent links without unbounded queues or repeated full-scene enumeration. Add opt-in counters for events, coalesced events, writes, suppressed echoes, retries, and solve duration. Avoid log spam at frame rate.

## 8. Persistence and lifecycle

### 8.1 Collection-specific storage

Register `obs_frontend_add_save_callback`. Store the plugin object at a namespaced key under the plugin save-data container provided by OBS (verify pinned implementation); use `obs_data_t`/arrays for serialization. Do not edit OBS scene collection JSON files directly. No global collection-name-indexed file and no machine paths or camera source settings in link payload.

Example logical representation (store item IDs as decimal strings to avoid JSON double precision loss and validate full int64 range on load):

```json
{
  "schemaVersion": 1,
  "links": [
    {
      "id": "a7a43b23-f1fc-42a0-a407-87a30594b2c9",
      "content": {"sceneUuid": "scene-uuid", "itemId": "42", "sourceUuid": "camera-uuid"},
      "frame": {"sceneUuid": "scene-uuid", "itemId": "43", "sourceUuid": "overlay-uuid"},
      "direction": "bidirectional",
      "geometryMode": "aperture",
      "aperture": {"left": 0.05, "top": 0.08, "right": 0.05, "bottom": 0.08},
      "margins": {"left": 12, "top": 12, "right": 12, "bottom": 12},
      "enabled": true,
      "initialDriver": "content"
    }
  ]
}
```

- Names are optionally stored only as diagnostic labels; not used for resolution. Stable string enum values; never serialize raw enum ordinals or pointers. Link IDs generated via a UUID generator (e.g. Qt `QUuid` at boundary).
- Reject malformed, self-linked, out-of-range or conflicting entries individually; retain recoverable missing endpoint entries in a disabled-suspended state without changing persisted user intent. Warn with row identifiers. Unknown newer schema: do not overwrite unknown content; keep a read-only opaque payload and disable editing until compatible. Add migration tests when incrementing the version.
- Persist on native collection save and request an ordinary frontend save after explicit config changes at a safe time; avoid saves in per-drag callbacks or recursively from save/load callbacks. A paused link remains paused after reload. Define `Pause all` as collection runtime-only (does not change individual persisted enabled flags), label it accordingly.
- Initial reload must not clobber existing saved positions automatically if they already satisfy the link. If mismatch after valid endpoints become ready, one-way uses fixed authority, bidirectional uses `initialDriver` (explicitly documented). Queue reconciliation after load completion, not mid-deserialization. If the user edits a valid item before scheduled initial reconciliation, honor normal direction/authority rules.

### 8.2 Lifecycle state machine

```text
Uninitialized -> Loading -> Ready -> Switching -> Loading -> Ready
                          \                       /
                           +----> ShuttingDown <--+
                                      |
                                     Dead
```

- `obs_module_load`: initialize resources, log version, register frontend callbacks, set up Qt controller/dock as permitted by frontend readiness. Complete observer registration only once frontend and collection are ready; handle initial loading and any supported late initialization.
- Collection save/load callback: serialize or deserialize only. Load config into pending state, no scene writes until resolved against new collection. Determine actual callback/event order with pinned frontend source and probe, rather than assuming `FINISHED_LOADING` fires on every collection switch.
- `OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGING`: stop writes, increment epoch, disconnect old observers, clear runtime state. Preserve outgoing data until its save callback has completed; do not serialize new config into the old collection. Verify ordering. On `SCENE_COLLECTION_CLEANUP`, invalidate old handles and release any remaining old refs.
- `OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED` and initial `FINISHED_LOADING`: rebuild scene indexes, resolve loaded link configs, attach observers, schedule readiness reconciliation. Deduplicate repeated readiness callbacks. `SCENE_LIST_CHANGED` refreshes observers/index; `SCENE_CHANGED`, `PREVIEW_SCENE_CHANGED`, Studio Mode events refresh UI scene selection. Confirm exact enum names on pinned headers.
- `OBS_FRONTEND_EVENT_EXIT`: stop processing, cancel queued work, disconnect signals, clean up frontend-dependent resources while frontend calls remain legal; verify final-save ordering and preserve data until it is no longer required. No frontend API calls after returning from EXIT. `obs_module_unload`: idempotent cleanup of any remaining non-frontend state; do not double-delete Qt dock widgets or unregister already-invalid frontend callbacks.
- Follow `obs_frontend_add_dock_by_id` ownership rules for the selected SDK. Use a lifetime-safe receiver (`QPointer` as applicable) and explicit shutdown state. No dangling callbacks, no Qt calls after application destruction.

## 9. Implementation milestones (execute in order)

### M0 — Bootstrap, build, and packaging baseline

- [ ] Inspect repository, upstream template, license and pinned dependency versions; establish compatibility ADR.
- [ ] Set module identity, version `0.1.0`, C++20, enable Qt/frontend API using actual template options, configure plugin source files and locale.
- [ ] Preserve working presets and CI; inspect `CMakePresets.json` / `buildspec.json`; record actual configure/build/package commands (do not invent preset names).
- [ ] Create standalone core + CTest build, lint/format config consistent with template.
- [ ] Implement minimal load/unload and dock registration with safe ownership; show placeholder UI and log plugin version.
- [ ] Build Windows x64 debug/release or available primary environment; verify OBS load if runtime exists.

**Gate:** core tests execute; native plugin compiles (or exact platform dependency blocker recorded); plugin loads/unloads and dock opens in real OBS before claiming this gate fully passed.

### M1 — Integration spike and geometry characterization (high-risk first)

- [ ] Build a temporary diagnostic mode logging scene item identity, source dimensions, crop, raw transform, box/draw matrices and thread ID at transform notifications; disable by default.
- [ ] Create original test fixtures: 1000x600 transparent PNG with known asymmetric aperture, 1920x1080 synthetic content image, and simple solid-color sources. Do not rely on a physical webcam to run mathematical tests.
- [ ] Verify box unit-square mapping and anchor behavior against actual OBS for 9 alignments, 0/30/90/180 degree rotation, nonuniform scale, positive cropped dimensions, and source size change. Confirm rendered corners are what users see.
- [ ] Verify timing of `item_transform` for preview drag, Edit Transform dialog, setter writes, crop, resize, inactive scenes, and source dimension updates. Check synchronous vs deferred readback; do not assume UI-only signals.
- [ ] Verify callback ownership, collection save/load order, scene item ID/UUID persistence across restart, duplicated scene/item behavior, and exit cleanup.
- [ ] Record observations and exact expected unsupported conditions in ADR and manual test notes. Strip or gate verbose logging.

**Gate:** verified extraction and write mapping for MVP geometry, documented event/readback timing, no unsupported geometry silently treated as valid. If no OBS runtime, complete code probes and mark manual validation pending.

### M2 — Pure geometry and solver

- [ ] Implement types, finite validation, axis math, corner comparison, pose normalization and tolerance handling.
- [ ] Implement A→B/B→A normalized aperture, fixed-margin inverse, capture from placement, explicit validation errors.
- [ ] Add deterministic fixture tests, randomized round-trip tests (seed recorded), edge cases and property-based invariant checks using pure C++.
- [ ] Keep source dimension/anchor conversion tests behind a pure helper where possible; no OBS mocks that assert behavior never observed in OBS.

**Gate:** all geometry unit tests pass; forward/reverse and capture round trips are covered.

### M3 — Observer, adapter, one-way vertical slice

- [ ] Implement RAII references, scene identity and resolution, enumeration/index, snapshot adapter, safe pose writes.
- [ ] Implement collection generation and signal ingress with coalesced UI dispatch; observe only linked scenes plus topology events needed for UI.
- [ ] Implement link manager, validation, one active link per endpoint, initial authority and pause/remove semantics.
- [ ] Implement pending write state and no-op check from the start, not as a later patch.
- [ ] Using a temporary test command or minimal dock controls, create A→B link and drag/resize/rotate a camera-like item. Then support B→A with same solver.
- [ ] Add fake adapter integration tests for duplicate events, reentrant signals, deferred echo, removed endpoints and stale generation.

**Gate:** both one-way modes work; no repeated writes on idle; no crashes on deletion/switching; fake adapter tests pass.

### M4 — Bidirectional and robustness

- [ ] Implement event classification and deterministic latest-external authority, including indistinguishable ties and multi-selection consistency.
- [ ] Implement deferred verification, bounded retries, conflict suspension, size-only authority and readiness recovery.
- [ ] Add event-driven diagnostics and low-rate watchdog, verify no normal-drag polling dependence.
- [ ] Test rapid alternating edits, source-size changes, crop changes, delayed echo out of order, disabled/resume links, simultaneous edits, conflicting third-party writer and external edits during pending write.
- [ ] Run repeated collection switch, scene/item delete, duplicate, rename, and close/open stress sequences.

**Gate:** bidirectional link converges; internal echoes never cause oscillation; unsupported cases do not mutate sources; lifecycle tests pass.

### M5 — Production dock and collection storage

- [ ] Implement table model, link editor, scene/item selectors, normalized/pixel controls, capture, fixed margins, validation and read-only preview.
- [ ] Add user-visible status, retry/rebind, explicit sync, pause/resume, removal and conflict indicators; connect UI exclusively through controller commands.
- [ ] Implement versioned obs_data serializer/deserializer, load staging, save ordering, unknown schema protection; test large IDs and invalid records.
- [ ] Add locale keys, OBS-theme-compatible UI, keyboard operation and accessible labels. Avoid unrelated configuration dialogs.
- [ ] Verify restart persistence, independent scene collections, renames, duplicates, missing endpoints and Studio Mode behavior.

**Gate:** primary workflow from §1.1 is fully possible via UI, without test-only commands or editing config by hand.

### M6 — QA, documentation and release-ready artifacts

- [ ] Execute full automated and manual test matrix. Capture build/test evidence in implementation status; note unsupported/unverified versions.
- [ ] Measure update latency and idle writes, stress with at least 20 independent links in test scenes and sustained dragging. Address leaks, races and update loops; run sanitizers on pure core and available integration environments.
- [ ] Add README with overview, install/uninstall, examples, screenshots captured from actual plugin (not mock screenshots), compatibility, directions, normalized aperture vs fixed margins, crop/rotation and known limitations.
- [ ] Document Windows installation using template-produced layout/package; use a separate test scene collection and back it up before native tests. Build other OS packages only after validated.
- [ ] Verify version, notices, clean install/upgrade/uninstall, no private OBS APIs, no unexpected dependencies, CI artifact names, changelog, release checklist. Do not publish without user request.

**Gate:** all MVP acceptance criteria met or explicitly tracked as blockers; no unsupported feature represented as working.

## 10. Test plan and acceptance matrix

### 10.1 Pure unit tests

| ID | Scenario | Expected result |
|---|---|---|
| G01 | A=500x300 at (100,200), insets .1 each | B=625x375 at (37.5,162.5) |
| G02 | B=(20,40), size 1000x600; l=.1,t=.2,r=.05,b=.1 | A=(120,160), size 850x420 |
| G03 | G02 with 90° clockwise rotation, ex=(0,1), ey=(-1,0) | A=(-100,140), size 850x420; reverse recovers B |
| G04 | Zero insets | Exact same pose |
| G05 | Fixed L=10,T=20,R=30,B=40, A=(100,100) size 500x300 | B=(90,80) size 540x360 |
| G06 | Frame smaller than total fixed margins | Reverse solve fails; no write |
| G07 | Capture known aperture with arbitrary valid rotation | Return original normalized insets |
| G08 | Capture content partly outside frame or different orientation | Reject, preserve existing settings |
| G09 | NaN, infinity, negative values, zero dimensions, sums >=1, tiny aperture, overflows | Validation fails safely |
| G10 | 1000+ seeded random valid poses/asymmetric insets | Forward then reverse recovers pose within relative tolerance; all aperture corners match |
| G11 | Different source sizes/crop e.g. 1920x1080 with left/right 160, desired 800x540 | Effective 1600x1080; scale .5,.5 |
| G12 | All 9 alignments, 30/90/180° rotations | Desired corner recovered from anchor math; real OBS probe separately confirms |
| G13 | Axes reflected/sheared or inconsistent fourth corner | Unsupported error; no pose write |
| G14 | Angle 359.999° vs 0°; near-equal corners | Equivalent within configured tolerances |

### 10.2 Fake adapter / policy tests

Use a fake adapter that records writes and can emit synchronous/asynchronous/duplicate/no notifications, delay matrix updates, remove endpoints, and advance a deterministic fake clock. Inject event sequence and generation explicitly; avoid sleeps in automated tests.

| ID | Scenario | Expected result |
|---|---|---|
| P01 | Edit A in A→B | Exactly one meaningful B write; zero A writes |
| P02 | Edit B in B→A | Exactly one meaningful A write; zero B writes |
| P03 | Edit follower in one-way mode | Correct follower only; driver stays unchanged |
| P04 | Alternating A/B edits in bidirectional mode | Correct authorities, all events settle |
| P05 | Self-generated notification arrives synchronously and again later | No reverse write, no recursion/deadlock |
| P06 | New external edit on same endpoint before delayed echo | Real edit is not swallowed by generic suppression |
| P07 | Both endpoints edited together | If invariant holds, zero writes; otherwise deterministic driver |
| P08 | Follower source dimensions change with same raw transform | Recompute scale from authority; remain aligned |
| P09 | Intrinsic size becomes 0 then valid | No invalid writes; recover once ready |
| P10 | Disabled link receives events | Zero writes until explicit resume |
| P11 | Missing endpoint, deletion during pending event, reused ID | No stale writes or automatic name rebind |
| P12 | Collection epoch increments before queued drain | Old batch and write expectations are ignored |
| P13 | Self-link, duplicate, overlapping enabled link | Reject before writes |
| P14 | Persistent readback mismatch / competing writer | Bounded retries, suspend and diagnose |
| P15 | Invisible source, no optional visibility sync | Geometry follows when possible without toggling visibility |
| P16 | 1,000 drag signals coalesced | Bounded queue; correct final pose; no idle writes |
| P17 | Existing valid relation on startup | Zero initialization writes |
| P18 | Setter emits no signal / stale matrix | Bounded verification and watchdog recovery |

### 10.3 Storage tests

- Round-trip all directions, geometry modes, enabled flags, IDs above 2^53, asymmetric insets, and initial driver.
- Parse absent/empty data as no links; reject nonnumeric IDs, overflow, malformed UUIDs where UUID format is verified, nonfinite numeric values, invalid enum values, type mismatches and impossible insets.
- Malformed record alongside valid record preserves the valid record. Unknown future schema remains opaque/read-only and survives save without destructive rewrite.
- Missing endpoints persist; collection A and B do not share link configs. A rename changes labels, not stored keys. Import/duplicate collection behavior is verified before promising reattachment.

### 10.4 Real OBS manual acceptance checklist

Run in a disposable scene collection using generated fixtures. Record OBS version, OS, display/canvas resolution, exact repro steps and observed pass/fail. Use native preview and Edit Transform; test at least two source resolutions and canvas configurations. Verify **visible output**, not just dock status.

- [ ] Windows native build installs, module appears in log, dock opens/closes/reopens and remembers standard OBS docking behavior.
- [ ] Webcam/camera-like image placed beneath alpha frame: resize A larger/smaller, drag, rotate; opening stays aligned within 1 canvas pixel after settle.
- [ ] Switch to B→A and repeat from B; bidirectional alternates A and B edits. Direction change does not exchange roles.
- [ ] Asymmetric aperture, normalized and pixel entry, capture current placement, fixed margin outer rectangle mode all produce correct geometry.
- [ ] Nonuniform resize (OBS modifier or numeric transform), manual crop via native controls, 9 alignments, rotation 30°/90°/180°, source size changes all preserve invariant for supported items.
- [ ] OBS bounds and negative scales, frame crop, group/nested scene items correctly report unsupported without altering transforms; reset to supported configuration recovers.
- [ ] OBS lock, selection, multiple selection (both endpoints), native undo/redo, hide/show, z-order changes; no oscillation or surprise ungrouping/unlocking/visibility change. Document actual native undo limitations.
- [ ] Same source used in another placement/scene does not move unless independently linked. Rename, duplicate, remove, rebind and scene deletion behave predictably.
- [ ] Inactive linked scene receives supported updates; Studio Mode operates on preview selection without changing program scene.
- [ ] Save, restart, switch collections repeatedly; links remain isolated; startup does not jump when already consistent. Close OBS during pending updates; no crash or callbacks after teardown.
- [ ] Short recording/streaming smoke test with live webcam and preview edits; no unexpected source setting, filter or output changes. Clearly note if brief asynchronous lag is visible under load.
- [ ] At least 20 independent links; repeated drag/resize for 60 seconds; idle writes remain zero; no unbounded queue, excessive CPU or recurring warning. Benchmark and record actual latency, event counts and writes.
- [ ] Uninstall plugin leaves scene items as last placed; no dependency on custom source types to render existing scene.

### 10.5 MVP definition of done

- All three modes and two geometry modes functional using existing scene items in the dock.
- Exact normalized rectangular aperture alignment in supported transforms, including content crop and rotation; final corner error <= 1 scene pixel in native tests (pure solver much tighter).
- Normal interactions settle automatically without manual sync; no transform feedback loop; deterministic conflict handling, zero repeated idle writes.
- Persistent links resolve by stable scene/item identity, survive restart, and are collection-local.
- Explicit diagnostics for unsupported transforms/missing items, no unexpected mutations, no crashes in lifecycle tests.
- Native build and real runtime smoke test on claimed platform/OBS versions; standalone tests pass; deterministic documented build and installation; clear licensing notices.

## 11. Logging, maintenance, and CI

Use OBS logging facilities with `[obs-source-link]` prefix and appropriate severity. Log module/version, lifecycle transitions, config errors and once-per-status-change failures. Debug stats and detailed geometry are opt-in. Do not log webcam contents, credentials, paths containing private data, or unrelated scene settings. No telemetry.

CI: maintain upstream workflow and dependency pins; add pure core configure/build/unit tests on Windows/Linux/macOS as feasible and native module builds where SDK supports them. Run formatting and static analysis consistently. Use warnings for new code; do not force third-party warnings to error. Build Debug and release-like configurations. Upload packages from CI without auto-publishing. Document exact test commands after verifying presets; sample standalone target shape:

```sh
cmake -S . -B build-core -DSOURCE_LINK_BUILD_PLUGIN=OFF -DBUILD_TESTING=ON
cmake --build build-core --config Debug
ctest --test-dir build-core -C Debug --output-on-failure
```

These commands are **proposed interfaces** to implement, not existing verified project commands. If using a separate core CMake entry point, update this specification's README instructions accordingly.

## 12. Post-MVP design (do not block v0.1)

### Implemented post-0.1.0 increments

- **Add from selection** — Dock action that reads two selected visual scene items in the active scene, infers Content/Frame order (preferring enclosing geometry when aligned, otherwise OBS z-order), and pre-populates the link editor with captured aperture insets when valid.
- **Optional visibility sync** (§12.5) — Per-link `Sync visibility` toggle persisted as an optional `syncVisibility` boolean in schema v1, using `item_visible` signals with independent expected-state echo suppression in `src/core` (`reconcileVisibility`).
- **Transparent PNG aperture detection** (§12 v0.3) — Opt-in `Detect opening` action in the link editor for image-backed frames; runs a pure-core edge flood-fill and largest interior transparent hole solver (`detectTransparentAperture`) to populate normalized aperture insets.
- **9-slice border thickness scaling** (§12 v0.3) — Per-link `Border thickness` (`borderScale`, 10%–400%) in Aperture mode backed by pure-core `effectiveAperture` math and a managed private OBS video filter (`obs-source-link-border`, `data/effects/nine-slice.effect`) that scales border thickness on static PNG or animated video frames without distorting corners or altering content size.
- **Dock header readability, AGPLv3 licensing, and manual-only CI** — Improved column header padding/alignment, relicensed original project code under GNU AGPLv3 (`AGPL-3.0-or-later`) while keeping upstream `obs-plugintemplate` notices, and disabled automatic GitHub Releases in `push.yaml`.

### v0.2 — Advanced linking (remaining)

1. **Bounds and aspect policies.** Adapter must distinguish editor box, rendered content, letterboxing and crop-to-bounds. Support bounded stretch first, then fit/cover with explicit semantics: Stretch fills the aperture exactly (possibly distortion); Fit preserves aspect ratio inside aperture and may leave empty area; Cover preserves aspect ratio while cropping overflow. Investigate mapping to OBS bounds modes and preserve preexisting settings unless user opts into a policy that changes them. Fit loses one degree of freedom; reverse bidirectional solving is not uniquely determined. Restrict ambiguous directions or use a stored reference aperture/aspect and explicit inverse policy, with tests. Do not claim exact bidirectional inverses for lossy constraints.
2. **Relative transforms.** Capture initial offsets, size ratios and rotation delta. Provide independent masks (position, size, rotation, visibility). Define offsets in scene axes or driver-local axes explicitly. Use a separate `Relative` geometry mode so aperture invariants are not inadvertently broken. Source transform compositions can produce shear when nonuniform scale and differing rotation combine; detect and reject or use a stated representable approximation, never silently decompose shear into wrong values.
3. **Directed dependency graph.** Permit A→B, A→C, B→D. Enforce at most one incoming authority per target/property, reject cycles by DFS/topological validation. Initially keep bidirectional pairs isolated from directed chains. Later collapse pair to a single propagation component, rejecting ambiguous multi-authority graphs. Process each transaction in topological order, propagate downstream only once; it must not stop just because an intermediate change is internally generated. Distinguish expected echo from legitimate downstream propagation.
4. **Groups.** Support endpoints with same immediate group parent first; then consider cross-parent transforms composed into a common scene coordinate space. Include group auto-resize/origin changes and parent transforms; prevent feedback through automatic group resizing. Reject nested scene cross-instance ambiguity (modifying a child scene changes every instance) unless the user opts in with a clear explanation. Test nonuniform scale + rotation/shear decomposition explicitly.
5. **Visibility and locks.** Add optional visibility propagation with independent expected-state handling. Never change media playback semantics silently. Follower lock feature records prior lock state and restores only plugin-owned changes, respecting user edits. Bidirectional mode should not lock both endpoints.
6. **Undo/redo.** Investigate `obs_frontend_add_undo_redo_action` on target SDK for plugin configuration operations and coordinated native transform undo. Avoid adding an undo record per signal/frame or conflicting with OBS's native drag history. Preserve operation IDs, validate collection epoch at playback, prevent propagation feedback and document remaining limitations.

### v0.3 — Dynamic layouts and rendering

- Native generated frame source or filter only where rendering is required: solid/styled frame, rounded corners, shadows; keep linking engine independent. 9-slice splits original frame artwork into four corners, four edges and center; corners retain specified scene-pixel size, edges stretch along one axis, center stays transparent if intended. Validate minimum dimensions (sum of nonstretchable slices) and prevent overlap. Integrate render-space transform and texture lifetime via verified OBS graphics APIs on correct thread.
- Optional aperture editor visual overlay, automatic aperture detection from rectangular transparency (with manual correction), anchor-based links, presets, import/export, responsive layouts and selective activation. Do not infer transparent hole from camera alpha or external source content without user opt-in.

## 13. Risk register

| Risk | Mitigation / decision gate |
|---|---|
| Matrix semantics differ from expected box mapping | M1 source/real OBS probe, explicit bounds exclusions |
| `item_transform` may be synchronous/deferred/render-thread | Ingress + UI drain, expected-state verification, no locks across setters |
| Infinite A↔B feedback | Single relationship, pending transaction fingerprints, no-op tolerance, bounded retries |
| User edit races with pending internal write | Fresh snapshots, sequence and generation, deterministic policy, conflict guard |
| Source IDs change on collection import/duplication | Validate stored identity; no silent fallback; explicit rebind |
| Fixed pixel margin incompatible with PNG aperture | Distinct modes and user-facing limitation; generated/9-slice future |
| Native OBS undo and multi-selection do not expose intent | Convergence policy, document MVP limitation, genuine undo integration later |
| Qt ownership or frontend teardown race | Verify lifecycle/ownership, epoch, disconnect, safe callback context |
| Inactive source dimensions not yet known | Deferred readiness; event+watchdog; no forced activation |
| SDK ABI / platform mismatch | Pinned template, compile against target, runtime smoke-test matrix before claims |

## 14. Upstream reference material

The following public references were used to choose the integration approach. They document available APIs, not a guarantee that the proposed plugin has already been tested. For implementation, use corresponding files from the pinned SDK tag/commit and write down exact revisions in the ADR.

- OBS plugin template and its build configuration: https://github.com/obsproject/obs-plugintemplate ; https://github.com/obsproject/obs-plugintemplate/blob/master/buildspec.json ; https://github.com/obsproject/obs-plugintemplate/blob/master/CMakeLists.txt
- Template build instructions: https://github.com/obsproject/obs-plugintemplate/wiki
- Scene API (signals, scene item geometry, lookup, deferred updates): https://docs.obsproject.com/reference-scenes
- Source API (source UUID, intrinsic size, source reference semantics): https://docs.obsproject.com/reference-sources
- Core API (source lookup): https://docs.obsproject.com/reference-core
- Frontend API (dock, callbacks, save/load, lifecycle): https://docs.obsproject.com/reference-frontend-api
- OBS scene implementation (inspect pinned version for actual matrix/event timing and lock order): https://github.com/obsproject/obs-studio/blob/master/libobs/obs-scene.c
- OBS public header: https://github.com/obsproject/obs-studio/blob/master/libobs/obs.h
- Frontend public header and implementation: https://github.com/obsproject/obs-studio/blob/master/frontend/api/obs-frontend-api.h ; https://github.com/obsproject/obs-studio/blob/master/frontend/OBSStudioAPI.cpp

## 15. Suggested initial Codex task

Use this prompt after placing this file at the repository root:

> Read `IMPLEMENTATION_PLAN.md` completely and inspect the existing repository and any `AGENTS.md` instructions. Implement OBS Source Link according to the plan. Start with M0 and M1, then proceed milestone by milestone, prioritizing the native camera/frame aperture link and its two-way synchronization. Preserve existing work, upstream dependencies and licensing. Use actual public OBS SDK APIs, implement pure core tests, and validate each milestone with real build/test commands. Maintain `docs/IMPLEMENTATION_STATUS.md` and the compatibility ADR with observed results and blockers. Do not claim runtime success without launching OBS; provide precise manual verification steps where unavailable. Continue through the MVP unless blocked by missing dependencies or a decision requiring owner approval; do not implement only placeholder functions, do not start post-MVP features before the MVP gates, and do not publish or push changes. Finish with a concise report of implemented functionality, files changed, commands/results, known limitations, and remaining acceptance checklist items.

---

**End of specification.**
