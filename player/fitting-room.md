# First-person fitting room

Launch the native `fitting_room` executable from the repository root, or pass `--root PATH` to point it at the asset pack. Each slot menu accepts any of the 32 sets or Unequipped. Equipped mass includes all four slots. Arm defence is the physical protection of the current arm piece. Sleeves and gauntlets use the same elbow, wrist and palm transforms as the bare hands. The head, body and leg choices contribute to the load display. [32 complete outfits](../review/armour-sets.jpg)

Drag in the left or right half of the viewport to move that controller horizontally or vertically. Scroll over either half to bring that controller closer or farther away. Choose the left and right gestures independently. The five settings drive trigger, squeeze and capacitive touches through the Touch fallback. Point extends the index finger, fist curls all digits, thumb up releases thumb contact, open releases all contacts, and pinch bends the index toward the opposing thumb. Ctrl+W closes the window.

The review starts at a 1.66 m eye height, with each grip 13 cm from the midline, 19.5 cm below the eye and 43 cm forward. The view looks down 24 degrees. Each capture uses the same left point and open right hand. It samples the base or armour atlas at the cooked mesh UVs, modulated by vertex colour and a directional light. These frames exercise the actual native skin with simulated controller poses. [Matched poses in bare hands, cloth sleeves and plate](../review/first-person-armour.jpg)

From the repository root, compile with FLTK 1.4, OpenGL, EGL, libpng, Fontconfig and the Mecha Hack XR headers. For example:

```sh
c++ -std=c++20 -O2 -I../Mecha-Hack-XR/include native/fitting_room.cpp \
  -o /tmp/fitting_room $(fltk-config --use-gl --cxxflags --ldflags) -lEGL -lpng -lfontconfig
/tmp/fitting_room
python3 tools/render_fitting_room.py /tmp/fitting_room
```

The Python wrapper calls `fitting_room --review DIRECTORY`, then captions the three PNG captures using the armour catalogue and balance records. Batch rendering uses a surfaceless EGL OpenGL context and works with Mesa software rendering on machines without a display. Actual optical/controller input enters through the runtime adapter. [OpenXR integration](README.md)
