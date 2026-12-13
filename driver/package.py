"""Packs a built driver and the switch wrapper into a package GameNative and similar apps can import.
usage: python package.py <variant> <version, for example dev2> <NDK folder>
Refuses to pack when the library is older than the newest patch, so a failed build cannot ship an old driver."""
import glob, hashlib, json, os, subprocess, sys, tempfile, zipfile
variant, version, ndk = sys.argv[1:4]
here = os.path.dirname(os.path.abspath(__file__)); root = os.path.dirname(here)
lib = f"{here}/out/{variant}/libvulkan_panfrost.so"
newest = max((os.path.getmtime(p) for p in glob.glob(here + "/patches/*.patch")), default=0)
if os.path.getmtime(lib) < newest: sys.exit("the library is older than the newest patch: build first")
host = next(d for d in glob.glob(ndk + "/toolchains/llvm/prebuilt/*"))
clang = host + "/bin/clang" + (".exe" if os.name == "nt" else "")
tmp = tempfile.mkdtemp(); shim = tmp + "/libvulkan_panfrost.so"
subprocess.run([clang, "--target=aarch64-linux-android29", "-O2", "-Wall", "-fPIC", "-shared", "-fvisibility=hidden", "-Wl,-soname,libvulkan_panfrost.so",
                "-Wl,-z,max-page-size=16384", root + "/wrapper/shim.c", "-o", shim, "-llog", "-ldl"], check=True)
sha = hashlib.sha256(open(lib, "rb").read()).hexdigest()
meta = {"schemaVersion": 1, "name": f"PanVK G1 {version} (own build)", "description": "UNOFFICIAL development build for Mali-G1-Ultra. Mesa 5a07217 with zenithblue-oss/panvk-kbase-android patches at cf70e02 and our own patches"
        + (", with the Kraid shader compiler (used when debug.g1.env contains PAN_USE_KRAID=all)" if variant == "kraid" else "") + f". Known to fail some driver tests. Lib {sha[:12]}.",
        "author": "DanishSalute, based on Mesa and zenithblue-oss/panvk-kbase-android", "packageVersion": f"g1{version}", "vendor": "Mesa", "driverVersion": "26.3.0-devel", "minApi": 29, "libraryName": "libvulkan_panfrost.so"}
out = f"{here}/out/panvk_g1{version}_{variant}_test.adpkg.zip"
with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
    z.writestr("meta.json", json.dumps(meta, indent=2)); z.write(root + "/LICENSE", "LICENSE"); z.write(shim, "libvulkan_panfrost.so"); z.write(lib, "libvulkan_g1real.so")
print(out, sha[:12])
