#!/usr/bin/env python3
"""Build and sign a standalone Quest 3 APK from the native dungeon and Mecha Quest libraries."""
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import zipfile

from stage_runtime import stage

ROOT = Path(__file__).resolve().parents[1]
PACKAGE = ROOT / "packaging/quest"
BUILD = ROOT / "build/quest"
ENGINE = Path(os.environ.get("MECHA_HACK_XR_DIR", ROOT.parent / "Mecha-Hack-XR")).resolve()
ENGINE_BUILD = Path(os.environ.get("MECHA_QUEST_BUILD_DIR", ENGINE / "build-mecha-quest")).resolve()
DEPS = Path(os.environ.get("IRON_DEPS", ROOT.parent / "Iron-Soldier-XR/.deps/src")).resolve()
SDK = Path(os.environ.get("ANDROID_HOME", Path.home() / "Android/Sdk")).resolve()
NDK = Path(os.environ.get("ANDROID_NDK_HOME", SDK / "ndk/29.0.14206865")).resolve()
TOOLS = SDK / "build-tools/36.1.0"
PLATFORM = SDK / "platforms/android-34/android.jar"
LLVM = NDK / "toolchains/llvm/prebuilt/linux-x86_64"
OUTPUT = ROOT / "build/releases/vesper-ossuary-quest3-arm64.apk"


def run(*args):
    subprocess.run(args, check=True)


def package(tmp):
    game = tmp / "assets/game"
    stage(game, ENGINE)
    licenses = game / "licenses"
    for source, name in [(DEPS / "sdl2/LICENSE.txt", "SDL2.txt"), (DEPS / "openxr-android/META-INF/LICENSE", "openxr.txt"),
                         (NDK / "NOTICE", "Android-NDK.txt"), (NDK / "NOTICE.toolchain", "Android-toolchain.txt")]:
        shutil.copy2(source, licenses / name)
    revision = hashlib.sha256()
    for path in sorted(game.rglob("*")):
        if path.is_file():
            revision.update(path.relative_to(game).as_posix().encode() + b"\0" + hashlib.sha256(path.read_bytes()).digest())
    (game / "revision.txt").write_text(revision.hexdigest())
    libs = tmp / "lib/arm64-v8a"
    libs.mkdir(parents=True)
    for source in [BUILD / "libvesper-ossuary.so", ENGINE_BUILD / "deps/sdl2/libSDL2.so",
                   DEPS / "openxr-android/jni/arm64-v8a/libopenxr_loader.so",
                   LLVM / "sysroot/usr/lib/aarch64-linux-android/libc++_shared.so"]:
        destination = libs / source.name
        shutil.copy2(source, destination)
        run(LLVM / "bin/llvm-strip", "--strip-unneeded", destination)
    for name in ("classes", "dex"):
        (tmp / name).mkdir()
    sdl_java = DEPS / "sdl2/android-project/app/src/main/java"
    run("javac", "-source", "8", "-target", "8", "-bootclasspath", PLATFORM, "-classpath",
        TOOLS / "core-lambda-stubs.jar", "-d", tmp / "classes", *sorted(PACKAGE.glob("*.java")), *sorted(sdl_java.rglob("*.java")))
    run("jar", "cf", tmp / "classes.jar", "-C", tmp / "classes", ".")
    run(TOOLS / "d8", "--min-api", "30", "--lib", PLATFORM, "--output", tmp / "dex", tmp / "classes.jar")
    unsigned = tmp / "unsigned.apk"
    run(TOOLS / "aapt2", "link", "-I", PLATFORM, "--manifest", PACKAGE / "AndroidManifest.xml", "-o", unsigned)
    with zipfile.ZipFile(unsigned, "a", zipfile.ZIP_DEFLATED) as archive:
        archive.write(tmp / "dex/classes.dex", "classes.dex")
        for directory in [tmp / "assets", tmp / "lib"]:
            for path in sorted(directory.rglob("*")):
                if path.is_file():
                    archive.write(path, path.relative_to(tmp))
    apk = tmp / "vesper.apk"
    run(TOOLS / "zipalign", "-P", "16", "-f", "4", unsigned, apk)
    store = os.environ.get("VESPER_KEYSTORE")
    password_file = os.environ.get("VESPER_KEYSTORE_PASSWORD_FILE")
    if bool(store) != bool(password_file):
        raise ValueError("Set both VESPER_KEYSTORE and VESPER_KEYSTORE_PASSWORD_FILE for custom signing")
    run(TOOLS / "apksigner", "sign", "--ks", store or Path.home() / ".android/debug.keystore",
        "--ks-pass", "file:" + password_file if store else "pass:android", "--v4-signing-enabled", "false", apk)
    run(TOOLS / "apksigner", "verify", "--verbose", apk)
    run(TOOLS / "zipalign", "-c", "-P", "16", "4", apk)
    os.replace(apk, OUTPUT)


if __name__ == "__main__":
    if "JAVA_HOME" in os.environ:
        os.environ["PATH"] = os.path.join(os.environ["JAVA_HOME"], "bin") + os.pathsep + os.environ["PATH"]
    run("cmake", "-S", PACKAGE, "-B", BUILD, "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release",
        "-DCMAKE_TOOLCHAIN_FILE=" + str(NDK / "build/cmake/android.toolchain.cmake"),
        "-DANDROID_ABI=arm64-v8a", "-DANDROID_PLATFORM=android-30", "-DANDROID_STL=c++_shared",
        "-DMECHA_HACK_XR_DIR=" + str(ENGINE), "-DMECHA_QUEST_BUILD_DIR=" + str(ENGINE_BUILD), "-DIRON_DEPS=" + str(DEPS))
    run("cmake", "--build", BUILD, "--parallel", "4")
    OUTPUT.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=BUILD) as temporary:
        package(Path(temporary))
    print(OUTPUT)
