# Known issues

What still needs fixing, most important first. State of v0.1.0-dev10, 2026-12-14. Remove an entry when its check passes.

## 1. The GPU is lost when geometry memory runs out

- **Seen:** `VK_ERROR_DEVICE_LOST` in about 1 of 10 runs with only 8 MB of geometry memory. 0 of 40 runs with 16 or 32 MB, 0 of 54 with the
  normal 400 MB. v0.1.0-dev8 has it too. Not seen in a game yet, a very heavy scene could reach it.
- **Reproduce** on the phone, in `/data/local/tmp/vkt`, about 12 times:
  `PAN_USE_KRAID=none PANVK_KBASE_HEAP_CHUNKS=8,8 ./drawtest $PWD/check/libvulkan_panfrost.so 120 0.12 40` (also with `60 1 2`)
- **Two symptoms in the log:** the vertex queue hangs (`timeout on subqueue 0`, `active 1`, no fault), or the GPU reads a garbage address
  (`CSF group 0 fatal error`, exception 0xc0, sideband like 0x0000424242424200 or 0x000000cfaf424200).
- **Parked on 2026-12-14**, because games get up to 400 MB. What is known now:
  - Two copies of the test at once make it easier to hit: about 10 of 104 runs with 8 MB, 0 of 40 with 16 MB.
  - Counting finished render passes (patch 0023) does not change it: 5 of 40 runs.
  - Skipping the out-of-memory handler when the tiling of its pass is done left 1 of 36 runs. Too few to call it better, so it is not included.
  - A maximum below 8 in `PANVK_KBASE_HEAP_CHUNKS` is ignored and the normal size is used. Such runs prove nothing.
- **Where to look:** the out-of-memory handler in `src/panfrost/vulkan/csf/panvk_vX_exception_handler.c`, and the place that gives memory back
  after a pass, `cs_finish_fragment` in `issue_fragment_jobs()` in `panvk_vX_cmd_draw.c`. The pictures of runs that finish are correct.
- **Done when:** 50 runs of both scenes pass with 8 MB. Then make the 8 MB run in `driver/check.sh` block again instead of warn.

## 2. Two fixes in v0.1.0-dev9 are not confirmed in a game

- **Grey screen** (patch 0022). Test with "Disable HW overlays" turned **off** in Android's Developer options and look at the real screen. A
  screenshot proves nothing. The images must really be uncompressed inside the app: `adb shell dumpsys SurfaceFlinger` must show
  `compressed: false` for the game's SurfaceView.
- **Black characters and missing ground colours** (patch 0021). `tools/aliastest.c` passes, the game has to show it.

## 3. Some scenes run much slower than g1fix2

- **Seen:** v0.1.0-dev8 in a 3D game's benchmark: 53, 22, 26, 49 and 26 fps for passes 0 to 4. g1fix2 about 43, 37, 37, 42 and 40.
- Passes 1, 2 and 4 are evenly slow (middle frame time close to the average), so it is a cost in every frame, not stalls.
- v0.1.0-dev10 fixes a drop to half speed after about 65535 render passes (patch 0023). Run the benchmark again first, it may explain part of this.
- **Next step:** compare GPU counters of pass 1 between both drivers with `tools/gpucount`, then find the expensive kind of draw.

## 4. Draws with a geometry shader are slow

- **Seen:** 8 draws take about 29 ms, the check `core.gs_side_effect_passthrough` allows about 15. Without the geometry shader about 1.5 ms.
- `perf.tess_small_draw_cost` (small tessellated draws) warns on this driver every time and passes on g1fix2.
- Could be part of issue 3, not checked.
- `core.gs_side_effect_passthrough` passes now and then by luck, which makes the next gate run stop. Keep it as `fail` in `progress/vktest.txt`.

## 5. Mapping the same memory twice fails

- **Seen:** `compat.nested_map`: a second `vkMapMemory` at the same address returns -5 (`VK_ERROR_MEMORY_MAP_FAILED`).

## Not bugs

- `bc.bc1_decode` and `bc.bc3_decode` fail because PC textures are stored as ETC2 to save memory, which shifts some colours slightly.
  `PANVK_BC_MODE=exact PANVK_BC_AFRC=0` gives exact BC1 colours.
- A warm phone halves its GPU speed. Compare versions side by side before blaming a change.

## Rules that saved time

- Change the driver with `driver/edit.sh`, one patch per change. Check with `driver/check.sh`, once with `SWITCH=PAN_USE_KRAID=none`, which is how
  apps run it, and once with `=all`.
- Run a check several times before trusting one pass or one fail. Three "fixed" results here were luck.
- Write a test that fails first, then fix.
