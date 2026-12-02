import Foundation
import simd

/// What the ground is made of, as stored in the course's surface.bin.
public enum Surface: UInt8, Sendable {
    case ocean = 0, beach, rough, fairway, green, tee, bunker, jungle, rock, fringe, water, native

    /// How a ball behaves on it.
    public struct Feel: Sendable {
        public let bounce: Double      // how much of its downward speed a landing ball gets back
        public let friction: Double
        public let roll: Double        // drag on a rolling ball, as a fraction of its weight
        public let keep: Double        // how much forward speed a ball keeps when it lands hard
    }

    public var feel: Feel {
        switch self {
        case .ocean, .water: return Feel(bounce: 0.0, friction: 1.0, roll: 1.0, keep: 0.0)
        case .beach: return Feel(bounce: 0.06, friction: 0.9, roll: 0.85, keep: 0.1)
        case .rough: return Feel(bounce: 0.22, friction: 0.6, roll: 0.30, keep: 0.34)
        case .fairway: return Feel(bounce: 0.36, friction: 0.45, roll: 0.16, keep: 0.64)
        case .green: return Feel(bounce: 0.32, friction: 0.40, roll: 0.056, keep: 0.36)
        case .tee: return Feel(bounce: 0.36, friction: 0.45, roll: 0.14, keep: 0.5)
        case .bunker: return Feel(bounce: 0.05, friction: 0.9, roll: 0.9, keep: 0.08)
        case .jungle: return Feel(bounce: 0.1, friction: 0.8, roll: 0.8, keep: 0.2)
        case .rock: return Feel(bounce: 0.6, friction: 0.3, roll: 0.1, keep: 0.85)
        case .fringe: return Feel(bounce: 0.32, friction: 0.42, roll: 0.085, keep: 0.45)
        case .native: return Feel(bounce: 0.12, friction: 0.7, roll: 0.55, keep: 0.25)
        }
    }

    public var name: String {
        ["the sea", "the beach", "the rough", "the fairway", "the green", "the tee", "a bunker", "the jungle",
         "the rocks", "the fringe", "the water", "the long grass"][Int(rawValue)]
    }
}

/// An upright trunk a ball can hit: its foot, radius and height.
public struct Trunk: Sendable {
    public let x: Double, y: Double, z: Double, radius: Double, height: Double
}

/// What the ball simulation needs to know about the ground.
public protocol Terrain: AnyObject {
    func groundHeight(_ x: Double, _ z: Double) -> Double
    func groundNormal(_ x: Double, _ z: Double) -> Vec3
    func surface(_ x: Double, _ z: Double) -> Surface
    /// Height of the water surface over a point (the sea is 0; dry land also answers 0, which is below it).
    func waterLevel(_ x: Double, _ z: Double) -> Double
    func trunks(near x: Double, _ z: Double) -> [Trunk]
}

public struct Hole: Sendable {
    public let number: Int
    public let par: Int
    public let name: String
    public let length: Double
    public let tee: Vec3
    public let teeDirection: Vec3      // level, unit length
    public let green: Vec3
    public let greenRadius: Double
    public let pin: Vec3
    public let path: [Vec3]
}

/// Offside Island, as written by course/export_avp.py: heights, water, surface types and the holes.
/// Axes: x east, y up, z south. The island sits in a 1280 m square centred on the origin.
public final class CourseData: Terrain {
    public static let n = 1025                 // height samples per side
    public static let cell = 1.25              // metres between them
    public static let half = 640.0
    public static let maskN = 2048             // surface-type samples per side

    public let holes: [Hole]
    public let par: Int
    public let length: Double
    public let clubhouse: Vec3
    public let waterfallFoot: Vec3
    public let bridge: (position: Vec3, yaw: Double, length: Double)
    public let heights: [Float]
    public let water: [Float]
    public let surfaces: [UInt8]
    public let allTrunks: [Trunk]
    /// For each kind of plant, rows of x, y, z, turn (radians), size, tint.
    public let instances: [String: [[Float]]]
    private var trunkGrid: [Int: [Trunk]] = [:]

    public enum LoadError: Error { case missing(String), malformed(String) }

    public init(directory: URL) throws {
        func bytes(_ name: String) throws -> Data {
            let url = directory.appendingPathComponent(name)
            guard let d = try? Data(contentsOf: url, options: .mappedIfSafe) else { throw LoadError.missing(url.path) }
            return d
        }
        func floats(_ d: Data) -> [Float] {
            d.withUnsafeBytes { Array($0.bindMemory(to: Float.self)) }
        }
        guard let doc = try JSONSerialization.jsonObject(with: try bytes("course.json")) as? [String: Any] else {
            throw LoadError.malformed("course.json")
        }
        func vec(_ any: Any?) -> Vec3 {
            let a = (any as? [NSNumber]) ?? []
            return a.count >= 3 ? Vec3(a[0].doubleValue, a[1].doubleValue, a[2].doubleValue) : Vec3(repeating: 0)
        }
        var list: [Hole] = []
        for h in (doc["holes"] as? [[String: Any]]) ?? [] {
            let dir = (h["tee_dir"] as? [NSNumber]) ?? [0, -1]
            list.append(Hole(number: (h["n"] as? NSNumber)?.intValue ?? 0, par: (h["par"] as? NSNumber)?.intValue ?? 4,
                             name: h["name"] as? String ?? "", length: (h["length"] as? NSNumber)?.doubleValue ?? 0,
                             tee: vec(h["tee"]), teeDirection: Vec3(dir[0].doubleValue, 0, dir[1].doubleValue),
                             green: vec(h["green"]), greenRadius: (h["green_r"] as? NSNumber)?.doubleValue ?? 12,
                             pin: vec(h["pin"]), path: ((h["path"] as? [Any]) ?? []).map(vec)))
        }
        holes = list
        par = (doc["par"] as? NSNumber)?.intValue ?? 0
        length = (doc["length"] as? NSNumber)?.doubleValue ?? 0
        clubhouse = vec(doc["clubhouse"])
        waterfallFoot = vec((doc["waterfall"] as? [String: Any])?["foot"])
        let b = (doc["bridge"] as? [String: Any]) ?? [:]
        bridge = (vec(b["pos"]), (b["yaw"] as? NSNumber)?.doubleValue ?? 0, (b["length"] as? NSNumber)?.doubleValue ?? 20)
        heights = floats(try bytes("height.bin"))
        water = floats(try bytes("water.bin"))
        surfaces = [UInt8](try bytes("surface.bin"))
        guard heights.count == Self.n * Self.n, water.count == heights.count,
              surfaces.count == Self.maskN * Self.maskN, holes.count == 18 else {
            throw LoadError.malformed("course data has the wrong size")
        }
        let packed = floats(try bytes("instances.bin"))
        var kinds: [String: [[Float]]] = [:]
        var trunkList: [Trunk] = []
        for (kind, span) in (doc["instances"] as? [String: [NSNumber]]) ?? [:] where span.count == 2 {
            let start = span[0].intValue, count = span[1].intValue
            let width = kind == "trunks" ? 5 : 6
            var rows: [[Float]] = []
            rows.reserveCapacity(count)
            for k in 0..<count {
                let o = start + k * width
                rows.append(Array(packed[o..<(o + width)]))
            }
            if kind == "trunks" {
                trunkList = rows.map { Trunk(x: Double($0[0]), y: Double($0[1]), z: Double($0[2]), radius: Double($0[3]), height: Double($0[4])) }
            } else {
                kinds[kind] = rows
            }
        }
        instances = kinds
        allTrunks = trunkList
        for t in trunkList {
            trunkGrid[Self.gridKey(t.x, t.z), default: []].append(t)
        }
    }

    private static func gridKey(_ x: Double, _ z: Double) -> Int {
        Int(floor((x + half) / 16.0)) * 1000 + Int(floor((z + half) / 16.0))
    }

    public func trunks(near x: Double, _ z: Double) -> [Trunk] {
        var out: [Trunk] = []
        for dx in [-16.0, 0.0, 16.0] {
            for dz in [-16.0, 0.0, 16.0] {
                if let cell = trunkGrid[Self.gridKey(x + dx, z + dz)] { out += cell }
            }
        }
        return out
    }

    /// Height of the ground, on the triangles the terrain mesh is made of: every cell is cut along the
    /// diagonal from its south-west corner to its north-east one.
    public func groundHeight(_ x: Double, _ z: Double) -> Double {
        let n = Self.n
        let u = min(max((x + Self.half) / Self.cell, 0), Double(n) - 1.001)
        let v = min(max((z + Self.half) / Self.cell, 0), Double(n) - 1.001)
        let i = Int(u), j = Int(v)
        let fu = u - Double(i), fv = v - Double(j)
        let k = j * n + i
        let h00 = Double(heights[k]), h10 = Double(heights[k + 1])
        let h01 = Double(heights[k + n]), h11 = Double(heights[k + n + 1])
        if fu + fv <= 1.0 {
            return h00 + (h10 - h00) * fu + (h01 - h00) * fv
        }
        return h11 + (h01 - h11) * (1.0 - fu) + (h10 - h11) * (1.0 - fv)
    }

    public func groundNormal(_ x: Double, _ z: Double) -> Vec3 {
        let e = 0.6
        let dx = groundHeight(x + e, z) - groundHeight(x - e, z)
        let dz = groundHeight(x, z + e) - groundHeight(x, z - e)
        return simd_normalize(Vec3(-dx, 2.0 * e, -dz))
    }

    public func onGround(_ p: Vec3) -> Vec3 {
        Vec3(p.x, groundHeight(p.x, p.z), p.z)
    }

    public func surface(_ x: Double, _ z: Double) -> Surface {
        let m = Self.maskN
        let i = min(max(Int((x + Self.half) / (2.0 * Self.half) * Double(m)), 0), m - 1)
        let j = min(max(Int((z + Self.half) / (2.0 * Self.half) * Double(m)), 0), m - 1)
        return Surface(rawValue: surfaces[j * m + i]) ?? .rough
    }

    public func waterLevel(_ x: Double, _ z: Double) -> Double {
        let n = Self.n
        let i = min(max(Int(((x + Self.half) / Self.cell).rounded()), 0), n - 1)
        let j = min(max(Int(((z + Self.half) / Self.cell).rounded()), 0), n - 1)
        return Double(water[j * n + i])
    }

    public func isWet(_ p: Vec3) -> Bool {
        groundHeight(p.x, p.z) < waterLevel(p.x, p.z) - 0.02
    }

    /// The nearest point to `from`, looking back towards `towards`, where a ball may be dropped: mown or
    /// unmown grass, not water, sand, rock or jungle.
    public func dropPoint(from: Vec3, towards: Vec3) -> Vec3 {
        let flat = Vec3(towards.x - from.x, 0, towards.z - from.z)
        let dist = simd_length(flat)
        let dir = flat / max(dist, 0.001)
        var d = 0.0
        while d <= dist {
            let q = from + dir * d
            switch surface(q.x, q.z) {
            case .rough, .fairway, .native, .fringe, .tee:
                let q2 = from + dir * min(d + 2.0, dist)      // two more metres in, to be clear of the edge
                return onGround(isWet(q2) ? q : q2)
            default:
                break
            }
            d += 0.5
        }
        return onGround(towards)
    }
}
