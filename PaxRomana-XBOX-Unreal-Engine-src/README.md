# Pax Romana — Unreal Engine edition

The same game as `PaxRomana-XBOX-CSharp-src` (Level Zero: The Keys, and Level One: BlitzScheiss Mountain), on
Unreal Engine 5.

> **Status.** The game itself (rules, both levels, the generated world, textures and sound) is ported and tested.
> The Unreal layer that draws it, plays its sound and reads the controller **has been written but not yet compiled
> or run**: Unreal Engine was not installed on the machine it was written on. Expect compile errors and wrong
> brightness or colours on the first run; see *First run* below.

> **Xbox.** Unreal Engine 5 cannot build for an Xbox in Developer Mode (that mode runs UWP apps only, and Unreal 5
> has no UWP target). Running this edition on an Xbox needs membership of an Xbox developer programme (ID@Xbox),
> Microsoft's GDK and Epic's Xbox extensions, and a Windows PC to build on. Until then it runs on a Mac or a
> Windows PC, and the C# edition remains the one that runs on the console.

## How it is put together

| Folder | What it is |
| --- | --- |
| `Source/PaxRomana/Sim/` | The game, in plain C++ with no engine headers: rules, player, rifle and ballistics, the garrison, both missions, and everything that is generated (castle, facility, terrain, trees, textures, sound effects, the HUD's layout). A file-for-file port of `PaxRomana-XBOX-CSharp-src/Game/`. |
| `Source/PaxRomana/` | The Unreal layer. `PaxGame` is the game loop, input, camera and HUD hook; `PaxScene` turns the generated world into meshes, materials, lights and fog; `PaxAudioDevice` plays the sound; `PaxConvert.h` converts coordinates and colours. |
| `Tests/` | The rules test (the same 129 checks as the C# edition) and a build script. Needs only a C++ compiler. |
| `Tools/` | Scripts: `setup.sh`, `build.sh`, `run.sh`, and `make_materials.py`, which creates the game's materials. |
| `Content/Voice/` | The intro narration (four WAVE files). The only files the game loads apart from its materials. |
| `Config/` | Project settings. The game has no map of its own: it runs on the engine's empty `Entry` map and builds everything in code. |

Nothing is modelled or painted in the editor. As in the C# edition, every mesh, texture and sound effect is
generated at start-up; Unreal adds real shadows, a sky with atmosphere, fog, bounced light and tone mapping.

## Test the game rules (no engine needed)

    cd Tests
    ./run.sh

It compiles `Sim/` with the same strictness Unreal uses, checks that the files also compile as one unit (Unreal
joins source files together), and runs the checks.

## Set up Unreal Engine on a Mac

The short version is below; [GETSTARTED.md](GETSTARTED.md) has the full toolchain, each step with a check, and
known problems.

1. Install the **Epic Games Launcher** (<https://www.unrealengine.com/download>) and sign in.
2. In the launcher: **Unreal Engine → Library → +**, choose **5.8** and install it to the default place
   (`/Users/Shared/Epic Games/UE_5.8`). No optional platforms are needed.
3. Install **Xcode 26.1.1**, the version Epic lists for Unreal 5.8 (Epic says 26.4 does not work).
4. Once: `xcodebuild -downloadComponent MetalToolchain`

If you install a different engine version, change `EngineAssociation` in `PaxRomana.uproject` to match.

## First run

    Tools/setup.sh        # once: compiles the game, then creates the materials in Content/Pax
    Tools/run.sh          # starts the game in a window
    Tools/run.sh --level 1

`Tools/build.sh` recompiles after a change to the C++. To use an engine that is not in the default place, set
`UE_ROOT`, for example `UE_ROOT="/Users/Shared/Epic Games/UE_5.8" Tools/setup.sh`. To build with an Xcode that is
not the selected one: `DEVELOPER_DIR=/path/to/Xcode.app/Contents/Developer Tools/setup.sh`.

Commit `Content/Pax/` after `setup.sh` has created it.

## Controls

The same as the C# edition: see `PaxRomana-XBOX-CSharp-src/README.md`. Press **H** (or **View** on a controller)
in the game for the list.

## What differs from the C# edition

- **Light.** Unreal lights the scene: the sun casts shadows, the sky is a physical atmosphere with clouds, and the
  haze is exponential fog set to the same reach. The C# edition's three-light rig is kept as the sun plus two
  shadowless fill lights, so the overall balance should be close; the exact look will need tuning on first run.
- **Trigger motors.** The engine has no channel for the two motors in the triggers, so the kick in the trigger
  when firing is not felt. The two body motors work as before.
- **Grass.** Far cells keep all their tufts instead of thinning with distance.
- **Rifle.** The rifle and arms are ordinary objects in the scene; held against a wall they can pass into it.
- **No start-up diary or on-screen error page.** Unreal has its own log (`Saved/Logs`).

## Changing the game

Game rules and generated content live in `Sim/`; change them there and run `Tests/run.sh`. `Sim/` must stay free
of engine headers, exceptions and run-time type information, and must compile with the flags in `Tests/run.sh`.
Where the same thing exists in the C# edition, keep the two in step.
