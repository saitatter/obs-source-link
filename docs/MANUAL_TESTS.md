# Native OBS verification

Use a fresh portable copy and a disposable scene collection. The checked-in PNG files under `tests/fixtures` are original generated assets. Run `python tests/fixtures/generate.py` to regenerate them.

## Automated tests inside OBS

Build the optional probe with the pinned SDK.

```powershell
cmake --preset windows-x64 -DSOURCE_LINK_BUILD_OBS_PROBE=ON
cmake --build --preset windows-x64
```

With portable OBS closed, copy `build_x64/RelWithDebInfo/obs-source-link.dll` and `build_x64/tests/probe/RelWithDebInfo/obs-source-link-probe.dll` to its `obs-plugins/64bit`. Copy this repository's `data` directory to the portable installation's `data/obs-plugins/obs-source-link`. Set these variables in the terminal that launches OBS.

```powershell
$env:OBS_SOURCE_LINK_PROBE = 'full'
$env:OBS_SOURCE_LINK_PROBE_RESULTS = 'C:\path\to\test-output\obs-results.txt'
$env:OBS_SOURCE_LINK_FIXTURES = (Resolve-Path tests/fixtures).Path
$env:OBS_SOURCE_LINK_DIAGNOSTICS = '1'
```

Launch portable OBS from its `bin/64bit` directory with `obs64.exe --portable --multi --disable-shutdown-check --disable-updater`. The probe creates a new collection, exercises the dock and public scene APIs, writes a PASS or FAIL report, and closes OBS. Use `restore` on the next launch to verify the link survived a full process restart. Use `placement` to drive the Quick placement controls in all directions. Use `seam` to render an antialiased frame over white and check that no background shows along the opening. Use `corners` to check docked edges, corner radius and canvas edge filling at several sizes, thicknesses and rotations. Use `stress` for the 20-link run, which takes about 65 seconds. Optional absolute paths in `OBS_SOURCE_LINK_PROBE_SCREENSHOT` and `OBS_SOURCE_LINK_PROBE_RENDER` save the native dock at several sizes (the size is appended to the file name) and the rendered scene. Create the output directory before launch. Set `OBS_SOURCE_LINK_PROBE_PREVIEW=1` to drive OBS native preview mouse events. To include a local synthetic recording, configure the disposable profile's Simple Output mode with the software x264 recording encoder and MKV format before launching, and set `OBS_SOURCE_LINK_PROBE_RECORD` to an existing absolute output directory.

## README images

Run the probe with `OBS_SOURCE_LINK_PROBE=gallery` on a 1920 x 1080 canvas. It draws its own camera, landscape and frame, links them through the native editor and writes every README image next to the results file. Copy these to `docs/screenshots`: `overview`, `link`, `follow`, `editor`, `geometry`, `border-thickness`, `corner-radius`, `fill-corners`, `edge-overlap`, `dock`, `quick-placement`, `resize` and `sync-visibility`. Regenerate them when the interface or rendering changes.

## Native editor checklist

1. Set a 1920 × 1080 canvas, add `content-1920x1080.png` as **Content**, and add `frame-1000x600.png` above it as **Frame**. Create a link with pixel insets 100, 120, 50, 60 in left, top, right, bottom order.
2. Move, stretch and rotate the authority in the preview. Repeat from each side in bidirectional mode. In **Edit Transform**, try a nonuniform size, a 30° rotation, and a crop of 160 pixels from both horizontal edges of the content. Check the rendered opening at rest.
3. Select both items and drag as a pair. Press Undo and Redo. Record which item or items OBS restores and whether the relationship settles. Hide, show, lock and reorder both sources.
4. Try negative scale, bounds, frame crop, a group and a nested scene. Restore supported geometry and verify the status recovers. Unlink and check that the transforms stay in place.
5. Repeat at 1280 × 720. Test an inactive linked scene and two different Studio Mode preview and program scenes. Duplicate the scene collection, switch between it and the original, and verify that the corresponding keys resolve or explicitly require rebind.
6. Run a short local recording with a live camera and the transparent overlay. Move and resize the camera while recording. Play the file and look for alignment lag and unrelated source or filter changes. Repeat with the opposite authority.
7. Close OBS during queued drag updates. Uninstall in the disposable copy, reopen the collection, and verify both stock sources render at their last saved positions.

Record OBS version, canvas dimensions, display size, source sizes, visible alignment and any failure. The [implementation status](IMPLEMENTATION_STATUS.md) lists the results already collected.
