import GolfSim
import SwiftUI

/// The board that stands by the ball: what the Quest edition draws as floating text, here a SwiftUI panel
/// the player looks at and pinches.
struct BoardView: View {
    @Bindable var model: GameModel

    var body: some View {
        VStack(alignment: .leading, spacing: 14) {
            if !model.ready {
                Text("OFFSIDE GOLF").font(.largeTitle.bold())
                Text(model.loading).font(.title3)
                ProgressView()
            } else {
                ForEach(Array(model.lines.enumerated()), id: \.offset) { index, line in
                    Text(line)
                        .font(index == 0 ? .title2.bold() : .system(size: 22, design: .monospaced))
                        .fixedSize(horizontal: false, vertical: true)
                }
                switch model.state {
                case .menu: menu
                case .address: address
                case .flight: EmptyView()
                case .result: Button("To the ball") { model.next() }
                case .holeDone: Button("Next hole") { model.next() }
                case .roundDone: Button("Menu") { model.next() }
                }
            }
        }
        .padding(34)
        .frame(width: 820, alignment: .leading)
        .glassBackgroundEffect()
    }

    private var menu: some View {
        VStack(alignment: .leading, spacing: 12) {
            Button(model.startHole == 1 ? "Play 18 holes" : "Play from hole \(model.startHole)") { model.play() }
                .font(.title2)
            Toggle("Easy swing: aim, hold for power, let go", isOn: $model.easy)
            Picker("Hand", selection: $model.rightHanded) {
                Text("Right-handed").tag(true)
                Text("Left-handed").tag(false)
            }
            .pickerStyle(.segmented)
            Toggle("Distances in yards", isOn: $model.yards)
            Toggle("Help squaring the club face", isOn: $model.assist)
            Stepper("Start at hole \(model.startHole)", value: $model.startHole, in: 1...18)
            Text(following)
                .font(.callout)
                .foregroundStyle(.secondary)
        }
        .onChange(of: model.yards) { model.settingsChanged() }
        .onChange(of: model.assist) { model.settingsChanged() }
    }

    private var following: String {
        if model.controllersFollowed { return "Controllers connected: hold the trigger and swing." }
        if model.handsFollowed { return "Following your hands: grip them together as on a club, and swing through the ball." }
        return "No hands or controllers are being followed here, so use the easy swing."
    }

    private var address: some View {
        VStack(alignment: .leading, spacing: 12) {
            if model.easy {
                ProgressView(value: min(model.power, 1.1), total: 1.1) {
                    Text("Power \(Int(model.power * 100))%")
                }
                Text(model.holding ? "Let go to hit" : "Hold to swing")
                    .font(.title3.bold())
                    .frame(maxWidth: .infinity)
                    .padding(.vertical, 18)
                    .background(.green.opacity(model.holding ? 0.7 : 0.35), in: .rect(cornerRadius: 18))
                    .contentShape(.rect(cornerRadius: 18))
                    .hoverEffect()
                    .gesture(DragGesture(minimumDistance: 0)
                        .onChanged { _ in model.holding = true }
                        .onEnded { _ in model.holding = false })
            } else {
                Text(model.controllersFollowed ? "Hold the trigger and swing through the ball."
                     : "Grip your hands together as on a club, and swing through the ball.")
                    .foregroundStyle(.secondary)
            }
            HStack {
                Text("Aim")
                Button("◀ 10°") { model.turnAim(degrees: -10) }
                Button("◀ 1°") { model.turnAim(degrees: -1) }
                Button("1° ▶") { model.turnAim(degrees: 1) }
                Button("10° ▶") { model.turnAim(degrees: 10) }
                Button("Caddie's line") { model.caddie() }
            }
            HStack {
                Text("Club")
                Button("Longer") { model.changeClub(-1) }
                Button("Shorter") { model.changeClub(1) }
                Spacer()
                Button("Menu") { model.toMenu() }
            }
        }
    }
}
