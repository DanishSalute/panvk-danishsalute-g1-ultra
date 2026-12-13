# Own PanVK build

Base: Mesa 5a07217 plus zenithblue-oss/panvk-kbase-android at cf70e02 (its release tree, scripts/prepare-rc5-tree.sh).

- `Dockerfile`: build container (Ubuntu 26.04, NDK r29, Rust, LLVM 21)
- `all.sh plain kraid`: builds the container and the named variants. Results go to `out/`
- `build.sh`: runs inside the container. Starts from a clean base and applies `patches/` in order on every build
- `package.py kraid 0.1.0-dev2 <NDK folder>`: packs a driver with the switch wrapper
- `kraid` is the same tree with `-Dpanfrost-rust=true`. Kraid is only used when `PAN_USE_KRAID` is set (cs, fs, vs, internal, all)

To roll back a change, revert its commit (or remove its patch) and build again.

## Names and versions

| Where | Name |
|---|---|
| In the app's driver list | PanVK DanishSalute v0.1.0-dev2 (Mali-G1) |
| File | `panvk_danishsalute_v0.1.0-dev2_mali-g1.adpkg.zip` |
| Git tag and release | `v0.1.0-dev2` |

- `-dev1`, `-dev2`: development builds for testing, not for everyday use
- `-beta1`: ready for other people to try
- no suffix: a normal release

Our own source builds start at 0.1.0. The v2.0.0-g1fix packages are faux123's driver with small fixes, not these builds.

## vktest on the Find X9, 2026-12-13

| Driver | Pass | Fail | Warn | Unsupported |
|---|---|---|---|---|
| plain | 93 | 10 | 3 | 2 |
| kraid, PAN_USE_KRAID unset, cs or vs | 93 | 10 | 3 | 2 |
| kraid, PAN_USE_KRAID=fs or all | 94 | 9 | 3 | 2 |
| g1fix2 (faux123 base), for comparison | 107 | 0 | 0 | 1 |

Fail on plain: bc.bc1_decode, bc.bc3_decode, compat.nested_map, push.max_combined_image_samplers, core.mrt_partial_kill,
stress.spill_helper_lanes, stress.many_command_buffers_one_submit (vkQueueSubmit returned -4), core.null_combined_image_sampler,
stress.vp_index_draw_memory, core.gs_side_effect_passthrough.

Kraid for fragment shaders fixes stress.spill_helper_lanes and adds no new failure.

## Our patches (patches/, applied in order)

- 0001: find the dma-buf of an Android native buffer instead of assuming fd 0. Without it every app with a screen fails on MT6993:
  vkCreateSwapchainKHR returns VK_ERROR_INVALID_EXTERNAL_HANDLE (-1000072003). Test: `../tools/anbtest.c`.
- 0002: do not copy sync payloads with DRM syncobjs, which kbase does not have. Without it every present fails
  (vkQueueSignalReleaseImageANDROID returns VK_ERROR_UNKNOWN), and the next vkCreateSwapchainKHR fails with
  VK_ERROR_NATIVE_WINDOW_IN_USE_KHR (-1000000001). Same test.

- 0003: import dma-bufs as inner-shareable on v14. Without it, parts of every frame stay in the GPU caches and the screen shows
  black dashes. Test: `../tools/imagetest.c`.

## Versions

| Version | What changed | Known state |
|---|---|---|
| v0.1.0-dev2 | patch 0001 | crashes when an app shows its first frame, do not use |
| v0.1.0-dev3 | patch 0002 | starts and draws a 3D game, but with artifacts and stalls. Not usable yet |
| v0.1.0-dev4 | patch 0003 | passes the gate with a picture test, not yet run in a game |
