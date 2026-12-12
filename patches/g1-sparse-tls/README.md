# Mali-G1 (v14) crash fix for v2.0.0

**Unofficial.** Not made or supported by faux123. Please report problems with this build in this fork, not upstream.

**What:** turns off sparse device TLS (shader scratch memory) on v14 GPUs.

**Why:** with it on, v2.0.0 loses the device (`DEVICE_LOST`) on the Mali-G1-Ultra. Reported upstream in [rp4pro issue 20](https://github.com/faux123/panvk-faux123-driver-rp4pro/issues/20).

**How:** the driver source is private, so `patch.py` changes one instruction in the released library. Other GPUs run the same code as before.

## Test

Oppo Find X9, Mali-G1-Ultra MC12, Android 17, FauxVkTest 1.36 checks:

| Check | v2.0.0 | Patched |
|---|---|---|
| `stress.tess_mixed_levels` | 0/10 pass | 10/10 pass |
| `perf.bc_texture_stats` | 0/10 pass | 10/10 pass |
| All 108 checks, one run | 2 fail | 0 fail |

**Not tested:** games, extra memory use, and any other device.

## Use

```
python patch.py libvulkan_panfrost.so patched.so
```

The input must be the v2.0.0 library. The script checks its SHA-256 and stops if it does not match.

| File | SHA-256 |
|---|---|
| Original | `31fdc15e5a8becd21e813bcd363eec4fcb50efc7f9df957149b696e72a6b15ba` |
| Patched | `21b959fbb8018679746413148058f63762a9b71db768e7f9164bf08fa71eabee` |

## Credit

The driver is by [faux123](https://github.com/faux123), built on Mesa and [zenithblue-oss/panvk-kbase-android](https://github.com/zenithblue-oss/panvk-kbase-android). The idea follows zenithblue [patch 0148](https://github.com/zenithblue-oss/panvk-kbase-android/blob/main/patches/jm-v7-wip/0148-panvk-csf-no-sparse-device-TLS-on-v14.patch). Found and patched with help from Claude (AI).
