# Known issues

What still needs fixing, most important first. State of v0.1.0-dev18, 2026-12-14. Remove an entry when its check passes.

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

## 2. Slower than the stock driver

- **Solved in v0.1.0-dev11:** passes 1, 2 and 4 of a 3D game's benchmark were slower than on g1fix2, because vertex shaders ran out of registers
  and moved up to 1151 MB per frame through memory. Patch 0024 fixed it.
- **Now:** GPU cycles per frame in millions. Stock holds 60 fps at a lower clock.

| Pass | v0.1.0-dev10 | v0.1.0-dev11 | g1fix2 | Stock |
|---|---|---|---|---|
| 1, vertex | 40.2 | 11.5 | 18.6 | 7.0 |
| 1, pixel | 23.2 | 27.3 | 22.3 | 12.5 |
| 2, vertex | 28.6 | 7.4 | 17.0 | 4.8 |
| 2, pixel | 16.6 | 21.5 | 19.1 | 12.6 |

- **Next step:** pixel work is now the larger part, about twice the stock driver's. Pixel shaders can be checked with `tools/shaderstat` once it
  supports them.
- **Copying constants (UBOs) into fast slots before each draw:** g1fix2 does this, we do not. Measured on 2026-12-14 with g1fix2, one run each: the
  benchmark got faster with it turned off (`PANVK_UBO_PUSH=0`): 58, 38, 43, 52 and 46 fps against 45, 37, 36, 42 and 38. It saves 1 to 3 M pixel
  cycles per frame but costs 7 to 11 M vertex cycles. Only worth building for pixel shaders, and only if the copy does not slow the vertex stage.
- **Frame drops:** with v0.1.0-dev13 and a phone left alone, passes 0 to 3 of the benchmark had 4 slow frames in 38 seconds, none above 31 ms. Stock has
  none. Pass 4, played for its full 40 seconds, is the bad one: 34 fps on average, with frames of 212 and 293 ms. Android reports memory pressure
  and closes other apps at that time, so memory use is the main suspect. v0.1.0-dev14 saves about 500 KiB for
  each ASTC or ETC2 texture with mipmaps (patch 0028), the effect in the game is still to measure. v0.1.0-dev15 does the same for
  uncompressed textures (patch 0029). `tools/memtest` now shows about the same sizes as stock for almost every kind of image.
- Ruled out as causes of the drops by reading the code and with small tests: converting PC textures (already batched, no extra waits), and starting
  work without telling the kernel. Freezes of about 104 ms in `tools/stalltest.sh` come from two busy programs taking turns on the GPU.
- **Where pixel work is slow,** measured with `tools/pixeltest`, 120 full screen layers. Textures were the largest gap until patch 0034.

| Scene | Stock | v0.1.0-dev15 | v0.1.0-dev18 |
|---|---|---|---|
| four textures at once | 15.9 ms | 32.6 ms | 13.9 ms |
| textures read in a chain | 9.3 ms | 19.2 ms | 9.4 ms |
| reading constants | 2.1 ms | 9.1 ms | 9.1 ms |
| one render pass per layer, varies a lot | 5.5 ms | 9 to 15 ms | 13 to 15 ms |
| arithmetic | 6.8 ms | 8.3 ms | 8.5 ms |

- **Threads per pixel shader:** 486 of 1104 pixel shaders of a 3D game need more than 32 registers and run with half the threads (606 before patch
  0032). Trying 1000 random instruction orders finds only about 20 more, so the rest needs changes before instruction ordering.
- **Render passes:** a 3D game causes 370 GPU interrupts and 93 cache flushes per frame, stock 13 and 9. Signalling inside the queue group instead of
  through the kernel did not make the pass test faster (15 ms against 12 ms, noisy), so it is not included. Next: find the cache flushes.
- **Clip distances:** pixel shaders get extra loads and a discard when the vertex shader writes clip distances. Stock does not offer the feature, so
  some games never use it there. Next: measure a game with it hidden.
- `PAN_USE_KRAID` does not change a game's saved shaders, so a game keeps using the old ones. Runs compared that way prove nothing.
- **Coloured sprinkles** in pass 2 with v0.1.0-dev10 are gone with v0.1.0-dev11, checked on the screen in one run. Patch 0024 is the only change.
  Why running out of registers also damaged colours is not known, so a bug in the spill code may still be there.
- **Vertex work:** deferred vertex shading works since v0.1.0-dev13 (patch 0027) and makes the triangle test as fast as the phone's own driver. A
  3D game's benchmark went from 45 to 48 fps on average. Draws made by tessellation and geometry shaders do not use it yet, because the memory they read is used
  again too early.
- **Cache flushes:** every command buffer ends with a full cache flush on each of the three queues. This probably explains most of the 93 per frame.

## 3. Draws with a geometry shader are slow

- **Seen:** 8 draws take about 29 ms, the check `core.gs_side_effect_passthrough` allows about 15. Without the geometry shader about 1.5 ms.
- `perf.tess_small_draw_cost` (small tessellated draws) warns on this driver every time and passes on g1fix2.
- Could be part of issue 2, not checked.
- Both checks passed 4 of 4 times with a cool phone on 2026-12-14, with v0.1.0-dev10 as well as v0.1.0-dev11. Heat may explain part of this.
- `core.gs_side_effect_passthrough` passes now and then by luck, which makes the next gate run stop. Keep it as `fail` in `progress/vktest.txt`.

## 4. Mapping the same memory twice fails

- **Seen:** `compat.nested_map`: a second `vkMapMemory` at the same address returns -5 (`VK_ERROR_MEMORY_MAP_FAILED`).

## 5. Screen images are not compressed

- The grey screen is solved in v0.1.0-dev12 (patch 0025), checked on the real screen in an emulator with "Disable HW overlays" turned off.
  It works around the cause by asking for uncompressed images.
- The better fix for later is to find why the display cannot read our compressed images. Compression saves memory traffic and power, and the
  phone's own driver uses it.

## 6. The GPU is sometimes lost with 4096 command buffers in one submission

- **Seen:** `stress.many_command_buffers_one_submit`: `vkQueueSubmit(4096 command buffers) returned -4`. Random: without Kraid 3 of 6 runs with
  v0.1.0-dev11 and 1 of 6 with v0.1.0-dev12, with Kraid once in the gate and 0 of 12 repeats.
- Games send far fewer at once, so this waits. It can stop the gate by chance: repeat that one check before blaming a change.

## Not bugs

- `bc.bc1_decode` and `bc.bc3_decode` fail because PC textures are stored as ETC2 to save memory, which shifts some colours slightly.
  `PANVK_BC_MODE=exact PANVK_BC_AFRC=0` gives exact BC1 colours.
- A warm phone halves its GPU speed. Compare versions side by side before blaming a change.

## Rules that saved time

- Change the driver with `driver/edit.sh`, one patch per change. Check with `driver/check.sh`, once with `SWITCH=PAN_USE_KRAID=none`, which is how
  apps run it, and once with `=all`.
- Run a check several times before trusting one pass or one fail. Three "fixed" results here were luck.
- Write a test that fails first, then fix.
