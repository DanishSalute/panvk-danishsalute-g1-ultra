# Known issues

What still needs fixing, most important first. State of v0.7.1, 2026-12-28. Solved and outdated entries are removed before every release, see
[WORKFLOW.md](WORKFLOW.md#before-a-release). What each fix did is in [driver/README.md](driver/README.md).

## Warning: flashes of pure colour are possible in some programs

- **What:** single frames with bright yellow, red or blue areas. Since v0.5.2 (patch 0078) vertex work starts before the pixels
  of earlier render passes are done. That is faster, 13% more fps in Fallout 4, but an emulator showed these flashes with it.
- **Turn it off:** set `PANVK_VERTEX_AHEAD=0` for the program before it starts. Do this first if you are sensitive to flashing light.
- **Off by itself** in programs whose name starts with `dev.nxnative.` (flashes seen) or `dev.eldennative.` (same base, not tested), and when the driver
  cannot read the program's name. `PANVK_VERTEX_AHEAD=1` turns it on there too. The log says once what applies, `panvk: vertex ahead on (default)`
  or `off (known to flash: ...)`.
- **Seen without flashes:** short runs of Fallout 4, Fallout: New Vegas, a Batman game and a native 3D game, a few minutes each. Other programs can still flash. Please report them.
- **Cause not known.** Waiting for fragments stops the flashes; waiting for earlier vertex work or emptying the texture caches does not. Also ruled out:
  deferred vertex shading, linear images that are also buffers (patch 0058), fragment shaders that write memory, command buffers that do not know
  about waits of the one before, and geometry memory that is used again too early (`tools/aheadtest.c`).
- **Next:** find out whether the vertex stages read something too early or overwrite something too early.

## Dark dots in the shadows of an emulated game at a resolution scale of 0.75

- **What:** since v0.6.3, Zelda: Breath of the Wild in the emulator Peanuts can show rows of dark dots on sunlit ground.
- **Avoid it:** set the resolution scale to 1x. The picture was clean there and about as fast, 48 to 51 fps.
- **Cause:** the emulator, as far as we can tell. It keeps one half-size depth picture at the wrong size. In one run its log shows that size changing, with dots before
  the change and none after it, on the same driver. Why v0.6.2 was clean at 0.75 is not known, the likely reason is timing.
- `PANVK_KBASE_CACHED_COHERENT=0` goes back to the slower memory of v0.6.2. Whether the dots go away with it has not been tested.

## Tears of the Kingdom: broken picture in the Water Temple

- **Reported** with v0.6.3 on a second phone with the same GPU, in TOTKDroid 0.6.0-beta: large white areas, purple and pink blocks, broken geometry and
  10 to 15 fps, see [issue #13](https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/issues/13).
- **Not cured** by v0.6.4 with `PANVK_VERTEX_AHEAD=0`, so early vertex work is very likely not the cause.
- **Not known:** whether the driver or the emulator causes it. The phone's own driver has not been compared yet.

## Bioshock Infinite in Peanuts: nothing is drawn after the intro videos

- **Reported** on 2026-12-27, see [issue #15](https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/issues/15). The videos play, then the picture stays empty.
- **Seen in the log** (v0.6.4): the game stops sending frames when the last video ends. Sound goes on, there is no GPU error, and
  no draw of the game itself ever reaches the driver.
- **Not known:** whether the driver, the emulator or the game waits for something there. One suspect on our side is patch 0091, new in v0.6.4: the GPU now really waits for
  events that the processor sets.
- **Next:** the same place with the phone's own driver, and with the emulator's setting `DM_VK_EVENT_WAIT=2`.

## Batman: Arkham Asylum freezes for about 5 seconds

- **Seen** in one session with v0.5.2: three freezes of about 5.07 s each, and uneven frames near 30 fps. The log shows no GPU error.
- **Not known:** the cause, and whether v0.5.1, any version since v0.6.0 or the phone's own driver do it too.
- **Next:** the same place with `PANVK_VERTEX_AHEAD=0`.

## Uneven frames while walking in Fallout 4

- **What:** v0.7.0 makes the frames even while standing still. While walking the speed still drops below a limit of 40 fps, with hardly a difference
  to the version before.
- **Ruled out** in one walk: new shaders and the conversion of textures. **Suspected, not proven:** memory, Android reported that it was running low.

## Tessellated draws are slower than on the phone's own driver

- **Measured** with `tools/tesstest`, 300 draws per frame with one control point per patch. Patch 0068 made small draws
  about 3 times faster, patch 0070 large ones.

| Per frame | v0.3.1 | v0.4.0 | v0.4.1 | Phone's own driver |
|---|---|---|---|---|
| 300 draws of 32 patches, level 1 | 17 ms | 3.7 ms | same | 2 ms |
| the same, level 8 | 41 ms | 8 to 14 ms | same | 5 ms |
| 300 draws of 1 patch, level 8 | 41 ms | 5 ms | same | 1.5 ms |
| 5 draws in each of 60 render passes | 45 ms | 18 ms | same | 9 to 12 ms |
| 1 draw of 9600 patches, level 8 | 8 to 9 ms | 11 to 12 ms | 7 ms | 4 ms |
| 1 draw of 4096 patches, level 1 | - | 1.4 ms | 0.8 ms | 0.3 ms |
| the same, every 400th patch at level 64 | - | 14.5 ms | 1.9 ms | 0.5 ms |

- **In a game:** Fallout 4 with god rays, the same place: 8.1 M compute cycles per frame with v0.4.0, 3.0 M with v0.4.1, 2.0 M without god rays.
- **Slower than before:** 9600 patches that all have level 32 take about 10% longer than with v0.4.0.
- **What is left:** in small draws that run side by side, one thread still makes all triangles of a patch, and a batch ends at every barrier. Draws whose
  shaders write memory or that count statistics still use the old way. With high levels everywhere, drawing the triangles is the slow part, not making them.
- **May explain** [issue #1](https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/issues/1), a game that uses such draws and ran at 7 to 9 fps with v0.3.0 and at 12 to 14 since v0.5.0. Not
  proven, because its log does not say how many of its draws are tessellated.
- **Next:** share high levels between threads in small draws too, as patch 0070 does in large ones.

## Black rectangles in one scene of a DirectX 11 game (parked)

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

## PC (BC) textures are not exact

- The GPU cannot read BC textures, so they are converted. Since v0.3.1 BC1 and BC3 go to ASTC 4x4, with colours within a few levels.
- **BC3 alpha that varies inside a 4x4 block** only gets 4 levels and can be off by up to about 30 of 255. That is why `bc.bc3_decode` fails. On noisy alpha
  it is 9 dB worse than in v0.3.0. `PANVK_BC_BC3=etc2` brings the old way back.
- **BC4, BC5 and BC7** go to lossy formats too and fail the exact checks of the Khronos CTS.
- `PANVK_BC_MODE=exact PANVK_BC_AFRC=0` is exact, but a DirectX 11 game then needed 5.1 GB of GPU memory and nearly stopped.
- **Speed not settled:** that game ran at 37 fps with v0.3.1-beta4 on a warm phone and at 47 with v0.3.1-beta2 on a cooler one. Next: compare
  both at the same temperature.

## Slower than the phone's own driver in a native 3D game

- **Pixel work is the larger part.** Per frame with v0.5.0: 14.2 M pixel cycles against 10.5 M, 5.7 M vertex cycles against 4.0 M.
- **Small render passes:** one with a small draw costs about 27 us, 12 on the phone's own driver (`tools/passts`, 5x3 pixels). The queue for pixel work is
  the limit, not vertex work.
- **Render passes that load old depth:** since v0.6.0 only in tiles that are drawn to. There each costs one extra pixel thread per pixel, the phone's own driver none. 60 full screen passes: 9.1 ms against 7.5
  (scene 15 of `tools/pixeltest`). In the benchmark 25% of pixel threads look for hidden pixels, 8.5% on the phone's own driver, and patch 0071 hardly
  changed that. The game of [issue #1](https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/issues/1) has about 185 passes per frame. Next: find out how the phone's own driver loads depth.
- **Reading constants** in pixel shaders is the slowest part in `tools/pixeltest`: 3.8 ms against 1.1 on the phone's own driver (scene 4, 2026-12-21). Arithmetic takes about 7.5 ms
  against 6.8, textures and render passes are level.
- **Draws that leave some colour targets out** hide nothing behind them. In a test made for it a full screen pass takes 2.8 ms, 1.2 on the phone's own driver.
  How often games do that is not known. A test build with a fix brought nothing in the benchmark of a native 3D game. Next: try it in a heavier game.
- **Hidden pixels** still get shaded in three cases where the phone's own driver skips them: shaders that write depth (22 ms against 5 in
  `TIME=60 KIND=3 tools/depthtest`), shaders that write the sample mask (`KIND=5`), and everything that Kraid compiled. Games rarely do the first two.
- **Vertex work:** draws made by tessellation and geometry shaders do not use deferred vertex shading yet, because the memory they read is used
  again too early.
- **Frame drops** in the long pass 4 of the benchmark, up to 293 ms with v0.1.0-dev13, when Android ran low on memory. The memory fixes since then
  (patches 0028, 0029 and 0048) are not measured there yet.
- **Copying constants (UBOs) into fast slots before each draw:** g1fix2 does this, we do not. Measured on 2026-12-14 with g1fix2, one run each: the
  benchmark got faster with it turned off (`PANVK_UBO_PUSH=0`): 58, 38, 43, 52 and 46 fps against 45, 37, 36, 42 and 38. It saves 1 to 3 M pixel
  cycles per frame but costs 7 to 11 M vertex cycles. Only worth building for pixel shaders, and only if the copy does not slow the vertex stage.
- **Too many pixels coloured?** In the first DirectX 11 game we run 87 million pixel threads per frame, the phone's own driver 33 million, with the same
  settings and the same triangles. It still runs much faster with ours. Next: find out which passes make the difference, first with `PANVK_HSR=0` and 1.
- **Threads per pixel shader:** 480 of 1104 pixel shaders of a 3D game need more than 32 registers and run with half the threads (606 before patch
  0032). Patch 0050 made it worse for 18 shaders and better for 5. Trying 1000 random instruction orders finds only about 20 more, so the rest needs changes before instruction ordering.
- **Clip distances:** with patch 0059 a pixel shader only looks for them when the vertex shader writes them. Draws that do use them still cost extra
  loads and a discard, because the GPU has no hardware for it.

## The GPU is lost with 8 MB of geometry memory and early vertex shading (parked)

- **Seen:** `VK_ERROR_DEVICE_LOST`, only with both `PANVK_KBASE_HEAP_CHUNKS=8,8` and `PANVK_DVS=0`. How often depends on the state of the phone:
  the same build failed in 0 of 4, 8 of 100 and 16 of 16 runs within one day. Counting failures of one build alone proves nothing.
- **Games do not run like that.** With deferred vertex shading, which is the default, 8 MB passed 20 of 20 runs, and 64 MB with early shading 16 of 16.
  Draws made by tessellation and geometry shaders use early shading, but get up to 400 MB.
- **Reproduce** on the phone, in `/data/local/tmp/vkt`, four copies at once:
  `PAN_USE_KRAID=none PANVK_DVS=0 PANVK_KBASE_HEAP_CHUNKS=8,8 ./drawtest $PWD/check/libvulkan_panfrost.so 120 0.12 40`
- **Looks like:** the vertex queue hangs in the middle of a pass, all passes before it are finished, no GPU fault.
- **Ruled out:** waits that are too lazy (`PANVK_LAZY_SYNC=0` fails too), and the mistakes in the out-of-memory handler that 0052 to 0056 fixed.
- **Parked on 2026-12-14.** `driver/check.sh` requires the way games run to pass and only reports the other one.

## Geometry shaders and storage images do not work together reliably

- **Seen:** the `read_image_geometry` synchronization tests of the Khronos CTS fail every time. So do three tests where a geometry shader writes an image
  or a buffer that is read afterwards. All 22 still fail with v0.4.0-beta1. Reading the same image in a vertex or pixel shader works, and so does reading
  buffers in a geometry shader. No game is known to be affected.
- **Next:** look at how images are bound for geometry shaders, which run as compute work.

## `stage.tess_levels_per_invocation` fails

- A check that is new in vktest 1.39. Not looked into yet.

## Clipping is not done when a viewport has the same nearest and farthest depth

- **What:** in such a viewport, what lies in front of the near plane or behind the far plane is still drawn, at that one depth. Four tests of the Khronos CTS
  fail because of it, `inverted_depth_ranges.nodepthclamp_deltazero`, in v0.5.0 too.
- **Why it stays for now:** the driver keeps the exact depth instead, because older DirectX games draw their sky and menus like that. No game is known to be affected.

## The first draw with a geometry shader takes about 15 ms

- **Cause:** the shared work area of 64 MiB gets its memory piece by piece when the GPU first touches it, and each piece stops the GPU. It happens once
  per start of a game. `core.gs_side_effect_passthrough` measures exactly that, so it sits at its limit: it failed 10 of 10 times with v0.4.0-beta1, but passed in one of the two gate runs. The gate keeps it as `fail`.
- Getting the memory before it is needed would fix it, but costs 64 MiB in every game that uses one geometry shader.

## Depth bounds test ignored in some pipelines

- **What:** a pipeline that leaves all its depth and stencil state open until the draw gets no depth bounds test. DXVK makes such pipelines. Found by reading
  the source and counting: 0 of 1630 pipeline libraries of a game got the version with the test.
- **Who notices:** hardly anyone. DirectX 11 has no such test of its own, a game can only ask for it through extensions of graphics card makers.
- **Next:** nothing until a game shows it.

## The compiler crashes with very large arrays in one shader

- **What:** a shader that uses more than 32 KB of memory per thread and also needs more registers than there are crashes the compiler. Older versions do
  the same. Seen only with a test shader made for it, none of 1201 game shaders does that.
- **Not the same** as the crash with smaller arrays that patch 0097 fixes.

## Screen images are not compressed

- Patch 0025 asks for uncompressed images, because the display showed our compressed ones grey. Compression saves memory traffic and power, and the
  phone's own driver uses it. Next: find why the display cannot read ours.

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

- `eds3.polygon_mode` and `depth.bias_float` are `unsupported` in vktest, because the GPU has no hardware for them.
- Speckled shadows in an emulated game: the phone's own driver shows them too.
- `PAN_USE_KRAID` does not change a game's saved shaders, so a game keeps using the old ones. Runs compared that way prove nothing.
- A warm phone halves its GPU speed. Compare versions side by side before blaming a change.

## Rules that saved time

- Change the driver with `driver/edit.sh`, one patch per change. Once it works in a game, check with `driver/check.sh` and `SWITCH=PAN_USE_KRAID=none`, which is how
  apps run it. `=all` is only needed before a release or after a change to the shader compiler.
- Run a check several times before trusting one pass or one fail. Three "fixed" results here were luck.
- Write a test that fails first, then fix.
