# OBS Source Link

Source Links is a native OBS Studio dock that keeps two scene items aligned. Put a camera or another visual item inside the rectangular opening of an overlay. Both items remain ordinary OBS sources.

![Source Links dock running on OBS Studio 31.1.1](docs/screenshots/dock.png)

## Install on Windows x64

Close OBS. Extract the package's `obs-source-link` directory to `%ProgramData%\obs-studio\plugins`. The DLL should be at `%ProgramData%\obs-studio\plugins\obs-source-link\bin\64bit\obs-source-link.dll`. The locale should be under the same plugin directory at `data\locale\en-US.ini`.

For portable OBS, copy the DLL into `obs-plugins\64bit` at the portable OBS root and the package's `data` directory to `data\obs-plugins\obs-source-link` at that root.

Start OBS and open **Docks → Source Links**. Upgrade by replacing the plugin files while OBS is closed. To uninstall, close OBS and remove the plugin files from the installation location. OBS can still render the items at their last saved positions.

Windows x64 builds were exercised in OBS Studio 31.1.1, 32.1.2 and 33.0.1. See [implementation status](docs/IMPLEMENTATION_STATUS.md) for the checks run and remaining coverage.

## Link a camera and a frame

1. Add both items directly to a scene. Place the overlay above the camera in the OBS Sources list.
2. Open **Source Links**, choose **Add**, and select the camera as **Content (A)** and the PNG as **Frame (B)**.
3. Choose **Aperture**. Enter the four insets in normalized coordinates or source pixels. You can also position the sources by hand and select **Capture current placement**. Both items must have matching rotations and the camera must fit inside the frame.
4. Choose a direction. **Content drives frame** makes the frame follow the camera. **Frame drives content** reverses that behavior. **Bidirectional** follows the most recent valid edit and lets you choose the authority for the first sync.
5. Review the predicted position and size in the dialog and click **Apply**.

For a 1000 × 600 overlay with an opening from (100, 120) to (950, 540), enter source-pixel insets of **100 left, 120 top, 50 right, 60 bottom**. These correspond to **0.10, 0.20, 0.05, 0.10** in normalized units. The aperture is stored proportionally. **Fixed outer margins** instead uses canvas pixels between the two outer rectangles. PNG artwork still stretches in that mode.

![Rotated frame and content captured from the OBS renderer](docs/screenshots/rotated-aperture.png)

Use the checkbox to pause a link persistently. **Pause all** applies until the collection is reopened. **Sync now** retries the selected link, and **Edit / Rebind** changes placements after removal. In Studio Mode the dock follows the preview scene by default. Links in other scenes still run.

## Supported geometry

Links synchronize movement, independent X/Y scale and rotation. The camera can be cropped with OBS controls. Use positive scales and **No bounds** on both items, and keep the frame uncropped. Links use distinct direct visual scene items in the same top-level scene. Each item can belong to one enabled link. A follower with the native OBS lock can still follow.

Aperture mode stretches the content to fill the opening. OBS native undo may restore one item at a time, and the link can reconcile after undo. Pause a link to edit either placement independently. When both placements are edited together, a relationship that already holds needs zero writes. A missing source stays unresolved until rebound.

## Build and test

Windows x64 requires Visual Studio 2022 with C++ desktop tools, Windows SDK 10.0.22621 and CMake 3.28 or newer. The template downloads and verifies its pinned OBS and Qt dependencies.

```powershell
cmake --preset windows-x64
cmake --build --preset windows-x64
ctest --test-dir build_x64 -C RelWithDebInfo --output-on-failure
cmake --install build_x64 --config RelWithDebInfo --prefix release/RelWithDebInfo
cmake -E chdir release/RelWithDebInfo cmake -E tar cf ../obs-source-link-0.1.0-windows-x64.zip --format=zip obs-source-link
```

The geometry and synchronization tests also build independently.

```powershell
cmake -S . -B build-core -DSOURCE_LINK_BUILD_PLUGIN=OFF -DBUILD_TESTING=ON
cmake --build build-core --config Debug
ctest --test-dir build-core -C Debug --output-on-failure
```

See [native verification](docs/MANUAL_TESTS.md) for the disposable OBS probe and fixture instructions. OBS Source Link is licensed under GNU AGPLv3 ([LICENSE](LICENSE)), retaining the upstream [OBS plugin template](https://github.com/obsproject/obs-plugintemplate) GPL-2.0-or-later build infrastructure notices.
