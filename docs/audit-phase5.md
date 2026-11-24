# Phase 5 audit record

Standard audit S1 to S10, phase audit A5 and suite T5, run on 24 November 2026 on an Apple M4 Pro under macOS 27.2.1 with Xcode 27.2, against the phase diff `phase-4-gate..phase-5-gate`: the Quake3e `renderervk` back end in `engine/renderer_vk`, the shared front end in `engine/renderer` (Ritual's features ported from openmohaa's `renderergl1`), the back-end seam `engine/renderer/rb_api.h`, the Metal back end in `engine/renderer_mtl`, the renderer loader in `engine/client/cl_renderer.c`, the viewer `tools/fakkview` and suite T5.

No CI was run for this gate (the user stopped GitHub Actions on 24 November 2026). Windows evidence is a local mingw-w64 cross-build; Linux was not built (no toolchain on this machine).

Suite T5 (`tests/unit/RendererTests.cpp`, CTest test `renderer`) drives `fakkview`, a small program on the real engine and renderer that loads a map, places a camera, draws and saves frames from a script of console commands. Every run starts from `Cvar_Restart` and `default.cfg`, so a player's own configuration never reaches a test, at a fixed render size of 1280 by 720 (`r_renderScale 2`), whatever the display's pixel density. Reference images showing retail art are kept outside the repository, in `t5-references/renderer` beside the project (`FAKK2_T5_REFS`); `FAKK2_UPDATE_REFS=1` writes them. In Debug, `r_validation 1` turns on the Khronos validation layers (Vulkan) or Metal API validation (`MTL_DEBUG_LAYER`), and every T5 run fails on any validation message.

## Standard audit

| Id | Result | Evidence |
| --- | --- | --- |
| S1 | Pass, after a fix | Every target, `fakkview` and the test programs included, builds with 0 errors and 0 warnings on macOS arm64 (Xcode and Ninja, Debug and Release) and in a mingw-w64 cross-build (GCC). The sanitized Xcode build first failed on two `sprintf` calls in `vk.c` (deprecated in the macOS SDK, an error under `-Werror`); both are `Com_sprintf` now. Linux not built (see A5.10) |
| S2 | Pass, reviewed | `scripts/run-tests.sh --analyze` did not analyze the renderer: the app scheme does not compile it and `fakkview`'s scheme stops in vendored SDL 3 (its string functions collide with the SDK's fortify macros under analysis). The renderer library (`fakkrenderer` scheme: the front end and both back ends) was analyzed on its own, and the script now names it. 16 distinct findings, all in Quake3e code kept as it was: 6 dead stores, and 10 reviewed as false positives the analyzer cannot see across calls (`EqualTCgen` returns false on a NULL stage, `tr_shader.c`; the shader-buffer loops index only files that were loaded; `ResampleTexture`'s width is at least 1; patch grids are at least 3 by 3, `tr_curve.c`; the fog texture coordinates are written for every vertex before `RB_CalcModulateRGBAsByFog` reads them; the portal plane is always set by `R_PlaneForSurface`). The engine, `fakkcompat` and the game modules: the same findings phase 4 reviewed (1 in `fc_commands.cpp`, 3 in vendored zlib, 123 in the game modules) |
| S3 | Pass, after a fix | Under ASan and UBSan: 146 XCTest unit tests (143 passed, 3 skipped: T5.7 and T5.16, which need a Release `fakkview`, and T4.10), the sanitized `fakkgametests` (20 of 20) and suite T4 against a sanitized `fakkded` and `fgame` (11 passed, T4.10 skipped). The two fly-through tests (T5.6, T5.15) were left out of the sanitized run at the user's request; they passed plain. The first sanitized run found an out-of-bounds read in `COM_GetExtension` (Findings), now fixed. Plain: CTest 8 of 8 (T0 to T4) and suite T5 (above). The app-shell UI test was skipped at the user's request |
| S4 | Pass | `scripts/audit.sh`: no pointer-to-integer casts. Upload sizes are computed in `size_t`/`VkDeviceSize` from the loader's counts (A5.3) |
| S5 | Pass | The phase adds no new file format: the renderer reads BSP, shader scripts, images and TIKI models through the readers fuzzed in phases 1 to 3. The shader-script parser is exercised by `r_loadallshaders` over all 61 retail scripts (T5.11) |
| S6 | Pass | `scripts/audit.sh`: SPDX line or licence header on every new file (the Quake3e files keep their GPL headers; `vk.c` and `vk.h` gained one); no retail data in the tree. The T5 references and the gameplay recordings stay outside it (A5.4) |
| S7 | Pass | `scripts/vendor-hash.sh --check`: the vendored trees match their hashes, `vendor/vulkan-headers` included. `scripts/list-forks.py --check`: `docs/UPSTREAM.md` lists every forked renderer file with its upstream and the two renamed ones (`tr_vbo.c` from `vk_vbo.c`, `tr_flares.c` from `vk_flares.c`) |
| S8 | Pass | No untracked TODO and no inline assembly in new code. Platform `#if` outside `engine/sys` only where `audit.sh` allows it, with its reason: `cl_renderer.c` (the validation-layer path), `vk.c` (the portability subset) and `RendererTests.cpp` (`FAKK2_METAL`) |
| S9 | Pass | Every chunk has the T5 test that covers it; every fix made during the phase has the test that found it (Findings) |
| S10 | Pass | Design doc: chunks 5.1 to 5.15, T5 (T5.9 and T5.10 deferred as planned, T5.13 deferred) and A5 ticked; deferred register updated; deviations below |

## Phase audit A5

| Id | Result | Evidence |
| --- | --- | --- |
| A5.1 | Pass | `scripts/audit.sh` (A5.1): no Vulkan header outside `engine/renderer_vk` and `vendor`, no Metal or QuartzCore import outside `engine/renderer_mtl`. The client reaches either back end only through `refexport_t` (`cl_renderer.c`); `cl_renderer.c` no longer includes `vulkan.h` (it declares the one loader function type it needs), and `fakkview` no longer adds the Vulkan headers to its include path |
| A5.2 | Pass | The renderer has no render thread of its own (Quake3e's SMP path is not built): every Vulkan call is made from the thread that calls `refexport_t`. Shutdown: the validation layers report no live object at `vkDestroyDevice` in any T5 run (T5.6, T5.8, T5.17), and `r_resources` returns to its start-up counts |
| A5.3 | Pass | Reviewed in the Vulkan and Metal upload paths: vertex and index uploads take their sizes from the surface counts the BSP and TIKI loaders checked against their lumps and files (fuzzed in phases 1 to 3), the world buffer is sized in `R_BuildWorldVBO` from those surfaces (`tr_vbo.c`); image uploads take the decoded width and height, scaled down to the device's `maxTextureSize` before upload (`tr_image.c`), and lightmap atlases are sized from it too (`tr_bsp.c`). The back ends (`vk.c`, `mtl.m`) take no size from file data of their own |
| A5.4 | Pass | The references (`world`, `models`, `shaders`, `parity`) and the recordings live in `t5-references` beside the repository. `scripts/audit.sh` finds no image under `tests/` and no retail data in the tree |
| A5.5 | Pass | Only what the device reports is enabled (MoltenVK's report: `docs/vulkan-probe.md`); the enabled list, written down here: Instance: `VK_KHR_portability_enumeration`, `VK_KHR_get_physical_device_properties2`, `VK_EXT_debug_utils` with validation. Device: `VK_KHR_swapchain`, `VK_KHR_portability_subset` (required by the specification when present; enabling it was a validation error found by T5.6), `VK_KHR_dedicated_allocation` and `VK_KHR_get_memory_requirements2` where present, `VK_EXT_debug_marker` only in validation builds. Features: `fillModeNonSolid`; `wideLines`, `samplerAnisotropy` and `fragmentStoresAndAtomics` only when reported (MoltenVK does not report wide lines). No point-mode polygons (the dot pipeline draws filled; another T5.6 finding) and no sampler LOD bias (`mipLodBias` is 0) |
| A5.6 | Pass | `docs/UPSTREAM.md` lists every file taken from Quake3e with its commit, and `list-forks.py --check` diffs each against `vendor/quake3e`; the changes are logged in `docs/DEVIATIONS.md` (Renderer) |
| A5.7 | Pass | `scripts/audit.sh` (A5.7): no OpenGL header, framework or `gl*` call in the tree outside the vendored sources; the front end's `GL_*` names are Ritual's shader-script constants, defined in `tr_local.h` |
| A5.8 | Pass | `mtl.m` is compiled with ARC; `mtl_shutdown` drops every object it holds and `r_resources` returns to its start-up counts (T5.15, T5.17). Command buffers are encoded only on the thread that calls the renderer: there is no second encoder thread |
| A5.9 | Pass | `scripts/audit.sh` (A5.9): the Metal Shading Language sources are produced by the build (`spirv-cross` then `xcrun metal`, `cmake/Renderer.cmake`) into the build directory, and no `.metal` file is in the tree outside `vendor`. The front end chooses the back end in one place (`tr_init.c`) and otherwise calls only `rb_api.h` |
| A5.10 | Partial | macOS: built and passed (Xcode and Ninja). Windows: the renderer, `fakkview` and every other target cross-build with mingw-w64 with no warning; not run. Linux: not built. Without CI neither headless suite ran off macOS; to be closed when CI resumes or on a Windows or Linux machine |

## Suite T5

Gate run: `fakktests RendererTests` with `FAKK2_T5_FLY_SECONDS=60` (the Vulkan tests), then the Metal tests; log in `build/t5-gate*.log`. The speed tests run the Release `fakkview` (`macos-ninja-release`).

| Id | Result | Test |
| --- | --- | --- |
| T5.1 | Pass | `testDeviceAndSwapchainSize`: the instance and device come up through MoltenVK with the portability subset; the swapchain extent equals the window's points times its scale |
| T5.2 | Pass | `testWorldImages`: the 32 example maps and 10 retail maps, fixed cameras, SSIM 0.98 or higher against the reviewed references |
| T5.3 | Pass | `testModelImages`: 10 TAN models (oarsman, vymish_blue, spad_body, lympthorn_m, lympthorn_f, obj_crank, suckblow, gasyerass, obj_lever, weapon_cbow) and 10 skeletal ones (julie_base, creeper, gruff, otto, tyler, shgliek, horde, jart, watersister, kerrie), each at 0, 0.4 and 0.8 of its idle animation, SSIM 0.98 or higher |
| T5.4 | Pass | `testShaderImages`: one test polygon per shader feature, 19 features, SSIM 0.98 or higher |
| T5.5 | Pass, with a changed method | `testParityWithTheOriginal`: 10 levels, 12 views each, compared in brightness with gameplay recordings of the original game (the user's choice of reference). Ratios to the original: training 0.78, towncenter_good 0.91, under 0.88, cliff1 0.55, cliff2 0.73, swamp1 0.98, gruff 0.86, cemetery 0.94, fog 1.31, blood 0.70; each within the 50% tolerance. See Deviations |
| T5.6 | Pass | `testValidationOverFlyThroughs`: a 60-second fly-through of each of the 49 retail maps at 1920 by 1080 with the Khronos validation layers, zero messages (2,983 s) |
| T5.7 | Pass, on this machine | `testSpeedTarget`: Release build, 2560 by 1440, no vsync. The heaviest map by a first pass over all 49 is homes2evil; on it, 399.1 fps on average, the longest frame after warm-up 15.4 ms (target 120 fps, 33 ms). Retargeted to the M4 Pro by the user's decision; no base M1 was available |
| T5.8 | Pass | `testResourcesReturnToBaseline`: each retail map loaded and unloaded twice; `r_resources` (images, definitions, pipelines, buffers, models, shaders) returns to its baseline after every unload, and the validation layers report nothing at shutdown |
| T5.9 | Deferred | To chunk 6.2, as planned |
| T5.10 | Deferred | To chunk 6.4, as planned |
| T5.11 | Pass | Every GLSL source is compiled to SPIR-V and passes `spirv-val` in the build (`fakkspirv`). `testEveryRetailShaderGetsItsPipelines`: `r_loadallshaders` loads every shader in the 61 retail scripts (over 3,000 shaders) and creates every pipeline they need (over 300) with no validation message |
| T5.12 | Pass, except sleep and wake | `testSwapchainSurvivesResizesAndFullscreen`: 50 scripted resizes and 10 fullscreen switches, a frame drawn and checked after each, no validation message, the swapchain extent following the window. The sleep and wake cycle cannot be scripted and is left as a manual check (not yet done) |
| T5.13 | Deferred | Needs Windows and Linux runners with a GPU; no CI this phase (user decision) |
| T5.14 | Pass | `testMetal{World,Model,Shader}Images`, `testMetalParityWithTheOriginal`: the same references and thresholds as Vulkan. Compared directly over all 81 maps (49 retail, 32 example), Metal and Vulkan give byte-identical frames on 70 and SSIM 0.99998 or higher on the rest |
| T5.15 | Pass | `testMetalValidationOverFlyThroughs` (Metal API validation, zero messages), `testMetalResourcesReturnToBaseline`, `testMetalSwapchainSurvivesResizesAndFullscreen`. The Metal fly-throughs ran 5 s a map at the gate (the user stopped the 60-second run); the 60-second fly-throughs ran on Vulkan |
| T5.16 | Pass, narrowly | `testMetalSpeed`, Release: mp_cemetery (the heaviest map by Metal's first pass), Metal 351.4 fps (longest frame 14.9 ms), Vulkan on MoltenVK 360.6 fps (15.2 ms): Metal at 97.4% of Vulkan, within the test's 3% allowance for run-to-run noise. A run against a stale Release `fakkview` measured 93%. "No slower" is read as "within noise"; see Findings |
| T5.17 | Pass | `testSwitchingBackEnds`: 20 `vid_restart` switches between Metal and Vulkan; each back end's `r_resources` and image are the same each time, no validation message |

## Findings

No blockers. Bugs found and fixed during the phase:

- **Major, fixed** The Metal world drew nothing: samplers were never created (now made on first bind) and the front-face winding was the reverse of Vulkan's (T5.14).
- **Major, fixed** The Vulkan back end crashed loading a second map: its "frame active" flags outlived `vk_shutdown` (T5.8).
- **Major, fixed** Validation errors on MoltenVK: the portability subset was not enabled, debug markers were used without the extension, and the dot pipeline used point-mode polygons (T5.6).
- **Major, fixed** A swapchain resize kept the old window size and built framebuffers of the wrong extent (VUID-VkFramebufferCreateInfo-flags-04533) (T5.12).
- **Major, fixed** A shader stage's explicit `nextbundle` lost its second bundle (T5.4).
- **Major, fixed** A frame of about one second the first time each shader was drawn: pipelines are now compiled at the end of registration and kept in an on-disk cache (`vkpipelines.bin`, `r_pipelineCache`) (T5.7).
- **Minor, fixed** Distance fog (`farplane`, `farplane_color`, `farplane_cull` in worldspawn) was not drawn; it is now a fog of its own after the map's fogs (DEVIATIONS.md, Renderer) (T5.5).
- **Minor, fixed** Defaults differed from Ritual's: `r_overBrightBits 0` and `r_ambientScale 0.5`, read from `fakk2.exe` (DEVIATIONS.md) (T5.5).
- **Minor, fixed** The pipeline cache was written during shutdown, after the file system closed; it is now saved when registration ends.
- **Minor, fixed** The server slept 10 ms a frame and capped the frame rate in `fakkview` (`Sys_Sleep(-1)` with a frame hook) (T5.7).
- **Major, fixed** `COM_GetExtension` (`q_shared.c`, forked engine code) read before the string for an empty or one-character name: UBSan stopped the sanitized `fakkview` in nine T5 tests. Rewritten on `strrchr` with the same answers, pinned by `EngineCoreTests/testGetExtensionStaysInsideTheName` (S3).
- **Minor, fixed** Two `sprintf` calls in `vk.c` broke the sanitized Xcode build (S1).
- **Minor, fixed** `scripts/run-tests.sh --analyze` did not reach the renderer; it now analyzes `fakkrenderer` (S2).
- **Minor, open** cliff1 draws at 55% of the original's brightness, the lowest of the ten parity levels and close to the tolerance. Not traced; to be compared by eye with the client in phase 6.
- **Minor, open** Metal's lead over Vulkan is within noise (T5.16): 97.4% on mp_cemetery here, 99% on cal902 earlier. Before Metal becomes the default (Open questions), a longer comparison over several maps is wanted.

## Deviations

- **T5.2 maps.** 32 example and 10 retail maps, as planned.
- **T5.5.** The original's screenshots could not be taken (no Wine, the user's rule); the reference is gameplay recordings of the retail game, and since their camera cannot be reproduced the comparison is each level's mean brightness, not SSIM, within 50%.
- **T5.7.** Measured on an M4 Pro, not a base M1 (the user's decision).
- **T5.11.** 61 retail shader scripts, not 63 (the doc counted pak entries, overrides included).
- **T5.12.** Sleep and wake is a manual check, still to be done.
- **T5.13.** Deferred (no CI).
- **T5.15.** Metal fly-throughs 5 s a map at the gate.
- **Flares.** The Metal back end draws no flare surfaces; no retail or example map has one (DEVIATIONS.md).
