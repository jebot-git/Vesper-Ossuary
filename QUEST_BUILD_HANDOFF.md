# Build and sideload Vesper Ossuary for Quest 3

| Branch | Installed client | Package |
| --- | --- | --- |
| `feature/vesper-rhythm-combat` | Native rhythm dungeon with the PSX roster, armour, backpack, pickups and Nocte styles. A new session starts in Corridor Whip. | `org.de_xr.vesperossuary`, version 0.30, code 30 |
| `main` | Native dungeon with the main branch's cooked assets and combat. | `org.de_xr.vesperossuary`, version 0.6, code 6 |

## Choose the checkout

Build from the root of the branch you intend to deploy. Each checkout owns its CMake cache, content manifest and release directory. For example, from an existing clone, the following creates a separate main checkout next to it.

```sh
git fetch origin
git worktree add --detach ../vesper-main-quest origin/main
cd ../vesper-main-quest
```

For the prototype, use `origin/feature/vesper-rhythm-combat` and a different worktree path. Record `git rev-parse HEAD` with the APK so the build can be reproduced.

## Build the arm64 Release APK

Use CMake, Ninja, Python 3 and a full JDK with both `javac` and `jar`. The packaging script targets Android platform 34 with build-tools 36.1.0 and NDK 29.0.14206865. Native code targets API 30. The following environment is available on the de-xr build host. On another host point the variables at the equivalent installations.

```sh
export JAVA_HOME="$HOME/.local/share/entryway-toolchains/jdk-17.0.20.1+1"
export ANDROID_HOME="$HOME/Android/Sdk"
export ANDROID_NDK_HOME="$ANDROID_HOME/ndk/29.0.14206865"
export MECHA_HACK_XR_DIR="$HOME/de-xr/Mecha-Hack-XR"
export MECHA_QUEST_BUILD_DIR="$MECHA_HACK_XR_DIR/build-mecha-quest"
export IRON_DEPS="$HOME/de-xr/Iron-Soldier-XR/.deps/src"
export PATH="$JAVA_HOME/bin:$ANDROID_HOME/platform-tools:$PATH"
python3 tools/build_quest.py
```

The Mecha Quest build must supply its arm64 Release SDL2 library, generated SDL2 headers and static libopus archive. The Iron cache supplies the Android OpenXR loader and headers, SDL2 Java sources, JSON and audio dependencies. Both projects also supply distribution licences. The Quest CMake configuration and `tools/build_quest.py` list the exact paths accessed. Check the first missing path if configuration or packaging fails.

The script stages the branch's runtime data, builds the native library, compiles the Java activity, aligns the APK, signs it and verifies its signature. The normal prototype build includes the Infirmary Relic set, the PSX assets, the playlist and the Nocte recordings. The navigation recorder has a separate package and launch path. Use the command above for a combat build.

Both branches write `build/releases/vesper-ossuary-quest3-arm64.apk`. Record its SHA-256 with the branch and commit.

```sh
apk=build/releases/vesper-ossuary-quest3-arm64.apk
sha256sum "$apk"
"$ANDROID_HOME/build-tools/36.1.0/apksigner" verify --verbose "$apk"
```

The default signer is the local Android debug key. For another signing identity, set both `VESPER_KEYSTORE` and `VESPER_KEYSTORE_PASSWORD_FILE`. Keep using the signer of the installed app when updating it.

## Install and verify

Identify the authorized device, then set `serial` to its USB serial or wireless ADB address. Check the model before installing on a host with multiple headsets.

```sh
adb devices -l
serial='REPLACE_WITH_QUEST_3_SERIAL'
adb -s "$serial" shell getprop ro.product.model
adb -s "$serial" install -r "$apk"
adb -s "$serial" shell am start -W -n org.de_xr.vesperossuary/.DungeonActivity
adb -s "$serial" shell dumpsys package org.de_xr.vesperossuary | rg 'versionCode=|versionName=|lastUpdateTime='
adb -s "$serial" shell pidof org.de_xr.vesperossuary
```

An in-place update retains the existing save. The main and prototype clients share an Android application ID. Android normally rejects installation of code 6 over code 30 and rejects replacement by a different signer. Use a separate test headset for the lower-version main build if the current save must be preserved.

On the first launch after a content change, the activity extracts the staged game data before starting OpenXR. Check logcat for extraction errors, native exceptions, stereo swapchain creation and session start. An unmounted headset can submit frames while tracking is unavailable. Wear the headset to check both hands, open the backpack, aim at a pocket and try a combat exchange.

The prototype pause menu shows the current rhythm style. Cycle that row to select Corridor Whip, Fury Cadence, Wallrun Ballet, Chain Conductor or Standard Rhythm. For a cold-start smoke test of one style, pass an Android activity extra, for example `adb -s "$serial" shell am start -S -W -n org.de_xr.vesperossuary/.DungeonActivity --es nocte_mode chain`. Loading a save restores its recorded style.

Prototype control details are in `prototypes/nocte_rhythm_combat/README.md`. Wearable fitting and rebuilding are in `prototypes/psx_props_armour/VR-fitting.md`.
