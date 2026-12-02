// swift-tools-version: 5.9
import PackageDescription

// The game of OffsideGolf with no graphics in it: clubs, ball flight, the course's ground, the rules of a
// round. It builds and tests on a Mac with `swift test`, and the visionOS app is a layer on top of it.
let package = Package(
    name: "GolfSim",
    platforms: [.macOS(.v14), .visionOS(.v1)],
    products: [.library(name: "GolfSim", targets: ["GolfSim"])],
    targets: [
        .target(name: "GolfSim"),
        .testTarget(name: "GolfSimTests", dependencies: ["GolfSim"]),
    ]
)
