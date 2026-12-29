# Own PanVK build

Base: Mesa 5a07217 plus zenithblue-oss/panvk-kbase-android at cf70e02 (its release tree, scripts/prepare-rc5-tree.sh).

- `Dockerfile`: build container (Ubuntu 26.04, NDK r29, Rust, LLVM 21)
- `all.sh plain kraid`: builds the container and the named variants. Results go to `out/`
- `clean.sh`: shows what the build takes on the disk and deletes old test builds. `all.sh` runs it after every build
- `build.sh`: runs inside the container. Starts from a clean base and applies `patches/` in order on every build
- `package.py kraid 0.1.0-dev2 <NDK folder>`: packs a driver with the switch wrapper
- `kraid` is the same tree with `-Dpanfrost-rust=true`. Kraid is only used when `PAN_USE_KRAID` is set (cs, fs, vs, internal, all)

To roll back a change, revert its commit (or remove its patch) and build again.

## Names and versions

| Where | Name |
|---|---|
| In the app's driver list | PanVK DanishSalute v0.7.1 (Mali-G1) |
| File | `panvk_danishsalute_v0.7.1_mali-g1.adpkg.zip` |
| Git tag and release | `v0.7.1` |

- **0.3.0**, the middle number: something new or clearly faster
- **0.2.1**, the last number: only fixes
- `-beta1` at the end: ready to try before a release
- **1.0.0:** five games look right and run without crashes, three of them Windows games through DXVK, the gate passes, and someone has tested it
  on a second phone

Every main version passes `check.sh` in both modes, a minor version after v0.6.0 a smaller part of it (see [WORKFLOW.md](../WORKFLOW.md)). v0.7.1 only had a short check and vktest. Each is looked at in a game before it is released. v0.1.0-dev1 to v0.1.0-dev25 were development
builds, before this rule. The v2.0.0-g1fix packages are faux123's driver with small fixes, not these builds, even if their number is higher.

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

- 0004: backport of Mesa ec7b2f32, an endless loop in the v14 tiler out-of-memory handler. It matters since 0006, which turns that handler on.

- 0005: on this phone, all queues of one kernel queue group share their control pages, with 16 bytes for each queue. The base wrote
  every queue's progress to the first slot, so queues 1 and 2 never saw their work. The driver now checks at startup whether the pages
  are shared.

- 0006: use one shared queue group on v14, now that it works. `PANVK_KBASE_TILER_IR=0` brings the old layout back.

- 0007: room for pushed combined image/samplers. Pushing more than 16 overwrote other memory. Crashed an emulator in v0.1.0-dev5.

- 0008: render passes give their geometry memory back. 0006 armed the out-of-memory handler but missed this half, so v0.1.0-dev5 lost the
  GPU in scenes with many triangles. Test: `../tools/drawtest.c`.

- 0009: stop replacing the geometry memory every few frames. Not needed since 0008, and slow.

- 0010: hand work to the GPU when the command ring is full, instead of waiting for it forever.

- 0011: keep earlier colours under a draw that does not write all of its images. They turned black before.

- 0012: an empty texture slot cleared the sampler next to it and kept the old texture, whose memory may be gone.

- 0013: jobs with different scratch memory sizes overwrote each other. 11 % of the jobs in `../tools/scratchtest.c` were hit. Same idea as
  Mesa 81db71cfba0, which fixed page faults in another app.

- 0014: removed, replaced by 0022. It asked for uncompressed screen images in one of two places only and had no effect in apps.

- 0015 to 0018: backports of Mesa 763ae2afa32, 4be8828efdb, 33e6787644a and 45ea3ed8ce6. Pixel shaders could read garbage back from scratch
  memory unless Kraid compiled them.

- 0019: close the files Android hands over with each screen image. One leaked per frame.

- 0020: draws that select a viewport or layer share one buffer. Each took its own, over 100 MB with a geometry shader.

- 0021: games attach one image to two color attachments and write through only one. The untouched one was stored over the drawing, so
  characters and ground lost their colours. Test: `../tools/aliastest.c`.

- 0022: ask for uncompressed screen images. Full screen frames were grey on the Find X9, because its display controller cannot show the
  compressed ones this driver draws. Turning on "Disable HW overlays" in Android's Developer options was a workaround; it must not be needed
  any more. `MESA_ANDROID_WSI_AFBC=1` allows compression again.

- 0023: count finished render passes. Only their start was counted, so after about 65535 passes the geometry memory stopped growing and scenes
  with many triangles took twice as long. Test: `WARM=700 ../tools/drawtest`.
- 0024: do not hoist shared code in vertex shaders. It ran large shaders out of registers: 459 vertex shaders of a 3D game had 9528 spills and
  30047 fills, and have 723 and 2508 now (g1fix2: 346 and 842). Test: `../tools/shaderstat.c`.
- 0025: ask for uncompressed screen images inside apps. There Android reads the usage from `vkGetPhysicalDeviceImageFormatProperties2` and never
  calls the two functions that 0022 changed, so 0022 had no effect. Test: `../tools/usagetest.c`.
- 0026: always log why the GPU was lost. The reason was stored and often never printed.

- 0027: deferred vertex shading, as on the phone's own driver. The varyings of hidden triangles are not computed any more. It needs a work buffer of
  6 pages per shader core and one more. A smaller one lets the GPU overwrite other memory without any error. Barriers after the vertex stages
  now wait for fragments too. Draws made by tessellation and geometry shaders, and vertex shaders that write memory, keep the early mode.
  `PANVK_DVS=0` turns it off. Test: `../tools/drawtest.c`, 1.8 million triangles took 10.6 ms per frame and take 5.1 ms, the phone's own driver 5.1 ms.
- 0028: do not give every small mip level its own 64 KiB tile. Each ASTC or ETC2 texture with mipmaps took about 500 KiB too much: a 256x256 ASTC 8x8
  texture needed 576 KiB and needs 56 now, the phone's own driver 22. Tests: `../tools/miptest.c` checks every block, `../tools/memtest.c` the sizes.
- 0029: the same waste in uncompressed textures. A 256x256 RGBA8 texture with mipmaps needed 804 KiB and needs 352 now, the phone's own driver 354.
- 0030: run up to 16 command buffers from one entry of the GPU's command ring. Each had its own entry on each of the three queues, with two cache
  flushes and an interrupt. 30 command buffers in one submission took 2.8 ms and take 1.4 ms. Test: `../tools/submittest.c`, which also fails when a
  cache flush is missing.
- 0031: keep the vertex attribute descriptors when a game only binds another descriptor set. Test: `../tools/recordtest.c`, 146 ns per draw down to 126.
- 0032: try other orders before giving up on 32 registers. A shader that needs more runs with half the threads. That was the case for 606 of 1104 pixel
  shaders of a 3D game, and 120 of those never needed more than 32.
- 0033: try several instruction orders when a shader needs many registers. With 0032: 486 pixel shaders with half the threads, 58 that spill (was
  142), and 145 of 459 vertex shaders with half the threads (was 224). Test: `../tools/regtest.py` and `../tools/regtest.c`, random shaders compared with
  the phone's own driver.
- 0034: let GPU memory use the chip's system level cache. The kernel sorts memory into groups, and only some may use that cache. The phone's own driver
  uses group 6, we used 0. Four textures at once in `../tools/pixeltest.c`: 32.6 ms down to 13.9, the phone's own driver needs 15.9.
  `PANVK_KBASE_MEM_GROUP=0` brings the old behaviour back.
- 0035: signals between our three GPU queues stay inside the GPU. Each one interrupted the phone's processor. An interrupt was pending 27.8% of the time
  in the render pass scene of `../tools/pixeltest.c`, now 0.4%.
- 0036: a queue no longer finishes all its own work before it waits for another one. Both 0035 and this were workarounds for separate queue groups,
  which 0006 replaced.
- 0037: skip the lists of timestamps when a command buffer has none.
- 0038: barriers only note what has to be waited for, and a queue waits when it gets work that needs it. Games put barriers for everything between render
  passes, and the GPU's small control processor was busy 79% of the time with waits nobody needed. 120 passes: 12.7 ms down to 5.4, the phone's own
  driver needs 5.5. `PANVK_LAZY_SYNC=0` brings the old behaviour back. Test: `../tools/synctest.c`, random chains of work compared with the processor.
- 0039: leave some room in the command ring. A completely full ring lost the GPU with 4096 command buffers in one submission, in up to 12 of 12 runs.
- 0040: the same as 0035 for draws with geometry and tessellation shaders.
- 0041: give both sides of a register copy the same register, so the copy disappears. 1.1% fewer instructions in the pixel shaders of a 3D game.
- 0042: put constants that one instruction needs together into one slot. An instruction can read one slot, and the other constant went through a register.
- 0043: 16-bit arithmetic for values that a shader marks as half precision. Phone games do that, the 3D game we test with does not.
- 0044: compile the vertex and pixel shader of a pipeline together: values nobody reads are not calculated, constant ones are not passed on.
  `PANVK_LINK_VARYINGS=0` turns it off. Test: `../tools/linktest.py` and `../tools/linktest.c`, random shader pairs compared with the phone's own driver.
- 0045: give slots to the constants that are used most. A sort compared addresses instead of counts, so it was luck which ones got a slot.
  All compiler patches since 0041 together, for the shaders of a 3D game: 3% fewer instructions in pixel shaders, 5% fewer cycles in vertex shaders.
- 0046: allow mapping memory twice, as the phone's own driver does. Fixes the check `compat.nested_map`.
- 0047: one comparison instead of a loop for every register in the command stream. Recording draws takes 7 to 14% less processor time.
- 0048: really give back freed memory. This phone's kernel keeps the pages of an unmapped buffer until the process ends, unless one more call follows.
  Up to v0.1.0-dev21 every texture and buffer that a game destroyed stayed in memory. `PANVK_KBASE_RELEASE=0` brings that back. Test:
  `../tools/leaktest.c` creates and destroys every kind of object: 200 rounds of one image left 576 MB behind, now nothing.
- 0049: three wrong rules about which pixels may be skipped because a nearer one covers them. One read a value before it was set, one took every
  shader with a discard for one with side effects, and one trusted Kraid, which does not report what the rules need.
- 0050: decide at the start of a shader which pixels it discards. Before, the GPU only knew at the very end.
- 0051: do not shade hidden pixels. 60 expensive layers on top of each other, with a shader that discards: 22 ms before, 4 to 6 ms now, the phone's own
  driver 6 to 7. It needs all three patches. `PANVK_HSR=0` turns it off. Test: `../tools/depthtest.c` compares random pictures with depth, stencil,
  blending, discards and counted pixels with the phone's own driver. All of them are the same.
- 0052 to 0056: backports of Mesa e90d5089, 75217eab, 0a65740a, c1584b1b and 141f953e. When geometry does not fit into memory, the GPU renders in
  parts. The code for that could return too early, skip a cache flush, use descriptors that were not written yet, and it changed the command
  buffer, so that one that is used again had the old scene behind the new one. Test: `../tools/resubmittest.c` with
  `PANVK_KBASE_HEAP_CHUNKS=8,8`, 3 of 6 pictures wrong before, none now. A GPU loss is left, see `../KNOWN-ISSUES.md`.
- 0057: a vertex shader comes out the same whichever pixel shader it is used with. 0044 removed the outputs nobody reads, and most surfaces of a 3D
  game were black around midday. 0044 still simplifies the pixel shader. No small test shows this yet, only a game, and why it
  happened is not known: giving 0 for values that are never written does not help, and neither does calculating positions exactly as written.
- 0058: vertex work waits for pixels that were drawn into a linear image, because that memory can also be read as a buffer. 0038 let it run ahead.
  Found while looking for coloured flashes in an emulator, which it does not fix, see 0062. A new command buffer now also knows that pixel shaders wrote memory
  in the one before it. Test: `NOSTORE=1 PANVK_DVS=0 ../tools/synctest.c`, v0.2.0 had 3 of 200 rounds wrong, with the patch 0 of 400.
- 0059: pixel shaders from pipeline libraries get a second version that does not look for clip distances. Without knowing the vertex shader, the
  first one has to read four more values and discard, which turns off the skipping of hidden pixels. The draw picks the right one. 60 hidden layers:
  13.3 ms before, 1.1 to 2.4 ms now, the same as whole pipelines. `PANVK_CLIP_ALT=0` turns it off. Test: `../tools/cliptest.c`.
- 0060: after a secondary command buffer, compute is set up again. If a game bound the same compute pipeline as before, the GPU ran whatever the
  secondary had left there, and hung. An old mistake in the base. Test: `SECOND=1 ../tools/synctest.c`, 14 of 260 rounds lost the GPU.
- 0061: vertex work also waits for render passes inside secondary command buffers. Found by reading the code, no test fails without it.
- 0062: vertex work waits for render passes again where the application asks for it. 0038 let it start early when its shader reads no images, and an
  emulator showed short flashes of pure colour. The exact cause is not known, see [KNOWN-ISSUES.md](../KNOWN-ISSUES.md). Waits are still bundled, and caches
  are only emptied when an image is read. `PANVK_VERTEX_AHEAD=1` brings the early start back.
- 0063: passes without attachments only cover what their draws can reach. DXVK uses the largest framebuffer the driver offers for shaders that only write
  memory, 65536 by 65536 pixels with 256 layers. The GPU walked over a billion empty tiles for each, 3.9 seconds, and a DirectX 11 game lost the GPU
  while loading. Now at most 7 ms, stock needs up to 88. An old mistake in the base, v0.2.0 has it too. Test: `../tools/emptytest.c`.
- 0065: BC1 textures go to ASTC 4x4 instead of ETC2, within 1.4 of 255 at 8 bits per pixel. Only BC1 RGB blocks that use the black of
  the 3-colour mode stay lossy. `PANVK_BC_BC1=etc2` brings ETC2 back. Host test: `../tools/bc1astc/run.sh`.
- 0066: switches for patch 0063, for finding faults: `PANVK_DRAWN_XY=0` covers the whole framebuffer area again, `PANVK_DRAWN_LAYERS=0`
  every layer (too slow for a game that asks for 256 layers). Defaults unchanged.
- 0067: BC3 textures go to ASTC 4x4 instead of ETC2 RGBA8, at the same 8 bits per pixel. Colour comes out within 1.4 of 255 where alpha
  is the same in the whole block, within about 4 otherwise; ETC2 was up to 75 off. Alpha that varies in a block gets 4 levels instead
  of 8: on noisy alpha 9 dB worse than EAC, on smooth alpha a few levels. `PANVK_BC_BC3=etc2` brings ETC2 back. Host test:
  `../tools/bc1astc/run.sh`, which compares both against the exact decode.
- 0068: the compute steps of up to 24 small tessellated draws run side by side, each draw with its own part of one work area. Before, every draw ran 4 or 5
  steps that waited for each other, and the next draw waited for all of them. 300 draws of 32 patches: 41 ms before, 8 to 14 now, the phone's own driver
  5. Indirect draws, draws that do not fit into a work area, conditional rendering, geometry shaders and transform feedback keep the old way.
  `PANVK_TESS_BATCH=0` turns it off. Also fixes the check `perf.tess_small_draw_cost`. Tests: `../tools/tesstest.c` for the time, `../tools/tessrandom.c` compares random pictures with and without it.
- 0069: waiting for the GPU gave up after 10 seconds and reported a lost device, even if work was still being finished. Now the 10 seconds count from the
  last progress. Test: `BURST=300 PANVK_TESS_BATCH=0 ../tools/tessrandom <driver> 1 41`, v0.3.1 failed 25 of 25 times.
- 0070: large tessellated draws run in one go. They were cut into pieces of about 480 patches, because every patch reserved memory for the highest level,
  and each piece waited for its slowest patch, whose triangles one thread made alone. Now up to 8192 patches share the memory, what does not fit goes to
  the next piece, and up to 64 threads share a patch with a high level. 4096 patches with every 400th at level 64: 14.5 ms before, 1.9 now, the phone's
  own driver 0.5. Shaders that write memory and pipeline statistics keep the old way. A draw of 9600 patches that are all at level 32, 20 million
  triangles, is about 10% slower. `PANVK_TESS_CHUNK=0` turns it off. Tests: scenes 8 and 9 of `../tools/tesstest.c`, `BIG=1 ../tools/tessrandom`.
- 0071: no search for hidden pixels in render passes with one or two small draws that can discard. The GPU ran such a pixel shader twice for nothing. 60 full
  screen passes: 13.4 ms before, 10.3 now. The phone's own driver also leaves it out with one or two draws. Passes that load old depth and do not
  discard keep it, they are faster with it. `PANVK_HSR_FEW_DRAWS=0` turns it off. No effect on shaders that Kraid compiled. Test: scenes 13 to 18 of
  `../tools/pixeltest.c`. In a 3D game it hardly changed how much is searched.
- 0072: vertex shaders with a loop or a branch did their work twice. Each shader runs once for positions and once for everything else, and the part that is
  not needed was only removed from shaders without control flow. 121 of 459 vertex shaders of a 3D game are affected, all 459 together have 42% fewer
  instructions. No switch. Test: `../tools/linktest.py`, half of its vertex shaders have a loop and a branch now. It checks the results, not the speed.
- 0073: a blended draw could delete what is below it when only the blend constants changed. Whether a draw hides what is below was only decided again when
  other state changed. Test: scene `constants` of `../tools/blendtest.c`.
- 0074: an event was set or reset right away, while the draws before it were still running, if no later stage was named. DXVK does that for games that ask how
  far the GPU is, and they could then overwrite data in use. Test: `EVENT=1 ../tools/hosttest`.
- 0075: a sky exactly on the far plane (z = w) had holes that changed with the direction of the camera. z * (1/w) could be one step above 1.0, and the GPU
  removes what is behind the far plane. One more step in the vertex shader makes it exactly 1.0. Test: `../tools/fartest.c`, 25 of 600 pictures with
  holes before, now single pixels in 2, as on the phone's own driver.
- 0076: a queue without work no longer signals after every secondary command buffer and nobody waits for it. A recorded frame of Fallout 4 takes 3 to 5%
  less time. `PANVK_SEC_SYNC=0` turns it off.
- 0077: a secondary command buffer that continues a render pass no longer claims that it wrote a linear image. Without it `PANVK_VERTEX_AHEAD=1` had no effect
  in DirectX 11 games. With it vertex and pixel work overlap: 13% more fps in Fallout 4 at the same GPU clock. The switch still shows coloured flashes in an
  emulator, see [KNOWN-ISSUES.md](../KNOWN-ISSUES.md).
- 0078: vertex work starts early by default. It still waits in programs known to flash, and when the program's name cannot be read. `PANVK_VERTEX_AHEAD=0` or
  `=1` always wins. One log line says which case applies.
- 0079: old depth is only loaded in tiles that are drawn to. Before, every pass that keeps its depth loaded it in all tiles. A small draw with depth takes
  about a half to a third of the time. No gain with uncompressed colour targets. `PANVK_ZS_PRELOAD_ALWAYS=1` brings the old way back. Test:
  `../tools/zsloadtest.c`.
- 0080: a pass without draws that only resolves a picture with several samples did nothing, the target kept its old content. Test: `SAMPLES=4 NODRAW=1` in
  the same tool.
- 0081: a resolve of a part of a picture could change pixels just outside that part. Test: `SAMPLES=4 PARTIAL=1` in the same tool.
- 0082: a pass that only clears no longer prepares for running out of geometry memory. A pass of 5x3 pixels: 17.5 to 15.0 us.
- 0083: a barrier before a pass no longer clears the texture caches, the pass does that itself when it starts. The only source for that is a comment in Mesa.
  Small passes that wait for the one before take 0.77 to 0.91 of the time. `PANVK_FRAG_INVAL=1` brings the old way back. Test: `../tools/stalecache.c`, not
  covered there: geometry and tessellation, secondary command buffers, depth and compressed formats.
- 0084: compute shaders with small workgroups run much faster. The GPU may put the threads of several workgroups into one warp of 16, but our driver lost that
  permission while compiling, so with one thread per workgroup 15 of 16 lanes stayed empty. Same fix as Mesa cf98950a3f. In `../tools/threadtest.c`: 261 to
  23 ms with one thread per workgroup (19 on the phone's own driver), 67 to 23 with 2x2, 34 to 23 with 8x1. Workgroups of 16 and more take the same time as
  before. `PANVK_CS_MERGE=0` turns it off. No gain in a game is measured yet.
- 0085: backport of Mesa 087e1fe4e6, needed where 0084 is used.
- 0086: shaders that would notice the merging are left alone: shared memory without a barrier, subgroup masks, derivatives, cooperative matrices. Before
  this patch the compiler did merge the first three, seen in compiled shaders. A library that merges where it must not gives wrong values in the test. Mesa
  itself has closed the shared memory gap since (b237565114). Not covered by a test on the phone: masks, derivatives, matrices.
  Tried and left out: Mesa a0d593804d (larger compute tasks). Arithmetic in workgroups of 64 gets 25% faster, but copying a large buffer takes 1.5 to 2 times
  as long.
- 0087: the buffer that carries vertex positions to the tiler has 128 KiB instead of 64, on v14 only. In Fallout 4 it was full for 57% of the
  tiler's time, now 21%. In the same place: 10 to 17% fewer tiler cycles and about 2.5% fewer GPU cycles per frame (one pair of runs). 256 KiB was not
  better. With 512 KiB and more nothing is drawn, the reason is not known. `PANVK_GEOM_BUF_KB=64` brings the old size back.
- 0088: memory that the processor maps as cached (command buffers, descriptors, HOST_CACHED memory) is allocated so that the GPU looks into the
  processor's caches, so nothing has to be flushed after a write. Updating a descriptor set with 4 uniform buffers takes 16 ns instead of 286, begin
  and end of a command buffer 502 instead of 924. The GPU is as fast as before in the tests. Only when the kernel reports a coherent GPU and keeps
  the flag, otherwise as before. `PANVK_KBASE_COHERENT_POOLS=0` turns it off. No game measured yet.
- 0089: a fourth memory type that is cached and coherent. Emulators ask for it first. Without it they took memory that the processor reads very
  slowly when it is mapped at an address of their choice: 256 bytes in 925 ns, now 7. Zelda: Breath of the Wild in Peanuts, standing still at the
  same spot: 26.6 fps before, 30.3 with this patch, which is the limit set there. DXVK 3.0 and newer puts all mapped memory into this type, no such
  game is measured yet. Offered only when the kernel passes a test at the start. `PANVK_KBASE_CACHED_COHERENT=0` turns it off.
  Known issue: Zelda can show dark dots in the shadows at a resolution scale of 0.75 in the emulator, at 1x the picture is clean, see [KNOWN-ISSUES.md](../KNOWN-ISSUES.md).
- 0090: `vkSetEvent` and `vkResetEvent` make sure that everything the processor wrote before is visible before the event changes. The GPU may already
  wait for the event, and no submit follows that would do it. Found by reading the source, no fault seen in a test.
- 0091: `vkCmdWaitEvents` with the host as its only first stage waited for nothing, so the GPU ran on before the processor had set the event. Emulators
  use this form. In `tools/hosttest` (EVENT=5, DELAY=20) all 10 frames were wrong before and none after, with cached and with uncached memory. A program
  that never sets its event now hangs until the time limit, as Vulkan allows. Zelda: Breath of the Wild in Peanuts ran with it for four minutes, about as fast as before.
- 0092: a thread that waits for the GPU could sleep up to 20 ms too long, because another thread had taken the notification. Now one thread reads the
  notifications and wakes all others. In `tools/waittest` with 3 waiting threads 28 to 60% of the waits were more than 5 ms late before (up to 28 ms), none
  after (at most 2.8 ms). `PANVK_KBASE_ONE_READER=0` brings the old way back. In Fallout 4,
  standing still with a limit of 40 fps, 88% of the frames came exactly on time instead of 54%, and none took more than 40 ms instead of 12%.
- 0093: a texture read takes its handle as one pair of constants. The two halves of a constant handle rarely ended up side by side, so both were copied to
  registers before every read. Now they get one slot together. The benchmark of a native 3D game needs about 8% fewer arithmetic instructions, but is not faster.
  `BIFROST_MESA_DEBUG=notexfau` brings the copies back.
- 0094: 32 vertex buffers and vertex inputs instead of 16. DXVK binds up to 32 without looking at the limit. The driver wrote past its list then, and
  inputs from 16 on read wrong data. In `tools/attribtest` every picture with 17 or more inputs was completely wrong before. Now all are exact, with 1 to
  32 inputs, instances, indirect draws and geometry shaders. A draw costs the processor the same as before.
- 0095: `PANVK_PASS_STATS=<seconds>` writes a table for one frame to the log every so many seconds: size, targets, vertex time, pixel time and waiting time of
  each render pass, most expensive first. For programs that never present, `PANVK_PASS_STATS=<seconds>,<submits>` sets the length of a frame. Off by
  default. With a table every 0.2 seconds a tiny render pass takes 52 to 58 us instead of 50 to 53, large ones cost the same. Used in Fallout 4.
- 0096: at the end of every render pass the driver waits until the geometry is ready, and a barrier right after it asked the GPU to wait for the same thing
  again. The driver now remembers the first wait. 20 small passes with a barrier each take 0.69 ms instead of 0.94 (6 runs each). In a recorded Fallout 4
  frame 49 of 104 such waits go away, which should be less than half a millisecond. No gain in fps was seen in a game.
- 0097: a fault of our own patch 0032. For a shader that needs more registers than there are, the compiler counted registers with numbers that were memory
  offsets by then, and could write past the end of its lists. A test shader with an array of 512 numbers crashed the compiler, now it compiles. 1201 game
  shaders compile to exactly the same code as before.
- 0098: a fault of the base driver. A vertex shader that fills a list of more than 256 bytes with constants and also reads from it with a variable index lost
  the constants, and all outputs got the same wrong value. None of the 1201 game shaders does that. With this patch all of them also compile with every
  assert switched on, to the same code as before.

With the screen off the phone dozes and the GPU runs about four times slower. Heavy tests then run into their time limit and look like a hang. Keep the
screen on while testing.

Screenshots are not proof of a clean picture, they go through the GPU and the screen does not. Look at the screen.

`tools/drawtest.c`, 1.8 million triangles per frame in two passes: about 109 ms per frame with v0.1.0-dev5, 11 ms with v0.1.0-dev6 and
with g1fix2.

BC textures: the GPU cannot read them, so they are converted. BC1 and BC3 go to ASTC 4x4 since patches 0065 and 0067, before that to ETC2. `bc.bc1_decode`
passes, `bc.bc3_decode` still fails because of its alpha. `PANVK_BC_MODE=exact PANVK_BC_AFRC=0` gives exact colours and needs more memory.
Tried as the default on 2026-12-15 (patch 0064, reverted): a DirectX 11 game went from about 650 MB to 5.1 GB of GPU memory, Android
ran out of memory and the game dropped to a few frames per second. Exact colours need a format the GPU reads at 8 bits per pixel or less.

## Solved: stalls of up to 1.3 seconds

In a game, presenting waited for our frame fence while the GPU was idle. The base used a separate kernel queue group for each GPU queue
(vertex, fragment, compute) on v14. The kernel parks and resumes each group on its own, and a frame waits for the slowest one.

Four runs each of `swaptest` (200 frames, 40 clears per frame) with g1fix2 as the busy program:

| Driver | Average frame | Slowest frame |
|---|---|---|
| separate groups (v0.1.0-dev4 layout) | 91 to 161 ms | 1301 ms |
| one shared group (v0.1.0-dev5) | 1.3 to 2.4 ms | 103 ms |
| g1fix2 | 6.1 to 7.5 ms | 303 ms |

The stalls have not been measured in a game yet.

## Versions

| Version | What changed | Known state |
|---|---|---|
| v0.1.0-dev2 | patch 0001 | crashes when an app shows its first frame, do not use |
| v0.1.0-dev3 | patch 0002 | starts and draws a 3D game, but with artifacts and stalls. Not usable yet |
| v0.1.0-dev4 | patch 0003 | clean picture in screenshots of a 3D game, but stalls of up to 1.3 seconds. Not usable yet |
| v0.1.0-dev5 | patches 0004 to 0006 | passes the gate, long stalls gone in the stall test, but a 3D game lost the GPU (VK_ERROR_DEVICE_LOST) after 86 seconds. Do not use |
| v0.1.0-dev6 | patches 0007 to 0011 | a 3D game still lost the GPU (read from address 0x10000000), an emulator's picture was grey on the screen. Do not use |
| v0.1.0-dev7 | patches 0012 to 0018 | first 3D game run without a lost GPU, about 44 fps, but the phone ran out of memory after a minute |
| v0.1.0-dev8 | patches 0019 and 0020, 0014 removed | first full run of a 3D game's benchmark, no crash: 53, 22, 26, 49 and 26 fps. g1fix2 does about 43, 37, 37, 42 and 40. An emulator's picture is still grey on the screen |
| v0.1.0-dev9 | patches 0021 and 0022 | passes the gate without Kraid, the run with Kraid was not finished. Can lose the GPU when geometry memory runs out, see `../KNOWN-ISSUES.md`. Not yet run in a game |
| v0.1.0-dev10 | patch 0023 | passes the gate without Kraid. With Kraid, the same vktest results as the baseline. Scenes with many triangles no longer drop to half speed after 65535 render passes. A 3D game's benchmark finishes at 51, 22, 26, 49 and 23 fps, the same as v0.1.0-dev8, with coloured sprinkles in one scene |
| v0.1.0-dev11 | patch 0024 | passes the gate with and without Kraid. A 3D game's benchmark: 58, 36, 40, 49 and 42 fps, against 51, 22, 26, 49 and 23 with v0.1.0-dev10, and the coloured sprinkles are gone |
| v0.1.0-dev12 | patch 0025 | passes the gate without Kraid. With Kraid one stress check failed, which also fails at random with v0.1.0-dev11. The grey screen in an emulator is gone, with "Disable HW overlays" turned off, and characters and ground have their colours |
| v0.1.0-dev13 | patches 0026 and 0027 | passes the gate without Kraid. Scenes with many triangles draw twice as fast in our test. A 3D game's benchmark: 60, 41, 44, 51 and 46 fps |
| v0.1.0-dev14 | patch 0028 | passes the gate without Kraid. Textures with mipmaps take up to ten times less memory. Not yet run in a game |
| v0.1.0-dev15 | patch 0029 | passes the gate without Kraid. Almost all kinds of images now take about as much memory as on the phone's own driver. Not yet run in a game |
| v0.1.0-dev16 | patch 0030 | passes the gate without Kraid. Many small command buffers take half the time. Not run in a game |
| v0.1.0-dev17 | patches 0031 to 0033 | passes the gate without Kraid. 120 pixel shaders and 79 vertex shaders of a 3D game now run with all threads. Not run in a game |
| v0.1.0-dev18 | patch 0034 | passes the gate with and without Kraid. Reading textures is twice as fast, as fast as on the phone's own driver. Not yet run in a game |
| v0.1.0-dev19 | patches 0035 to 0040 | passes the gate with and without Kraid. Frames with many render passes no longer wait for nothing, and 4096 command buffers at once no longer lose the GPU. Not yet run in a game |
| v0.1.0-dev20 | patches 0041 to 0045 | passes the gate with and without Kraid. Shaders are shorter. Not yet run in a game |
| v0.1.0-dev21 | patches 0046 and 0047 | passes the gate with and without Kraid. Recording draws is cheaper, memory can be mapped twice. Not yet run in a game |
| v0.1.0-dev22 | patch 0048 | passes the gate with and without Kraid. Destroyed textures and buffers no longer stay in memory. Not yet run in a game |
| v0.1.0-dev23 | patches 0049 to 0051 | passes the gate with and without Kraid. Pixels hidden by nearer ones are no longer shaded, also below leaves, fences and hair. Not yet run in a game |
| v0.1.0-dev24 | patches 0052 to 0056 | **do not use**, like v0.1.0-dev20 to v0.1.0-dev23: most surfaces of a 3D game are black around midday (patch 0044). Passes the gate |
| v0.1.0-dev25 | patch 0057 | passes the gate with and without Kraid. All scenes of a 3D game's benchmark look right, also on the real screen: 60, 45, 47 and 54 fps in passes 0 to 3, v0.1.0-dev13 had 59, 41, 42 and 49. The long pass 4 was not played to its end |
| **v0.2.0** | none | the first release. The same driver as v0.1.0-dev25 under its new name. An emulator shows short flashes of pure colour with it |
| v0.3.0-beta1 | patches 0058 to 0061 | passes the gate with and without Kraid. Not released: the flashes in an emulator are still there |
| v0.3.0-beta2 | patch 0062 | passes the gate with and without Kraid. No flashes in the emulator any more. A 3D game's benchmark: 57, 38, 49 and 58 fps in passes 0 to 3, v0.1.0-dev25 had 60, 45, 47 and 54 on a phone that was 3 degrees cooler. One run each, no errors. A DirectX 11 game loses the GPU while loading, so not released |
| v0.3.0-beta3 | patch 0063 | a DirectX 11 game loads and runs at 44 to 60 fps, 10 on the phone's own driver in the same scene, at 4.5 times the speed for the same GPU clock. Passes the gate with and without Kraid |
| **v0.3.0** | none | the same driver as v0.3.0-beta3 under its release name |
| v0.3.1-beta2 | patch 0065 | BC1 to ASTC. Passes the gate with and without Kraid. In a DirectX 11 game GPU memory stays at 2.3 GB on average (exact BC decode, tried and reverted, needed 5.1 GB) |
| v0.3.1-beta4 | patches 0066, 0067 | BC3 to ASTC, switches for 0063. Passes the gate with and without Kraid. A DirectX 11 game looks right to the user. 37 fps median in the second run on a warm phone (thermal status 2), against 47 for beta2 earlier on a cooler phone: not yet known whether BC3 to ASTC or the heat costs the difference. 2.3 GB GPU memory on average |
| **v0.3.1** | none | the same driver as v0.3.1-beta4 under its release name. A second DirectX 11 game plays in Winlator, and an emulated game runs without a lost GPU |
| v0.4.0-beta1 | patches 0068 and 0069 | small tessellated draws are about 3 times faster. Passes the gate with and without Kraid, and the tessellation tests of the Khronos CTS ran without a failure with patch 0068 (847 pass, as with v0.3.1). Fallout 4 ran on it |
| **v0.4.0** | none | the same driver as v0.4.0-beta1 under its release name |
| v0.4.1-beta1 | patch 0070 | large tessellated draws, as god rays use them, are up to 8 times faster in our test. Passes the gate with and without Kraid, and the tessellation tests of the Khronos CTS without a failure (847 pass). Fallout 4 with god rays in the same place: 30.1 million GPU cycles per frame instead of 36.6 in v0.4.0-beta1 (29.3 without god rays), which is about a fifth more frames at the same GPU speed |
| **v0.4.1** | none | the same driver as v0.4.1-beta1 under its release name |
| v0.5.0-beta1 | patches 0071 and 0072 | vertex shaders with loops or branches no longer do their work twice. Winlator's GPU test: geometry 1326 to 1818 fps, balanced 1672 to 1984. A 3D game's benchmark: 59, 57, 57, 60 and 56 fps, about 5% less GPU work per frame than v0.3.0-beta2. Passes the gate with and without Kraid, and 1799 shader tests of the Khronos CTS without a failure, mostly vertex shaders with loops, branches and array access |
| **v0.5.0** | none | the same driver as v0.5.0-beta1 under its release name |
| v0.5.1-beta2 | patches 0073 to 0075 | no more holes in the sky of Fallout 4 in our tests, steady in a first game run. A recorded frame takes the same GPU time as with v0.5.0 (17.1 ms, three rounds in turn). Passes the gate with and without Kraid. Khronos CTS, depth and clipping: 1655 pass, 4 fail, the same 4 as with v0.5.0 |
| **v0.5.1** | none | the same driver as v0.5.1-beta2 under its release name |
| v0.5.2-beta1 | patches 0076 and 0077 | passes the gate without Kraid. Fallout 4 looks right, an emulator shows no flashes with the default settings. A recorded frame takes about 6% less time than with v0.5.1 |
| v0.5.2-beta4 | patch 0078 | vertex work starts early by default, 13% more fps in Fallout 4. Short runs of Fallout 4, a native 3D game, Fallout: New Vegas and Batman without flashes, Batman froze three times for about 5 seconds. Passes the gate with and without Kraid |
| **v0.5.2** | none | the same driver as v0.5.2-beta4 under its release name |
| v0.6.0-beta2 | patches 0079 to 0083 | less work for passes with old depth and for very small passes, two fixes for resolves. Passes the gate with and without Kraid. A two minute run of Fallout 4 looks right: 51 to 60 fps, about 38 once the phone is hot. Speed and memory not compared with v0.5.2 in a game |
| **v0.6.0** | none | the same driver as v0.6.0-beta2 under its release name |
| v0.6.1-beta1 | patches 0084 to 0086 | compute shaders with fewer than 16 threads per workgroup are up to 11 times faster, larger ones the same. Passes the small gate (random waits, shaders, links, tessellation, old texture data, scratch memory, compute, vktest) without Kraid. A run of Fallout 4 of two and a half minutes looks right, fps as with v0.6.0. No gain in a game measured |
| **v0.6.1** | none | the same driver as v0.6.1-beta1 under its release name |
| v0.6.2-beta1 | patch 0087 as a test build | the size of the position buffer can be chosen, 64 KiB by default. Fallout 4 ran on it with 64 and 128 KiB |
| v0.6.2-beta2 | patch 0087 | position buffer of 128 KiB by default. Passes the gate without Kraid. Fallout 4 looks right |
| **v0.6.2** | none | the same driver as v0.6.2-beta2 under its release name |
| v0.6.3-beta2 | patches 0088 and 0089 | much less processor time per frame in programs that write a lot of memory. Passes a short gate without Kraid. Ran in Zelda and Fallout 4 |
| **v0.6.3** | none | the same driver as v0.6.3-beta2 under its release name |
| v0.6.4-beta1 | patches 0090 and 0091 | the GPU waits for events that the processor sets. Passes the gate without Kraid. Ran in Zelda |
| **v0.6.4** | none | the same driver as v0.6.4-beta1 under its release name |
| v0.7.0-beta1 | patch 0092 | waits for the GPU end on time, so frames come more evenly. Passes the gate with and without Kraid. Ran in Fallout 4 and the benchmark of a native 3D game |
| **v0.7.0** | none | the same driver as v0.7.0-beta1 under its release name |
| v0.7.1-beta2 | patches 0093 to 0098 | 32 vertex inputs, two fixes in the shader compiler, a repeated wait less per render pass, a table of the cost of each pass. Passes a short check (screen, waits, shaders, vertex inputs, blending, all of vktest), the full gate was not run. Ran in Fallout 4, Skyrim and the benchmark of a native 3D game |
| **v0.7.1** | none | the same driver as v0.7.1-beta2 under its release name. The switch wrapper also accepts `BIFROST_` switches |
