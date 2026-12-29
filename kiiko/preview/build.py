#!/usr/bin/env python3
"""Compiles the Kiiko screens with the firmware's own drawing code for this computer.

  python3 kiiko/preview/build.py [--check]     then run .artifacts/preview/preview

Needs one earlier firmware build (for the ArduinoJson download). Functions the
screens link to but never call here stay unresolved, so only macOS is supported.
"""
import concurrent.futures as cf
import glob
import os
import subprocess
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "../.."))
OUT = os.path.join(ROOT, ".artifacts/preview")
os.chdir(ROOT)
os.makedirs(OUT, exist_ok=True)

inc = ["kiiko/preview/stubs", "src"] + sorted(glob.glob(".pio/libdeps/*/ArduinoJson/src"))[:1]
for lib in sorted(glob.glob("lib/*")) + sorted(glob.glob("freeink-sdk/libs/*/*")):
    inc += [d for d in (lib, lib + "/src", lib + "/include") if os.path.isdir(d)]
flags = ["-w", "-O1", "-g", "-DCROSSPOINT_EMULATED=1", "-DFREEINK_DEVICE_X4=1", "-DFREEINK_DEVICE_X3=1",
         "-DEINK_DISPLAY_SINGLE_BUFFER_MODE=1", '-DCROSSPOINT_VERSION="0.1.0-kiiko"', "-DLOG_LEVEL=1",
         "-DXML_GE=0"] + ["-I" + d for d in inc]

sources = [
    "kiiko/preview/preview.cpp", *glob.glob("src/kiiko/*.cpp"), *glob.glob("lib/GfxRenderer/*.cpp"),
    *glob.glob("src/components/themes/**/*.cpp", recursive=True), "src/components/UITheme.cpp",
    *glob.glob("src/components/*.cpp"), *glob.glob("lib/I18n/*.cpp"), *glob.glob("lib/Utf8/*.cpp"),
    *glob.glob("lib/MiniBidi/*.c*"), *glob.glob("lib/OtShaper/*.cpp"), "lib/EpdFont/EpdFont.cpp",
    "lib/EpdFont/EpdFontFamily.cpp", "lib/EpdFont/FontDecompressor.cpp", "lib/EpdFont/ComplexShaper.cpp",
    "lib/InflateReader/InflateReader.cpp", "lib/FsHelpers/FsHelpers.cpp", "lib/uzlib/src/tinflate.c", "lib/Memory/BuildScratch.cpp",
    "freeink-sdk/libs/ui/FreeInkUI/src/FreeInkUI.cpp", "src/util/ButtonNavigator.cpp", "src/MappedInputManager.cpp",
    "src/activities/Activity.cpp", "src/activities/util/ConfirmationActivity.cpp",
]
sources = list(dict.fromkeys(sources))

stubs = glob.glob("kiiko/preview/stubs/**/*.h", recursive=True)  # a new stub can shadow any header


def build(src):
    obj = os.path.join(OUT, src.replace("/", "_") + ".o")
    deps = obj[:-2] + ".d"
    if os.path.exists(obj) and os.path.exists(deps):
        used = open(deps).read().split(":", 1)[1].replace("\\\n", " ").split()
        if all(os.path.exists(d) and os.path.getmtime(d) < os.path.getmtime(obj) for d in used + stubs):
            return src, obj, None
    lang = ["cc", "-std=gnu11"] if src.endswith(".c") else ["c++", "-std=gnu++20", "-fno-exceptions"]
    run = subprocess.run([*lang, *flags, "-MMD", "-c", src, "-o", obj], capture_output=True, text=True)
    return src, obj, run


failed = False
objects = []
with cf.ThreadPoolExecutor(3) as pool:
    for src, obj, run in pool.map(build, sources):
        objects.append(obj)
        if run and run.returncode:
            failed = True
            lines = [l for l in run.stderr.splitlines() if "error" in l]
            print("==", src, *lines[:6], sep="\n")
if failed or "--check" in sys.argv:
    sys.exit(failed)
sys.exit(subprocess.call(["c++", "-o", OUT + "/preview", *objects, "-Wl,-undefined,dynamic_lookup",
                          "-Wl,-no_fixup_chains"]))
