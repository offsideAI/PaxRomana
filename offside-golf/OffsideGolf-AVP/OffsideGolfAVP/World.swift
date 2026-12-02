import CoreGraphics
import Foundation
import GolfSim
import RealityKit
import UIKit

/// Everything the player sees: the island, built from the files course/export_avp.py writes.
///
/// The player never moves through the scene. To "walk" to the ball, the whole island (`root`) is moved and
/// turned so that the spot where the player should stand comes to rest under their feet.
@MainActor
final class World {
    let root = Entity()
    let course: CourseData
    let board = Entity()            // where the SwiftUI board stands, in the course
    let ball: ModelEntity
    let club = Entity()
    private let peg: ModelEntity
    private let aimLine: ModelEntity
    private let post: ModelEntity
    private let tracer = ModelEntity()
    private var flags: [Entity] = []
    private var palette: [PhysicallyBasedMaterial] = []
    private var fine: [(Entity, SIMD2<Float>)] = []
    private var coarse: [(Entity, SIMD2<Float>)] = []
    private var plantsNear: [String: Entity] = [:]
    private var plantsFar: [String: Entity] = [:]
    private var plantCentres: [String: SIMD2<Float>] = [:]
    private var waterfall: ModelEntity?
    private var fallOffset: Float = 0
    private var roomTurn: Float = 0
    private var trailDrawn = 0
    private var clubBuiltFor = -1
    private var clubHand: Float = 0

    init(course: CourseData) {
        self.course = course
        ball = ModelEntity(mesh: .generateSphere(radius: Float(BallSim.radius)), materials: [World.plain(.white, roughness: 0.35)])
        peg = ModelEntity(mesh: .generateCylinder(height: 0.05, radius: 0.004), materials: [World.plain(UIColor(red: 0.92, green: 0.75, blue: 0.3, alpha: 1))])
        aimLine = ModelEntity(mesh: .generateBox(size: [0.012, 0.002, 3.0]), materials: [UnlitMaterial(color: UIColor(white: 1, alpha: 0.8))])
        post = ModelEntity(mesh: .generateCylinder(height: 1, radius: 0.05), materials: [UnlitMaterial(color: UIColor(red: 1, green: 0.85, blue: 0.2, alpha: 0.85))])
        for e in [ball, peg, aimLine, post, tracer, club, board] as [Entity] { root.addChild(e) }
    }

    static func plain(_ colour: UIColor, roughness: Float = 1.0, metallic: Float = 0.0) -> PhysicallyBasedMaterial {
        var m = PhysicallyBasedMaterial()
        m.baseColor = .init(tint: colour)
        m.roughness = .init(floatLiteral: roughness)
        m.metallic = .init(floatLiteral: metallic)
        m.faceCulling = .none          // leaves, fronds and the flag are single sheets, seen from both sides
        return m
    }

    // MARK: building

    func build(from directory: URL, say: (String) -> Void) async throws {
        let scene = try JSONSerialization.jsonObject(with: Data(contentsOf: directory.appendingPathComponent("scene.json"))) as? [String: Any] ?? [:]
        palette = ((scene["palette"] as? [[NSNumber]]) ?? []).map {
            World.plain(UIColor(red: CGFloat($0[0].doubleValue / 255), green: CGFloat($0[1].doubleValue / 255), blue: CGFloat($0[2].doubleValue / 255), alpha: 1))
        }

        say("Raising the island…")
        var ground = PhysicallyBasedMaterial()
        ground.baseColor = .init(texture: .init(try await TextureResource(contentsOf: directory.appendingPathComponent("ground.png"))))
        ground.roughness = 1.0
        ground.metallic = 0.0
        var hasFine: [String: Bool] = [:]
        var centres: [String: SIMD2<Float>] = [:]
        for c in (scene["chunks"] as? [[String: Any]]) ?? [] {
            guard let name = c["name"] as? String, let at = c["centre"] as? [NSNumber] else { continue }
            hasFine[name] = (c["has_lod0"] as? Bool) ?? false
            centres[name] = SIMD2(at[0].floatValue, at[1].floatValue)
        }
        for data in try MeshFile.read(directory.appendingPathComponent("terrain.ogm")) {
            let (mesh, _) = try await data.resource()
            let e = ModelEntity(mesh: mesh, materials: [ground])
            root.addChild(e)
            let centre = centres[data.name] ?? .zero
            if data.name.hasSuffix("lod0") {
                fine.append((e, centre))
                e.isEnabled = false
            } else if hasFine[data.name] == true {
                coarse.append((e, centre))
            }
        }

        say("Filling the sea…")
        var sea = PhysicallyBasedMaterial()
        sea.baseColor = .init(texture: .init(try await TextureResource(contentsOf: directory.appendingPathComponent("water.png"))))
        sea.roughness = 0.12
        sea.metallic = 0.0
        for data in try MeshFile.read(directory.appendingPathComponent("water.ogm")) {
            let (mesh, _) = try await data.resource()
            if data.name == "waterfall" {
                var falling = UnlitMaterial()
                falling.color = .init(tint: .white, texture: .init(try await TextureResource(image: World.streaks(), options: .init(semantic: .color))))
                let e = ModelEntity(mesh: mesh, materials: [falling])
                waterfall = e
                root.addChild(e)
            } else {
                root.addChild(ModelEntity(mesh: mesh, materials: [sea]))
            }
        }

        say("Planting the jungle…")
        var parts: [String: (MeshResource, [any Material])] = [:]
        let cells = (scene["veg_cells"] as? [String: [NSNumber]]) ?? [:]
        for data in try MeshFile.read(directory.appendingPathComponent("props.ogm")) {
            let (mesh, used) = try await data.resource()
            let materials: [any Material] = used.map { palette[min($0, palette.count - 1)] }
            if data.name.hasPrefix("veg_") || data.name.hasPrefix("canopy_") {
                let e = ModelEntity(mesh: mesh, materials: materials)
                root.addChild(e)
                let bits = data.name.split(separator: "_")
                if bits.count == 3, let at = cells[String(bits[2])] {
                    let key = String(bits[2])
                    plantCentres[key] = SIMD2(at[0].floatValue, at[1].floatValue)
                    if bits[1] == "near" {
                        plantsNear[key] = e
                        e.isEnabled = false
                    } else {
                        plantsFar[key] = e
                    }
                }
            } else {
                parts[data.name] = (mesh, materials)
            }
        }

        func place(_ name: String, at: Vec3, turn: Double = 0) -> Entity {
            guard let (mesh, materials) = parts[name] else { return Entity() }
            let e = ModelEntity(mesh: mesh, materials: materials)
            e.position = SIMD3<Float>(at)
            e.orientation = simd_quatf(angle: Float(turn), axis: [0, 1, 0])
            root.addChild(e)
            return e
        }
        _ = place("clubhouse", at: course.clubhouse - Vec3(0, 0.1, 0))
        _ = place("bridge", at: course.bridge.position, turn: course.bridge.yaw)
        let dark = UnlitMaterial(color: UIColor(white: 0.03, alpha: 1))
        for h in course.holes {
            flags.append(place("flag", at: h.pin, turn: 0.6 * Double(h.number)))
            let cup = ModelEntity(mesh: .generateCylinder(height: 0.004, radius: Float(BallSim.cupRadius)), materials: [dark])
            cup.position = SIMD3<Float>(h.pin + Vec3(0, 0.003, 0))
            root.addChild(cup)
            let side = simd_cross(h.teeDirection, Vec3(0, 1, 0))
            for sign in [-1.0, 1.0] {
                _ = place("tee_marker", at: course.onGround(h.tee + h.teeDirection * 1.2 + side * 2.6 * sign))
            }
        }

        say("Lighting the sky…")
        let sky = World.skyImage()
        var dome = UnlitMaterial()
        dome.color = .init(tint: .white, texture: .init(try await TextureResource(image: sky, options: .init(semantic: .color))))
        let shell = ModelEntity(mesh: .generateSphere(radius: 3000), materials: [dome])
        shell.scale = [-1, 1, 1]          // turned inside out, so it is seen from within
        root.addChild(shell)
        let environment = try await EnvironmentResource(equirectangular: sky)
        root.components.set(ImageBasedLightComponent(source: .single(environment), intensityExponent: 0.4))
        root.components.set(ImageBasedLightReceiverComponent(imageBasedLight: root))
        // the sun stands in the south-east, 50 degrees up, as in the Blender scene and the Quest edition
        let az = -58.0 * Double.pi / 180, el = 50.0 * Double.pi / 180
        let toSun = SIMD3<Float>(Float(cos(el) * cos(az)), Float(sin(el)), Float(-cos(el) * sin(az)))
        let sun = Entity()
        sun.components.set(DirectionalLightComponent(color: UIColor(red: 1.0, green: 0.96, blue: 0.88, alpha: 1), intensity: 5000))
        var shadow = DirectionalLightComponent.Shadow()
        shadow.shadowProjection = .automatic(maximumDistance: 80)
        sun.components.set(shadow)
        sun.look(at: .zero, from: toSun * 100, relativeTo: nil)
        root.addChild(sun)
        showFlag(0)
    }

    /// Shows the flag of hole `number` only (1 to 18; 0 shows them all).
    func showFlag(_ number: Int) {
        for (k, flag) in flags.enumerated() { flag.isEnabled = number == 0 || k == number - 1 }
    }

    /// A sunny sky as one wide picture: deep blue overhead, pale at the horizon, fair-weather clouds, and the
    /// colour of the sea below. It is both what the player sees and what lights the island.
    static func skyImage() -> CGImage {
        let w = 2048, h = 1024
        let space = CGColorSpace(name: CGColorSpace.sRGB)!
        let ctx = CGContext(data: nil, width: w, height: h, bitsPerComponent: 8, bytesPerRow: 0, space: space,
                            bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
        func colour(_ r: CGFloat, _ g: CGFloat, _ b: CGFloat, _ a: CGFloat = 1) -> CGColor { CGColor(colorSpace: space, components: [r, g, b, a])! }
        // CoreGraphics draws with y up: the top half of the picture is the sky
        let up = CGGradient(colorsSpace: space, colors: [colour(0.70, 0.86, 0.97), colour(0.36, 0.62, 0.92), colour(0.16, 0.42, 0.86)] as CFArray, locations: [0, 0.35, 1])!
        ctx.drawLinearGradient(up, start: CGPoint(x: 0, y: h / 2), end: CGPoint(x: 0, y: h), options: [])
        let down = CGGradient(colorsSpace: space, colors: [colour(0.62, 0.82, 0.94), colour(0.10, 0.36, 0.60)] as CFArray, locations: [0, 1])!
        ctx.drawLinearGradient(down, start: CGPoint(x: 0, y: h / 2), end: CGPoint(x: 0, y: h / 2 - 90), options: [.drawsAfterEndLocation])
        var seed: UInt64 = 11
        func rnd() -> CGFloat {
            seed = seed &* 6364136223846793005 &+ 1442695040888963407
            return CGFloat(seed >> 11) / CGFloat(1 << 53)
        }
        let puff = CGGradient(colorsSpace: space, colors: [colour(1, 1, 1, 0.85), colour(1, 1, 1, 0)] as CFArray, locations: [0, 1])!
        for _ in 0..<46 {
            let cx = rnd() * CGFloat(w), cy = CGFloat(h) * (0.55 + 0.22 * rnd())
            for _ in 0..<7 {
                let x = cx + (rnd() - 0.5) * 150, y = cy + (rnd() - 0.5) * 26, r = 22 + rnd() * 46
                ctx.saveGState()
                ctx.translateBy(x: x, y: y)
                ctx.scaleBy(x: 1.9, y: 0.6)
                ctx.drawRadialGradient(puff, startCenter: .zero, startRadius: 0, endCenter: .zero, endRadius: r, options: [])
                ctx.restoreGState()
            }
        }
        return ctx.makeImage()!
    }

    /// White streaks on blue, for the waterfall.
    static func streaks() -> CGImage {
        let w = 128, h = 256
        let space = CGColorSpace(name: CGColorSpace.sRGB)!
        let ctx = CGContext(data: nil, width: w, height: h, bitsPerComponent: 8, bytesPerRow: 0, space: space,
                            bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
        ctx.setFillColor(CGColor(colorSpace: space, components: [0.47, 0.78, 0.86, 1])!)
        ctx.fill(CGRect(x: 0, y: 0, width: w, height: h))
        var seed: UInt64 = 5
        func rnd() -> CGFloat {
            seed = seed &* 6364136223846793005 &+ 1442695040888963407
            return CGFloat(seed >> 11) / CGFloat(1 << 53)
        }
        for _ in 0..<90 {
            ctx.setFillColor(CGColor(colorSpace: space, components: [1, 1, 1, 0.35 + 0.5 * rnd()])!)
            ctx.fill(CGRect(x: rnd() * CGFloat(w), y: rnd() * CGFloat(h), width: 1.5 + rnd() * 5, height: 30 + rnd() * 120))
        }
        return ctx.makeImage()!
    }

    // MARK: where the player stands

    /// Puts the player's feet on the course point `feet` (at height `floor`), facing `facing`. `head` is where
    /// the headset is in the room. With `fresh`, the island is also turned to suit the way the player happens
    /// to be facing in their room, so they never have to turn round to find the ball.
    func stand(feet: Vec3, floor: Double, facing: Vec3, head: simd_float4x4?, fresh: Bool) {
        var headAt = SIMD3<Float>(0, 1.5, 0)
        if let head {
            headAt = SIMD3(head.columns.3.x, head.columns.3.y, head.columns.3.z)
            if fresh {
                let look = -SIMD3(head.columns.2.x, head.columns.2.y, head.columns.2.z)
                if simd_length(SIMD2(look.x, look.z)) > 0.2 { roomTurn = atan2(-look.x, -look.z) }
            }
        } else if fresh {
            roomTurn = 0
        }
        let turn = roomTurn - Float(atan2(-facing.x, -facing.z))
        let rotation = simd_quatf(angle: turn, axis: [0, 1, 0])
        let onCourse = SIMD3<Float>(Float(feet.x), Float(floor), Float(feet.z))
        root.transform = Transform(scale: .one, rotation: rotation, translation: SIMD3(headAt.x, 0, headAt.z) - rotation.act(onCourse))
    }

    /// A point in the room, as a point on the course.
    func toCourse(_ p: SIMD3<Float>) -> Vec3 {
        Vec3(root.transform.rotation.inverse.act(p - root.transform.translation))
    }

    /// A direction in the room, as a direction on the course.
    func turnToCourse(_ d: SIMD3<Float>) -> Vec3 {
        Vec3(root.transform.rotation.inverse.act(d))
    }

    // MARK: every frame

    /// Draws full detail near the viewer and the lighter stand-ins beyond.
    func showDetail(around viewer: Vec3) {
        let v = SIMD2<Float>(Float(viewer.x), Float(viewer.z))
        for (k, item) in fine.enumerated() {
            let near = simd_distance(item.1, v) < 170
            item.0.isEnabled = near
            if k < coarse.count { coarse[k].0.isEnabled = !near }
        }
        for (key, centre) in plantCentres {
            let near = simd_distance(centre, v) < 300
            plantsNear[key]?.isEnabled = near
            plantsFar[key]?.isEnabled = !near
        }
    }

    func animate(_ dt: Float) {
        guard let waterfall, var m = waterfall.model?.materials.first as? UnlitMaterial else { return }
        fallOffset = (fallOffset + dt * 0.35).truncatingRemainder(dividingBy: 1)
        m.textureCoordinateTransform = .init(offset: [0, fallOffset], scale: [1, 1], rotation: 0)
        waterfall.model?.materials = [m]
    }

    /// Shows the ball, and what marks the shot: the peg, the aim line, the post where the shot should land.
    func show(round: Round, viewer: Vec3) {
        let at = round.ball.position
        ball.position = SIMD3<Float>(at)
        // a real ball is a speck at any distance: draw it bigger the further off it is, so it can be followed
        ball.scale = .one * Float(max(1.0, simd_distance(viewer, at) / 14.0))
        let addressing = round.state == .address
        peg.isEnabled = addressing && round.onTee
        aimLine.isEnabled = addressing
        post.isEnabled = addressing && round.reach > 12
        club.isEnabled = addressing && round.mode == .real
        ball.isEnabled = round.state != .menu
        if addressing {
            peg.position = SIMD3<Float>(round.lie + Vec3(0, round.teeLift - 0.025, 0))
            let heading = simd_quatf(angle: Float(atan2(-round.aim.x, -round.aim.z)), axis: [0, 1, 0])
            aimLine.transform = Transform(scale: .one, rotation: heading, translation: SIMD3<Float>(round.lie + round.aim * 1.7 + Vec3(0, 0.012, 0)))
            let target = course.onGround(round.lie + round.aim * round.reach)
            let wide = Float(max(1.0, round.reach / 60.0))
            post.transform = Transform(scale: [wide, 6, wide], rotation: simd_quatf(), translation: SIMD3<Float>(target + Vec3(0, 3, 0)))
        }
        // the ball's path through the air, redrawn as it grows
        let showTrail = round.state == .flight || round.state == .result
        tracer.isEnabled = showTrail && round.trail.count >= 2
        if tracer.isEnabled && round.trail.count != trailDrawn {
            trailDrawn = round.trail.count
            var positions: [SIMD3<Float>] = []
            var indices: [UInt32] = []
            for (k, p) in round.trail.enumerated() {
                let w = Float(0.02 + simd_distance(viewer, p) * 0.0016)
                positions.append(SIMD3<Float>(p) + [0, w, 0])
                positions.append(SIMD3<Float>(p) - [0, w, 0])
                if k > 0 {
                    let a = UInt32(k * 2 - 2)
                    indices += [a, a + 1, a + 2, a + 1, a + 3, a + 2, a, a + 2, a + 1, a + 1, a + 2, a + 3]
                }
            }
            var d = MeshDescriptor(name: "trail")
            d.positions = MeshBuffers.Positions(positions)
            d.primitives = .triangles(indices)
            if let mesh = try? MeshResource.generate(from: [d]) {
                tracer.model = ModelComponent(mesh: mesh, materials: [UnlitMaterial(color: UIColor(white: 1, alpha: 0.75))])
            }
        }
    }

    /// Stands the board to the side of the line of play, facing the player.
    func standBoard(eye: Vec3, floor: Double, towards: Vec3, distance: Double) {
        let at = eye + simd_normalize(towards) * distance
        let position = SIMD3<Float>(Float(at.x), Float(floor + 1.25), Float(at.z))
        let back = SIMD3<Float>(Float(eye.x), position.y, Float(eye.z))
        board.look(at: position * 2 - back, from: position, relativeTo: root)
    }

    /// Builds the club for `index` and holds it with its grip at `origin` and its shaft along `direction`
    /// (both on the course). `up` is the way the top of the hand faces, which sets which way the head points.
    func holdClub(_ index: Int, rightHanded: Bool, origin: Vec3, direction: Vec3, up: Vec3) {
        let c = Clubs.all[index]
        let hand: Float = rightHanded ? 1 : -1
        if clubBuiltFor != index || clubHand != hand {
            clubBuiltFor = index
            clubHand = hand
            club.children.removeAll()
            let length = Float(c.length)
            let shaft = ModelEntity(mesh: .generateCylinder(height: length, radius: 0.0055), materials: [World.plain(UIColor(white: 0.78, alpha: 1), roughness: 0.35, metallic: 0.6)])
            shaft.orientation = simd_quatf(angle: .pi / 2, axis: [1, 0, 0])
            shaft.position = [0, 0, -length / 2]
            club.addChild(shaft)
            // the head's own axes, in the hand's: towards the target, up when the club is soled, out to the toe
            let lie = Float(c.lie)
            let toTarget = SIMD3<Float>(-hand, 0, 0), upAxis = SIMD3<Float>(0, cos(lie), sin(lie)), toe = SIMD3<Float>(0, sin(lie), -cos(lie))
            var size = SIMD3<Float>(0.022, 0.046, 0.078)
            var colour = UIColor(white: 0.72, alpha: 1)
            if index == 0 {
                size = [0.105, 0.058, 0.115]
                colour = UIColor(white: 0.09, alpha: 1)
            } else if index < 4 {
                size = [0.08, 0.042, 0.095]
                colour = UIColor(white: 0.11, alpha: 1)
            } else if c.isPutter {
                size = [0.028, 0.026, 0.105]
                colour = UIColor(white: 0.56, alpha: 1)
            }
            let head = ModelEntity(mesh: .generateBox(size: size), materials: [World.plain(colour, roughness: 0.35, metallic: 0.6)])
            let end = SIMD3<Float>(0, 0, -length)
            head.transform = Transform(matrix: simd_float4x4(SIMD4(toTarget, 0), SIMD4(upAxis, 0), SIMD4(toe, 0),
                                                              SIMD4(end + toe * (size.z * 0.5 - 0.012) + upAxis * size.y * 0.5 - toTarget * (size.x * 0.5 - 0.011), 1)))
            club.addChild(head)
        }
        let from = SIMD3<Float>(origin)
        club.look(at: from + SIMD3<Float>(direction), from: from, upVector: SIMD3<Float>(up), relativeTo: root)
    }
}

extension SIMD3 where Scalar == Float {
    init(_ v: Vec3) { self.init(Float(v.x), Float(v.y), Float(v.z)) }
}

extension SIMD3 where Scalar == Double {
    init(_ v: SIMD3<Float>) { self.init(Double(v.x), Double(v.y), Double(v.z)) }
}
