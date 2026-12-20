# Roadmap

<!-- Written by progress/build.py. Edit progress/milestones.json instead. -->

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="progress/progress-dark.svg">
  <img alt="Progress per milestone, same numbers as the table below" src="progress/progress-light.svg">
</picture>

**50% overall** for v0.5.0-beta1: the plain average of the milestones. It counts finished goals, not time. The goals left are mostly the harder ones.

| Milestone | Progress | Done when |
|---|---|---|
| M1 Build our own driver | 100% (5 of 5) | Anyone can build the driver from source and undo any change. |
| M2 Run a game cleanly | 57% (4 of 7) | A 3D game starts, looks right, and keeps running. |
| M3 Pass the driver tests | 95% (113 of 118) | Every vktest check the GPU supports passes. |
| M4 Keep the GPU busy | 80% (4 of 5) | The GPU always has work while a frame is drawn, as on the stock driver. |
| M5 Speed up the vertex stage | 33% (2 of 6) | Vertex work costs no more than on the stock driver. |
| M6 Use less memory | 60% (3 of 5) | Games fit in memory, and each frame moves no more data than on the stock driver. |
| M7 Speed up pixels and shaders | 20% (1 of 5) | Pixel work costs no more than on the stock driver. |
| M8 Cut the CPU cost | 33% (1 of 3) | The driver leaves the processor to the game. It matters most for PC games. |
| M9 Smooth frames | 0% (0 of 3) | The benchmark game holds 60 fps, and the slow frames are hard to notice. |
| M10 Run cool | 0% (0 of 4) | The same frame rate for no more power than the stock driver. |
| M11 Run PC games | 80% (4 of 5) | Windows games run through DXVK on our own build. |
| M12 Release it for others | 40% (2 of 5) | Someone else can install it, and report problems usefully. |

## M1 Build our own driver: 100%

Anyone can build the driver from source and undo any change.

| Goal | Status | Proof |
|---|---|---|
| Builds from source with one command | Done | driver/all.sh |
| Every build starts clean and replays our patches | Done | driver/build.sh |
| Packages with a public name and version | Done | driver/package.py |
| New shader compiler (Kraid) built in, no new test failures | Done | driver/README.md |
| Tested builds are tagged | Done | tag v0.1.0-dev3 |

## M2 Run a game cleanly: 57%

A 3D game starts, looks right, and keeps running.

| Goal | Status | Proof |
|---|---|---|
| Screen buffers can be imported | Done | patch 0001, tools/anbtest.c |
| Finished frames reach the screen | Done | patch 0002, tools/anbtest.c |
| A 3D game starts and draws its scene | Done | v0.1.0-dev3 |
| No artifacts on screen | In progress | A 3D game looks right since v0.1.0-dev25. An emulator has no flashes of pure colour any more with v0.3.0-beta2. Windows games still to be looked at |
| All GPU queues run in one shared group | Done | patches 0005 and 0006, tools/stalltest.sh |
| No frame waits more than 50 ms on a fence in a game (was up to 1311 ms on v0.1.0-dev4) | In progress |  |
| 30 minutes without a crash | To do |  |

## M3 Pass the driver tests: 95%

Every vktest check the GPU supports passes.

113 checks pass. The target is 118: vktest 1.39 has 119 checks, and the GPU has no hardware for one of them. With 1.36, 107 of 108 passed on g1fix2, the best result on this GPU. These don't pass yet:

| Goal | Status | Proof |
|---|---|---|
| `eds3.polygon_mode` | To do | result: unsupported |
| `bc.bc3_decode` | To do | result: fail |
| `stage.tess_levels_per_invocation` | To do | result: fail |
| `compat.texel_buffer_type_punning` | To do | result: warn |
| `core.gs_side_effect_passthrough` | To do | result: fail |

## M4 Keep the GPU busy: 80%

The GPU always has work while a frame is drawn, as on the stock driver.

| Goal | Status | Proof |
|---|---|---|
| Know where the GPU time goes, against stock | Done | hardware counters, tools/gpucount |
| Full benchmark run on our own build, as the new baseline | Done | v0.1.0-dev11: 58, 36, 40, 49 and 42 fps, 31 M GPU cycles per frame |
| Queues wait for each other on the GPU, without the CPU (6 interrupts per frame, 331 on g1fix2, stock 13) | Done | v0.1.0-dev25, measured in a 3D game |
| At most 15 cache flushes per frame (15, 104 on g1fix2, stock 9) | Done | v0.1.0-dev25, measured in a 3D game |
| No queue has work for under 8% of GPU time (16% with v0.5.0-beta1, was 20%, stock 8%) | To do |  |

## M5 Speed up the vertex stage: 33%

Vertex work costs no more than on the stock driver.

| Goal | Status | Proof |
|---|---|---|
| Find why the tiler waits for vertex positions (4.1 M cycles per frame with v0.5.0-beta1, was 10.5 M, stock 2.7 M) | To do |  |
| Vertex stage under 6 M cycles per frame (was 15.2 M on g1fix2, stock 4.0 M) | Done | v0.5.0-beta1: 5.7 M in a 3D game's benchmark, one run |
| Deferred vertex shading works | Done | patch 0027, tools/drawtest.c: 10.6 ms down to 5.1 ms |
| Deferred vertex shading covers 90% of triangles (84% with v0.5.0-beta1, stock 96%) | In progress |  |
| 300 small tessellated draws in at most 10 ms (8 to 14 ms with v0.4.0-beta1, was 41 ms, stock 5 ms) | In progress |  |
| Vertex stage at 4 M cycles per frame | To do |  |

## M6 Use less memory: 60%

Games fit in memory, and each frame moves no more data than on the stock driver.

| Goal | Status | Proof |
|---|---|---|
| PC textures use no more than 1.5 times their PC memory | Done | tools/memtest.c: at most 1.08 times with v0.1.0-dev15 |
| The tiler recovers when its memory runs out, instead of crashing the GPU | In progress |  |
| Destroyed textures and buffers give their memory back | Done | patch 0048, tools/leaktest.c |
| Screen images are compressed, without artifacts | Done | patch 0003, tools/imagetest.c |
| At most 330 MB moved per frame in the benchmark game (392 MB with v0.5.0-beta1, was 427 MB, stock 326 MB) | To do |  |

## M7 Speed up pixels and shaders: 20%

Pixel work costs no more than on the stock driver.

| Goal | Status | Proof |
|---|---|---|
| Kraid's effect on speed measured | To do |  |
| Kraid compiles every shader by default | To do |  |
| At most 29 M arithmetic instructions per frame (41 M with v0.5.0-beta1, was 46 M, stock 24 M) | To do |  |
| Hidden pixels are skipped before shading, with correct pictures | Done | patches 0049 to 0051, tools/depthtest.c: 22 ms down to 4 to 6 ms |
| Pixel stage under 11 M cycles per frame (14.2 M with v0.5.0-beta1, was 16.3 M, stock 10.5 M) | To do |  |

## M8 Cut the CPU cost: 33%

The driver leaves the processor to the game. It matters most for PC games.

| Goal | Status | Proof |
|---|---|---|
| CPU time per draw measured, against stock | Done | tools/recordtest.c |
| CPU time per draw no higher than stock (lower for 5 of 7 kinds of draws, switching pipelines is slower) | In progress |  |
| No shader stutter on the second run of a game | To do |  |

## M9 Smooth frames: 0%

The benchmark game holds 60 fps, and the slow frames are hard to notice.

| Goal | Status | Proof |
|---|---|---|
| 60 fps in the benchmark game (56 to 60 with v0.5.0-beta1, one run) | To do |  |
| Slowest 1% of frames under 22 ms, as on stock (34 to 38 ms) | To do |  |
| Slowest 1% of frames under 16.7 ms | To do |  |

## M10 Run cool: 0%

The same frame rate for no more power than the stock driver.

| Goal | Status | Proof |
|---|---|---|
| Power and temperature measured off the charger, against stock | To do |  |
| 60 fps at 1100 MHz or less (39 fps at 1582 MHz, stock 60 fps at 1022 MHz) | To do |  |
| Power at 60 fps no higher than stock | To do |  |
| Less than 5% fps lost over 30 minutes | To do |  |

## M11 Run PC games: 80%

Windows games run through DXVK on our own build.

| Goal | Status | Proof |
|---|---|---|
| Fallout: New Vegas plays (DirectX 9) | Done | v0.3.0-beta2, 58 fps |
| Batman: Arkham Asylum plays (DirectX 9) | Done | v0.3.0-beta2, as fast as the phone's own driver |
| Outlast 2 plays (DirectX 11) | Done | v0.3.0-beta3, 44 to 60 fps, 10 on the phone's own driver |
| Monster Hunter: World gets in game (DirectX 11) | To do |  |
| Works in GameNative and one more emulator | Done | v0.3.1-beta4: Fallout 4 (DirectX 11) plays in Winlator Ludashi |

## M12 Release it for others: 40%

Someone else can install it, and report problems usefully.

| Goal | Status | Proof |
|---|---|---|
| Clear names and version numbers | Done | driver/README.md |
| Install guide for our own builds | Done | README.md, Install |
| Beta tested on 3 other phones | To do |  |
| Problem report form | To do |  |
| v1.0.0 released | To do |  |
