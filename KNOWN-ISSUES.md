# Known issues

What still needs fixing, most important first. State of v0.3.0, 2026-12-14. Remove an entry when its check passes.

## 1. Short flashes of pure colour in an emulator (worked around in v0.3.0)

- **Seen:** with v0.2.0 and v0.3.0-beta1, triangles of terrain, walls or bushes turn pure red, yellow, blue or cyan for 1 to 3 frames. They are in the
  right place, only the values at their corners are wrong. A 3D game's own Android version did not show it.
- **Comes from** patch 0038, which lets vertex work start before earlier render passes are done if its shader reads no images. The phone's own driver
  does not show the flashes.
- **Measured** with a build that did one part of the postponed work every 12 seconds, two recordings of 170 seconds. Pictures with flashes:

| Done right away | Recording 1 | Recording 2 |
|---|---|---|
| nothing | 7.4% | 3.7% |
| waiting for earlier vertex work | 12.8% | 8.0% |
| emptying the texture caches | 8.8% | 5.5% |
| waiting for fragments | none | none |
| everything | none | none |

  The last two rows had a few hits, 0.3 to 3.4%. The worst picture of each section was looked at: a menu, a running character and dark grass.
- **Worked around** by patch 0062 for v0.3.0: vertex work waits for fragments again. Confirmed in the emulator with
  v0.3.0-beta2, on the screen and in a recording: 0 of 345 pictures with pure colour, 18 of 154 with v0.3.0-beta1.
  With 120 render passes per picture, the worst case, that costs 11 to 25%, with millions of small triangles 13 to 22%.
- **Cause not known.** Ruled out: deferred vertex shading (`PANVK_DVS=0` flashes too), linear images that are also buffers (patch 0058 fixed a real
  mistake there, but not this), fragment shaders that write memory (there are none), command buffers that do not know about waits of the one before, and
  geometry memory that is used again too early (`tools/aheadtest.c`, also with `MIX=1`, finds nothing).
- **Next:** find out whether the vertex stages read something too early or overwrite something too early. `PANVK_VERTEX_AHEAD=1` brings the flashes back.
- The speckled shadows in the same game are not ours, the phone's own driver shows them too.

## 2. The GPU is lost with 8 MB of geometry memory and early vertex shading

- **Seen:** `VK_ERROR_DEVICE_LOST`, only with both `PANVK_KBASE_HEAP_CHUNKS=8,8` and `PANVK_DVS=0`. How often depends on the state of the phone:
  the same build failed in 0 of 4, 8 of 100 and 16 of 16 runs within one day. Counting failures of one build alone proves nothing.
- **Games do not run like that.** With deferred vertex shading, which is the default, 8 MB passed 20 of 20 runs, and 64 MB with early shading 16 of 16.
  Draws made by tessellation and geometry shaders use early shading, but get up to 400 MB.
- **Reproduce** on the phone, in `/data/local/tmp/vkt`, four copies at once:
  `PAN_USE_KRAID=none PANVK_DVS=0 PANVK_KBASE_HEAP_CHUNKS=8,8 ./drawtest $PWD/check/libvulkan_panfrost.so 120 0.12 40`
- **Looks like:** the vertex queue hangs in the middle of a pass, all passes before it are finished, no GPU fault.
- **Ruled out:** waits that are too lazy (`PANVK_LAZY_SYNC=0` fails too), and the mistakes in the out-of-memory handler that 0052 to 0056 fixed.
  The notes for v0.1.0-dev24 called the loss much rarer and blamed passes that run ahead. Both were wrong.
- **Parked on 2026-12-14.** `driver/check.sh` requires the way games run to pass and only reports the other one.

## 3. Why a vertex shader must not depend on the fragment shader

- Patch 0044 removed vertex shader outputs that nobody reads. Most surfaces of a 3D game were black around midday, from v0.1.0-dev20 to
  v0.1.0-dev24. Patch 0057 keeps the outputs, and all scenes of its benchmark are right.
- **Not understood yet.** Giving 0 for values that are never written does not help, and neither does calculating positions exactly as written. Our
  tests with random shader pairs do not show the problem, so nothing but a game catches it. Next: a test that draws the same geometry twice with
  two fragment shaders and an equal depth test.

## 4. Slower than the stock driver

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
  Found after that: up to v0.1.0-dev21 the driver never gave freed memory back (patch 0048). That fits a game that runs out of memory after a while.
  Next: play pass 4 with v0.1.0-dev22 and look at the memory of the game and the slowest frames.
- Ruled out as causes of the drops by reading the code and with small tests: converting PC textures (already batched, no extra waits), and starting
  work without telling the kernel. Freezes of about 104 ms in `tools/stalltest.sh` come from two busy programs taking turns on the GPU.
- **Where pixel work is slow,** measured with `tools/pixeltest`, 120 full screen layers. Textures were the largest gap until patch 0034.

| Scene | Stock | v0.1.0-dev15 | v0.1.0-dev19 |
|---|---|---|---|
| four textures at once | 15.9 ms | 32.6 ms | 13.9 ms |
| textures read in a chain | 9.3 ms | 19.2 ms | 9.4 ms |
| reading constants | 2.1 ms | 9.1 ms | 9.1 ms |
| one render pass per layer | 5.5 ms | 9 to 15 ms | 5.4 ms |
| arithmetic | 6.8 ms | 8.3 ms | about 7.5 ms with v0.1.0-dev21 |

- **Hidden pixels:** skipped since v0.1.0-dev23 (patches 0049 to 0051). Three kinds still get shaded, where the phone's own driver skips them: shaders
  that write depth (22 ms against 5 in `TIME=60 KIND=3 tools/depthtest`), shaders that write the sample mask (`KIND=5`), and everything that Kraid
  compiled. Games rarely do the first two. Next: count pixel cycles in a game, with `PANVK_HSR=0` for comparison.
- **Too many pixels coloured?** In the first DirectX 11 game we run 87 million pixel threads per frame, the phone's own driver 33 million, with the same
  settings and the same triangles. It still runs much faster with ours. Next: find out which passes make the difference, first with `PANVK_HSR=0` and 1.
- **Threads per pixel shader:** 480 of 1104 pixel shaders of a 3D game need more than 32 registers and run with half the threads (606 before patch
  0032). Patch 0050 made it worse for 18 shaders and better for 5. Trying 1000 random instruction orders finds only about 20 more, so the rest needs changes before instruction ordering.
- **Render passes:** solved in the synthetic test with patches 0035 to 0038. A 3D game had 370 GPU interrupts and 93 cache flushes per frame with
  v0.1.0-dev12, stock 13 and 9. v0.1.0-dev25 has 6 and 15 in the same game.
- **Clip distances:** with patch 0059 a pixel shader only looks for them when the vertex shader writes them. Draws that do use them still cost extra
  loads and a discard, because the GPU has no hardware for it.
- `PAN_USE_KRAID` does not change a game's saved shaders, so a game keeps using the old ones. Runs compared that way prove nothing.
- **Coloured sprinkles** in pass 2 with v0.1.0-dev10 are gone with v0.1.0-dev11, checked on the screen in one run. Patch 0024 is the only change.
  Why running out of registers also damaged colours is not known, so a bug in the spill code may still be there.
- **Vertex work:** deferred vertex shading works since v0.1.0-dev13 (patch 0027) and makes the triangle test as fast as the phone's own driver. A
  3D game's benchmark went from 45 to 48 fps on average. Draws made by tessellation and geometry shaders do not use it yet, because the memory they read is used
  again too early.
- **Cache flushes:** patch 0030 flushes once for up to 16 command buffers in a submission instead of after each one.

## 5. The first draw with a geometry shader takes about 15 ms

- **Cause:** the shared work area of 64 MiB gets its memory piece by piece when the GPU first touches it, and each piece stops the GPU. It happens once
  per start of a game. `core.gs_side_effect_passthrough` measures exactly that, so it passes and fails around its limit. The gate keeps it as `fail`.
- Getting the memory before it is needed would fix it, but costs 64 MiB in every game that uses one geometry shader.
- `perf.tess_small_draw_cost` passed 6 of 6 times with v0.1.0-dev19, close to its limit. Small tessellated draws cost about 50 microseconds each.

## 6. Screen images are not compressed

- The grey screen is solved in v0.1.0-dev12 (patch 0025), checked on the real screen in an emulator with "Disable HW overlays" turned off.
  It works around the cause by asking for uncompressed images.
- The better fix for later is to find why the display cannot read our compressed images. Compression saves memory traffic and power, and the
  phone's own driver uses it.

## 7. Black rectangles in one scene of a DirectX 11 game (open, parked)

- **What:** at the start of one outdoor night scene, large black rectangles cover parts of the picture, with straight, stepped edges that follow
  the screen, not the scene. The same scene on the phone's own driver has none. v0.3.0 and v0.3.1-beta2/3 show it.
- **Ruled out, each in a game run that confirmed the switch reached the game:** BC textures (`PANVK_BC_BC1=etc2`, and BC emulation in the
  app so the driver gets no BC images), `PANVK_HSR=0`, `PANVK_LAZY_SYNC=0`, `PANVK_DVS=0`, `PANVK_LINK_VARYINGS=0` with a cleared shader cache,
  `PANVK_TESS_FUSE=0`, `PANVK_KBASE_MEM_GROUP=0`, the area limit of patch 0063 (`PANVK_DRAWN_XY=0`, patch 0066),
  `PANVK_DEBUG=noafbc`, and `PANVK_DEBUG=no_crc,implicit_others_inv,sync`. The last one also rules out timing between submissions: the
  fault is the same every time.
- **Not ruled out:** the layer limit of patch 0063 (`PANVK_DRAWN_LAYERS=0` makes passes without attachments too slow to load the game),
  the patches without switches, and the base driver.
- **Khronos CTS 1.4.7.2 found nothing related:** dynamic rendering (1738 pass, 0 fail of a 1931-case selection) and compute (612 pass, 0 fail).
- **Next, when picked up again:** a bisect that removes only speed and picture patches and keeps every crash fix. Removing all of 0031 to
  0062 at once makes the game crash before the scene, and many split points in 0007 to 0029 do not build without later patches.

## What we know about this GPU

Measured with small shaders on 2026-12-14, useful for the next compiler changes:

- It starts two instructions at once. That fails if both read a constant slot with the same parity (`u3` and `u5`, or `u3` twice). 96 multiply-adds take
  9.4 ms instead of 5.1. In the shaders of a 3D game only about 2% of the instructions are affected, so nothing is done about it yet.
- Waiting for the result of the instruction right before costs nothing, because other threads run meanwhile. Reordering instructions for that did not
  change any time.
- A shader that needs more than 32 registers runs with half the threads.
- A wait between two GPU queues that really has to wait goes through the control processor and costs about 50 microseconds.
- Memory in group 6 may use the system level cache, group 0 may not.
- The GPU counts the last entry of a command ring as unread until the next one starts.
- The kernel keeps the memory of unmapped buffers until request 81 (with value 0) tells it to let go.
- To skip hidden pixels below a draw that discards, three things are needed at once: `ATEST` early in the shader, the bits "can cull" and "can be culled"
  of the draw, and the prepass switched on for the render pass. Each one alone does nothing.
- The phone's own driver changes the stencil of discarded pixels when the depth test is `NEVER`. Ours does not, which is right.

## Not bugs

- `bc.bc1_decode` and `bc.bc3_decode` fail because PC textures are stored as ETC2 to save memory, which shifts some colours slightly.
  `PANVK_BC_MODE=exact PANVK_BC_AFRC=0` gives exact BC1 colours.
- A warm phone halves its GPU speed. Compare versions side by side before blaming a change.

## Rules that saved time

- Change the driver with `driver/edit.sh`, one patch per change. Check with `driver/check.sh`, once with `SWITCH=PAN_USE_KRAID=none`, which is how
  apps run it, and once with `=all`.
- Run a check several times before trusting one pass or one fail. Three "fixed" results here were luck.
- Write a test that fails first, then fix.
