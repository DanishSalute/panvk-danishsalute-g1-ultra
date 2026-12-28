# How we work on the driver

[ROADMAP.md](ROADMAP.md) says what is left. This page says how one piece of it gets done.

## Rules

1. **One goal at a time.** Take the goal in [ROADMAP.md](ROADMAP.md) that is furthest from its target and that we can move. A crash or wrong picture comes before speed.
2. **Reproduce it in a small test first.** The test runs from a command line in seconds. Always run it on a driver that works too, so a broken test shows up.
3. **Measure before guessing.** After two wrong guesses, stop and collect data: counters (`tools/gpucount`), logs, or a comparison with the stock driver.
4. **One change, one patch, one commit.** To undo it, revert the commit and build again.
5. **First make it work, then the gate.** A patch has to show its effect in the small test and in a game. Only then it goes through `driver/check.sh`. Nothing is committed or released
   as a version without passing it, in the size that fits the version (see "The gate").
6. **Every goal is a number.** It has a start, a target and a way to measure it. Progress is the way that is done, calculated by `progress/build.py`, never typed by hand. A number
   counts for the version it was measured with. If it got worse, it is written down as well. "Not measured" counts as 0%.

## Branches

- `own-build`: all development. Every commit is pushed here.
- `main`: the stable version, what visitors see. It only moves at a release, to the commit of the new version tag.
- Pull requests from others go into `own-build`, see [CONTRIBUTING.md](CONTRIBUTING.md). The maintainer builds and tests them before merging.

## One round

| Step | What happens | Result |
|---|---|---|
| 1. Pick | Take the goal and measure where it stands today | one number to beat |
| 2. Reproduce | Write or extend a test in `tools/` | it fails on ours, passes on a good driver |
| 3. Fix | Add one patch in `driver/patches/` with `driver/edit.sh` | the test passes |
| 4. Try it | `QUICK=1 driver/check.sh kraid 0.3.0-beta1`, then run the game and record the result | real numbers and a right picture, or back to step 3 |
| 5. Check | `SWITCH=PAN_USE_KRAID=none driver/check.sh kraid 0.3.0-beta1`, once | PASS, or back to step 3 |
| 6. Save | Commit the patch, commit the test, tag the build, push | can be undone |
| 7. Update | Add the new value with its version to `hist` of the goal in `progress/milestones.json`, add the version to the top of `progress/updates.json`, run `python progress/build.py`, commit | the chart and the front page move |

## The gate

`driver/check.sh` builds and packs the driver, then tests exactly what is inside the package on the phone:

- screen buffers: frames are handed back, with solid colours
- picture: a detailed image drawn by our driver and read back by the phone's own driver. Every pixel must match
- frame pacing: a game-like loop of 200 frames. It reports the times, it does not judge them yet
- vktest: every check. Any check that passed before and fails now stops the driver

Known gap: the gate does not catch stalls that only show up in a real game.

It runs once for each finished patch, after the game, the way games run the driver (`SWITCH=PAN_USE_KRAID=none`). The run with the new shader compiler
(`SWITCH=PAN_USE_KRAID=all`) is only needed before a release, or when a patch changes the shader compiler. `QUICK=1` only runs the first
checks, so that a patch does not go into a game with a broken screen or picture. It is not a pass.

Betas and minor versions get a smaller gate: `ONLY="shaders vktest" driver/check.sh kraid 0.3.1` runs the first checks and then only the named parts.

| For | What runs |
|---|---|
| Beta | the first checks and the parts that fit the patch |
| Minor version, like 0.6.1 | the same and `vktest` |
| Main version, like 0.7.0 | everything, in both modes |
| A patch for memory, waiting between jobs or geometry memory | everything, without the new shader compiler, in a minor version too |

The release text says which parts were left out. The small gate leaves the list of vktest results as it is.

It takes about 10 minutes and shows nothing on the phone's screen.
Set `NDK` to your Android NDK folder first.

## Before a release

Every time, when the work is finished and before anything is published:

1. **Clean up [KNOWN-ISSUES.md](KNOWN-ISSUES.md).** Go through every entry. Remove what is solved, and what is outdated or no longer true. In an entry that is
   partly solved, keep only the open part. A workaround is not a fix: keep what it costs and what is still unknown. If a solved entry holds a
   lesson that is still useful, move it to the patch notes in [driver/README.md](driver/README.md). Never remove an open problem to make the list
   shorter. Add problems that were found and not written down yet.
2. **Do the same** with "Known problems" in [README.md](README.md), and update the version and date at the top of KNOWN-ISSUES.md.
3. **Run the gate** that fits the version, see the table above, if this library has not passed it yet. A main version also with Kraid (`SWITCH=PAN_USE_KRAID=all`). Never at the same time as another phone test.
4. **Same library.** A release is the last beta under its release name, with the library that passed that gate and ran in a game. Compare the
   checksums. Anything else goes through the gate again.
5. **Measure and update.** Run the benchmark once and add the values of this version to `progress/milestones.json`. A value that was not measured again stays as it is. Then update the version in
   `progress/milestones.json`, `progress/updates.json` and the README files, and run `python progress/build.py`.
6. **Commit, tag, push, publish.** Now `main` moves to the tagged commit. The notes say what changed, what was tested and what is still wrong. Then download the published package and compare its
   checksum.

## Versions

Numbers follow [driver/README.md](driver/README.md#names-and-versions). A version passes the gate in both modes and looks right in a game before it is
released, and has at most five new patches. 1.0.0 has its own list there.
