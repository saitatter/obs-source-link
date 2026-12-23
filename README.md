# OBS Source Link

OBS Source Link is a native OBS Studio dock plugin that keeps two visual scene items aligned. Place a webcam, gameplay capture, or any visual source inside the opening of a PNG or animated frame, then move, resize or rotate one of them and the other follows. Both items remain ordinary OBS sources and keep their last saved transforms even if the plugin is uninstalled.

![Camera inside a frame, docked to the bottom-right of an OBS canvas](docs/screenshots/overview.png)

- [Quick start](#quick-start)
- [Features by example](#features-by-example)
- [Install](#install)
- [Manage links](#manage-links)
- [Parameter reference](#parameter-reference)
- [Supported geometry and notes](#supported-geometry-and-notes)
- [Build and test](#build-and-test)

## Quick start

1. [Install](#install) the plugin and open **Docks -> Source Links**.
2. Add the camera and the frame directly to the same scene, with the frame above the camera in the Sources list. Items inside groups or nested scenes cannot be linked.
3. Select both in the Sources list (Ctrl+Click) and click **Add from selection**.
4. Click **Detect opening**, then **Apply**.

![Before and after linking a camera to a frame](docs/screenshots/link.png)

From now on, edit the camera as usual. The frame follows it.

## Features by example

The canvas images below are rendered by OBS Studio itself with generated artwork. See [native verification](docs/MANUAL_TESTS.md#readme-images) to recreate them.

### Follow movement, size and rotation

**Direction** decides which item leads. `Content drives frame` moves the frame with the camera, `Frame drives content` does the opposite, and `Bidirectional` follows whichever item you edited last.

![A camera and frame that follow each other when moved, resized or rotated](docs/screenshots/follow.png)

### Set the opening

<img src="docs/screenshots/editor.png" alt="Link editor" width="459">

In **Aperture** mode, four insets describe the opening inside the frame. Fill them with any of these:

- **Detect opening** finds the largest enclosed transparent area of an image frame.
- **Capture current placement** uses the camera position you set by hand in the OBS preview. Both items need the same rotation. This keeps the placement exactly as it is and sets **Edge overlap** to `0`.
- **Manual entry** accepts fractions of the frame (`0..1`) or source pixels, chosen in **Aperture units**. For a 1000 x 600 frame with an opening from `(100, 120)` to `(950, 540)`, enter **100 left, 120 top, 50 right, 60 bottom** in source pixels, or **0.10, 0.20, 0.05, 0.10** normalized.

The bottom of the editor shows where the other item will land before you apply.

### Aperture or fixed outer margins

Use **Aperture** for frame artwork: the border grows and shrinks with the camera. Use **Fixed outer margins** for a plain backplate that should extend the same number of canvas pixels at every size. Put the backplate below the camera in the Sources list.

![Aperture scales the border while fixed margins stay constant](docs/screenshots/geometry.png)

### Border thickness

Make the border thinner or thicker (`10%`-`400%`) without changing the camera or distorting the corners.

![The same frame at 50, 100 and 200 percent border thickness](docs/screenshots/border-thickness.png)

### Corner radius

Keep the corners of the artwork (`Original`), make them straight (`0`), or choose a radius in canvas pixels. The lines of the border follow the new corner. The radius is limited so that the camera never sticks out.

![Original, straight and rounded frame corners](docs/screenshots/corner-radius.png)

### Fill corners at canvas edges

A rounded frame leaves a small gap in the corner of the canvas. This option straightens only the corners that touch a canvas edge. The frame keeps its position and thickness.

![A docked frame with and without filled corners](docs/screenshots/fill-corners.png)

### Edge overlap

Soft frame edges can let a thin line of background through. By default the camera extends `1.5` canvas pixels under the border to cover it. Raise the value if a line is still visible, for example with an enlarged frame, or use `0` for an exact fit.

![Enlarged opening corner with and without edge overlap](docs/screenshots/edge-overlap.png)

### Quick placement

<img src="docs/screenshots/dock.png" alt="Source Links dock with Quick placement" width="474">

Click a point on the mini-canvas to dock the pair to a corner, a side or the center, or drag it anywhere in between (hold Shift to disable snapping). **Margin** keeps a distance from the canvas edges.

![A pair docked to the top-left and bottom-right of the canvas](docs/screenshots/quick-placement.png)

Resize with **W** and **H**, or scroll over the mini-canvas. With **Lock ratio** off, width and height change independently: the camera is cropped around its center instead of stretched, and the border corners keep their shape.

![A pair resized with and without a locked ratio](docs/screenshots/resize.png)

### Sync visibility

With **Sync visibility** checked, the OBS eye icon on one item hides or shows the other as well.

![Hiding the camera also hides the frame](docs/screenshots/sync-visibility.png)

## Install

Download the package for your platform from [Releases](https://github.com/saitatter/obs-source-link/releases):

### Windows x64 (Installer — recommended)

1. Close OBS Studio.
2. Run `obs-source-link-0.2.0-windows-x64-Installer.exe`. It installs automatically to `%ProgramData%\obs-studio\plugins\obs-source-link` and registers a standard Windows uninstaller.
3. Start OBS and open **Docks -> Source Links**.

### Windows x64 (Portable ZIP)

1. Close OBS Studio.
2. Download `obs-source-link-0.2.0-windows-x64.zip`.
3. For standard OBS, extract the `obs-source-link` directory into `%ProgramData%\obs-studio\plugins` so the layout contains:
   - `%ProgramData%\obs-studio\plugins\obs-source-link\bin\64bit\obs-source-link.dll`
   - `%ProgramData%\obs-studio\plugins\obs-source-link\data\locale\en-US.ini`
   - `%ProgramData%\obs-studio\plugins\obs-source-link\data\effects\nine-slice.effect`
4. For portable OBS, copy `obs-source-link.dll` into `obs-plugins\64bit` at the portable OBS root and copy the package's `data` directory into `data\obs-plugins\obs-source-link`.
5. Start OBS and open **Docks -> Source Links**.

### macOS and Ubuntu Linux

- **macOS (Universal):** Run `obs-source-link-0.2.0-macos-universal.pkg` (built in CI; not yet runtime-tested on physical macOS hardware).
- **Ubuntu 24.04 x86_64:** Install `obs-source-link-0.2.0-x86_64-linux-gnu.deb` with `sudo apt install ./obs-source-link-0.2.0-x86_64-linux-gnu.deb` (built in CI; not yet runtime-tested on physical Linux hardware).

To upgrade, close OBS and run the new installer or replace the plugin files. To uninstall, use Windows Settings -> Installed Apps (for the installer) or close OBS and delete the plugin directory; OBS will keep rendering your sources at their last saved positions.

Windows x64 builds were exercised in OBS Studio 31.1.1, 32.1.2, 33.0.1 and 33.0.3. See [implementation status](docs/IMPLEMENTATION_STATUS.md) for executed checks and remaining coverage.

## Manage links

- **On** pauses or resumes a single link and is saved, so you can adjust either item on its own.
- **Pause all** pauses every link until the scene collection is reopened.
- **Edit / Rebind** changes any parameter, or rebinds an endpoint whose source was removed.
- **Duplicate** opens a new link with the settings of the selected one.
- **Sync now** aligns the selected link again, for example after a conflict.
- **Scene** follows the scene you are editing (the preview scene in Studio Mode), or shows the links of another scene without switching. Links in inactive scenes keep running.

## Parameter reference

### Dock controls

| Control | Description |
| --- | --- |
| **Scene** | Selects which scene's links are displayed. Defaults to following the edited scene (preview in Studio Mode). |
| **On** | Persistently enables or pauses an individual link. |
| **Content / Frame** | Displays the bound scene items for Content (A) and Frame (B). |
| **Mode** | Shows the sync direction (`A -> B`, `B -> A`, or `A <-> B`). |
| **Status** | Shows live state (`Active`, `Paused`, `Waiting for source dimensions`, `Missing endpoint`, `Unsupported transform`, `Conflict`, `Update failed`, or `Collection loading`). |
| **Add / Add from selection** | Opens the link editor empty or pre-populated from two selected visual items in the current scene. |
| **Edit / Rebind** | Edits the selected link or rebinds a removed endpoint without losing geometry settings. |
| **Duplicate** | Creates a new link draft copied from the selected link. |
| **Remove** | Deletes the link without moving either source in OBS. |
| **Sync now** | Forces an immediate alignment pass on the selected link. |
| **Pause all** | Pauses all links for the current session without modifying saved per-link enabled states. |
| **Quick placement** | Collapsible 2D mini-canvas for moving the selected linked pair to the 8 cardinal points, center, or any position in between, resizing uniformly or non-uniformly (**W**/**H %** + **Lock ratio** + mouse wheel with smart camera crop and crisp 9-slice corners), and setting an optional canvas-edge **Margin** in pixels. |

### Link editor parameters

| Parameter | Description |
| --- | --- |
| **Content (A)** | The inner visual scene item (for example, a webcam or capture source). |
| **Frame (B)** | The outer overlay or border scene item (for example, a PNG image, WebM/MOV animation, or color source). |
| **Direction** | `Content drives frame` (`A -> B`) moves/scales Frame to follow Content; `Frame drives content` (`B -> A`) reverses that; `Bidirectional` (`A <-> B`) follows whichever item was edited most recently. |
| **Geometry** | `Aperture` stores proportional insets of the frame (recommended for PNG/video overlays); `Fixed outer margins` keeps exact canvas-pixel padding around Content (best for solid backplates). |
| **Aperture units** | Input display units for Aperture mode: `Normalized` (`0..1` fractions of frame size) or `Source pixels` (pixels of the uncropped frame source). |
| **Left / Top / Right / Bottom inset** | Distance from each outer edge of Frame (B) to the inner opening (in Aperture mode) or canvas pixels outside Content (A) (in Fixed outer margins mode). |
| **Border thickness** | Aperture mode only (`10%`-`400%`, default `100%`). Scales the frame's border thickness via a managed 9-slice GPU filter while keeping Content (A) the exact same size and corners undistorted. |
| **Edge overlap** | Aperture mode only (`0`-`50` canvas px, default `1.5`). Distance the content extends under each border side. Sides with a `0` inset stay flush. |
| **Corner radius** | Aperture mode only (`Original`, or `0`-`500` canvas px). Redraws the outer corners from the straight sides next to them, limited so that Content stays covered. Corner artwork is replaced. |
| **Fill corners at canvas edges** | Aperture mode only. Straightens the corners that touch a canvas edge, in every scene that shows the frame. Has no effect while the frame item uses an OBS scale filter. |
| **Capture current placement** | Computes Aperture insets from the current canvas positions of Content (A) and Frame (B). Requires matching rotations and Content lying inside Frame. Resets Border thickness to `100%` and Edge overlap to `0`. |
| **Detect opening** | Image-backed frames only. Scans the frame image's alpha channel to find the largest enclosed transparent opening and fills exact Aperture insets. Resets Border thickness to `100%` and Edge overlap to `1.5`. |
| **Reset insets** | Resets all four insets to `0` (and Border thickness to `100%` and Edge overlap to `1.5` in Aperture mode). |
| **Initial driver** | Used in `Bidirectional` mode to choose which item acts as the authority for the first alignment or on resume/sync. |
| **Sync visibility** | When checked, toggling the OBS eye icon on the driver hides or shows the follower automatically. |

## Supported geometry and notes

- Synchronizes movement, independent X/Y scale, rotation, and optional visibility. Content (A) may be cropped with OBS crop controls.
- Requires positive scales, **No bounds** on both items, and an uncropped Frame (B). Both items must be distinct direct visual items in the same top-level scene, and each item can belong to at most one enabled link.
- A follower locked with the native OBS lock can still follow programmatic updates.
- Aperture mode stretches Content (A) to fill the opening. Scenes that share one frame source also share its border settings. If their links use different **Border thickness** or corner settings, the edited scene takes precedence, so use the same values on every link of that frame. **Fill corners at canvas edges** still adapts to the position in each scene.
- OBS native undo may restore one item at a time; the link reconciles automatically after undo. Pause a link to edit either item independently. A missing source stays unresolved until rebound.

## Build and test

Windows x64 requires Visual Studio 2022 with C++ desktop tools, Windows SDK 10.0.22621 and CMake 3.28 or newer. The template downloads and verifies its pinned OBS and Qt dependencies.

```powershell
cmake --preset windows-x64
cmake --build --preset windows-x64
ctest --test-dir build_x64 -C RelWithDebInfo --output-on-failure
cmake --install build_x64 --config RelWithDebInfo --prefix release/RelWithDebInfo
cmake -E chdir release/RelWithDebInfo cmake -E tar cf ../obs-source-link-0.2.0-windows-x64.zip --format=zip obs-source-link
```

The geometry and synchronization tests also build independently without OBS or Qt:

```powershell
cmake -S . -B build-core -DSOURCE_LINK_BUILD_PLUGIN=OFF -DBUILD_TESTING=ON
cmake --build build-core --config Debug
ctest --test-dir build-core -C Debug --output-on-failure
```

See [native verification](docs/MANUAL_TESTS.md) for the disposable OBS probe and fixture instructions. OBS Source Link is licensed under GNU AGPLv3 ([LICENSE](LICENSE)), retaining the upstream [OBS plugin template](https://github.com/obsproject/obs-plugintemplate) GPL-2.0-or-later build infrastructure notices.
