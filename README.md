# OBS Source Link

OBS Source Link is a native OBS Studio dock plugin that keeps two visual scene items aligned. Place a webcam, gameplay capture, or any visual source inside the rectangular opening of a static PNG or animated video frame. Both items remain ordinary OBS sources and keep their last saved transforms even if the plugin is uninstalled.

![Source Links dock running on OBS Studio 31.1.1](docs/screenshots/dock.png)

## Visual examples

<table>
  <tr>
    <td width="50%">
      <img src="docs/screenshots/example-aperture-insets.png" alt="Aperture insets example" width="100%">
      <br><sub><strong>Aperture insets</strong>: define the opening inside a frame in normalized units or source pixels, or auto-fill with Detect opening / Capture current placement.</sub>
    </td>
    <td width="50%">
      <img src="docs/screenshots/example-border-thickness.png" alt="Border thickness 9-slice scaling" width="100%">
      <br><sub><strong>Border thickness (9-slice)</strong>: scale PNG or animated border thickness (10%-400%) while keeping Content (A) unchanged and corners crisp.</sub>
    </td>
  </tr>
  <tr>
    <td width="50%">
      <img src="docs/screenshots/example-directions.png" alt="Direction modes and visibility sync" width="100%">
      <br><sub><strong>Direction modes and Sync visibility</strong>: choose Content -> Frame, Frame -> Content, or Bidirectional, plus optional show/hide synchronization.</sub>
    </td>
    <td width="50%">
      <img src="docs/screenshots/example-aperture-vs-margins.png" alt="Aperture vs fixed outer margins" width="100%">
      <br><sub><strong>Aperture vs Fixed outer margins</strong>: proportional opening scaling for artwork frames versus exact canvas-pixel padding for solid backplates.</sub>
    </td>
  </tr>
</table>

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

Windows x64 builds were exercised in OBS Studio 31.1.1, 32.1.2 and 33.0.1. See [implementation status](docs/IMPLEMENTATION_STATUS.md) for executed checks and remaining coverage.

## Complete workflow

### 1. Prepare sources in OBS

Add both visual items directly to a top-level OBS scene (not inside a group or nested scene). Place the overlay/frame source above the content source in the OBS Sources list so the border draws on top of the camera.

### 2. Create a link

You have two ways to open the link editor in **Docks -> Source Links**:

- **Add from selection (fastest):** Select both visual sources in the OBS Sources list (Ctrl+Click) and click **Add from selection**. The plugin infers Content (A) and Frame (B) automatically (using enclosing geometry when already positioned, otherwise OBS z-order) and pre-populates the aperture insets if the content already sits inside the frame.
- **Add:** Click **Add** and choose **Content (A)** and **Frame (B)** from the dropdowns manually.

### 3. Configure the opening

Choose **Aperture** (recommended for PNG and animated overlays) and fill the four insets using any of these methods:

- **Detect opening:** For image-backed frames (PNG with a transparent center), click **Detect opening** to automatically find the largest enclosed transparent opening and fill exact insets.
- **Capture current placement:** Position and resize the content inside the frame by hand in the OBS preview (with matching rotations), then click **Capture current placement**. This keeps the placement exactly as it is and sets **Edge overlap** to `0`.
- **Manual entry:** Switch **Aperture units** between **Normalized** (`0..1`) and **Source pixels**, then type the four insets. For a 1000 x 600 frame with an opening from `(100, 120)` to `(950, 540)`, enter **100 left, 120 top, 50 right, 60 bottom** in source pixels (or **0.10, 0.20, 0.05, 0.10** normalized).

### 4. Adjust border thickness, direction, and visibility

- Use **Border thickness** (`10%`-`400%`) to make a PNG or animated border thinner or thicker without changing the camera's size. When set to anything other than `100%`, OBS Source Link attaches a managed 9-slice GPU filter (`Source Link Border`) to the frame source and scales the outer frame to match.
- **Edge overlap** (default `1.5` canvas px) extends the content slightly under the border so soft or rescaled opening edges do not show the background. Raise it if a thin line is still visible, for example with an enlarged frame, or use `0` for an exact fit.
- **Corner radius** redraws the outer corners of the border: `Original` keeps the artwork, `0` makes them straight, larger values round them. **Fill corners at canvas edges** straightens only the corners that touch a canvas edge, so a rounded frame docked to a corner leaves no gap. Neither moves the frame or changes its thickness.
- Pick a **Direction** (`Content drives frame`, `Frame drives content`, or `Bidirectional`).
- Optionally check **Sync visibility** so toggling the OBS eye icon hides or shows the paired item automatically.
- Review the live predicted position, size, and angle in the preview area, then click **Apply**.

![Rotated frame and content captured from the OBS renderer](docs/screenshots/rotated-aperture.png)

### 5. Manage existing links

- **Enable/Pause checkbox (On column):** Persistently pauses or resumes a single link so you can adjust either item independently.
- **Pause all / Resume all:** Temporarily pauses all links until the scene collection is reopened.
- **Quick placement:** Expand the collapsible 2D mini-canvas in the dock to position the selected linked pair by clicking any of the 8 cardinal points or center, or clicking and dragging anywhere between them (hold Shift to disable snapping). Use the **W** and **H** sliders (or scroll the mouse wheel over the mini-canvas) to resize in place while keeping the current anchor and **Margin** (in canvas pixels). Keep **Lock ratio** checked for uniform scaling, or uncheck it to resize width and height independently with centered smart crop on Content (A) and crisp 9-slice border corners on Frame (B).
- **Edit / Rebind:** Modify any parameter or rebind a missing endpoint after a source is removed.
- **Duplicate:** Open a new link dialog pre-filled with the selected link's settings.
- **Sync now:** Immediately re-aligns the selected link (useful after a conflict suspension or manual override).
- **Scene selector:** Follows the edited scene by default (preview scene in Studio Mode, current scene otherwise), or lets you inspect and edit links in another scene without switching scenes. Links in inactive scenes continue running in the background.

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
- Aperture mode stretches Content (A) to fill the opening. If a shared frame source is used in multiple scenes with different **Border thickness** values, the active/edited scene takes precedence for the managed 9-slice filter.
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
