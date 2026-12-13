# Roadmap

<!-- Written by progress/build.py. Edit progress/milestones.json instead. -->

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="progress/progress-dark.svg">
  <img alt="Progress per milestone, same numbers as the table below" src="progress/progress-light.svg">
</picture>

**45% overall** for v0.1.0-dev3: the plain average of the milestones. It counts finished goals, not time. The goals left are mostly the harder ones.

| Milestone | Progress | Done when |
|---|---|---|
| M1 Build our own driver | 100% (5 of 5) | Anyone can build the driver from source and undo any change. |
| M2 Run a game cleanly | 50% (3 of 6) | A 3D game starts, looks right, and keeps running. |
| M3 Pass the driver tests | 87% (94 of 107) | Every vktest check the GPU supports passes. |
| M4 Match the stock driver's speed | 14% (1 of 7) | The benchmark game holds 60 fps, as it does on the phone's own driver. |
| M5 Run PC games | 0% (0 of 5) | Windows games run through DXVK on our own build. |
| M6 Release it for others | 20% (1 of 5) | Someone else can install it, and report problems usefully. |

## M1 Build our own driver: 100%

Anyone can build the driver from source and undo any change.

| Goal | Status | Proof |
|---|---|---|
| Builds from source with one command | Done | driver/all.sh |
| Every build starts clean and replays our patches | Done | driver/build.sh |
| Packages with a public name and version | Done | driver/package.py |
| New shader compiler (Kraid) built in, no new test failures | Done | driver/README.md |
| Tested builds are tagged | Done | tag v0.1.0-dev3 |

## M2 Run a game cleanly: 50%

A 3D game starts, looks right, and keeps running.

| Goal | Status | Proof |
|---|---|---|
| Screen buffers can be imported | Done | patch 0001, tools/anbtest.c |
| Finished frames reach the screen | Done | patch 0002, tools/anbtest.c |
| A 3D game starts and draws its scene | Done | v0.1.0-dev3, with visible artifacts |
| No artifacts on screen | In progress |  |
| No stalls between frames | In progress |  |
| 30 minutes without a crash | To do |  |

## M3 Pass the driver tests: 87%

Every vktest check the GPU supports passes.

94 checks pass. The target is 107: 107 of 108 pass on g1fix2, the best result on this GPU. These don't pass yet:

| Goal | Status | Proof |
|---|---|---|
| `eds3.polygon_mode` | To do | result: unsupported |
| `bc.bc1_decode` | To do | result: fail |
| `bc.bc3_decode` | To do | result: fail |
| `compat.nested_map` | To do | result: fail |
| `push.max_combined_image_samplers` | To do | result: fail |
| `core.mrt_partial_kill` | To do | result: fail |
| `mem.image_padding` | To do | result: warn |
| `perf.tess_small_draw_cost` | To do | result: warn |
| `stress.many_command_buffers_one_submit` | To do | result: fail |
| `compat.texel_buffer_type_punning` | To do | result: warn |
| `core.null_combined_image_sampler` | To do | result: fail |
| `stress.vp_index_draw_memory` | To do | result: fail |
| `core.gs_side_effect_passthrough` | To do | result: fail |

## M4 Match the stock driver's speed: 14%

The benchmark game holds 60 fps, as it does on the phone's own driver.

| Goal | Status | Proof |
|---|---|---|
| Know where the GPU time goes, ours against stock | Done | hardware counters, tools/gpucount |
| Full benchmark run on our own build | To do |  |
| Kraid's effect on speed measured | To do |  |
| Vertex stage costs no more than 1.5 times stock | To do |  |
| Vertex and pixel work overlap | To do |  |
| Shaders use no more than 1.2 times stock's instructions | To do |  |
| 60 fps in the benchmark game | To do |  |

## M5 Run PC games: 0%

Windows games run through DXVK on our own build.

| Goal | Status | Proof |
|---|---|---|
| Fallout: New Vegas plays (DirectX 9) | To do |  |
| Batman: Arkham Asylum plays (DirectX 9) | To do |  |
| Monster Hunter: World gets in game (DirectX 11) | To do |  |
| PC textures use no more than 1.5 times their PC memory | To do |  |
| Works in GameNative and one more emulator | To do |  |

## M6 Release it for others: 20%

Someone else can install it, and report problems usefully.

| Goal | Status | Proof |
|---|---|---|
| Clear names and version numbers | Done | driver/README.md |
| Install guide for our own builds | To do |  |
| Beta tested on 3 other phones | To do |  |
| Problem report form | To do |  |
| v0.1.0 released | To do |  |
