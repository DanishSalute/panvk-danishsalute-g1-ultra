# g1fix2: crash and lighting fixes for Mali-G1 (v14)

**Unofficial.** Not made or supported by faux123. This replaces [g1fix1](../g1-sparse-tls).

The driver source for faux123 v2.0.0 is private, so `patch.py` changes two instructions in the released library. Both are in v14-only code. Other GPUs run the same code as before.

| Change | Fixes |
|---|---|
| Sparse TLS (shader scratch memory) off | `DEVICE_LOST` in FauxVkTest |
| Sparse WLS (compute shader shared memory) off | Square lighting artifacts in Monster Hunter: World |

## Test

Oppo Find X9, Mali-G1-Ultra MC12, Android 17, FauxVkTest 1.36 checks:

| Check | v2.0.0 | g1fix2 |
|---|---|---|
| `stress.tess_mixed_levels` | 0/10 pass | 10/10 pass |
| `perf.bc_texture_stats` | 0/10 pass | 10/10 pass |
| All 108 checks, one run | 2 fail | 107 pass, 1 unsupported |

The artifact fix was confirmed in the game by setting `PANVK_WLS_SPARSE=0` on g1fix1. g1fix2 builds the same setting in. FauxVkTest does not catch this bug.

## Use

```
python patch.py libvulkan_panfrost.so patched.so
```

The input must be the v2.0.0 library. The script checks its SHA-256 and stops if it does not match.

| File | SHA-256 |
|---|---|
| Original library | `31fdc15e5a8becd21e813bcd363eec4fcb50efc7f9df957149b696e72a6b15ba` |
| Patched library | `a9f5e39e564b9be716ffe144c759251a26ab65eda4fdd456958b314d50559f98` |

## Credit

The TLS change follows zenithblue [patch 0148](https://github.com/zenithblue-oss/panvk-kbase-android/blob/main/patches/jm-v7-wip/0148-panvk-csf-no-sparse-device-TLS-on-v14.patch). Found and patched with help from Claude (AI).
