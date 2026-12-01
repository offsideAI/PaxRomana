# Getting started on a Mac

What to install, and in what order, to build and run the Unreal Engine edition of Pax Romana on a Mac. What the
project is and how it is laid out is in [README.md](README.md).

> **How far this has been tested.** Step 1 (the rules test) runs today. Steps 2 to 4 follow Epic's and Apple's
> published requirements. Steps 5 and 6 (compiling the Unreal layer and starting the game) **have not been run
> yet**: the layer was written on a Mac with no engine installed, so expect compile errors on the first build.
> Written 1 December 2026.

## The toolchain

| Tool | Version | Used for | Where it comes from |
| --- | --- | --- | --- |
| Mac with Apple Silicon | M1 or later; Epic recommends M3 and 32 GB of memory (16 GB minimum) | Everything | |
| macOS | Sonoma 14.5 or later. Epic recommends the latest Sequoia 15; see *Known problems* for macOS 26 | Everything | |
| A C++ compiler (`clang++`) | Any that handles C++20 | The rules test | Any Xcode, or Apple's Command Line Tools |
| Xcode | **26.1.1** (Epic's recommended version for Unreal 5.8; 26.0 is the minimum, and Epic says 26.4 does not work) | Compiling the game's C++ for the engine | Apple's developer downloads |
| Metal toolchain | The one that belongs to that Xcode | Compiling shaders | Downloaded by `xcodebuild` |
| Epic Games Launcher | Current | Installing the engine | Epic (needs a free Epic Games account) |
| Unreal Engine | **5.8** (the launcher installs the newest 5.8.x) | Building and running the game | Epic Games Launcher |

Nothing else is needed. The engine brings its own .NET (for its build tool) and its own Python (for
`Tools/make_materials.py`), and the three engine plugins the project uses (`ProceduralMeshComponent`,
`PythonScriptPlugin`, `EditorScriptingUtilities`) are part of every engine install. An Xbox or other controller is
optional: the game also plays with keyboard and mouse.

The Xcode and macOS versions are from Epic's
[macOS development requirements](https://dev.epicgames.com/documentation/en-us/unreal-engine/macos-development-requirements-for-unreal-engine)
page. Check it again if you install a different engine version.

## See what is already installed

    sw_vers -productVersion                # macOS version
    uname -m                               # arm64 on Apple Silicon
    mdfind "kMDItemCFBundleIdentifier == 'com.apple.dt.Xcode'"    # every Xcode on the disk
    xcode-select -p                        # the Xcode that is used by default
    ls "/Users/Shared/Epic Games"          # installed engines, e.g. UE_5.8

## 1. Run the rules test

This needs only a C++ compiler, so it is a quick way to check that the folder is intact before installing anything
large.

    cd Tests
    ./run.sh

It should end with `ALL CHECKS PASSED`. If `clang++` is missing, macOS offers to install the Command Line Tools;
accept, or run `xcode-select --install`.

## 2. Install Xcode 26.1.1

Several versions of Xcode can sit side by side, so there is no need to remove a newer one.

1. Sign in at <https://developer.apple.com/download/all/> with an Apple Account, search for **Xcode 26.1.1**, and
   download the `.xip` file. (The App Store only offers the newest Xcode.)
2. Double-click the `.xip` to unpack it, rename the app so the version is in its name, and move it to where you
   keep your Xcodes. These instructions use `/Applications/Xcode-26.1.1.app`.
3. In the terminal you will build from, point at that Xcode. This lasts for that terminal window only and leaves
   the default Xcode alone:

       export DEVELOPER_DIR="/Applications/Xcode-26.1.1.app/Contents/Developer"

4. Accept the licence and install its system components. This is needed once:

       sudo env DEVELOPER_DIR="$DEVELOPER_DIR" xcodebuild -runFirstLaunch

   The `env DEVELOPER_DIR=...` part matters: `sudo` drops the variable, and without it the command acts on the
   default Xcode instead.
5. Check: `xcodebuild -version` should print `Xcode 26.1.1`.

Every later step that mentions `DEVELOPER_DIR` assumes the `export` line above was run in the same terminal. Put it
in `~/.zshrc` only if you want this Xcode for everything.

## 3. Install the Metal toolchain

Since Xcode 26 the shader compiler is a separate download, and each Xcode has its own copy.

    xcodebuild -downloadComponent MetalToolchain

Check, in the same terminal:

    xcrun metal --version

It should print `Apple metal version ...`. If it prints `cannot execute tool 'metal' due to missing Metal
Toolchain`, the download did not happen for this Xcode: check `DEVELOPER_DIR` and run the download again.

## 4. Install the Epic Games Launcher and Unreal Engine 5.8

1. Download the launcher from <https://www.unrealengine.com/download> and drag it to Applications. With Homebrew,
   `brew install --cask epic-games` does the same.
2. Open it and sign in with an Epic Games account (free to create).
3. Go to **Unreal Engine → Library**, click **+** beside *Engine Versions*, and choose **5.8** in the new slot's
   version menu.
4. Click **Install** and keep the default location, `/Users/Shared/Epic Games/UE_5.8`. The scripts in `Tools/` look
   there. Under **Options** you can untick every target platform (Android, iOS, Linux and so on): the project
   builds only for the Mac.
5. Wait for the download. It is tens of gigabytes; the launcher shows the exact size before you confirm.

Check: `ls "/Users/Shared/Epic Games"` should list `UE_5.8`.

If you install another engine version, change `EngineAssociation` in `PaxRomana.uproject` to match. If you install
it somewhere else, set `UE_ROOT` to its folder before running the scripts, for example
`export UE_ROOT="/Volumes/Work/UE_5.8"`.

## 5. Build the game and create its materials

In the terminal where `DEVELOPER_DIR` is set, from this folder:

    Tools/setup.sh

This compiles the game's C++ for the engine (`Tools/build.sh`), then has the engine create the game's materials in
`Content/Pax` without opening a window. The first build takes a while, and it is the first time this code meets
the Unreal compiler: read the errors, fix them under `Source/PaxRomana/`, and run it again. It ends with
`Done. Start the game with Tools/run.sh`.

Commit `Content/Pax/` once it has been created. After that, `Tools/build.sh` alone is enough when the C++ changes;
run `Tools/setup.sh` again only if `Tools/make_materials.py` changes.

## 6. Run the game

    Tools/run.sh              # Level Zero, in a 1600 x 900 window
    Tools/run.sh --level 1    # Level One
    Tools/run.sh --fullscreen

Start it this way, from the terminal where `DEVELOPER_DIR` is set, and not from the Epic Games Launcher: a program
started from the launcher does not see the terminal's `DEVELOPER_DIR` and uses the default Xcode's Metal toolchain.
The first start compiles shaders and is slow. The engine's log is in `Saved/Logs/`.

## Known problems

These are from Epic's and Apple's forums. None has been tried on this project, because the engine has not yet been
installed alongside it.

- **The engine crashes as it starts, on macOS 26.5 or later.** Posters blame a change in macOS that broke the
  engine's Metal shader converter; they disagree on whether the 5.8 release fixed it. The reported workaround is to
  turn off bindless rendering. For the game: `Tools/run.sh -BindlessOff`. For `Tools/setup.sh`, which does not pass
  arguments on, add this to `Config/DefaultEngine.ini`:

      [ShaderPlatformConfig METAL_SM5]
      BindlessConfiguration=Disabled

      [ShaderPlatformConfig METAL_SM6]
      BindlessConfiguration=Disabled

  ([forum thread](https://forums.unrealengine.com/t/ue-5-8-preview-on-macos-xcode-26-5-is-crashing/2722969))
- **The editor's main window never appears, on Unreal 5.8.2 with macOS 26.** The editor runs and its menu bar
  works, but no window shows. This is about the full editor; whether it affects the game window that
  `Tools/run.sh` opens is not known, and `Tools/setup.sh` opens no window at all. Reported workaround for the
  editor: open **UnrealEditor → Preferences**, close it, then pick the editor in the **Window** menu.
  ([forum thread](https://forums.unrealengine.com/t/macos-5-8-2-editor-main-window-is-never-displayed-on-macos-26-regression-works-in-5-7/2762721))
- **The build refuses the Xcode version.** The range the engine accepts is in
  `Engine/Config/Apple/Apple_SDK.json` inside the engine folder. Use an Xcode in that range in preference to
  editing the file.
- **The build uses the wrong Xcode even though `DEVELOPER_DIR` is set.** Make 26.1.1 the default for the length of
  the build, then put the old default back:

      sudo xcode-select -s /Applications/Xcode-26.1.1.app/Contents/Developer
      Tools/setup.sh
      sudo xcode-select -s /path/to/your/usual/Xcode.app/Contents/Developer

- **The Metal toolchain download hangs at "Beginning asset download".** Reported on several Xcode versions
  ([Apple forum thread](https://developer.apple.com/forums/thread/847746)). Stop it and run the command again.
- **"Unreal Engine was not found".** The engine is not in `/Users/Shared/Epic Games`: set `UE_ROOT` (step 4).

## Other platforms

Only the Mac is covered here. Unreal Engine 5 cannot build for an Xbox in Developer Mode; what an Xbox build would
need is in [README.md](README.md).
