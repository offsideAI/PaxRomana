# OffsideGolf for Apple Vision Pro

The same game as `../OffsideGolf` (the Meta Quest edition): eighteen holes on Offside Island, par 71. This
edition is a native visionOS app, written in Swift with RealityKit, SwiftUI and ARKit. It opens straight into a
fully immersive space: the island is all round you.

> **How far this has been tested.** `./check.sh` passes: the rules and physics (the same checks as the Quest
> edition, with the same results), the course's mesh files, and a clean compile for both the visionOS
> simulator and the headset. **The app has never been launched**, not on a headset and not in the simulator.
> Everything you see (lighting, textures, the size and place of the board) and everything about how the club
> follows your hands or controllers is written from the SDK's interfaces and has not been looked at. Expect to
> tune it on the first run; see *First run*.
> Written 2 December 2026.

## What you need

| Tool | Version | Used for |
| --- | --- | --- |
| Xcode | 27.0, with the visionOS 27 SDK | Building. The app's minimum is visionOS 26. |
| Blender | 5.2 | Only for its Python (numpy), which generates the course |
| Apple Vision Pro, or the visionOS simulator | visionOS 26 or later | Running it |
| PlayStation VR2 Sense controllers | optional | A more exact swing than hand tracking gives |

## Make the course, then check everything

    ../tools/make_course.sh      # writes OffsideGolfAVP/Course/ (generated, not in git)
    ./check.sh                   # tests, mesh files, and a build for simulator and headset

## Run it

Open `OffsideGolfAVP.xcodeproj` in Xcode, choose an Apple Vision Pro simulator or your headset, and press Run.
For a headset, first pick your team under *Signing & Capabilities*.

From the terminal, with a simulator already booted:

    ./build.sh
    xcrun simctl install booted build/Build/Products/Debug-xrsimulator/OffsideGolf.app
    xcrun simctl launch booted com.offsideai.offsidegolf.avp

The simulator has no hands and no controllers, so play it there with the easy swing. Three launch arguments
help when trying things out:

| Argument | What it does |
| --- | --- |
| `-hole 9` | Starts a round on that hole at once, in easy mode |
| `-swing 1.0` | With `-hole`, plays one shot at that power a moment after starting |
| `-flipTextures YES` | Turns the ground and water textures over, north for south (see *First run*) |

## How to play

A board stands by the ball. It shows the hole, the distance, the club and the score, and has the buttons:
look at one and pinch.

| | |
| --- | --- |
| **Real swing, with your hands** | Grip your hands together as on a club: a right-hander's left hand on top. The club appears in them. Swing through the ball. |
| **Real swing, with PS VR2 Sense controllers** | The club is in your right controller (left, if you choose left-handed). Hold the trigger and swing. Stick left/right turns the aim, up/down changes club, ✕ moves on, ○ aims down the caddie's line. |
| **Easy swing** | Choose it in the menu. Aim with the board's buttons, then press and hold *Hold to swing* while the power meter fills, and let go. |
| **Aim and club** | The board's *Aim* and *Club* buttons, in any mode. |

After each shot you are moved to your ball. A ball in water or lost in the jungle costs a stroke and is
dropped where it went in; a hole is picked up after ten.

## How it is put together

| Folder | What it is |
| --- | --- |
| `GolfSim/` | A Swift package with no graphics in it: clubs and impact, the ball, the course's ground, the rules of a round. A port of `clubs.gd`, `ball.gd` and the rules in `game.gd` from the Quest edition. Tested with `swift test` on the Mac. |
| `OffsideGolfAVP/` | The app. `World` builds the island in RealityKit; `Tracking` reads head, hands and controllers from ARKit; `GameModel` steps the round once a frame and connects the two; `BoardView` is the SwiftUI board; `Sounds` makes the sound effects. |
| `OffsideGolfAVP/Course/` | The course, written by `../course/export_avp.py`. Generated. |
| `Tools/meshcheck/` | A small Mac program that reads the mesh files with the app's own reader. |

### What differs from the Quest edition

- **The ball is simulated by the game, not by a physics engine.** The Quest edition gives the ball to Godot's
  Jolt physics and adds forces to it. RealityKit's physics cannot be stepped or tested outside a running
  app, so here `BallSim` does the whole job itself: flight, bounce, grip, roll, the trunks of trees, and the
  cup as real geometry (a rim to catch, walls, a floor). The numbers are the same ones, and the tests hold
  it to the same references. Its results match the Quest edition's closely: a tour-average drive carries
  242.6 m here and 242.9 m there, greens run at 9.6 on the Stimpmeter in both, and the robot goes round in
  66 in both.
- **No custom shaders.** RealityKit on visionOS does not allow them, so the ground's and water's colours are
  baked into two textures, and the plants are painted from a palette of 34 plain colours. The water does not
  move, apart from the waterfall.
- **The player is not moved; the island is.** To stand you at your ball, the whole island is moved and turned
  so the right spot comes under your feet, facing the way you already face in your room.
- **A board with buttons** in place of controller buttons, since hands have none.

## First run

Things most likely to need attention, in the order you will meet them:

1. **Ground paint the wrong way round.** If fairways and greens are painted where the land is not, the
   textures are upside down for RealityKit: launch with `-flipTextures YES`. If that fixes it, change the
   default of `MeshFile.flipTextures`.
2. **Too bright or too dark.** The sun's strength and the sky's are guesses: `intensity` and
   `intensityExponent` in `World.build`.
3. **The board's size and place.** `board.scale` in `ImmersiveView`, and the distances passed to
   `World.standBoard` in `GameModel.stand`.
4. **The club in your hands.** The shaft is drawn from the top hand's little-finger knuckle to the bottom
   hand's index knuckle (`Tracking.grip`). If it points the wrong way or shakes, that is where to look. Hand
   tracking loses fast hands, so full swings may read slow; there is no scaling of club head speed yet.
5. **The club in a controller.** The shaft is taken to run along the controller's forward axis, and its
   buttons are read by the names `trigger`, `thumbstick`, `a` and `b`. Neither has been tried. The entry in
   `Info.plist` that declares controller support (`GCSupportedGameControllers`, `SpatialGamepad`) is also
   untried.
6. **Frame rate.** About 600,000 triangles can be in view. Full-detail ground is drawn within 170 m and
   full-detail plants within 300 m (`World.showDetail`); lower those first.

Help squaring the club face is on by default, as in the Quest edition: your swing sets club head speed, the
direction of the path and how steeply the club comes down, and the face is taken to follow the path with the
club's own loft.

## Changing the game

Rules and physics live in `GolfSim/`; change them there and run `swift test` in that folder. Where the same
thing exists in the Quest edition (`../OffsideGolf/scripts/`), keep the two in step: the constants in
`BallSim.swift`, `Course.swift` and `Clubs.swift` are copies of the ones in `ball.gd` and `clubs.gd`.
