# PanVK DanishSalute for Mali-G1-Ultra (unofficial)

A custom Vulkan driver for running PC games on Android phones with the **Mali-G1-Ultra** GPU, such as the Oppo Find X9. No root needed.

**v0.6.2 is the newest release of our own driver**, built from source on Mesa and [zenithblue-oss/panvk-kbase-android](https://github.com/zenithblue-oss/panvk-kbase-android). It is an early version, tested on one phone. Some games may crash or show glitches. It is not made or supported by faux123, zenithblue-oss or Mesa, so please do not report problems with it to them.

**Where it comes from:** Mesa's open source PanVK driver, zenithblue-oss's patches that make it run on Android, and on top of those our own patches for this GPU in [driver/patches](driver/patches). Everything is built here from source with one command, see [driver](driver/README.md).

This repository started as a fork of faux123's driver. Only the two oldest releases (v2.0.0-g1fix) still are that driver, with two small fixes by us. Their number is higher, but they are older. The releases since v0.2.0 do not use its code.

## Progress

Jump to: [Milestones](#milestones) | [Updates](#updates) | [Speed](#how-our-driver-performs) | [Install](#install)

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="progress/progress-dark.svg">
  <img alt="Progress of our own driver per milestone, same numbers as in ROADMAP.md" src="progress/progress-light.svg">
</picture>

### Milestones

<!-- milestones: written by progress/build.py -->
**50% overall** with v0.6.2. This counts finished goals, not time left. Every goal and its proof: [ROADMAP.md](ROADMAP.md).

| Milestone | Progress | Goals done | Next |
|---|---|---|---|
| **M1** Build our own driver | `██████████` 100% | 5 of 5 | Complete |
| **M2** Run a game cleanly | `█████░░░░░` 57% | 4 of 7 | No artifacts on screen |
| **M3** Pass the driver tests | `█████████░` 95% | 113 of 118 | 5 checks left |
| **M4** Keep the GPU busy | `████████░░` 80% | 4 of 5 | No queue has work for under 8% of GPU time |
| **M5** Speed up the vertex stage | `███░░░░░░░` 33% | 2 of 6 | Deferred vertex shading covers 90% of triangles |
| **M6** Use less memory | `██████░░░░` 60% | 3 of 5 | The tiler recovers when its memory runs out, instead of crashing the GPU |
| **M7** Speed up pixels and shaders | `██░░░░░░░░` 20% | 1 of 5 | Kraid's effect on speed measured |
| **M8** Cut the CPU cost | `███░░░░░░░` 33% | 1 of 3 | CPU time per draw no higher than stock |
| **M9** Smooth frames | `░░░░░░░░░░` 0% | 0 of 3 | 60 fps in the benchmark game |
| **M10** Run cool | `░░░░░░░░░░` 0% | 0 of 4 | Power and temperature measured off the charger, against stock |
| **M11** Run PC games | `████████░░` 80% | 4 of 5 | Monster Hunter: World gets in game |
| **M12** Release it for others | `████░░░░░░` 40% | 2 of 5 | Beta tested on 3 other phones |
<!-- end of milestones -->

### Updates

Newest first. The technical details of each one are in [driver/README.md](driver/README.md), open bugs in [KNOWN-ISSUES.md](KNOWN-ISSUES.md), and
how we work in [WORKFLOW.md](WORKFLOW.md).

<!-- updates: written by progress/build.py -->
| Version | Date | What got better | State |
|---|---|---|---|
| [v0.6.2](https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/tree/v0.6.2) | 2026-12-24 | Less waiting in games with much geometry: the memory that passes vertex positions on is twice as large. In Fallout 4 the geometry unit has 10 to 17% less work and the GPU about 2.5% less per frame, measured in one pair of runs | Newest release. Expect 1 to 2 fps at most. Fallout 4 looks right in two short runs, no other game tested. The warning about flashes of pure colour from v0.5.2 still applies |
| [v0.6.1](https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/tree/v0.6.1) | 2026-12-23 | Effects that split their work into very small groups run up to 11 times faster in our test. The driver left most of the GPU's lanes empty there | Use v0.6.2. Most games do not use such small groups and run at the same speed. Fallout 4 looks right in a short run. The warning about flashes of pure colour from v0.5.2 still applies |
| [v0.6.0](https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/tree/v0.6.0) | 2026-12-22 | Less work in frames made of many small steps: old depth is only loaded where something is drawn, and very small steps start faster. Two fixes for smoothed edges (MSAA): pictures that stayed old, and pixels that changed next to the updated part | Use v0.6.1. Faster in our small tests, the gain in games is not measured. Fallout 4 looks right in a short run. The warning about flashes of pure colour from v0.5.2 still applies |
| [v0.5.2](https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/tree/v0.5.2) | 2026-12-22 | Faster: 13% more fps in Fallout 4, because the GPU starts on the next part of a frame earlier, and less waiting between the small steps of a frame | Use v0.6.0. Warning: some programs can show flashes of pure colour, PANVK_VERTEX_AHEAD=0 turns that off. No flashes in short runs of four games. Batman: Arkham Asylum froze three times for about 5 seconds |
| [v0.5.1](https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/tree/v0.5.1) | 2026-12-21 | The sky in Fallout 4 no longer loses pieces while the view moves: the driver cut parts of it away because of a rounding error. Two more fixes for blended draws and for data that a game overwrote too early. Same speed as v0.5.0 | Use v0.5.2, it is faster. Use this one if v0.5.2 shows flashes. Steady sky in the intro of Fallout 4 |
| [v0.5.0](https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/tree/v0.5.0) | 2026-12-20 | Many vertex shaders no longer do their work twice. Winlator's GPU test: geometry up 37%, balanced up 19%. A 3D game's benchmark runs at 56 to 60 fps, with about 5% less GPU work per frame than v0.3.0-beta2. Some full screen effects cost less | Use v0.5.1. One 3D game looks right. Fallout 4 plays, but pieces of the sky flicker, as with v0.4.1 |
| [v0.4.1](https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/tree/v0.4.1) | 2026-12-20 | God rays cost far less in Fallout 4: the GPU starts 15 compute jobs per frame instead of 60 and needs 62% less time for them, which is about 20% more fps at the same GPU speed | Use v0.5.0, it draws vertices faster. In Fallout 4 pieces of the sky flicker. Other games with a lot of tessellation are not tested yet |
| [v0.4.0](https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/tree/v0.4.0) | 2026-12-20 | Many small tessellated objects are drawn about 3 times faster in our test. The driver no longer gives up after 10 seconds while the GPU is still making progress | Use v0.4.1, which also speeds up large tessellated draws |
| [v0.3.1](https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/tree/v0.3.1) | 2026-12-20 | Better texture colours in PC games: the two most common kinds of PC textures (BC1 and BC3) keep their colours almost exactly | Use v0.4.1, it is faster in games with tessellation. Fallout 4 and Outlast 2 play. Smooth transparency is a little less exact than in v0.3.0 |
| [v0.3.0](https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/tree/v0.3.0) | 2026-12-14 | DirectX 11 games run: Outlast 2 at 44 to 60 fps, 10 on the phone's own driver. No more flashes of pure colour in emulated games, and games with pipeline libraries skip hidden pixels again | Use v0.3.1 for better texture colours. Three Windows games, an emulated game and an Android game look right |
| [v0.2.0](https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/tree/v0.2.0) | 2026-12-14 | First release of our own driver. The same as v0.1.0-dev25: correct picture, about 10% faster than v0.1.0-dev13 in a 3D game | Use v0.3.0 instead: emulated games can show flashes of pure colour, and some DirectX 11 games hang |
| [v0.1.0-dev25](https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/tree/v0.1.0-dev25) | 2026-12-14 | Surfaces in a 3D game are no longer black in daylight. This was broken from v0.1.0-dev20 to v0.1.0-dev24 | A 3D game looks right on the screen and runs about 10% faster than with v0.1.0-dev13 |
| [v0.1.0-dev24](https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/tree/v0.1.0-dev24) | 2026-12-14 | Very heavy scenes that run out of geometry memory no longer leave old pictures behind | Do not use: surfaces in a 3D game are black, like in v0.1.0-dev20 to dev23 |
| [v0.1.0-dev23](https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/tree/v0.1.0-dev23) | 2026-12-14 | The GPU no longer colours pixels that end up hidden, also behind leaves, fences and hair. Up to 5 times faster in our test, as fast as the phone's own driver | Passes our tests |
| [v0.1.0-dev22](https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/tree/v0.1.0-dev22) | 2026-12-14 | Textures and buffers that a game no longer needs really leave memory. Before, memory use only went up until the game closed | Passes our tests |
| [v0.1.0-dev21](https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/tree/v0.1.0-dev21) | 2026-12-14 | Preparing a frame takes 7 to 14% less processor time, and apps that map memory twice work | Passes our tests |
| [v0.1.0-dev20](https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/tree/v0.1.0-dev20) | 2026-12-14 | Shaders are shorter: 3 to 5% less work for the same picture, and more for games that allow half precision | Passes our tests |
| [v0.1.0-dev19](https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/tree/v0.1.0-dev19) | 2026-12-14 | Frames drawn in many steps are more than twice as fast in our test, as fast as on the phone's own driver. A crash with very many pieces of work at once is gone | Passes our tests |
| [v0.1.0-dev18](https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/tree/v0.1.0-dev18) | 2026-12-14 | Reading textures is twice as fast, now as fast as on the phone's own driver. The GPU could not use the chip's big shared cache before | Passes our tests |
| [v0.1.0-dev17](https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/tree/v0.1.0-dev17) | 2026-12-14 | About 200 of 1563 shaders of a 3D game now run with twice as many threads, and far fewer run out of registers | Passes our tests |
| [v0.1.0-dev16](https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/tree/v0.1.0-dev16) | 2026-12-14 | Frames made of many small pieces of work take half the time to process, and wake the processor far less often | Passes our tests |
| [v0.1.0-dev15](https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/tree/v0.1.0-dev15) | 2026-12-14 | Uncompressed textures take less memory too, up to half. Almost every kind of image now needs about as much as on the phone's own driver | Passes our tests |
| [v0.1.0-dev14](https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/tree/v0.1.0-dev14) | 2026-12-14 | Textures take far less memory. Each one with smaller versions of itself wasted about half a megabyte, up to 27 times its real size | Passes our tests |
| [v0.1.0-dev13](https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/tree/v0.1.0-dev13) | 2026-12-14 | Triangles that end up hidden cost much less. A 3D game went from 45 to 48 fps on average, and its slowest frames got shorter | Fastest build in the benchmark so far |
| [v0.1.0-dev12](https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/tree/v0.1.0-dev12) | 2026-12-14 | Full screen games are no longer grey, and nobody has to change a phone setting for it | Two test games look right. One stress check fails at random, in older builds too |
| [v0.1.0-dev11](https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/tree/v0.1.0-dev11) | 2026-12-14 | Big vertex shaders no longer run out of registers. The slow scenes of a 3D game went from 22, 26 and 23 fps to 36, 40 and 42, and coloured dots on the screen are gone | Faster than g1fix2 on average |
| [v0.1.0-dev10](https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/tree/v0.1.0-dev10) | 2026-12-14 | Heavy scenes no longer drop to half speed after a few minutes | Coloured dots in one scene |
| [v0.1.0-dev9](https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/tree/v0.1.0-dev9) | 2026-12-13 | Characters and ground no longer lose their colours in games that use one image twice | First try at the grey screen, did not work in apps |
| [v0.1.0-dev8](https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/tree/v0.1.0-dev8) | 2026-12-13 | Fixed a file leaked with every frame, and draws that took over 100 MB each | First build that finished a 3D game's benchmark |
| [v0.1.0-dev7](https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/tree/v0.1.0-dev7) | 2026-12-13 | Shaders no longer overwrite each other's scratch memory | Ran out of memory after a minute |
| [v0.1.0-dev6](https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/tree/v0.1.0-dev6) | 2026-12-13 | Scenes with millions of triangles no longer crash the GPU in our test, and draw 10 times faster | Do not use, a 3D game still crashed |
| [v0.1.0-dev5](https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/tree/v0.1.0-dev5) | 2026-12-13 | Freezes of up to 1.3 seconds are gone in our test | Do not use, a 3D game crashed after 86 seconds |
| [v0.1.0-dev4](https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/tree/v0.1.0-dev4) | 2026-12-13 | Black dashes all over the picture are gone | Long freezes |
| [v0.1.0-dev3](https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/tree/v0.1.0-dev3) | 2026-12-13 | First build that starts and draws a 3D game | Wrong pixels and long freezes |
| [v0.1.0-dev2](https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/tree/v0.1.0-dev2) | 2026-12-13 | First build from our own source that apps can set up a screen with | Do not use, crashes on the first frame |
| [v2.0.0-g1fix2](https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/tree/v2.0.0-g1fix2) | 2026-12-13 | faux123's driver with two fixes: GPU crashes in tessellation and BC texture tests, and square patches in lit scenes | On the Releases page |
<!-- end of updates -->

### How our driver performs

Built-in benchmark of a 3D game, Oppo Find X9, same settings, one run per driver, 2026-12-13 and 2026-12-14. Average fps, higher is better.

| Scene | v0.1.0-dev10 | v0.1.0-dev13 | **v0.2.0** | g1fix2 (faux123 with two fixes) | Phone's own driver |
|---|---|---|---|---|---|
| 0 | 51 | 60 | **60** | 44 | 62 |
| 1 | 22 | 41 | **45** | 37 | 61 |
| 2 | 26 | 44 | **47** | 37 | 61 |
| 3 | 49 | 51 | **54** | 41 | 61 |
| 4 | 23 | 46 | not played to its end | 40 | 61 |

The phone's own driver was probably held at 60 fps by the game, so the real gap can be larger.

Per frame in scenes 0 to 3, lower is better:

| | v0.1.0-dev13 | **v0.2.0** | Phone's own driver |
|---|---|---|---|
| All GPU cycles | 31 M | **25 M** | 17 M |
| Vertex cycles | 6.2 M | **5.9 M** | 3.9 M |
| Pixel cycles | 17.8 M | **14.9 M** | 10.5 M |
| GPU interrupts | 301 | **6** | 13 |

## Will it work on my phone?

| GPU | Use this build? |
|---|---|
| Mali-G1-Ultra | Yes. This is what it is for |
| Mali-G1-Premium, Mali-G1-Pro | Untested. Same GPU generation (v14), but some settings are tuned for the G1-Ultra |
| Other Mali | No. Use [zenithblue-oss](https://github.com/zenithblue-oss/panvk-kbase-android/releases) or [faux123](https://github.com/faux123/panvk-faux123-driver-ace/releases) |
| Adreno (Snapdragon) | No. Use a Turnip driver |

## Game results

Oppo Find X9 (PLJ110, about 11 GB usable RAM), Android 17, GameNative, 1280x720, 2026-12-14. Short sessions with the betas of v0.3.0. Fallout 4 ran in Winlator Ludashi on 2026-12-20, and Fallout: New Vegas and Batman ran again that day, in the test sessions for v0.5.0. Fallout 4 ran again with the driver released as v0.5.1 on 2026-12-21. Fallout 4, GTA 5, Fallout: New Vegas and Batman ran for a few minutes each with the driver released as v0.5.2 on 2026-12-22, without flashes. Fallout 4 ran for about two minutes with the driver released as v0.6.0 that evening, and for two and a half minutes with the one released as v0.6.1 on 2026-12-23.

| Game | API | Our driver | Phone's own driver |
|---|---|---|---|
| Outlast 2 | DirectX 11 | **44 to 60 fps**, looks right | 10 fps in the same scene |
| Fallout 4 | DirectX 11 | about 52 to 63 fps with low settings. With god rays and v0.4.1: 44 fps on a cool phone, 28 to 30 after it got hot. The sky flickered up to v0.5.0. With v0.5.1 it is steady in the intro, other places not checked yet. v0.6.0: 51 to 60 fps in the first minute, about 38 once the phone was hot, looks right. v0.6.1: the same, about 58 at the start and 36 hot. v0.6.2: looks right, about 2.5% less GPU work per frame in one pair of runs | does not run |
| Batman: Arkham Asylum | DirectX 9 | 37 to 38 fps, looks right. 28 fps on 2026-12-20, place and settings not compared. With v0.5.2 near 30 fps, with three freezes of about 5 seconds | 38 fps |
| Fallout: New Vegas | DirectX 9 | 57 to 58 fps, 23 to 33 with many characters, where the processor is the limit. Looks right | not tested |
| Monster Hunter: World | DirectX 11 | not tested. With v2.0.0-g1fix2 it ran out of memory while loading | not tested |

- **Outlast 2 hangs while loading with v0.2.0 and older.** DXVK uses very large empty surfaces there, and the phone's own driver walks over them too,
  which is why it is so slow.
- In Batman the GPU is not the limit, so a driver makes little difference.
- A native Android 3D game also looks right and runs without crashes, see [Speed](#how-our-driver-performs).

## Install

1. Download the `.adpkg.zip` from [Releases](../../releases). Do not unzip it.
2. In GameNative, open the driver manager and import the zip.
3. In the game's graphics settings, select `PanVK DanishSalute v0.6.2 (Mali-G1)`.
4. Set BCn emulation to None, otherwise the app converts the textures itself.

To undo it, select another driver. Your system driver is not changed. If the screen freezes, force-close the app, or hold the power button to restart.

## Known problems

- **Warning, flashing colours are possible since v0.5.2.** The driver then starts vertex work earlier, which makes games faster (13% more
  fps in Fallout 4). In some programs it can show short, bright flashes of pure colour. The cause is not known. It is off by itself in programs whose
  name starts with `dev.nxnative.` or `dev.eldennative.`. **If you are sensitive to flashing light, turn it off before you start a game:** set the
  environment variable `PANVK_VERTEX_AHEAD=0` in the settings of the game or container. That costs some speed and nothing else.
- PC (BC) textures are converted, because the GPU cannot read them. BC1 and BC3 colours are within a few levels, but BC3 alpha that varies
  inside a 4x4 block can be off by up to about 30 of 255.
- One night scene in Outlast 2 shows black rectangles.
- Open bugs are listed in [KNOWN-ISSUES.md](KNOWN-ISSUES.md).
- The driver is not conformant, and other games may crash or show glitches.

## Reporting results

[Open an issue](https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/issues/new), for games that work as well as games that don't. Please include:

- Phone model, GPU and Android version
- App and version, for example GameNative 1.4.2
- Game, graphics settings, and DXVK version
- What happened, with a screenshot if something looks wrong

Logs can contain account details, so check them before posting.

## Credits

- **[Mesa and the Panfrost team](https://gitlab.freedesktop.org/mesa/mesa)** wrote PanVK.
- **[zenithblue-oss](https://github.com/zenithblue-oss/panvk-kbase-android)** wrote the patches that run PanVK on Android's Mali kernel driver. Our driver is built on their work.
- **[faux123](https://github.com/faux123)** made the driver the first releases here were based on. You can [sponsor their work](https://github.com/sponsors/faux123).
- **[bylaws](https://github.com/bylaws/libadrenotools)** wrote AdrenoTools, which loads custom drivers without root.

The fixes here were found and made with help from Claude (AI).

## License

[MIT](LICENSE), like Mesa and the Android patches it is built on. Not affiliated with or endorsed by Arm, Oppo, MediaTek, faux123, or the Mesa project.
