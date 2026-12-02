import XCTest
import simd
@testable import GolfSim

/// Level ground, with the surface chosen by lane (x), for testing the ball on its own.
final class Flat: Terrain {
    var lanes: [Int: Surface] = [:]
    func groundHeight(_ x: Double, _ z: Double) -> Double { 0 }
    func groundNormal(_ x: Double, _ z: Double) -> Vec3 { Vec3(0, 1, 0) }
    func surface(_ x: Double, _ z: Double) -> Surface { lanes[Int((x / 30.0).rounded())] ?? .fairway }
    func waterLevel(_ x: Double, _ z: Double) -> Double { -100 }
    func trunks(near x: Double, _ z: Double) -> [Trunk] { [] }
}

func courseDirectory() -> URL {
    // .../OffsideGolf-AVP/GolfSim/Tests/GolfSimTests/GolfSimTests.swift
    let avp = URL(fileURLWithPath: #filePath).deletingLastPathComponent().deletingLastPathComponent()
        .deletingLastPathComponent().deletingLastPathComponent()
    let own = avp.appendingPathComponent("OffsideGolfAVP/Course")
    if FileManager.default.fileExists(atPath: own.appendingPathComponent("course.json").path) { return own }
    return avp.deletingLastPathComponent().appendingPathComponent("OffsideGolf/course")
}

final class PhysicsTests: XCTestCase {
    let forward = Vec3(0, 0, -1)

    /// Plays one shot on the flat and returns carry, total, apex.
    func fly(_ terrain: Flat, _ impact: Impact, lane: Double = 0, lift: Double = 0, pin: Vec3? = nil,
             from: Vec3? = nil) -> (ball: BallSim, carry: Double, total: Double, stop: BallSim.Stop?) {
        let ball = BallSim(terrain: terrain)
        if let pin { ball.pin = pin }
        ball.place(at: from ?? Vec3(lane, 0, 0), lift: lift)
        ball.launch(impact)
        var carry = 0.0
        var t = 0.0
        while ball.inPlay && t < 60 {
            ball.advance(1.0 / 90.0)
            if ball.justLanded { carry = -ball.carryPoint.z }
            t += 1.0 / 90.0
        }
        return (ball, carry, -ball.position.z, ball.result)
    }

    func testTourAverageSwings() {
        // 1. the impact: ball speed, launch and spin against TrackMan's PGA Tour averages
        print("\n1. Tour-average swings (TrackMan PGA Tour averages in brackets)")
        let flat = Flat()
        for i in 0..<Clubs.putter {
            let c = Clubs.all[i]
            let row = Clubs.table[i]
            let out = Clubs.swing(c, aim: forward, power: 1.0)!
            let speed = simd_length(out.velocity) / Units.mph
            let launch = asin(out.velocity.y / simd_length(out.velocity)) * 180 / .pi
            let spin = simd_length(out.spin) / Units.rpm
            XCTAssertEqual(speed, row.7, accuracy: 0.5, c.name)
            XCTAssertEqual(launch, row.8, accuracy: 0.2, c.name)
            XCTAssertEqual(spin, row.9, accuracy: 30, c.name)
            // 2. the flight: carry as flown by the simulation
            let shot = fly(flat, out, lift: i == 0 ? 0.03 : 0)
            let run = shot.total - shot.carry
            print(String(format: "  %@ loft %4.1f  ball %5.1f mph (%.0f)  launch %4.1f (%.1f)  spin %5.0f (%.0f)  carry %5.1f m / %3.0f yd (%3.0f yd)  apex %4.1f m  runs %4.1f m",
                         c.name.padding(toLength: 15, withPad: " ", startingAt: 0), c.loft * 180 / .pi, speed, row.7, launch, row.8,
                         spin, row.9, shot.carry, shot.carry / Units.yard, row.10 / Units.yard, shot.ball.apex, run))
            XCTAssertEqual(shot.carry, row.10, accuracy: row.10 * 0.06, "\(c.name) carry")
            if i == 0 {
                XCTAssertTrue(run > 10 && run < 45, "a drive runs on 10 to 45 m after it lands, not \(run)")
            }
        }
    }

    func testLandingOnAGreen() {
        let flat = Flat()
        flat.lanes = [0: .green]
        var runs: [Double] = []
        for i in [0, 6, 11] {
            let shot = fly(flat, Clubs.swing(Clubs.all[i], aim: forward, power: 1.0)!)
            runs.append(shot.total - shot.carry)
        }
        print(String(format: "\n   landing on a green, the run after the first bounce: driver %.1f m, 7 iron %.1f m, sand wedge %.1f m", runs[0], runs[1], runs[2]))
        XCTAssertLessThan(runs[1], 12, "an iron holds a green")
        XCTAssertTrue(runs[2] < 5 && runs[2] > -6, "a wedge stops within a few metres, not \(runs[2])")
    }

    func testRolling() {
        print("\n2. Rolling")
        let flat = Flat()
        flat.lanes = [0: .green, 1: .fairway, 2: .rough, 3: .bunker]
        var rolls: [Double] = []
        for lane in 0..<4 {
            // rolled, not struck: moving at Stimpmeter speed and already turning to match
            let shot = fly(flat, Impact(velocity: Vec3(0, 0, -1.83), spin: Vec3(-1.83 / BallSim.radius, 0, 0)), lane: Double(lane) * 30)
            rolls.append(shot.total)
        }
        print(String(format: "  green: a ball rolled at 1.83 m/s runs %.2f m (a Stimpmeter reading of %.1f ft); fairway %.2f m, rough %.2f m, sand %.2f m",
                     rolls[0], rolls[0] / 0.3048, rolls[1], rolls[2], rolls[3]))
        XCTAssertEqual(rolls[0], 3.05, accuracy: 0.35)
        XCTAssertTrue(rolls[1] < rolls[0] && rolls[2] < rolls[1], "longer grass holds the ball back more")

        let ball = BallSim(terrain: flat)
        ball.place(at: Vec3(30, 1.0, 0))
        ball.launch(Impact(velocity: Vec3(repeating: 0), spin: Vec3(repeating: 0)))
        var best = 0.0
        var rising = false
        for _ in 0..<220 {
            ball.advance(1.0 / 90.0)
            if ball.velocity.y > 0 { rising = true }
            if rising { best = max(best, ball.position.y - BallSim.radius) }
        }
        print(String(format: "  a ball dropped from 1 m onto fairway bounces to %.2f m", best))
        XCTAssertTrue(best > 0.05 && best < 0.3)
    }

    func testTheCup() {
        print("\n3. The cup")
        let flat = Flat()
        flat.lanes = [0: .green]
        let cases: [(Double, Double, Bool, String)] = [
            (1.6, 0.0, true, "holing pace, dead centre"), (3.3, 0.0, false, "far too fast, dead centre"),
            (1.6, 0.03, true, "holing pace, 3 cm off line"), (1.6, 0.075, false, "holing pace, 7.5 cm wide"),
        ]
        for (speed, off, holes, what) in cases {
            let shot = fly(flat, Impact(velocity: Vec3(0, 0, -speed), spin: Vec3(-speed / BallSim.radius, 0, 0)),
                           pin: Vec3(0, 0, -2), from: Vec3(off, 0, 0))
            print(String(format: "  %@: %@ (ball ends %.2f m past the hole)", what, shot.stop?.rawValue ?? "none", shot.total - 2.0))
            XCTAssertEqual(shot.stop == .holed, holes, what)
        }
    }

    func testTheIsland() throws {
        print("\n4. The island")
        let course = try CourseData(directory: courseDirectory())
        var good = 0
        for h in course.holes {
            if course.surface(h.tee.x, h.tee.z) == .tee && course.surface(h.pin.x, h.pin.z) == .green
                && abs(course.groundHeight(h.pin.x, h.pin.z) - h.pin.y) < 0.01 && !course.isWet(h.tee) {
                good += 1
            }
        }
        XCTAssertEqual(good, 18, "every hole has a tee on a tee and a pin on a green")
        print("  course: par \(course.par), \(Int(course.length)) m (\(Int(course.length / Units.yard)) yd), \(course.allTrunks.count) trunks")

        func play(_ holeIndex: Int, _ clubIndex: Int, _ power: Double) -> (BallSim.Stop?, Double, Surface, Double) {
            let h = course.holes[holeIndex]
            let aim = holeIndex == 0 ? h.teeDirection : simd_normalize(Vec3(h.pin.x - h.tee.x, 0, h.pin.z - h.tee.z))
            let ball = BallSim(terrain: course)
            ball.pin = h.pin
            ball.place(at: course.onGround(h.tee), lift: 0.03)
            ball.launch(Clubs.swing(Clubs.all[clubIndex], aim: aim, power: power)!)
            var t = 0.0
            while ball.inPlay && t < 60 {
                ball.advance(1.0 / 90.0)
                t += 1.0 / 90.0
            }
            let p = ball.position
            let gone = ((p.x - h.tee.x) * (p.x - h.tee.x) + (p.z - h.tee.z) * (p.z - h.tee.z)).squareRoot()
            let left = ((p.x - h.pin.x) * (p.x - h.pin.x) + (p.z - h.pin.z) * (p.z - h.pin.z)).squareRoot()
            return (ball.result, gone, course.surface(p.x, p.z), left)
        }
        let drive = play(0, 0, 1.0), carryLagoon = play(8, 5, 1.0), weak = play(8, 5, 0.6)
        for (what, r) in [("hole 1, driver", drive), ("hole 9, 6 iron", carryLagoon), ("hole 9, 6 iron at 60%", weak)] {
            print(String(format: "  %@: %@ after %.0f m, in %@, %.0f m from the pin", what, r.0?.rawValue ?? "none", r.1, r.2.name, r.3))
        }
        XCTAssertEqual(drive.0, .rest, "a drive down the 1st stays on dry land")
        XCTAssertEqual(carryLagoon.0, .rest, "a full 6 iron at the 9th carries the lagoon")
        XCTAssertEqual(weak.0, .water, "a weak one finds the water")
    }
}

/// Plays all eighteen holes with a simple robot golfer, through the real rules and the real course. The
/// robot aims where the caddie points and picks a power for the distance. It does not read greens, so it is
/// no great player; the point is that every hole can be played from tee to cup.
final class RoundTests: XCTestCase {
    func testRobotPlaysEighteen() throws {
        let course = try CourseData(directory: courseDirectory())
        let round = Round(course: course)
        var seed: UInt64 = 7
        round.random = {
            seed = seed &* 6364136223846793005 &+ 1442695040888963407
            return Double(seed >> 11) / Double(1 << 53)
        }
        round.mode = .easy
        round.startRound()
        var ticks = 0
        var holed = 0
        print("")
        while round.state != .roundDone && ticks < 600_000 {
            ticks += 1
            switch round.state {
            case .address:
                let pin = round.hole.pin
                let d = ((pin.x - round.lie.x) * (pin.x - round.lie.x) + (pin.z - round.lie.z) * (pin.z - round.lie.z)).squareRoot()
                let club = round.club
                var amount = 1.0
                if club.isPutter {
                    // a putt leaves the face sliding and settles into a roll at 5/7 of that speed
                    let rise = pin.y - round.lie.y
                    let ballSpeed = 1.4 * (max(2.0 * 9.81 * (0.056 * (d + 0.3) + rise), 0.05)).squareRoot()
                    let head = ballSpeed / ((1.0 + club.restitution) * club.massFactor)
                    amount = (head / (club.refSpeed * 2.1)).squareRoot()
                } else if d < club.carry * 1.05 {
                    amount = min(max(pow(d / (club.carry * 1.05), 0.6), 0.12), 1.0)
                }
                round.easyShot(amount)
            case .result:
                round.nextAfterResult()
            case .holeDone:
                let s = round.scores[round.holeIndex]
                if s < Round.maxStrokes { holed += 1 }
                print(String(format: "  hole %2d  par %d  %2d  %@", round.hole.number, round.hole.par, s,
                             String(round.message.split(separator: "\n").first ?? "")))
                round.nextHole()
            default:
                round.update(1.0 / 90.0)
            }
        }
        print(round.card().joined(separator: "\n"))
        let total = round.scores.reduce(0, +)
        print("  robot's round: \(total) strokes, \(holed) of 18 holes holed out")
        XCTAssertEqual(round.state, .roundDone)
        XCTAssertGreaterThanOrEqual(holed, 15, "the robot should hole out on at least 15 holes")
    }
}
