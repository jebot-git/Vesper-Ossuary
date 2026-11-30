# Quest 3 dungeon navigation playtest

Open **Vesper Navigation Recorder** under Unknown Sources. Stand at the center of the intended 2 × 1.8 m area. The app starts a fresh walk on seed 137 and records automatically. Use the Touch controllers for this test.

Walk the dungeon as the architecture suggests. Use the grips to climb when a route includes a ladder. **Click left Y once for each generator failure** and keep walking if possible. Examples include having to turn around in open space, reaching a physical boundary before the visible turn, or finding no walkable continuation. Holding Y counts once. A press records a failure even if the tester later finds another way through.

The recorder writes a left-eye MP4 and a JSON Lines route log into the navigation app’s external files. The route includes floor, room, tracked-space and dungeon-space head poses, tracking interruptions, and a timestamped `generator_failure` for each Y click. During tracking loss, a reported click uses the last known location and is marked untracked. The session header records the seed and effective bounds in metres. Video segment metadata gives the first frame’s Unix timestamp in milliseconds for alignment with the route. Video contains the app image only, without microphone audio. Leave the app normally to finalize the MP4 before copying files.

Reconnect to the headset with ADB to retrieve the session. Replace SERIAL with its USB serial or wireless ADB address.

```sh
adb -s SERIAL pull /sdcard/Android/data/org.de_xr.vesperossuary.navigation/files/recordings/ ./navigation-recordings/
```

Each Y marker reports a dungeon defect. Classify it during review using the tester’s observation and the paired video. Count graphical defects separately from navigation failures. Preserve the raw marker and record its classification against the route filename and failure number. A session without markers records only that the tester reported none.
