"""Packs a built driver and the switch wrapper into a package GameNative and similar apps can import.
usage: python package.py <variant> <version, for example 0.2.0> <NDK folder>
Names follow the scheme in README.md (Names and versions).
Refuses to pack when the library is older than the newest patch, so a failed build cannot ship an old driver."""
import glob, hashlib, json, os, re, subprocess, sys, tempfile, zipfile
variant, version, ndk = sys.argv[1:4]
if not re.fullmatch(r"\d+\.\d+\.\d+(-(dev|beta)\d+)?", version): sys.exit("version must look like 0.1.0, 0.1.0-beta1 or 0.1.0-dev2")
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
stage = "Development build for testing, expect crashes and glitches. " if "-dev" in version else "Beta build. " if "-beta" in version else "Early version, some games may crash or show glitches. " if version.startswith("0.") else ""
meta = {"schemaVersion": 1, "name": f"PanVK DanishSalute v{version} (Mali-G1)",
        "description": f"Unofficial Vulkan driver for Mali-G1-Ultra phones. {stage}Not made or supported by Arm, Mesa, zenithblue-oss or faux123. Based on Mesa 5a07217 and zenithblue-oss/panvk-kbase-android cf70e02. Library {sha[:12]}.",
        "author": "DanishSalute, based on Mesa PanVK and zenithblue-oss/panvk-kbase-android", "packageVersion": f"v{version}", "vendor": "Mesa", "driverVersion": "26.3.0-devel", "minApi": 29, "libraryName": "libvulkan_panfrost.so"}
out = f"{here}/out/panvk_danishsalute_v{version}_mali-g1.adpkg.zip"
with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
    z.writestr("meta.json", json.dumps(meta, indent=2)); z.write(root + "/LICENSE", "LICENSE"); z.write(shim, "libvulkan_panfrost.so"); z.write(lib, "libvulkan_g1real.so")
print(out, sha[:12])
