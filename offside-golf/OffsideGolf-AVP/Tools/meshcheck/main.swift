import Foundation
import RealityKit

// Reads the three mesh files with the app's own reader and checks what comes out.
var bad = 0
for name in ["terrain.ogm", "water.ogm", "props.ogm"] {
    let meshes = try MeshFile.read(URL(fileURLWithPath: CommandLine.arguments[1]).appendingPathComponent(name))
    var triangles = 0, vertices = 0, painted = 0, maxColour = 0
    var lo = SIMD3<Float>(repeating: .infinity), hi = SIMD3<Float>(repeating: -.infinity)
    for m in meshes {
        triangles += m.indices.count / 3
        vertices += m.positions.count
        if let top = m.indices.max(), Int(top) >= m.positions.count { bad += 1; print("  index out of range in", m.name) }
        if m.normals.contains(where: { abs(simd_length($0) - 1) > 0.02 }) { bad += 1; print("  bad normal in", m.name) }
        if let f = m.faceColours { painted += 1; maxColour = max(maxColour, Int(f.max() ?? 0)); if f.count != m.indices.count / 3 { bad += 1 } }
        if let uv = m.uvs, uv.count != m.positions.count { bad += 1 }
        if !m.name.hasPrefix("sea") { for p in m.positions { lo = simd_min(lo, p); hi = simd_max(hi, p) } }
    }
    print("\(name): \(meshes.count) meshes, \(vertices) vertices, \(triangles) triangles, \(painted) painted (top colour \(maxColour)), from \(lo) to \(hi)")
    print("   first:", meshes.prefix(3).map(\.name), " last:", meshes.suffix(2).map(\.name))
}
print(bad == 0 ? "all mesh files read cleanly" : "\(bad) problems")
exit(bad == 0 ? 0 : 1)
