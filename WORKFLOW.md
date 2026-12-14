# How we work on the driver

[ROADMAP.md](ROADMAP.md) says what is left. This page says how one piece of it gets done.

## Rules

1. **One goal at a time.** Take the next unfinished goal of the lowest unfinished milestone. A crash or wrong picture comes before speed.
2. **Reproduce it in a small test first.** The test runs from a command line in seconds. Always run it on a driver that works too, so a broken test shows up.
3. **Measure before guessing.** After two wrong guesses, stop and collect data: counters (`tools/gpucount`), logs, or a comparison with the stock driver.
4. **One change, one patch, one commit.** To undo it, revert the commit and build again.
5. **The gate decides, not us.** Nobody opens a game with a driver that has not passed `driver/check.sh`.
6. **Done needs proof.** A goal is finished when a test, a tag or a recorded result shows it.

## One round

| Step | What happens | Result |
|---|---|---|
| 1. Pick | Take the goal, mark it `doing` in `progress/milestones.json` | one clear target |
| 2. Reproduce | Write or extend a test in `tools/` | it fails on ours, passes on a good driver |
| 3. Fix | Add one patch in `driver/patches/` with `driver/edit.sh` | the test passes |
| 4. Check | `driver/check.sh kraid 0.3.0` | PASS, or back to step 3 |
| 5. Save | Commit the patch, commit the test, tag the build, push | can be undone |
| 6. Try it | Run the benchmark game, record the result | real numbers |
| 7. Update | Mark the goal `done` with its proof, add the version to the top of `progress/updates.json`, run `python progress/build.py`, commit | the chart and the front page move |

## The gate

`driver/check.sh` builds and packs the driver, then tests exactly what is inside the package on the phone:

- screen buffers: frames are handed back, with solid colours
- picture: a detailed image drawn by our driver and read back by the phone's own driver. Every pixel must match
- frame pacing: a game-like loop of 200 frames. It reports the times, it does not judge them yet
- vktest: all 108 checks. Any check that passed before and fails now stops the driver

Known gap: the gate does not catch stalls that only show up in a real game.

It takes about 2 minutes and shows nothing on the phone's screen.
Set `NDK` to your Android NDK folder first. `SWITCH=PAN_USE_KRAID=all` tests with the new shader compiler.

## Versions

Numbers follow [driver/README.md](driver/README.md#names-and-versions). A version passes the gate in both modes and looks right in a game before it is
released, and has at most five new patches. 1.0.0 has its own list there.
