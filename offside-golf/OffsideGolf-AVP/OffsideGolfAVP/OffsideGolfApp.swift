import SwiftUI

/// OffsideGolf for Apple Vision Pro: eighteen holes on Offside Island.
/// The app has one scene, a fully immersive space, and opens straight into it (see Info.plist).
@main
struct OffsideGolfApp: App {
    @State private var model = GameModel()
    @State private var immersion: ImmersionStyle = .full

    var body: some Scene {
        ImmersiveSpace(id: "island") {
            ImmersiveView()
                .environment(model)
        }
        .immersionStyle(selection: $immersion, in: .full)
    }
}
