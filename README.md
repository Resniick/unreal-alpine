# Alpine

A downhill ski game in Unreal Engine 5.9. Choose a track, ski between the gates and beat your own best score. Your best run on each track comes back as a blue ghost.

## Play it

You do not need Unreal Engine. On 64-bit Windows 10 or 11 with a DirectX 12 graphics card:

1. Download `Alpine-Windows.zip` from the [latest release](https://github.com/Resniick/unreal-alpine/releases/latest).
2. Unpack the whole folder and open `Alpine.exe`.

Windows may warn about an unknown program, because the game is not signed. Choose **More info**, then **Run anyway**.

## Build it yourself

You need Windows and:
- Unreal Engine 5.9, including its **Templates and Feature Packs** option
- Visual Studio with the C++ tools for games (MSVC 14.50)
- Git with Git LFS. Clone the repository; GitHub's "Download ZIP" may leave out the large files.

Then, in PowerShell in the project folder:

```powershell
powershell -ExecutionPolicy Bypass -File Tools\build.ps1
```

This finds the engine, copies the skier's body from it and compiles the code. Run it once before you open the project. After that, open `Alpine.uproject` and press Play, or run `Tools\package.ps1` to make a stand-alone game in `Packaged\Windows`.

If the engine is not found, set the environment variable `UE_ROOT` to its folder.

## Controls

| | Keyboard | Gamepad |
|---|---|---|
| Turn | A / D or arrows | Left stick |
| Tuck (faster) | W, Up or Space | Right trigger |
| Brake | S or Down | Left trigger |
| Restart run | R | Y |
| Change camera | C | Right bumper |
| Pause | Esc or P | Start |

## Score

Each gate gives 100 points, plus up to 100 for skiing close to the turning pole, times your streak. Missing a gate costs 150 and the streak, and a fall costs 300. At the finish you get a time bonus, and 2000 if you missed nothing. The rules are at the top of `Source/Alpine/Core/AlpineRace.h`.

## Change things

- **Light, sky and fog:** the `LOOKS` table in `Tools/Bake/make_levels.py`, then `Tools\rebuild.ps1 -KeepMeshes`.
- **Tracks (length, slope, gates, jumps):** `Source/Alpine/Core/AlpineTrack.cpp`, then `Tools\rebuild.ps1`.
- **Add your own objects:** open a map in `Content/Alpine/Maps` and place them. A rebuild keeps them.

Close the editor before running these:

| Script | What it does |
|---|---|
| `Tools\build.ps1` | Compiles the C++ code |
| `Tools\test.ps1` | Runs the automated tests |
| `Tools\rebuild.ps1` | Compiles, then rebuilds materials and levels |
| `Tools\shots.ps1` | Lets the autopilot ski and saves pictures |
| `Tools\package.ps1` | Makes the stand-alone game |
| `Tools\zip.ps1` | Packs that game into a zip to share |

Run them the same way as `build.ps1` above.

## Made by others

- The skier's body is Epic Games' mannequin. It comes with Unreal Engine and is not stored here.
- The [Barlow](https://github.com/jpt/barlow) font is by The Barlow Project Authors, under the SIL Open Font License (`Content/Slate/Fonts/OFL.txt`).

The other models, textures, sounds and levels are made by the scripts in `Tools`.
