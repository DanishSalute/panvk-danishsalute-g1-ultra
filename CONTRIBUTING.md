# Contributing

Help is welcome, also from people who never worked on a driver. This is a small project with one maintainer, so an answer can take a few days.

| You have | What helps most |
|---|---|
| A phone with a Mali-G1 GPU | [Test a game](#test-a-game), above all on a phone that is not in the [game results](README.md#game-results) yet |
| A bug you can repeat | [Report it](#report-a-bug) with a log |
| A PC with Docker, and some C | [Change the driver](#change-the-driver) |
| An eye for text | Fix what is wrong or unclear in our documents, no phone needed |

By sending something in, you agree that it is published under the [MIT license](LICENSE) of this project, and you confirm that you have the right to give it.

## Test a game

Games that work are as useful as games that do not. Use the newest [release](../../releases), play for a few minutes, and
[open a game report](../../issues/new/choose). The form asks for what we need.

- **If you are sensitive to flashing light,** read the warning in [Known problems](README.md#known-problems) before you start.
- Keep an eye on the heat. A hot phone halves its GPU speed, so write down whether it was cool or hot.
- One change at a time: the same place in the game, the same settings, only the driver is different.
- Compare with the phone's own driver if the game runs there. If the fault shows there too, it is not ours.
- Check that the app really uses our driver. Importing it does not select it.

## Report a bug

1. Look in [KNOWN-ISSUES.md](KNOWN-ISSUES.md) and in the [open issues](../../issues). If it is there, add your phone and version to that issue.
2. Try it with the newest release, and once with `PANVK_VERTEX_AHEAD=0` in the settings of the game or container.
3. Open an issue with the steps that lead to the fault, a screenshot if the picture is wrong, and a log as a file.

**Read a log before you post it.** It can hold account names, file paths and serial numbers. Never post game files or keys.

If a fault could be used to attack someone, do not describe it in public. Use "Report a vulnerability" in the Security tab if it is there. If not, open an
issue that only asks for a private contact, without details.

## Change the driver

**Open an issue first** for anything larger than a small fix. Many ideas were tried before and did not work, and not all of them are written down here.

### What we take

- Fixes for crashes and wrong pictures come before speed.
- Speed never at the cost of the picture, and no build that switches features off for one scene.
- Backports from Mesa are fine. Name the Mesa commit. Nothing from Mesa 27.0 before 27.0.0 is released.
- **No code or knowledge from taking Arm's closed driver apart,** and nothing from leaked source. Measuring it from outside, as our tests do, is fine.
- Help from AI tools is fine, this project uses them too. Say so in the pull request. You must understand the change and have run it yourself.

### What you need

- Docker, Git and Python 3, callable as `python`. On Windows run the scripts in Git Bash, not in WSL.
- To make a package and to test it: the Android NDK on your PC and `adb`. Set `NDK` to its folder, on Windows written like `C:/...`.
- About 15 GB of free disk space. See [Disk space](#disk-space).
- A phone with a Mali-G1-Ultra for the tests. Without one you can still send a change. Say that it was not tested on a phone.

### Set up

Fork the repository on GitHub. Untick "Copy the `main` branch only", because all work starts from `own-build`. Then make a branch for each change,
with any name you like:

```bash
git clone -b own-build https://github.com/<your name>/panvk-danishsalute-g1-ultra.git
cd panvk-danishsalute-g1-ultra
git switch -c my-fix
bash driver/all.sh kraid
```

The first run builds the container and downloads Mesa. The result is `driver/out/kraid/libvulkan_panfrost.so`, the log `driver/out/build-kraid.log`.
Build once before you change anything, so that you know your setup works.

### Disk space

After the first build the setup takes about 5 GB: 4 GB for the container, and 1.2 GB for the Mesa source, one build and the compiler cache.
The cache can grow to 1 GB. After every build `all.sh` cleans up by itself:

- build folders of variants that you did not build for 7 days, and an older version of the container
- test packages (`-dev`) older than 7 days. The newest 3 stay. Betas, releases and finished libraries are never deleted

```bash
bash driver/clean.sh          # shows what takes space, deletes nothing
bash driver/clean.sh all      # when you are done: deletes everything the build put into Docker. Asks first
```

- Do not keep more copies of the Mesa source in the volume `panvk-work`. Each one with its build takes 1 GB or more, and no script deletes it.
- Never let the disk run full during a build. Docker can then stop working until it is repaired.
- **On Windows the disk file of Docker grows, but does not shrink by itself.** Deleted data leaves empty room in it that Docker uses again. To give that
  room back to Windows, quit Docker Desktop, run `wsl --shutdown` (this stops all your WSL systems), open `diskpart` as administrator and type:

  ```text
  select vdisk file="C:\Users\<your name>\AppData\Local\Docker\wsl\disk\docker_data.vhdx"
  attach vdisk readonly
  compact vdisk
  detach vdisk
  exit
  ```

  The path is different if you moved Docker's data. Do not start Docker before `detach vdisk` is done. Never use "Reset to factory defaults" for this,
  it deletes the data of all your projects.

### Make a patch

The driver is Mesa plus the patches in [driver/patches](driver/patches). Do not edit a patch by hand. Write a small Python script that edits the Mesa source,
and a text file with the commit message:

```python
# edit.py, runs inside the Mesa folder with all our patches applied
p = "src/panfrost/vulkan/csf/panvk_vX_cmd_draw.c"
s = open(p).read()
old = "the exact lines to replace"
assert s.count(old) == 1
open(p, "w").write(s.replace(old, "the new lines"))
```

```bash
bash driver/edit.sh edit.py message.txt    # adds the next numbered patch
bash driver/all.sh kraid                   # builds with it
```

- One change is one patch and one commit.
- The message starts with the part of Mesa, for example `panvk/csf: do not wait twice for ...`. Then say what was wrong, why, and what the change does.
- Add a line for the patch under "Our patches" in [driver/README.md](driver/README.md).
- If a change could go wrong in a game, give it a switch (an environment variable), so that it can be turned off without a new build.

### Test it

Write a small test first that fails without your change, see `tools/`. The first lines of each test say how to run it. Then, with the phone on USB and no game open:

```bash
adb shell mkdir -p /data/local/tmp/vkt                    # once
QUICK=1 bash driver/check.sh kraid 0.0.1-dev1             # first checks, then the package is in the phone's Downloads
```

After that, try the package in a game. Install the driver only through an app, never into the system. The parts of the longer test are explained in
[WORKFLOW.md](WORKFLOW.md#the-gate). `ONLY="shaders waits" bash driver/check.sh kraid 0.0.1-dev1` runs only the named ones.
**These tests load the GPU.** Let the phone cool down in between. `PAUSE=600` rests ten minutes whenever the phone gets warm.

You do not have to run the full gate, the maintainer does that before a release. The part `vktest` needs the FauxVkTest app, leave it out if you do not have it.

### Send a pull request

- **Into `own-build`, not `main`.** GitHub suggests `main`, so change it. `main` only moves at a release.
- Say what you measured, on which phone, and what you did not test. "Not tested" is a fine answer, a guess written as a fact is not.
- Leave `progress/`, `ROADMAP.md`, `VERSIONS.md` and the tables in the README alone. They are written by a script from measurements of the maintainer.
- Never change an expected result to make a test pass.
- No logs, captures, built drivers or game files in the repository.
- If someone else's patch got the same number first, the maintainer changes yours.

An automatic check looks at the scripts and applies all patches to the clean source. It does not build the driver. The maintainer builds it, looks at a game,
and then merges it. A change that is right can still be turned down, for example when it is slower in games. You will get the reason.

## Being decent

Be friendly and stick to the matter. Any language is fine, a short English translation helps. Do not take problems with this driver to Mesa, zenithblue-oss
or faux123, unless you can show the same fault in their version. The maintainer removes insults and spam.
