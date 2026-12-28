# Roadmap

<!-- Written by progress/build.py. Edit progress/milestones.json instead. -->

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="progress/progress-dark.svg">
  <img alt="Progress per milestone, same numbers as below" src="progress/progress-light.svg">
</picture>

**41% overall** for v0.7.1. Every goal is a number that we measure. Its progress is how much of the way from the start to the goal is done, a milestone is the average of its goals. Something nobody measured yet counts as 0%.

This way of counting is new since 2026-12-24. Before, a goal counted only when it was finished, so percentages of older versions cannot be compared with these.

## M1 As fast as the phone's own driver: 58%

Every number of a frame is as low as on the phone's own driver.

| Goal | Start | Now | Goal | Progress | Version | How it is measured |
|---|---|---|---|---|---|---|
| GPU work per frame | 40.1 M cycles | **24.1 M cycles** | 15.4 M cycles | 64% | v0.7.1 | benchmark of a native 3D game, passes 0 to 3, one run per version, `tools/gpucount` and `tools/perframe.py` |
| Vertex work per frame | 15.2 M cycles | **4.9 M cycles** | 3.5 M cycles | 88% | v0.7.1 | benchmark of a native 3D game, passes 0 to 3, one run per version, `tools/gpucount` and `tools/perframe.py` |
| Pixel work per frame | 16.3 M cycles | **14 M cycles** | 10.4 M cycles | 38% | v0.7.1 | benchmark of a native 3D game, passes 0 to 3, one run per version, `tools/gpucount` and `tools/perframe.py` |
| Arithmetic instructions per frame | 46.2 M | **37.6 M** | 23.1 M | 37% | v0.7.1 | benchmark of a native 3D game, passes 0 to 3, one run per version, `tools/gpucount` and `tools/perframe.py` |
| Memory moved per frame | 427 MB | **382 MB** | 335 MB | 48% | v0.7.1 | benchmark of a native 3D game, passes 0 to 3, one run per version, `tools/gpucount` and `tools/perframe.py` |
| 300 small tessellated draws | 41 ms | **13.6 ms** | 5 ms | 76% | v0.6.2 | `tools/tesstest`, middle of three runs. Not steady: the GPU clock changes during the test, so one version takes between 9 and 20 ms. At full clock v0.6.4 takes 10.2 ms and the phone's own driver 3.7 |

## M2 Smooth frames: 60%

No frame that you notice, standing or walking.

| Goal | Start | Now | Goal | Progress | Version | How it is measured |
|---|---|---|---|---|---|---|
| Average speed in the benchmark | 39.2 fps | **56.7 fps** | 59.9 fps | 84% | v0.7.1 | benchmark of a native 3D game, passes 0 to 3, one run per version, `tools/gpucount` and `tools/perframe.py`. The game stops at about 60 |
| 99 of 100 frames in the benchmark are faster than | 37.1 ms | **26.1 ms** | 24.3 ms | 85% | v0.7.1 | benchmark of a native 3D game, passes 0 to 3, one run per version, `tools/gpucount` and `tools/perframe.py` |
| Fallout 4 standing, limit 40 fps: frames shown exactly on time | 54% | **84%** | 95% | 73% | v0.7.1 | time on the screen of every frame for 35 s, panel at 120 Hz. The value for v0.6.4 is a test build of v0.7.0 with its fix switched off. The value for v0.7.1 was taken with extra logging switched on |
| Fallout 4 walking for 60 s, limit 40 fps: slowest 5 seconds | not measured | **not measured** | 36 fps | 0% | - | not measured yet on a fixed way. First walks dropped to between 13 and 24 |

## M3 Little processor work: 50%

The driver leaves the processor to the game.

| Goal | Start | Now | Goal | Progress | Version | How it is measured |
|---|---|---|---|---|---|---|
| Update 4 uniform buffers | 286 ns | **18 ns** | 16 ns | 99% | v0.7.1 | `tools/calltest`, two runs |
| Begin and end a command buffer | 924 ns | **475 ns** | 49 ns | 51% | v0.7.1 | `tools/calltest`, two runs |
| Draw with a new pipeline | 371 ns | **392 ns** | 246 ns | 0% | v0.7.1 | `tools/recordtest`, two runs |

## M4 Stays fast when hot: 0%

A long session is as good as the first minute.

| Goal | Start | Now | Goal | Progress | Version | How it is measured |
|---|---|---|---|---|---|---|
| Fallout 4, limit 60 fps, phone at about 50 degrees | 43 fps | **43 fps** | 54 fps | 0% | v0.6.3 | one run, 60 fps while cool |
| Battery power at 60 fps, against the phone's own driver | not measured | **not measured** | 1x | 0% | - | not measured yet. Benchmark off the charger, both drivers on one day |

## M5 Right picture, no crashes: 57%

Every test passes and no fault is known in a game.

| Goal | Start | Now | Goal | Progress | Version | How it is measured |
|---|---|---|---|---|---|---|
| vktest checks that pass | 0 | **113** | 118 | 95% | v0.7.1 | vktest 1.39 has 119 checks, the GPU has no hardware for one of them |
| Picture faults found in games that are cured | 0 | **7** | 9 | 77% | v0.6.2 | cured: square patches, black dashes, lost colours, coloured dots, grey screen, black surfaces, missing sky. Open: flashes of pure colour with early vertex work, black rectangles in one scene |
| Games played for 30 minutes without a crash or freeze | 0 | **0** | 3 | 0% | v0.6.2 | not tried yet, our test runs last a few minutes |

Checks that do not pass yet: `eds3.polygon_mode` (unsupported), `bc.bc3_decode` (fail), `stage.tess_levels_per_invocation` (fail), `compat.texel_buffer_type_punning` (warn), `core.gs_side_effect_passthrough` (fail).

## M6 More games, more phones: 21%

It works for other people, not only here.

| Goal | Start | Now | Goal | Progress | Version | How it is measured |
|---|---|---|---|---|---|---|
| Windows games that work | 0 | **2** | 10 | 20% | v0.6.2 | works = gets in game, 30 fps or more on average, no known picture fault, no freeze. Today Fallout 4 and Fallout: New Vegas. Outlast 2 misses it for black rectangles, Batman for freezes |
| DirectX 12 games that work | 0 | **0** | 1 | 0% | v0.6.2 | the same rule, not tried yet |
| The heavy game of issue #1 | 9.7 fps | **12.4 fps** | 30 fps | 13% | v0.7.1 | logs of a tester on another phone, average. Settings and app version were not always the same |
| Phones with a test report | 0 | **2** | 4 | 50% | v0.6.2 | Oppo Find X9 and OnePlus Ace 6, both Mali-G1-Ultra |

## Finished earlier

Goals of the old list that were done.

| Goal | Proof |
|---|---|
| Builds from source with one command | driver/all.sh |
| Every build starts clean and replays our patches | driver/build.sh |
| Packages with a public name and version | driver/package.py |
| New shader compiler (Kraid) built in, no new test failures | driver/README.md |
| Tested builds are tagged | tag v0.1.0-dev3 |
| Screen buffers can be imported | patch 0001, tools/anbtest.c |
| Finished frames reach the screen | patch 0002, tools/anbtest.c |
| A 3D game starts and draws its scene | v0.1.0-dev3 |
| All GPU queues run in one shared group | patches 0005 and 0006, tools/stalltest.sh |
| Know where the GPU time goes, against stock | hardware counters, tools/gpucount |
| Full benchmark run on our own build, as the new baseline | v0.1.0-dev11: 58, 36, 40, 49 and 42 fps, 31 M GPU cycles per frame |
| Queues wait for each other on the GPU, without the CPU (6 interrupts per frame, 331 on g1fix2, stock 13) | v0.1.0-dev25, measured in a 3D game |
| At most 15 cache flushes per frame (15, 104 on g1fix2, stock 9) | v0.1.0-dev25, measured in a 3D game |
| Vertex stage under 6 M cycles per frame (was 15.2 M on g1fix2, stock 4.0 M) | v0.5.0-beta1: 5.7 M in a 3D game's benchmark, one run |
| Deferred vertex shading works | patch 0027, tools/drawtest.c: 10.6 ms down to 5.1 ms |
| PC textures use no more than 1.5 times their PC memory | tools/memtest.c: at most 1.08 times with v0.1.0-dev15 |
| Destroyed textures and buffers give their memory back | patch 0048, tools/leaktest.c |
| Screen images are compressed, without artifacts | patch 0003, tools/imagetest.c |
| Hidden pixels are skipped before shading, with correct pictures | patches 0049 to 0051, tools/depthtest.c: 22 ms down to 4 to 6 ms |
| CPU time per draw measured, against stock | tools/recordtest.c |
| Fallout: New Vegas plays (DirectX 9) | v0.3.0-beta2, 58 fps |
| Batman: Arkham Asylum plays (DirectX 9) | v0.3.0-beta2, as fast as the phone's own driver |
| Outlast 2 plays (DirectX 11) | v0.3.0-beta3, 44 to 60 fps, 10 on the phone's own driver |
| Works in GameNative and one more emulator | v0.3.1-beta4: Fallout 4 (DirectX 11) plays in Winlator Ludashi |
| Clear names and version numbers | driver/README.md |
| Install guide for our own builds | README.md, Install |
