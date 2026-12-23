# Implementation status

OBS Source Link 0.1.0 is built for Windows x64. Work uses the upstream OBS plugin template and SDK 31.1.1. The [compatibility record](decisions/0001-obs-compatibility.md) contains pinned sources, toolchain and integration assumptions.

## Milestones

| Milestone | Implemented and verified |
| --- | --- |
| M0 | Initialized the template and retained its dependency pins and license. Built Debug and RelWithDebInfo with MSVC. A native baseline OBS session logged the module loading and unloading. |
| M1 | Generated original fixtures. Measured 36 cropped alignment/rotation cases against live matrices with a maximum 0.29013 px from target and 0.00008 px draw/box difference. Verified synchronous setter readback in those cases. |
| M2 | Implemented the pure aperture and fixed-margin solvers, capture and validation. Standalone CTest passed, including 2,500 seeded forward/reverse tests. |
| M3 | Added direct-item resolution, one-way authority, conflict validation and the queued scene observer. Native one-way changes, follower lock and explicit rebind passed. |
| M4 | Added bidirectional selection, durable write verification, retries, conflict suspension and the dimension watchdog. Fake-clock tests cover deferred echo, user input ahead of a delayed echo, repeated mismatch, size changes and missing/paused inputs. Native alternate edits, source size changes and unsupported bounds recovery passed. |
| M5 | Added the dock, direction/authority selector, aperture capture, pixel entry, margins, geometry preview, pause, rename and versioned collection data. Native tests cover storage round trips, IDs above 2^53, malformed records, opaque future data, rebind, collection switches and a separate process restart. |
| M6 | Built and extracted the local Windows x64 ZIP. Tested package install and uninstall on a separate portable copy. Exercised real preview drag and resize, rendered OBS scene screenshots and a local recording with synthetic sources. |
| Post-0.1.0 | Added **Add from selection**, optional **Sync visibility** (`item_visible` + pure-core `reconcileVisibility`), opt-in **Detect opening** from transparent frame PNGs (`detectTransparentAperture`), **Border thickness** scaling via a managed 9-slice GPU filter (`obs-source-link-border` + `effects/nine-slice.effect` + pure-core `effectiveAperture`), dock column header padding/alignment, GNU AGPLv3 licensing, and manual-only CI builds. Verified with standalone `build-core` CTest, `windows-x64` MSVC build + CTest, `gersemi --check`, and `clang-format --dry-run --Werror`. |
| Unreleased | Added collapsible **Quick placement** interactive 2D canvas pad (`PlacementPad`) in the Source Links dock with 8 cardinal points + center, free click/drag placement between points (with optional Shift to disable snap), live pair preview, opaque outer-border detection (`detectOpaqueOuterInsets`, `mapOuterInsets`, `insetPose`), uniform and non-uniform **W**/**H %** sliders with **Lock ratio** toggle, mouse-wheel resizing, centered smart cover-crop (`coverCrop`), and aspect-preserving 9-slice border corners (`aspectAperture`, `preserveCorners`), backed by pure-core placement geometry and atomic pair writes (`applyPair`, `writePair`). Verified with standalone `build-core` Debug CTest, `windows-x64` RelWithDebInfo build + CTest, `clang-format 19.1.5 --dry-run --Werror`, `uvx gersemi==0.21.0 --check CMakeLists.txt`, and live OBS Studio 33.0.3 testing. |
| Unreleased | Added **Edge overlap** (content extends `1.5` canvas px under the border), a scrolling dock with responsive buttons and a growing pad, and shared placement/resize code. Unchanged border filters and hidden docks no longer cause watchdog work. Independent resize now converges on the requested size. Verified with standalone core CTest (Debug and AddressSanitizer), `windows-x64` build + CTest, clang-format 19.1.5, and the `full` (with native preview gestures), `restore`, `placement`, `seam` and `stress` probes on a portable OBS 33.0.3. The `seam` render over white counted 3,170 exposed pixels with an exact fit and none with the default overlap at 100% and 60% border thickness. |
| Unreleased | **Quick placement** docks the solid edge of the frame: soft outer pixels are skipped and the pair rounds outwards at canvas sides it touches, because OBS rounds positions to half pixels. Verified with standalone core CTest (Debug), `windows-x64` build + CTest, clang-format 19.1.5, and the `placement`, `seam` and `full` (without native preview gestures) probes on a portable OBS 33.0.3. The `placement` render over white counts no exposed pixels along docked sides at four sizes in both corners. |
| Unreleased | Added **Corner radius** and **Fill corners at canvas edges**. The managed border filter redraws corners from the straight sides next to them and reads the draw matrix, so scenes sharing a frame source each get their own corners. Per-item OBS scale filters hide that matrix, so edge filling has no effect there. Verified with standalone core CTest (Debug), `windows-x64` build + CTest, clang-format 19.1.5, and the `placement`, `corners`, `seam` and `full` (without native preview gestures) probes on a portable OBS 33.0.3. The `corners` render counts background pixels per corner for original, filled, straight and rounded corners, and for a second scene sharing the frame. |
| Unreleased | Frame sources are found by UUID without locking their scene, and the border filter declares sRGB support, which keeps soft edges identical to the unfiltered source and allows direct drawing. Enlarged frames dock slightly further out so blended edge pixels stay off the canvas. The probe is split into support, visual tests and a `gallery` mode that renders the README images. Verified with core CTest (Debug and AddressSanitizer), `windows-x64` build + CTest, clang-format 19.1.5, gersemi 0.21.0, and the `full`, `restore`, `placement`, `corners`, `seam`, `gallery` and `stress` probes on a portable OBS 33.0.3. With 20 links under stress, the slowest reconcile batch took 1,432 us, against 2,062 us for the previous build run at the same time. |

## Commands executed

```powershell
cmake -S . -B build-core -DSOURCE_LINK_BUILD_PLUGIN=OFF -DBUILD_TESTING=ON
cmake --build build-core --config Debug
ctest --test-dir build-core -C Debug --output-on-failure

cmake --preset windows-ci-x64 -DSOURCE_LINK_BUILD_OBS_PROBE=ON
cmake --build --preset windows-ci-x64
cmake --build build_x64 --config Debug
ctest --test-dir build_x64 -C Debug --output-on-failure
ctest --test-dir build_x64 -C RelWithDebInfo --output-on-failure

cmake -S . -B build-core-asan -DSOURCE_LINK_BUILD_PLUGIN=OFF -DBUILD_TESTING=ON -DCMAKE_CXX_FLAGS=/fsanitize=address -DCMAKE_EXE_LINKER_FLAGS=/INCREMENTAL:NO
cmake --build build-core-asan --config RelWithDebInfo
ctest --test-dir build-core-asan -C RelWithDebInfo --output-on-failure

cmake --install build_x64 --config RelWithDebInfo --prefix release/RelWithDebInfo
cmake -E chdir release/RelWithDebInfo cmake -E tar cf ../obs-source-link-0.1.0-windows-x64.zip --format=zip obs-source-link
cmake -E tar tf release/obs-source-link-0.1.0-windows-x64.zip
```

All final CTest runs passed. AddressSanitizer required the MSVC `Hostx64/x64` runtime directory on `PATH`. The Windows CI preset enabled warnings as errors for the plugin. Clang-format 19.1.5 and `git diff --check` completed. `dumpbin /DEPENDENTS` listed libobs, the OBS frontend API, Qt Core and Widgets, and Windows/MSVC runtime libraries. CI jobs for standalone CTest on Windows, Linux and macOS are configured for repository runs.

## Windows native results

Full dock/geometry/storage probes passed on 31.1.1, 32.1.2 and 33.0.1 with a 1920 × 1080 base canvas. A clean package installation on 31.1.1 passed at 1280 × 720, including native preview dragging, stretching, multi-selection and convergence after undo and redo. The package probe also checked flips, frame crop, group and nested item exclusion, updates in an inactive scene and distinct Studio Mode preview and program scenes. OBS-generated scene renders were inspected, and the visible image filled the rotated aperture. All three runtimes restored a persisted link after a process restart. An aligned collection generated zero transform writes at restart. The uninstall probe confirmed that the existing stock OBS sources retained their last transforms with the DLL and locale removed.

The 31.1.1 stress test ran 20 independent links for 60 seconds with 1,954 transform batches. It measured 16.56 ms p95 and 17.24 ms maximum settle time from edit to verified geometry. The 1,000-event burst coalesced 999 notifications and generated one follower write. The runtime counter recorded 39,101 writes including setup, zero retries and a 667 μs maximum UI batch. Idle checks recorded zero transform writes before and after the run. This measurement includes the probe's UI event-loop polling interval.

The 33.0.1 stress run also passed with 3,309 batches, 6.29 ms p95, 17.46 ms maximum, and zero idle writes. The probe counted 133,361 transform notifications including its initial burst.

A local OBS recording with synthetic sources exercised seven live edits. FFprobe reported H.264 at 1280 × 720 and 30 fps over 1.366 s. FFmpeg decoded the complete file successfully. The probe disconnected audio inputs in its disposable profile. The module and its QA probe were tested in portable copies on a 2560 × 1440 display. The separate package excludes the probe.

## Remaining acceptance coverage

- Physical camera input and a longer recording session with production capture sources.
- Remaining editor gestures such as rotation and crop handles, plus broader undo/redo workflows. Native preview drag, resize, multi-selection and undo/redo convergence were verified.
- Duplicate and imported collections with independently changed scene identities.
- Native Linux and macOS builds and runtime verification. The release artifact is Windows x64.
- Upgrade from a previous plugin version once a previous release exists.

[Reproduction steps and manual checklist](MANUAL_TESTS.md).
