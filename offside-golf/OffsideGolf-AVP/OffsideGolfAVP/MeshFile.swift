import Foundation
import RealityKit

/// One mesh out of a .ogm file (written by course/export_avp.py, which describes the format).
struct MeshData {
    var name: String
    var positions: [SIMD3<Float>]
    var normals: [SIMD3<Float>]
    var uvs: [SIMD2<Float>]?
    var indices: [UInt32]
    /// One index into the scene's palette for each triangle, if the mesh is painted from it.
    var faceColours: [UInt8]?
}

enum MeshFile {
    enum Failure: Error { case notAMeshFile(String) }

    /// The files store texture coordinates with v running up the picture. Launching with `-flipTextures YES`
    /// turns them over, in case the ground's paint comes out north-for-south on a headset (see README.md).
    static let flipTextures = UserDefaults.standard.bool(forKey: "flipTextures")

    static func read(_ url: URL) throws -> [MeshData] {
        let data = try Data(contentsOf: url, options: .mappedIfSafe)
        var at = 0

        func scalars<T>(_ count: Int, _ zero: T) -> [T] {
            let size = count * MemoryLayout<T>.stride
            var out = [T](repeating: zero, count: count)
            out.withUnsafeMutableBytes { dst in
                data.withUnsafeBytes { src in
                    dst.copyMemory(from: UnsafeRawBufferPointer(rebasing: src[at..<(at + size)]))
                }
            }
            at += size
            return out
        }

        guard data.count > 8, data.prefix(4) == Data("OGM1".utf8) else { throw Failure.notAMeshFile(url.lastPathComponent) }
        at = 4
        let count = Int(scalars(1, UInt32(0))[0])
        var meshes: [MeshData] = []
        meshes.reserveCapacity(count)
        for _ in 0..<count {
            let nameLength = Int(scalars(1, UInt16(0))[0])
            let name = String(decoding: data[at..<(at + nameLength)], as: UTF8.self)
            at += nameLength
            let vertexCount = Int(scalars(1, UInt32(0))[0])
            let indexCount = Int(scalars(1, UInt32(0))[0])
            let flags = scalars(1, UInt8(0))[0]
            let p = scalars(vertexCount * 3, Float(0))
            let n = scalars(vertexCount * 3, Float(0))
            var uvs: [SIMD2<Float>]?
            if flags & 2 != 0 {
                let t = scalars(vertexCount * 2, Float(0))
                uvs = (0..<vertexCount).map { SIMD2(t[$0 * 2], t[$0 * 2 + 1]) }
            }
            let indices = scalars(indexCount, UInt32(0))
            let faces = flags & 4 != 0 ? scalars(indexCount / 3, UInt8(0)) : nil
            meshes.append(MeshData(
                name: name,
                positions: (0..<vertexCount).map { SIMD3(p[$0 * 3], p[$0 * 3 + 1], p[$0 * 3 + 2]) },
                normals: (0..<vertexCount).map { SIMD3(n[$0 * 3], n[$0 * 3 + 1], n[$0 * 3 + 2]) },
                uvs: uvs, indices: indices, faceColours: faces))
        }
        return meshes
    }
}

extension MeshData {
    /// The mesh as RealityKit wants it, and which palette colours its material slots stand for (in order).
    func resource() async throws -> (MeshResource, [Int]) {
        var d = MeshDescriptor(name: name)
        d.positions = MeshBuffers.Positions(positions)
        d.normals = MeshBuffers.Normals(normals)
        if let uvs {
            d.textureCoordinates = MeshBuffers.TextureCoordinates(MeshFile.flipTextures ? uvs.map { SIMD2($0.x, 1 - $0.y) } : uvs)
        }
        d.primitives = .triangles(indices)
        var used: [Int] = []
        if let faceColours {
            var slot: [UInt8: UInt32] = [:]
            var perFace: [UInt32] = []
            perFace.reserveCapacity(faceColours.count)
            for c in faceColours {
                if let s = slot[c] {
                    perFace.append(s)
                } else {
                    slot[c] = UInt32(used.count)
                    perFace.append(UInt32(used.count))
                    used.append(Int(c))
                }
            }
            d.materials = .perFace(perFace)
        }
        return (try await MeshResource(from: [d]), used)
    }
}
