import RealityKit
import SwiftUI

/// The one scene of the app: the island all round the player, and the board.
struct ImmersiveView: View {
    @Environment(GameModel.self) private var model
    @State private var everyFrame: EventSubscription?

    var body: some View {
        RealityView { content, attachments in
            content.add(model.stage)
            if let board = attachments.entity(for: "board") {
                // in front of the player while the island loads; by the ball once there is one
                board.position = [0, 1.3, -1.6]
                board.scale = .one * 1.5
                model.stage.addChild(board)
            }
            everyFrame = content.subscribe(to: SceneEvents.Update.self) { event in
                model.frame(event.deltaTime)
            }
        } update: { _, attachments in
            if model.ready, let board = attachments.entity(for: "board"), let world = model.world, board.parent !== world.board {
                board.position = .zero
                world.board.addChild(board)
            }
        } attachments: {
            Attachment(id: "board") {
                BoardView(model: model)
            }
        }
        .task { await model.load() }
        .upperLimbVisibility(.visible)
    }
}
