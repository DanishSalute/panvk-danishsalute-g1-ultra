# PanVK DanishSalute for Mali-G1-Ultra (unofficial)

A custom Vulkan driver for running PC games on Android phones with the **Mali-G1-Ultra** GPU, such as the Oppo Find X9. No root needed.

**v0.7.1 is the newest release of our own driver**, built from source on Mesa and [zenithblue-oss/panvk-kbase-android](https://github.com/zenithblue-oss/panvk-kbase-android). It is an early version, tested here on one phone, with reports from a second one with the same GPU. Some games may crash or show glitches. It is not made or supported by faux123, zenithblue-oss or Mesa, so please do not report problems with it to them.

**Where it comes from:** Mesa's open source PanVK driver, zenithblue-oss's patches that make it run on Android, and on top of those our own patches for this GPU in [driver/patches](driver/patches). Everything is built here from source with one command, see [driver](driver/README.md).

This repository started as a fork of faux123's driver. Only the two oldest releases (v2.0.0-g1fix) still are that driver, with two small fixes by us. Their number is higher, but they are older. The releases since v0.2.0 do not use its code.

## Progress

Jump to: [Milestones](#milestones) | [Updates](#updates) | [Next versions](#next-versions) | [Speed](#how-our-driver-performs) | [Install](#install) | [Contributing](#contributing)

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="progress/progress-dark.svg">
  <img alt="Progress of our own driver per milestone, same numbers as in ROADMAP.md" src="progress/progress-light.svg">
</picture>

### Milestones

<!-- milestones: written by progress/build.py -->
**41% overall** with v0.7.1. Every goal is a number we measure, and progress is how much of the way from the start to the goal is done. How each one is measured: [ROADMAP.md](ROADMAP.md).

**M1 As fast as the phone's own driver** `█████░░░░░` 58%

| | Start | Now | Goal | Progress |
|---|---|---|---|---|
| GPU work per frame | 40.1 M cycles | **24.1 M cycles** | 15.4 M cycles | 64% |
| Vertex work per frame | 15.2 M cycles | **4.9 M cycles** | 3.5 M cycles | 88% |
| Pixel work per frame | 16.3 M cycles | **14 M cycles** | 10.4 M cycles | 38% |
| Arithmetic instructions per frame | 46.2 M | **37.6 M** | 23.1 M | 37% |
| Memory moved per frame | 427 MB | **382 MB** | 335 MB | 48% |
| 300 small tessellated draws | 41 ms | **13.6 ms** | 5 ms | 76% |

**M2 Smooth frames** `██████░░░░` 60%

| | Start | Now | Goal | Progress |
|---|---|---|---|---|
| Average speed in the benchmark | 39.2 fps | **56.7 fps** | 59.9 fps | 84% |
| 99 of 100 frames in the benchmark are faster than | 37.1 ms | **26.1 ms** | 24.3 ms | 85% |
| Fallout 4 standing, limit 40 fps: frames shown exactly on time | 54% | **84%** | 95% | 73% |
| Fallout 4 walking for 60 s, limit 40 fps: slowest 5 seconds | not measured | **not measured** | 36 fps | 0% |

**M3 Little processor work** `█████░░░░░` 50%

| | Start | Now | Goal | Progress |
|---|---|---|---|---|
| Update 4 uniform buffers | 286 ns | **18 ns** | 16 ns | 99% |
| Begin and end a command buffer | 924 ns | **475 ns** | 49 ns | 51% |
| Draw with a new pipeline | 371 ns | **392 ns** | 246 ns | 0% |

**M4 Stays fast when hot** `░░░░░░░░░░` 0%

| | Start | Now | Goal | Progress |
|---|---|---|---|---|
| Fallout 4, limit 60 fps, phone at about 50 degrees | 43 fps | **43 fps** | 54 fps | 0% |
| Battery power at 60 fps, against the phone's own driver | not measured | **not measured** | 1x | 0% |

**M5 Right picture, no crashes** `█████░░░░░` 57%

| | Start | Now | Goal | Progress |
|---|---|---|---|---|
| vktest checks that pass | 0 | **113** | 118 | 95% |
| Picture faults found in games that are cured | 0 | **7** | 9 | 77% |
| Games played for 30 minutes without a crash or freeze | 0 | **0** | 3 | 0% |

**M6 More games, more phones** `██░░░░░░░░` 21%

| | Start | Now | Goal | Progress |
|---|---|---|---|---|
| Windows games that work | 0 | **2** | 10 | 20% |
| DirectX 12 games that work | 0 | **0** | 1 | 0% |
| The heavy game of issue #1 | 9.7 fps | **12.4 fps** | 30 fps | 13% |
| Phones with a test report | 0 | **2** | 4 | 50% |
<!-- end of milestones -->

### Updates

The newest five. All of them are in [VERSIONS.md](VERSIONS.md), the technical details in [driver/README.md](driver/README.md), open bugs in [KNOWN-ISSUES.md](KNOWN-ISSUES.md), and
how we work in [WORKFLOW.md](WORKFLOW.md).

<!-- updates: written by progress/build.py -->
| Version | Date | What got better | State |
|---|---|---|---|
| [v0.7.1](https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/tree/v0.7.1) | 2026-12-28 | Mostly fixes. Programs that use 17 to 32 vertex inputs get the right picture, before it was completely wrong in our test. Two faults in the shader compiler are gone: a crash, and constants that got lost. No game we know was hit by them | Newest release. Do not expect more speed. Fallout 4 looks right, Skyrim ran for about two minutes. Passes a short check and vktest, our full test run was left out this time. The warning about flashes of pure colour from v0.5.2 still applies |
| [v0.7.0](https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/tree/v0.7.0) | 2026-12-27 | Steadier frames: the driver could notice up to 20 ms too late that the GPU was done. In Fallout 4, standing still with a limit of 40 fps, 88% of the frames came exactly on time instead of 54%, one pair of runs | Use v0.7.1. The average fps stay the same, and while walking in Fallout 4 there was hardly a difference. Passes all our tests. The warning about flashes of pure colour from v0.5.2 still applies |
| [v0.6.4](https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/tree/v0.6.4) | 2026-12-26 | Two fixes for programs in which the GPU waits for the processor. In one case the driver did not wait at all, and the GPU used data that was not ready: 10 of 10 pictures were wrong in our test, now none | Use v0.7.0. Most games do not use this, so do not expect more speed. Zelda ran for four minutes, about as fast as with v0.6.3. The warning about flashes of pure colour from v0.5.2 still applies |
| [v0.6.3](https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/tree/v0.6.3) | 2026-12-25 | Much less work for the processor in emulators: memory that games read and write is now cached. Zelda: Breath of the Wild in Peanuts went from 32 to 46 fps at almost the same spot, one pair of runs | Use v0.6.4. Games where the GPU is the limit run at the same speed. Zelda can show dark dots in the shadows at a resolution scale of 0.75, use 1x. Fallout 4 ran without a GPU error. The warning about flashes of pure colour from v0.5.2 still applies |
| [v0.6.2](https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/tree/v0.6.2) | 2026-12-24 | Less waiting in games with much geometry: the memory that passes vertex positions on is twice as large. In Fallout 4 the geometry unit has 10 to 17% less work and the GPU about 2.5% less per frame, measured in one pair of runs | Use v0.6.3. Expect 1 to 2 fps at most. Fallout 4 looks right in two short runs, no other game tested. The warning about flashes of pure colour from v0.5.2 still applies |
<!-- end of updates -->

### Next versions

The next goal is less GPU work per frame. Also open: find out why Fallout 4 drops below its frame limit while walking, and which steps of a frame cost more than on the phone's own driver.

### How our driver performs

Built-in benchmark of a native 3D game on the Oppo Find X9, one run per version, passes 0 to 3. More fps is better, everything else is better when it is lower.
g1fix2 is faux123's driver with two fixes, where we started.

<!-- speed: written by progress/build.py -->
| Benchmark | g1fix2 | v0.2.0 | v0.5.0 | v0.6.3 | v0.6.4 | v0.7.0 | **v0.7.1** | Phone's own driver |
|---|---|---|---|---|---|---|---|---|
| GPU work per frame, M cycles | 40.1 | 25.1 | 24.6 | 24.4 | 24.9 | 24.5 | **24.1** | 15.4 |
| Vertex work per frame, M cycles | 15.2 | 6 | 5.7 | 5.1 | 5.2 | 5.1 | **4.9** | 3.5 |
| Pixel work per frame, M cycles | 16.3 | 14.9 | 14.2 | 14.1 | 14.3 | 14.1 | **14** | 10.4 |
| Arithmetic instructions per frame, M | 46.2 | 44.2 | 40.8 | 40.7 | 41.4 | 41 | **37.6** | 23.1 |
| Memory moved per frame, MB | 427 | 389 | 392 | 381 | 387 | 381 | **382** | 335 |
| Average speed in the benchmark, fps | 39.2 | 51.6 | 56.3 | 56.7 | 56 | 56.2 | **56.7** | 59.9 |
| 99 of 100 frames in the benchmark are faster than, ms | 37.1 | 33.5 | 25.8 | 25.7 | 26.9 | 26.4 | **26.1** | 24.3 |
<!-- end of speed -->

- The small steps in speed since v0.6.3 are chance. One run can differ from the next by up to 5%, even with the same driver.
- v0.7.1 ran twice: 54.0 and 56.7 fps. The table shows the second run. Why the first one was slower is not known. Both runs needed about 8% fewer arithmetic instructions, which made no difference in speed.
- The game stops at about 60 fps, so the phone's own driver could be faster than its fps say. The work per frame does not have that limit.
- Two settings, grass and particles, were one step higher for g1fix2 and v0.2.0 than for the newer versions and the phone's own driver. So a small part of the first step comes from that.
- Calculated with [tools/perframe.py](tools/perframe.py) from the GPU's own counters, all runs in the same way.

## Will it work on my phone?

| GPU | Use this build? |
|---|---|
| Mali-G1-Ultra | Yes. This is what it is for |
| Mali-G1-Premium, Mali-G1-Pro | Untested. Same GPU generation (v14), but some settings are tuned for the G1-Ultra |
| Other Mali | No. Use [zenithblue-oss](https://github.com/zenithblue-oss/panvk-kbase-android/releases) or [faux123](https://github.com/faux123/panvk-faux123-driver-ace/releases) |
| Adreno (Snapdragon) | No. Use a Turnip driver |

## Game results

Oppo Find X9 (PLJ110, about 11 GB usable RAM), Android 17, 1280x720, short sessions of a few minutes. Outlast 2, Batman and Fallout: New Vegas ran in GameNative, Fallout 4 and Skyrim in Winlator Ludashi, Zelda in the emulator Peanuts.
A game **works** when it gets in game, runs at 30 fps or more on average, has no known picture fault and does not freeze.

| Game | API | Works | fps, cool phone | fps, hot phone | Tested with | Phone's own driver |
|---|---|---|---|---|---|---|
| Fallout 4, low settings | DirectX 11 | **yes** | 51 to 60 | 36 to 43 | v0.7.1 looks right, fps from v0.6.0, v0.6.1 and v0.6.3 | does not run |
| Skyrim Special Edition | DirectX 11 | short run only, about 2 minutes, looked fine | about 60 | not measured | v0.7.1 | starts, but 67 textures could not be created |
| Fallout: New Vegas | DirectX 9 | **yes** | 57 to 58, with many characters 23 to 33 | not measured | v0.5.2 looks right, fps from v0.3.0 | not tested |
| Outlast 2 | DirectX 11 | no, black rectangles in one night scene | 44 to 60 | not measured | v0.3.0 | 10 fps in the same scene |
| Batman: Arkham Asylum | DirectX 9 | no, three freezes of about 5 seconds | 37 to 38 with v0.3.0, near 30 with v0.5.2 | not measured | v0.5.2 | 38 fps |
| Zelda: Breath of the Wild | Vulkan, emulated | **yes**, at a resolution scale of 1x | 46 to 51 | 23 to 45 with a newer test build | v0.6.3 | not tested |
| Monster Hunter: World | DirectX 11 | not tested | - | - | v2.0.0-g1fix2 ran out of memory while loading | not tested |

- **Outlast 2 hangs while loading with v0.2.0 and older.** DXVK uses very large empty surfaces there, and the phone's own driver walks over them too,
  which is why it is so slow.
- Zelda shows dark dots in the shadows at a resolution scale of 0.75. The low value on the hot phone is one dip of 35 seconds, in which the phone had halved its
  processor speed.
- No sound in Skyrim on Winlator: set XAudio to native under Win Components. That has nothing to do with the driver.
- In Batman the GPU is not the limit, so a driver makes little difference. In New Vegas the processor is the limit when many characters are there.
- A native Android 3D game also looks right and runs without crashes, see [Speed](#how-our-driver-performs).

## Install

1. Download the `.adpkg.zip` from [Releases](../../releases). Do not unzip it.
2. Import the zip in the driver manager of your app, for example GameNative or Winlator.
3. In the graphics settings of the game, or of its container or shortcut, select `PanVK DanishSalute v0.7.1 (Mali-G1)`. Importing alone does not switch to it,
   also not after an update.
4. Set BCn emulation to None, otherwise the app converts the textures itself.

The first minutes after a driver change can stutter more, because the shaders are compiled again. Judge the speed from the second start.

To undo it, select another driver. Your system driver is not changed. If the screen freezes, force-close the app, or hold the power button to restart.

## Known problems

- **Warning, flashing colours are possible since v0.5.2.** The driver then starts vertex work earlier, which makes games faster (13% more
  fps in Fallout 4). In some programs it can show short, bright flashes of pure colour. The cause is not known. It is off by itself in programs whose
  name starts with `dev.nxnative.` or `dev.eldennative.`. **If you are sensitive to flashing light, turn it off before you start a game:** set the
  environment variable `PANVK_VERTEX_AHEAD=0` in the settings of the game or container. That costs some speed and nothing else.
- PC (BC) textures are converted, because the GPU cannot read them. BC1 and BC3 colours are within a few levels, but BC3 alpha that varies
  inside a 4x4 block can be off by up to about 30 of 255.
- One night scene in Outlast 2 shows black rectangles.
- Zelda: Breath of the Wild in Peanuts can show dark dots in the shadows at a resolution scale of 0.75. Use 1x.
- Open bugs are listed in [KNOWN-ISSUES.md](KNOWN-ISSUES.md).
- The driver is not conformant, and other games may crash or show glitches.

## Reporting results

[Open an issue](https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/issues/new/choose), for games that work as well as games that don't. Please include:

- Phone model, GPU and Android version
- App and version, for example GameNative 1.4.2
- Game, graphics settings, and DXVK version
- What happened, with a screenshot if something looks wrong

Logs can contain account details, so check them before posting.

## Contributing

Game reports, bug reports, patches and corrections to the text are welcome. [CONTRIBUTING.md](CONTRIBUTING.md) explains how, step by step. Pull requests go into the branch `own-build`.

## Credits

- **[Mesa and the Panfrost team](https://gitlab.freedesktop.org/mesa/mesa)** wrote PanVK.
- **[zenithblue-oss](https://github.com/zenithblue-oss/panvk-kbase-android)** wrote the patches that run PanVK on Android's Mali kernel driver. Our driver is built on their work.
- **[faux123](https://github.com/faux123)** made the driver the first releases here were based on. You can [sponsor their work](https://github.com/sponsors/faux123).
- **[bylaws](https://github.com/bylaws/libadrenotools)** wrote AdrenoTools, which loads custom drivers without root.

The fixes here were found and made with help from Claude (AI).

## License

[MIT](LICENSE), like Mesa and the Android patches it is built on. Not affiliated with or endorsed by Arm, Oppo, MediaTek, faux123, or the Mesa project.
