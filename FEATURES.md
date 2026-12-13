# Wind controls and weather response

| Mode | Behavior |
| --- | --- |
| Auto | A fresh profile starts at 15% and uses Adaptive when a valid field reading arrives. |
| Manual | One fixed percentage with the game's gust timing. |
| Adaptive | Clear weather uses your baseline. Weather lifts increase the target towards native wind. |
| Serenity | A fixed 8% breeze. |
| Vanilla | Native wind. Press Ctrl+F10 again to resume the previous mode. |

With the optional Crimson Mod Menu installed, use F5 to open Wind, Response or Hotkeys. Hold Space on Save for half a second.

Response changes the remaining gap to full wind. A calm baseline of 10% and a rain lift of 50% give a 55% rain target. Choose Classic, Steady or Cinematic for transitions. Storm flags still target full strength in Adaptive.

The optional controller handoff depends on the reader seeing a reported override. Keep only one direct wind modifier enabled.

See the [controls and install guide](README.md) for details. The [read-only API example](examples/read_wind.cpp) shows how other mods can consume a current wind reading.
