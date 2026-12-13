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

- 0004: backport of Mesa ec7b2f32, an endless loop in the v14 tiler out-of-memory handler. No effect until the shared group works.

## Open problem: stalls of up to 1.3 seconds

In a game, presenting waits for our frame fence while the GPU is idle. `tools/stalltest.sh` reproduces it without a game.

On v14 the base puts each GPU queue (vertex, fragment, compute) in its own kernel queue group. g1fix2 puts all three in one group and stalls
far less. `PANVK_KBASE_TILER_IR=1` selects one shared group, but then device creation fails on the Find X9: queue 0 runs its first job, queues
1 and 2 fetch theirs and never execute it, not even the first instruction.

Compared with g1fix2 up to that point, using `tools/ioctllog.c`:

- the same 91 kernel calls and mappings in the same order, except the tiler heap size, which does not matter (tested)
- the same GPU memory, except the out-of-memory handler and one tessellation counter
- the same instructions in the function that starts a queue, and similar timing between starts

Ruled out by test: command ring caching (GPU uncached), the resource request, the out-of-memory handler flag, how completion is signalled,
the error barrier, start order, delays, extra doorbells, heap size.

With separate groups, asking the kernel to re-check waiting queues every 0.3 or 1 ms does not cure the stalls. This was not tried on the shared group.

Separate groups cause stalls. g1fix2 has a switch for this, and it stalls too when forced into separate groups. This driver stalls harder
than that in the same test (70 to 83 ms), so something else may add to it. Four runs each of
`swaptest` (200 frames, 40 clears per frame) with g1fix2 as the busy program:

| Driver | Average frame | Slowest frame |
|---|---|---|
| g1fix2, shared group | 6.4 to 8.0 ms | 206 ms |
| g1fix2, `PANVK_KBASE_ONE_GROUP=0` | 27 to 37 ms | 518 ms |

Tried and not adopted: a small extra group that runs empty commands every 2 ms to keep the kernel's scheduler awake. g1fix2 has the same
thing, off by default. For this driver:

| Situation | Off | Every 2 ms |
|---|---|---|
| busy program is g1fix2 | 70 to 83 ms, slowest 1361 ms | 23 to 34 ms, slowest 224 ms |
| busy program is this driver | 10 to 19 ms | 29 to 33 ms |
| GPU free, game-like frames | 13.1 to 13.3 ms | 13.1 to 13.4 ms |
| GPU free, very light frames | 0.6 to 0.7 ms | 2.5 to 3.3 ms |

It helps one case and hurts two, and has not been tried in a game. The real fix is still the shared group.

Seen on g1fix2 as well: a job added to queue 1 or 2 from outside, after the group went idle, is fetched but not executed unless g1fix2
starts all three queues itself. Nobody here knows why yet.

## Versions

| Version | What changed | Known state |
|---|---|---|
| v0.1.0-dev2 | patch 0001 | crashes when an app shows its first frame, do not use |
| v0.1.0-dev3 | patch 0002 | starts and draws a 3D game, but with artifacts and stalls. Not usable yet |
| v0.1.0-dev4 | patch 0003 | clean picture in a 3D game, but stalls of up to 1.3 seconds. Not usable yet |
