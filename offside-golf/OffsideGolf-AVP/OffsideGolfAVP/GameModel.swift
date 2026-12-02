import Foundation
import GolfSim
import Observation
import RealityKit
import simd

/// The game as the app sees it: the round (GolfSim), the island (World), and the player's hands (Tracking),
/// stepped once a frame. SwiftUI reads the few properties at the top to draw the board.
@MainActor
@Observable
final class GameModel {
    // what the board shows
    var loading = "Loading the island…"
    var ready = false
    var state = Round.State.menu
    var lines: [String] = []
    var power = 0.0
    var easy = false
    var rightHanded = true
    var yards = false
    var assist = true
    var startHole = 1
    var handsFollowed = false
    var controllersFollowed = false
    /// True while the player holds the easy mode's swing button.
    var holding = false

    /// Holds the island. The view adds this to the scene once, and the island arrives in it when it is built.
    @ObservationIgnored let stage = Entity()
    @ObservationIgnored private(set) var world: World?
    @ObservationIgnored private(set) var round: Round?
    @ObservationIgnored private let tracking = Tracking()
    @ObservationIgnored private var sounds: Sounds?
    @ObservationIgnored private var stanceSeen = -1
    @ObservationIgnored private var shotSeen = -1
    @ObservationIgnored private var boardClock = 0.0
    @ObservationIgnored private var clock = 0.0
    @ObservationIgnored private var headTrack: [(at: Vec3, time: Double)] = []
    @ObservationIgnored private var padBefore = Tracking.Pad()
    @ObservationIgnored private var started = false

    func load() async {
        guard !started else { return }
        started = true
        do {
            guard let directory = Bundle.main.resourceURL else { throw CourseData.LoadError.missing("the app's resources") }
            let course = try CourseData(directory: directory)
            let world = World(course: course)
            try await world.build(from: directory) { self.loading = $0 }
            let round = Round(course: course)
            let sounds = Sounds()
            round.onSound = { [weak sounds] sound in sounds?.play(sound) }
            self.sounds = sounds
            self.world = world
            self.round = round
            stage.addChild(world.root)
            await tracking.start()
            handsFollowed = tracking.handsRunning
            controllersFollowed = tracking.controllersRunning
            ready = true
            refreshBoard()
            // For trying things without a headset: `-hole 9` starts a round on that hole in easy mode, and
            // `-swing 1.0` then plays one shot at that power (see README.md).
            let arguments = UserDefaults.standard
            if (1...18).contains(arguments.integer(forKey: "hole")) {
                easy = true
                startHole = arguments.integer(forKey: "hole")
                play()
                let swing = arguments.double(forKey: "swing")
                if swing > 0 {
                    Task {
                        try? await Task.sleep(for: .seconds(1.5))
                        round.easyShot(swing)
                    }
                }
            }
        } catch {
            loading = "The island could not be loaded: \(error)"
        }
    }

    // MARK: what the board's buttons do

    func play() {
        guard let round else { return }
        round.mode = easy ? .easy : .real
        round.rightHanded = rightHanded
        round.yards = yards
        round.assist = assist
        round.startHole = startHole
        round.startRound()
        refreshBoard()
    }

    func next() {
        guard let round else { return }
        switch round.state {
        case .menu: play()
        case .result: round.nextAfterResult()
        case .holeDone: round.nextHole()
        case .roundDone: round.toMenu()
        default: break
        }
        refreshBoard()
    }

    func turnAim(degrees: Double) {
        round?.turnAim(by: degrees * .pi / 180)
    }

    func changeClub(_ step: Int) {
        guard let round else { return }
        round.setClub(round.clubIndex + step)
        refreshBoard()
    }

    func caddie() {
        round?.aimAgain()
    }

    func toMenu() {
        round?.toMenu()
        refreshBoard()
    }

    func settingsChanged() {
        guard let round else { return }
        round.yards = yards
        round.assist = assist
        refreshBoard()
    }

    // MARK: every frame

    func frame(_ dt: Double) {
        guard let world, let round else { return }
        let head = tracking.head()
        let headInRoom = head.map { SIMD3<Float>($0.columns.3.x, $0.columns.3.y, $0.columns.3.z) } ?? SIMD3<Float>(0, 1.5, 0)
        controllersFollowed = tracking.controllersRunning

        var pad = Tracking.Pad()
        if tracking.controllersRunning {
            let pads = tracking.pads(rightHanded: rightHanded)
            pad = pads.club
            let stickX = abs(pads.other.stick.x) > abs(pad.stick.x) ? pads.other.stick.x : pad.stick.x
            if abs(stickX) > 0.25 { round.turnAim(by: Double(stickX * abs(stickX)) * 0.6 * dt) }
            if pad.stick.y > 0.7 && padBefore.stick.y <= 0.7 { changeClub(-1) }
            if pad.stick.y < -0.7 && padBefore.stick.y >= -0.7 { changeClub(1) }
            if (pad.a || pads.other.a) && !padBefore.a { next() }
            if (pad.b || pads.other.b) && !padBefore.b { caddie() }
            padBefore = pad
            padBefore.a = pad.a || pads.other.a
            padBefore.b = pad.b || pads.other.b
        }

        round.update(dt)
        if round.mode == .easy { round.chargeEasy(held: holding || pad.trigger > 0.5, dt: dt) }
        if round.stanceCount != stanceSeen { stand(head: head) }

        let viewer = world.toCourse(headInRoom)
        world.show(round: round, viewer: viewer)
        world.showDetail(around: viewer)
        world.animate(Float(dt))
        if round.state == .address && round.mode == .real {
            watchSwing(dt, trigger: pad.trigger)
        } else {
            headTrack = []
        }

        boardClock += dt
        if boardClock > 0.12 || round.state != state {
            boardClock = 0
            refreshBoard()
        }
    }

    private func refreshBoard() {
        guard let round else { return }
        state = round.state
        lines = round.boardLines()
        power = round.power
    }

    /// Stands the player to the ball (or on the clubhouse deck, for the menu).
    private func stand(head: simd_float4x4?) {
        guard let world, let round else { return }
        let fresh = round.shotCount != shotSeen
        stanceSeen = round.stanceCount
        shotSeen = round.shotCount
        if round.state == .menu {
            let deck = world.course.clubhouse + Vec3(0, 0.35, 0)
            let facing = simd_normalize(Vec3(-0.35, 0, -1))
            world.stand(feet: deck, floor: deck.y, facing: facing, head: head, fresh: true)
            world.standBoard(eye: deck, floor: deck.y, towards: facing, distance: 1.7)
            world.showFlag(0)
            return
        }
        // a right-hander stands with the target on their left
        let facing = rotateY(round.aim, rightHanded ? -.pi / 2 : .pi / 2)
        let away = round.club.length * cos(round.club.lie) + 0.28
        let feet = round.lie - facing * away
        // the room's floor is put at the height of the ball's lie, so the club always reaches it
        world.stand(feet: feet, floor: round.lie.y, facing: facing, head: head, fresh: fresh)
        world.standBoard(eye: feet, floor: round.lie.y, towards: round.aim * 0.8 + facing * 0.6, distance: 1.7)
        world.showFlag(round.hole.number)
    }

    /// Has the club head passed through the ball since the last frame? If so, play the shot.
    private func watchSwing(_ dt: Double, trigger: Float) {
        guard let world, let round, let grip = tracking.grip(rightHanded: rightHanded, trigger: trigger) else {
            headTrack = []
            world?.club.isEnabled = false
            return
        }
        let club = round.club
        let origin = world.toCourse(grip.origin)
        let direction = world.turnToCourse(grip.direction)
        let up = world.turnToCourse(grip.up)
        world.holdClub(round.clubIndex, rightHanded: rightHanded, origin: origin, direction: direction, up: up)
        // hands hold the grip some way down from its end; a controller is the end
        let reach = club.length - (grip.fromController ? 0.0 : 0.12)
        let headAt = origin + direction * reach + up * (BallSim.radius + 0.004)
        clock += dt
        headTrack.append((headAt, clock))
        if headTrack.count > 4 { headTrack.removeFirst() }
        guard grip.armed, headTrack.count >= 2 else { return }
        let before = headTrack[headTrack.count - 2].at
        let centre = round.ball.position
        let seg = headAt - before
        let t = min(max(simd_dot(centre - before, seg) / max(simd_length_squared(seg), 1e-9), 0), 1)
        guard simd_distance(before + seg * t, centre) <= BallSim.radius + 0.05 else { return }

        var velocity: Vec3
        if let v = grip.velocity, let w = grip.spin, simd_length(v) > 0.01 {
            // the device's own measure of how it is moving and turning: sharper than differencing positions
            let arm = grip.direction * Float(reach)
            velocity = world.turnToCourse(v + simd_cross(w, arm))
        } else {
            let first = headTrack[0]
            velocity = (headAt - first.at) / max(clock - first.time, 1e-3)
        }
        let slowest = club.isPutter || grip.fromController ? 0.15 : 1.0
        guard simd_length(velocity) >= slowest else { return }
        // where the face points: to the left of a right-hander's grip, tilted back by the club's loft
        let hand = rightHanded ? 1.0 : -1.0
        let toTarget = simd_cross(direction, up) * -hand
        let soleUp = up * cos(club.lie) - direction * sin(club.lie)
        let face = toTarget * cos(club.loft) + soleUp * sin(club.loft)
        if round.strike(headVelocity: velocity, faceNormal: face) {
            headTrack = []
            refreshBoard()
        }
    }
}
