import Foundation
import simd

public typealias Vec3 = SIMD3<Double>

public enum Units {
    public static let mph = 0.44704
    public static let rpm = 2.0 * Double.pi / 60.0
    public static let yard = 0.9144
}

/// One club in the bag.
///
/// Impact is worked out as a collision between two bodies: along the face's normal the ball leaves by
/// restitution, and across the face friction drags it, which is where spin comes from. Each club's restitution
/// and grip are solved once so that a tour-average swing with that club gives the ball speed, launch angle and
/// spin that TrackMan reports for the PGA Tour. Everything else (a slower swing, an open face, a steep attack)
/// follows from the same sums. This is a port of scripts/clubs.gd in the Quest edition.
public struct Club: Sendable {
    public let name: String
    public let short: String
    public let length: Double          // metres
    public let lie: Double             // radians
    public let mass: Double            // kg, the head
    public let refSpeed: Double        // m/s, the tour-average club speed
    public let attack: Double          // radians, negative is hitting down
    public var loft = 0.0              // radians: the face's tilt at impact in the reference swing
    public var restitution = 0.8
    public var grip = 1.0              // how much more spin than a rigid ball would take
    public let carry: Double           // metres, a full reference shot
    public let isPutter: Bool

    public var massFactor: Double { mass / (mass + Clubs.ballMass) }
}

public struct Impact: Sendable {
    public var velocity: Vec3
    public var spin: Vec3
}

public enum Clubs {
    public static let ballMass = 0.04593
    public static let ballRadius = 0.02135

    /// name, short name, length m, lie deg, head mass kg, then the reference swing: club speed mph, attack
    /// deg, and what the ball should do: speed mph, launch deg, spin rpm, carry m.
    public static let table: [(String, String, Double, Double, Double, Double, Double, Double, Double, Double, Double)] = [
        ("Driver", "Dr", 1.14, 56.0, 0.200, 113.0, -1.3, 167.0, 10.9, 2686.0, 251.0),
        ("3 wood", "3W", 1.09, 57.0, 0.215, 107.0, -2.9, 158.0, 9.2, 3655.0, 222.0),
        ("5 wood", "5W", 1.07, 58.0, 0.220, 103.0, -3.3, 152.0, 9.4, 4350.0, 210.0),
        ("Hybrid", "Hy", 1.02, 59.0, 0.235, 100.0, -3.5, 146.0, 10.2, 4437.0, 206.0),
        ("5 iron", "5i", 0.965, 61.0, 0.257, 94.0, -3.7, 132.0, 12.1, 5361.0, 177.0),
        ("6 iron", "6i", 0.953, 61.5, 0.264, 92.0, -4.1, 127.0, 14.1, 6231.0, 167.0),
        ("7 iron", "7i", 0.940, 62.0, 0.271, 90.0, -4.3, 120.0, 16.3, 7097.0, 157.0),
        ("8 iron", "8i", 0.927, 62.5, 0.278, 87.0, -4.5, 115.0, 18.1, 7998.0, 146.0),
        ("9 iron", "9i", 0.914, 63.0, 0.285, 85.0, -4.7, 109.0, 20.4, 8647.0, 135.0),
        ("Pitching wedge", "PW", 0.902, 63.5, 0.290, 83.0, -5.0, 102.0, 24.2, 9304.0, 124.0),
        ("Gap wedge", "GW", 0.900, 64.0, 0.295, 81.0, -5.0, 96.0, 27.0, 9800.0, 108.0),
        ("Sand wedge", "SW", 0.895, 64.0, 0.300, 78.0, -5.0, 87.0, 31.0, 10300.0, 91.0),
    ]
    public static let putter = 12

    public static let all: [Club] = {
        var list: [Club] = []
        for row in table {
            var c = Club(name: row.0, short: row.1, length: row.2, lie: row.3 * .pi / 180, mass: row.4,
                         refSpeed: row.5 * Units.mph, attack: row.6 * .pi / 180, carry: row.10, isPutter: false)
            solve(&c, ballSpeed: row.7 * Units.mph, launch: row.8 * .pi / 180, spin: row.9 * Units.rpm)
            list.append(c)
        }
        var p = Club(name: "Putter", short: "Pt", length: 0.86, lie: 70.0 * .pi / 180, mass: 0.340, refSpeed: 2.0,
                     attack: 0, carry: 0, isPutter: true)
        p.loft = 3.0 * .pi / 180
        p.restitution = 0.78
        p.grip = 1.0
        list.append(p)
        return list
    }()

    /// A glancing blow loses grip: past about 27 degrees between face and path the ball starts to slide up
    /// the face. `ratio` is the face's speed across the ball over its speed into it.
    static func glance(_ ratio: Double) -> Double {
        min(max(1.25 - 0.5 * ratio, 0.45), 1.0)
    }

    /// Finds the face tilt, restitution and grip that turn the reference swing into the reference ball flight.
    static func solve(_ c: inout Club, ballSpeed: Double, launch: Double, spin: Double) {
        let mf = c.massFactor
        var sl = launch - c.attack + 3.0 * .pi / 180     // spin loft: the angle between face and path
        var e = 0.8
        for _ in 0..<24 {
            let vn = c.refSpeed * cos(sl)
            let ut = c.refSpeed * sin(sl)
            let bt = (2.0 / 7.0) * mf * ut
            let bn = (max(ballSpeed * ballSpeed - bt * bt, 0)).squareRoot()
            e = bn / (mf * vn) - 1.0
            sl = launch - c.attack + atan2(bt, bn)
        }
        c.restitution = e
        c.loft = sl + c.attack
        c.grip = spin * ballRadius / ((5.0 / 7.0) * mf * c.refSpeed * sin(sl) * glance(tan(sl)))
    }

    /// The ball's velocity and spin after a face moving at `headVelocity` with outward normal `faceNormal`
    /// strikes it at rest. Nil if the face is moving away from the ball.
    public static func impact(_ c: Club, headVelocity: Vec3, faceNormal: Vec3) -> Impact? {
        let n = simd_normalize(faceNormal)
        let vn = simd_dot(headVelocity, n)
        if vn <= 0.02 { return nil }
        let mf = c.massFactor
        let across = headVelocity - n * vn
        let ut = simd_length(across)
        var velocity = n * ((1.0 + c.restitution) * mf * vn)
        var spin = Vec3(repeating: 0)
        if ut > 1e-4 {
            let dir = across / ut
            velocity += dir * ((2.0 / 7.0) * mf * ut)
            spin = simd_cross(dir, n) * (c.grip * glance(ut / max(vn, 0.01)) * (5.0 / 7.0) * mf * ut / ballRadius)
        }
        return Impact(velocity: velocity, spin: spin)
    }

    /// A swing described by numbers rather than by moving hands: `power` of the reference club speed along
    /// `aim` (level, unit length), with the face turned `faceDegrees` open or shut and the path `pathDegrees`
    /// in-to-out. Used by the easy mode and the tests.
    public static func swing(_ c: Club, aim: Vec3, power: Double, faceDegrees: Double = 0, pathDegrees: Double = 0) -> Impact? {
        let up = Vec3(0, 1, 0)
        let t = rotateY(aim, -pathDegrees * .pi / 180)
        let v = (t * cos(c.attack) + up * sin(c.attack)) * (c.refSpeed * power)
        let f = rotateY(aim, -faceDegrees * .pi / 180)
        let n = f * cos(c.loft) + up * sin(c.loft)
        return impact(c, headVelocity: v, faceNormal: n)
    }

    /// The club to reach for with `distance` metres to go.
    public static func suggest(distance: Double, onGreen: Bool, fromTee: Bool, par: Int) -> Int {
        if onGreen { return putter }
        if fromTee && par > 3 { return 0 }
        for i in stride(from: putter - 1, through: 0, by: -1) where all[i].carry >= distance {
            return max(i, fromTee ? 0 : 1)
        }
        return fromTee ? 0 : 1
    }
}

/// Turns a vector about the vertical axis, anticlockwise seen from above for a positive angle.
public func rotateY(_ v: Vec3, _ angle: Double) -> Vec3 {
    let c = cos(angle), s = sin(angle)
    return Vec3(v.x * c + v.z * s, v.y, -v.x * s + v.z * c)
}
