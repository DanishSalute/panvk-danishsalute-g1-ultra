# PanVK DanishSalute for Mali-G1-Ultra (unofficial)

A custom Vulkan driver for running PC games on Android phones with the **Mali-G1-Ultra** GPU, such as the Oppo Find X9. No root needed.

This is a fork of [faux123's PanVK driver](https://github.com/faux123/panvk-faux123-driver-ace) v2.0.0 with two fixes for this GPU. **It is not made or supported by faux123.** Please do not report problems with this build to them.

**This is an experimental test build.** It has been tested on one phone.

## Our own driver: progress

The releases here are faux123's driver with two fixes. On this branch we build our own from source. It is not ready for use yet.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="progress/progress-dark.svg">
  <img alt="Progress of our own driver per milestone, same numbers as in ROADMAP.md" src="progress/progress-light.svg">
</picture>

What is done and what is missing: [ROADMAP.md](ROADMAP.md). How we work: [WORKFLOW.md](WORKFLOW.md).

### How our driver performs

Built-in benchmark of a 3D game, Oppo Find X9, same settings, one run per driver, 2026-12-13 and 2026-12-14. Average fps, higher is better.

| Scene | Our v0.1.0-dev8 | Our v0.1.0-dev10 | **Our v0.1.0-dev11** | g1fix2 (faux123 with two fixes) | Phone's own driver |
|---|---|---|---|---|---|
| 0 | 53 | 51 | **58** | 44 | 62 |
| 1 | 22 | 22 | **36** | 37 | 61 |
| 2 | 26 | 26 | **40** | 37 | 61 |
| 3 | 49 | 49 | **49** | 41 | 61 |
| 4 | 26 | 23 | **42** | 40 | 61 |
| Average | 35 | 34 | **45** | 40 | 61 |

The phone's own driver was probably held at 60 fps by the game, so the real gap can be larger.

GPU work per frame in scene 1, lower is better:

| | Our v0.1.0-dev10 | **Our v0.1.0-dev11** | g1fix2 | Phone's own driver |
|---|---|---|---|---|
| All GPU cycles | 69 M | **44 M** | 47 M | 19 M |
| Vertex cycles | 40 M | **12 M** | 19 M | 7 M |
| Pixel cycles | 23 M | **27 M** | 22 M | 13 M |
| Shader writes to memory | 1151 MB | **195 MB** | 197 MB | 195 MB |

## Will it work on my phone?

| GPU | Use this build? |
|---|---|
| Mali-G1-Ultra | Yes. This is what it is for |
| Mali-G1-Premium, Mali-G1-Pro | Untested. They use the same GPU generation (v14), so the fixes should apply |
| Other Mali | No. The fixes do nothing there. Use [faux123's release](https://github.com/faux123/panvk-faux123-driver-ace/releases) |
| Adreno (Snapdragon) | No. Use a Turnip driver |

## What it fixes

- GPU crashes (`DEVICE_LOST`) in tessellation and BC texture tests.
- Dark and bright squares over lit scenes in Monster Hunter: World.

Details and the patch: [patches/g1-sparse-tls-wls](patches/g1-sparse-tls-wls).

## Game results

Oppo Find X9 (PLJ110, about 11 GB usable RAM), Android 17, GameNative 1.4.2, DXVK 2.6.1-gplasync, 1280x720. Short sessions, 2026-12-13.

| Game | API | Result |
|---|---|---|
| Fallout: New Vegas | DirectX 9 | Runs. Median 52 fps over about 5 minutes |
| Batman: Arkham Asylum | DirectX 9 | Runs. Median 42 fps on Low, 17 fps on Very High |
| Monster Hunter: World | DirectX 11 | **Does not get in game.** Reaches the save screen, then runs out of memory while loading |

No GPU errors were logged in these sessions. No DirectX 11 game has been played past its menus yet.

## Install

1. Download the `.adpkg.zip` from [Releases](../../releases). Do not unzip it.
2. In GameNative, open the driver manager and import the zip.
3. In the game's graphics settings, select `PanVK faux123 v2.0.0 G1 fix 2 (unofficial)`.
4. Set BCn emulation to None.

To undo it, select another driver. Your system driver is not changed. If the screen freezes, force-close the app, or hold the power button to restart.

## Known problems

- **High memory use.** Compressed (BC) textures take several times more memory than on a PC. Large games can be closed by Android.
- The driver is not conformant, and other games may crash or show glitches.

## Reporting results

[Open an issue](https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/issues/new), for games that work as well as games that don't. Please include:

- Phone model, GPU and Android version
- App and version, for example GameNative 1.4.2
- Game, graphics settings, and DXVK version
- What happened, with a screenshot if something looks wrong

Logs can contain account details, so check them before posting.

## Credits

- **[faux123](https://github.com/faux123)** made the driver this build is based on. You can [sponsor their work](https://github.com/sponsors/faux123).
- **[Mesa and the Panfrost team](https://gitlab.freedesktop.org/mesa/mesa)** wrote PanVK.
- **[zenithblue-oss](https://github.com/zenithblue-oss/panvk-kbase-android)** wrote the patches that run PanVK on Android's Mali kernel driver.
- **[bylaws](https://github.com/bylaws/libadrenotools)** wrote AdrenoTools, which loads custom drivers without root.

The fixes here were found and made with help from Claude (AI).

## License

[MIT](LICENSE), the same as the original. Not affiliated with or endorsed by Arm, Oppo, MediaTek, faux123, or the Mesa project.
