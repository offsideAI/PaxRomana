import Foundation
import simd

/// The golf ball: a sphere with mass, velocity and spin, stepped through the air and over the ground.
///
/// In the air it feels gravity, drag, and lift from its backspin (which is what makes a drive carry). On the
/// ground it bounces, grips, skids into a roll, and is held back by the grass, differently on every surface.
/// At the hole it meets the real shape of a cup: a rim it can catch, walls, and a floor. The numbers are the
/// ones the Quest edition was tuned to (scripts/ball.gd); the tests check them against the same references.
public final class BallSim {
    public enum Stop: String, Sendable { case rest, holed, water, jungle }

    public static let radius = Clubs.ballRadius
    public static let mass = Clubs.ballMass
    static let area = Double.pi * radius * radius
    static let air = 1.20                    // kg/m3, warm air at sea level
    public static let gravity = 9.81
    // drag and lift, fitted to TrackMan's PGA Tour carry distances
    static let cd0 = 0.2599
    static let cdSpin = 0.2147
    static let cdFast = 0.1039               // drag falls away at driver speeds
    static let clMax = 0.3679
    static let clRate = 5.6403
    static let spinLife = 25.0               // seconds for spin to fall to 1/e
    static let springAcross = 0.35           // how much of its slip across the turf a landing ball gives back
    public static let cupRadius = 0.054
    public static let cupDepth = 0.10
    /// The simulation always advances in steps of this length, whatever the frame rate.
    public static let step = 1.0 / 300.0

    public unowned let terrain: Terrain
    public var position = Vec3(repeating: 0)
    public var velocity = Vec3(repeating: 0)
    public var spin = Vec3(repeating: 0)
    public var pin = Vec3(0, -1000, 0)       // the middle of the cup, at ground level
    public var wind = Vec3(repeating: 0)
    public private(set) var inPlay = false
    public private(set) var surface = Surface.fairway
    public private(set) var onGround = false
    public private(set) var apex = 0.0
    public private(set) var carryPoint = Vec3(repeating: 0)
    public private(set) var hasLanded = false
    public private(set) var flightTime = 0.0
    public private(set) var result: Stop?
    /// Set for one step when the ball first touches down after a shot.
    public private(set) var justLanded = false
    private var still = 0.0
    private var jungleTime = 0.0

    public init(terrain: Terrain) {
        self.terrain = terrain
    }

    /// Puts the ball at rest at `at` (the point on the ground under it), `lift` metres up (a tee peg).
    public func place(at: Vec3, lift: Double = 0) {
        inPlay = false
        velocity = Vec3(repeating: 0)
        spin = Vec3(repeating: 0)
        position = at + Vec3(0, Self.radius + lift, 0)
        result = nil
    }

    public func launch(_ impact: Impact) {
        velocity = impact.velocity
        spin = impact.spin
        inPlay = true
        hasLanded = false
        justLanded = false
        apex = position.y
        carryPoint = position
        flightTime = 0
        still = 0
        jungleTime = 0
        result = nil
    }

    /// Drag and lift on a ball moving at `v` through the air with spin `w`, in newtons.
    public static func airForce(_ v: Vec3, _ w: Vec3) -> Vec3 {
        let speed = simd_length(v)
        if speed < 0.05 { return Vec3(repeating: 0) }
        let s = simd_length(w) * radius / speed
        let t = min(max((speed - 45.0) / 30.0, 0), 1)
        let cd = cd0 + cdSpin * s - cdFast * t * t * (3.0 - 2.0 * t)
        let cl = clMax * (1.0 - exp(-clRate * s))
        let q = 0.5 * air * area * speed
        var force = -v * (q * cd)
        let axis = simd_cross(w, v)
        if simd_length_squared(axis) > 1e-12 {
            force += simd_normalize(axis) * (q * cl * speed)
        }
        return force
    }

    /// Advances the ball by `seconds`, in fixed steps. Returns how the shot ended, if it did.
    @discardableResult
    public func advance(_ seconds: Double) -> Stop? {
        var left = seconds
        var landed = false
        while left > 1e-9 && inPlay {
            stepOnce(min(Self.step, left))
            landed = landed || justLanded
            left -= Self.step
        }
        justLanded = landed
        return result
    }

    private func finish(_ how: Stop) {
        velocity = Vec3(repeating: 0)
        spin = Vec3(repeating: 0)
        inPlay = false
        result = how
    }

    private func stepOnce(_ dt: Double) {
        justLanded = false
        flightTime += dt
        let before = position
        velocity += (Vec3(0, -Self.gravity, 0) + Self.airForce(velocity - wind, spin) / Self.mass) * dt
        position += velocity * dt
        spin *= exp(-dt / Self.spinLife)
        apex = max(apex, position.y)
        surface = terrain.surface(position.x, position.z)
        let feel = surface.feel
        onGround = false

        // the cup: inside its rim there is no turf under the ball, only the rim, the walls and the floor
        let fromPin = Vec3(position.x - pin.x, 0, position.z - pin.z)
        let out = simd_length(fromPin)
        let inCup = out < Self.cupRadius && position.y < pin.y + Self.radius + 0.03 && position.y > pin.y - 0.5
        if inCup {
            if position.y >= pin.y {
                if out > 1e-6 {
                    // the rim: a ball whose centre is over the hole can still be resting on its edge
                    let rim = pin + fromPin / out * Self.cupRadius
                    let off = position - rim
                    let gap = simd_length(off)
                    if gap < Self.radius && gap > 1e-9 {
                        touch(normal: off / gap, depth: gap - Self.radius, feel: feel, dt: dt, turf: false)
                    }
                }
            } else if out > Self.cupRadius - Self.radius && out > 1e-6 {
                touch(normal: -fromPin / out, depth: (Self.cupRadius - out) - Self.radius, feel: feel, dt: dt, turf: false)
            }
            let floorGap = position.y - Self.radius - (pin.y - Self.cupDepth)
            if floorGap < 0 {
                touch(normal: Vec3(0, 1, 0), depth: floorGap, feel: feel, dt: dt, turf: false)
            }
            if position.y < pin.y - 0.035 && simd_length(velocity) < 1.5 {
                finish(.holed)
            }
            return
        }

        let ground = terrain.groundHeight(position.x, position.z)
        if position.y - Self.radius < terrain.waterLevel(position.x, position.z) - 0.03 {
            finish(.water)
            return
        }
        if surface == .jungle {
            // under the canopy: the ball is lost once it has been in there a moment
            if position.y - ground < 7.0 {
                jungleTime += dt
                if jungleTime > 0.25 {
                    finish(.jungle)
                    return
                }
            }
        } else {
            jungleTime = 0
        }

        if position.y - ground < 12.0 {
            for t in terrain.trunks(near: position.x, position.z) {
                hitTrunk(t, from: before)
            }
        }

        let normal = terrain.groundNormal(position.x, position.z)
        let depth = (position.y - ground) * normal.y - Self.radius
        if depth < 0 {
            touch(normal: normal, depth: depth, feel: feel, dt: dt, turf: true)
            if !hasLanded && flightTime > 0.08 {
                hasLanded = true
                justLanded = true
                carryPoint = position
            }
        } else {
            still = 0
        }
        if flightTime > 45.0 {
            finish(.rest)
        }
    }

    /// Resolves contact with a surface whose outward normal is `normal`; `depth` is negative by how far the
    /// ball has sunk in. `turf` is false for the cup's own surfaces.
    private func touch(normal n: Vec3, depth: Double, feel: Surface.Feel, dt: Double, turf: Bool) {
        onGround = true
        position -= n * depth
        let arm = -n * Self.radius
        let vn = simd_dot(velocity, n)
        let hit = max(-vn, 0)
        var tangent = velocity - n * vn
        if hit > 1.0 {
            if turf {
                // A landing. How the ball's spin bites is worked out here: a real ball is springy across the
                // contact as well as into it (that is what makes a wedge shot check), and turf gives under a
                // hard landing. It leaves rolling, because the turf has hold of it.
                var slip = tangent + simd_cross(spin, arm)
                slip -= n * simd_dot(slip, n)
                var push = -slip * ((2.0 / 7.0) * (1.0 + Self.springAcross))
                let bounce = feel.bounce * min(max(1.0 - 0.022 * hit, 0.3), 1.0)
                let most = feel.friction * 1.5 * (1.0 + feel.bounce) * hit
                if simd_length(push) > most { push = simd_normalize(push) * most }
                let keep = 1.0 + (feel.keep - 1.0) * min(max((hit - 2.0) / 6.0, 0), 1)
                tangent = (tangent + push) * keep
                velocity = n * (bounce * hit) + tangent
                spin = simd_cross(n, tangent) / Self.radius
            } else {
                velocity = tangent + n * (0.3 * hit)
            }
            still = 0
            return
        }
        if vn < 0 { velocity = tangent }
        // friction: the contact point drags until the ball is rolling
        var slip = tangent + simd_cross(spin, arm)
        slip -= n * simd_dot(slip, n)
        let slipSpeed = simd_length(slip)
        if slipSpeed > 1e-6 {
            let grip = min(feel.friction * (Self.gravity * max(n.y, 0) * dt + hit), (2.0 / 7.0) * slipSpeed)
            let push = -slip / slipSpeed * grip
            velocity += push
            spin += simd_cross(arm, push) * (2.5 / (Self.radius * Self.radius))
        }
        guard turf else { return }
        // grass holding a rolling ball back, taken from its motion and its spin alike so it keeps rolling
        let along = velocity - n * simd_dot(velocity, n)
        let speed = simd_length(along)
        let drag = feel.roll * Self.gravity
        if speed > 0.02 {
            let dv = min(drag * dt, speed)
            let dir = along / speed
            velocity -= dir * dv
            spin -= simd_cross(n, dir) * (dv / Self.radius)
        }
        // at rest? slow enough, and the slope cannot overcome the grass
        let slopePull = Self.gravity * (max(1.0 - n.y * n.y, 0)).squareRoot()
        if speed < 0.07 && abs(velocity.y) < 0.15 && slopePull < drag * 1.15 {
            still += dt
            if still > 0.3 { finish(.rest) }
        } else {
            still = 0
        }
    }

    private func hitTrunk(_ t: Trunk, from before: Vec3) {
        guard position.y > t.y - Self.radius && position.y < t.y + t.height else { return }
        // the nearest the ball's centre came to the trunk's axis during this step, seen from above
        let ax = before.x - t.x, az = before.z - t.z
        let dx = position.x - before.x, dz = position.z - before.z
        let len2 = dx * dx + dz * dz
        let s = len2 > 1e-12 ? min(max(-(ax * dx + az * dz) / len2, 0), 1) : 1
        let qx = ax + dx * s, qz = az + dz * s
        let reach = t.radius + Self.radius
        let gap = (qx * qx + qz * qz).squareRoot()
        guard gap < reach && gap > 1e-9 else { return }
        let n = Vec3(qx / gap, 0, qz / gap)
        position = Vec3(t.x + n.x * reach, position.y, t.z + n.z * reach)
        let vn = simd_dot(velocity, n)
        if vn < 0 {
            velocity -= n * (1.35 * vn)
            velocity *= 0.85
            spin *= 0.5
        }
    }
}
