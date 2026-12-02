import Foundation
import simd

/// A round of golf: the rules, the score, and where the player stands. No graphics and no input devices:
/// the app tells it what the player did (`shoot`, `strike`, `setClub`, `turnAim`) and calls `update` every
/// frame; it answers with state the app draws. A port of scripts/game.gd in the Quest edition.
public final class Round {
    public enum State: Sendable { case menu, address, flight, result, holeDone, roundDone }
    public enum Mode: Sendable { case real, easy }
    public enum Sound: Sendable { case drive, iron, putt, bounce, cup, splash, click, cheer }

    public static let maxStrokes = 10
    static let scoreNames: [Int: String] = [-3: "Albatross!", -2: "Eagle!", -1: "Birdie!", 0: "Par.", 1: "Bogey.",
                                            2: "Double bogey.", 3: "Triple bogey."]
    /// What the lie takes off the shot: ball speed, spin.
    static let lieEffect: [Surface: (Double, Double)] = [.rough: (0.93, 0.75), .native: (0.82, 0.6), .bunker: (0.85, 0.8),
                                                         .beach: (0.85, 0.8), .rock: (0.8, 0.7), .jungle: (0.7, 0.6)]

    public let course: CourseData
    public let ball: BallSim

    // settings
    public var mode = Mode.real
    public var rightHanded = true
    public var yards = false
    public var assist = true
    public var startHole = 1

    public private(set) var state = State.menu
    public private(set) var holeIndex = 0
    public private(set) var strokes = 0
    public private(set) var scores = [Int](repeating: 0, count: 18)
    public private(set) var clubIndex = 0
    public private(set) var aim = Vec3(0, 0, -1)        // level, unit length
    public private(set) var lie = Vec3(repeating: 0)    // the point on the ground under the ball
    public private(set) var lastLie = Vec3(repeating: 0)
    public private(set) var onTee = true
    public private(set) var teeLift = 0.0
    public private(set) var power = 0.0
    public private(set) var message = ""
    public private(set) var lastShot = ""
    public private(set) var trail: [Vec3] = []
    /// Goes up whenever the player should be stood to the ball afresh (a new shot, a new club, a new aim).
    public private(set) var stanceCount = 0
    /// Goes up when a new shot is set up, as opposed to the aim or club changing on the same shot.
    public private(set) var shotCount = 0

    public var onSound: ((Sound) -> Void)?
    /// Random numbers in 0..<1, for the small scatter in easy-mode shots. Tests replace it.
    public var random: () -> Double = { Double.random(in: 0..<1) }

    private var timer = 0.0
    private var charging = false
    private var rising = true

    public var hole: Hole { course.holes[holeIndex] }
    public var club: Club { Clubs.all[clubIndex] }

    public init(course: CourseData) {
        self.course = course
        ball = BallSim(terrain: course)
    }

    // MARK: the round

    public func toMenu() {
        state = .menu
        stanceCount += 1
    }

    public func startRound() {
        scores = [Int](repeating: 0, count: 18)
        beginHole(min(max(startHole, 1), 18) - 1)
    }

    public func beginHole(_ index: Int) {
        holeIndex = index
        strokes = 0
        onTee = true
        lastShot = ""
        lie = course.onGround(hole.tee)
        lastLie = lie
        ball.pin = hole.pin
        takeStance()
    }

    /// Sets the ball on its lie, picks a club and a line, and has the player stood to it.
    func takeStance() {
        let pin = hole.pin
        let toPin = flatDistance(pin, lie)
        let here = course.surface(lie.x, lie.z)
        let putting = here == .green || (here == .fringe && toPin < 12.0)
        clubIndex = Clubs.suggest(distance: toPin, onGreen: putting, fromTee: onTee, par: hole.par)
        if !putting && !onTee {
            if here == .bunker || here == .beach {
                clubIndex = max(clubIndex, 6)
            } else if here == .rough || here == .native {
                clubIndex = max(clubIndex, 3)
            }
        }
        teeLift = onTee ? (clubIndex == 0 ? 0.038 : 0.012) : 0.0
        ball.place(at: lie, lift: teeLift)
        aim = lineToPlay()
        power = 0
        charging = false
        trail = []
        state = .address
        stanceCount += 1
        shotCount += 1
    }

    /// Where a caddie would point: at the pin if this club can reach it, otherwise down the hole.
    public func lineToPlay() -> Vec3 {
        let pin = hole.pin
        let toPin = Vec3(pin.x - lie.x, 0, pin.z - lie.z)
        if club.isPutter || simd_length(toPin) <= club.carry * 1.1 {
            return simd_normalize(toPin)
        }
        var nearest = 0
        var best = Double.infinity
        for (k, p) in hole.path.enumerated() {
            let d = flatDistance(p, lie)
            if d < best {
                best = d
                nearest = k
            }
        }
        for k in (nearest + 1)..<max(hole.path.count, nearest + 1) {
            let p = Vec3(hole.path[k].x - lie.x, 0, hole.path[k].z - lie.z)
            if simd_length(p) >= club.carry * 0.98 {
                return simd_normalize(p)
            }
        }
        return simd_normalize(toPin)
    }

    public func setClub(_ index: Int) {
        let i = min(max(index, 0), Clubs.putter)
        guard state == .address, i != clubIndex else { return }
        clubIndex = i
        onSound?(.click)
        if onTee {
            teeLift = clubIndex == 0 ? 0.038 : 0.012
            ball.place(at: lie, lift: teeLift)
        }
        stanceCount += 1
    }

    /// Turns the aim; positive is to the right.
    public func turnAim(by radians: Double) {
        guard state == .address else { return }
        aim = simd_normalize(rotateY(aim, -radians))
        stanceCount += 1
    }

    public func aimAgain() {
        guard state == .address else { return }
        aim = lineToPlay()
        stanceCount += 1
        shotCount += 1
    }

    /// How far a full shot with the club in hand goes, or the distance to the pin if that is nearer.
    public var reach: Double {
        let toPin = flatDistance(hole.pin, lie)
        return club.isPutter ? toPin : min(club.carry, toPin)
    }

    /// Turns a finished impact into a shot.
    public func shoot(_ impact: Impact?) {
        guard state == .address, var out = impact else { return }
        let here = course.surface(lie.x, lie.z)
        if !onTee, !club.isPutter, let effect = Self.lieEffect[here] {
            out.velocity *= effect.0
            out.spin *= effect.1
        }
        strokes += 1
        lastLie = lie
        trail = [ball.position]
        ball.launch(out)
        state = .flight
        onSound?(club.isPutter ? .putt : (clubIndex < 4 ? .drive : .iron))
    }

    /// A shot by numbers: `amount` of a full swing (1 is the tour-average swing) along the aim line.
    public func easyShot(_ amount: Double) {
        var p = amount
        if club.isPutter {
            p = 2.1 * amount * amount          // the putter's meter is finer at the short end
        }
        shoot(Clubs.swing(club, aim: aim, power: max(p, 0.01), faceDegrees: random() * 1.2 - 0.6,
                          pathDegrees: random() * 1.2 - 0.6))
    }

    /// The club head has met the ball: `headVelocity` in metres a second, and where the face was pointing.
    /// With help on, the player's swing sets the speed, the direction of the path and how steeply the club
    /// comes down; the face follows the path most of the way and keeps the club's own loft. (Hands and
    /// controllers cannot sole a club behind the ball, so their exact twist is a poor guide to a real face.)
    @discardableResult
    public func strike(headVelocity: Vec3, faceNormal: Vec3) -> Bool {
        guard state == .address else { return false }
        var velocity = headVelocity
        var normal = faceNormal
        let speed = simd_length(velocity)
        if speed < 0.12 { return false }
        if assist {
            let level = Vec3(velocity.x, 0, velocity.z)
            let levelSpeed = simd_length(level)
            if levelSpeed < 0.05 { return false }
            let path = level / levelSpeed
            var face = Vec3(normal.x, 0, normal.z)
            face = simd_length(face) < 0.2 || simd_dot(simd_normalize(face), path) < 0.3 ? path : simd_normalize(face)
            let steep = min(max(atan2(velocity.y, levelSpeed), -9.0 * .pi / 180), 6.0 * .pi / 180)
            velocity = (path * cos(steep) + Vec3(0, 1, 0) * sin(steep)) * speed
            let points = simd_normalize(path * 0.7 + face * 0.3)
            normal = points * cos(club.loft) + Vec3(0, 1, 0) * sin(club.loft)
        }
        guard let out = Clubs.impact(club, headVelocity: velocity, faceNormal: normal) else { return false }
        lastShot = "Club head \(Int(speed / Units.mph)) mph"
        shoot(out)
        return true
    }

    /// Easy mode's power meter: call every frame with whether the player is holding. Letting go plays the shot.
    public func chargeEasy(held: Bool, dt: Double) {
        guard state == .address, mode == .easy else { return }
        if held {
            if !charging {
                charging = true
                rising = true
                power = 0
            }
            power += (dt / 1.5) * (rising ? 1 : -1)
            if power >= 1.1 { rising = false } else if power <= 0 { rising = true }
        } else if charging {
            charging = false
            easyShot(power)
        }
    }

    /// Call once a frame.
    public func update(_ dt: Double) {
        switch state {
        case .flight:
            let stop = ball.advance(dt)
            if ball.justLanded { onSound?(.bounce) }
            if let last = trail.last, simd_distance(last, ball.position) > 0.5 { trail.append(ball.position) }
            if let stop { stopped(stop) }
        case .result:
            timer += dt
            if timer > 2.6 { nextAfterResult() }
        default:
            break
        }
    }

    private func stopped(_ reason: BallSim.Stop) {
        let at = ball.position
        let pin = hole.pin
        let flown = flatDistance(ball.carryPoint, lastLie)
        let total = flatDistance(at, lastLie)
        onTee = false
        if reason == .holed {
            scores[holeIndex] = strokes
            let diff = strokes - hole.par
            message = "In the hole in \(strokes).  " + (strokes == 1 ? "Hole in one!" : (Self.scoreNames[diff] ?? "\(diff > 0 ? "+" : "")\(diff)."))
            onSound?(.cup)
            if diff <= 0 { onSound?(.cheer) }
            state = .holeDone
            return
        }
        if reason == .water || reason == .jungle {
            strokes += 1
            if reason == .water { onSound?(.splash) }
            lie = course.dropPoint(from: at, towards: lastLie)
            message = (reason == .water ? "In the water." : "Lost in the jungle.")
                + "  One penalty stroke; your ball is dropped where it went in."
        } else {
            lie = course.onGround(at)
            let left = flatDistance(pin, at)
            if club.isPutter {
                message = "\(fmt(left)) to go."
            } else {
                message = "Carried \(fmt(flown)), \(fmt(total)) in all.  In \(course.surface(at.x, at.z).name), \(fmt(left)) from the pin."
            }
        }
        lastShot = message
        if strokes >= Self.maxStrokes {
            scores[holeIndex] = Self.maxStrokes
            message += "\nThat is ten: pick up and move on."
            state = .holeDone
        } else {
            state = .result
            timer = 0
        }
    }

    public func nextAfterResult() {
        if state == .result { takeStance() }
    }

    public func nextHole() {
        guard state == .holeDone else { return }
        if holeIndex >= 17 {
            state = .roundDone
        } else {
            beginHole(holeIndex + 1)
        }
    }

    // MARK: words and numbers

    func flatDistance(_ a: Vec3, _ b: Vec3) -> Double {
        let dx = a.x - b.x, dz = a.z - b.z
        return (dx * dx + dz * dz).squareRoot()
    }

    public func fmt(_ metres: Double) -> String {
        if yards {
            if metres < 18.0 { return "\(Int((metres / 0.3048).rounded())) ft" }
            return "\(Int((metres / Units.yard).rounded())) yd"
        }
        if metres < 20.0 { return String(format: "%.1f m", metres) }
        return "\(Int(metres.rounded())) m"
    }

    public var runningScore: String {
        var shots = 0, par = 0, played = 0
        for k in 0..<18 where scores[k] > 0 {
            shots += scores[k]
            par += course.holes[k].par
            played += 1
        }
        if played == 0 { return "" }
        let diff = shots - par
        return (diff == 0 ? "Level par" : (diff > 0 ? "+\(diff)" : "\(diff)")) + " after \(played)"
    }

    public func card() -> [String] {
        var lines: [String] = []
        for half in 0..<2 {
            var pars = "", mine = ""
            var parSum = 0, mySum = 0
            for k in (half * 9)..<(half * 9 + 9) {
                pars += String(format: "%2d ", course.holes[k].par)
                mine += scores[k] == 0 ? " – " : String(format: "%2d ", scores[k])
                parSum += course.holes[k].par
                mySum += scores[k]
            }
            lines.append("\(half == 0 ? "Out" : "In ")   par  \(pars)= \(parSum)")
            lines.append("       you  \(mine)= \(mySum)")
        }
        if !runningScore.isEmpty { lines.append("Round:  \(runningScore)") }
        return lines
    }

    /// What the board by the ball says.
    public func boardLines() -> [String] {
        var lines: [String] = []
        switch state {
        case .menu:
            lines.append("OFFSIDE GOLF   ·   Offside Island, par \(course.par), \(fmt(course.length))")
        case .roundDone:
            lines.append("ROUND COMPLETE")
            lines += card()
        default:
            lines.append("HOLE \(hole.number)   \(hole.name)   ·   Par \(hole.par)   ·   \(fmt(hole.length))")
            switch state {
            case .holeDone:
                lines.append(message)
                lines += card()
            case .flight:
                lines.append("Shot \(strokes)   ·   \(club.name)")
                lines.append(lastShot)
            case .result:
                lines.append("Shot \(strokes)   ·   \(club.name)")
                lines.append(message)
            default:
                let left = flatDistance(hole.pin, lie)
                let rise = hole.pin.y - lie.y
                let slope = abs(rise) < 1.5 ? "" : ", \(fmt(abs(rise))) \(rise > 0 ? "up" : "down")"
                lines.append("Shot \(strokes + 1)   ·   \(fmt(left)) to the pin\(slope)   ·   on \(onTee ? "the tee" : course.surface(lie.x, lie.z).name)")
                lines.append(club.isPutter ? club.name : "\(club.name)   ·   carries about \(fmt(club.carry))")
                if !lastShot.isEmpty { lines.append("Last shot:  " + lastShot) }
            }
            if !runningScore.isEmpty && state != .holeDone { lines.append("Round:  " + runningScore) }
        }
        return lines
    }
}
