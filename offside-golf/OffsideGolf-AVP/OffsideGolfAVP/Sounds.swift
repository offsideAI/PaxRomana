import AVFoundation
import Foundation
import GolfSim

/// Every sound in the game, made from arithmetic at start-up: there are no audio files.
@MainActor
final class Sounds {
    private static let rate = 22050.0
    private var players: [Round.Sound: AVAudioPlayer] = [:]
    private var surf: AVAudioPlayer?

    init() {
        var low = 0.0
        func make(_ seconds: Double, soften: Double = 0.6, _ shape: (Double, Double) -> Double) -> Data {
            let count = Int(seconds * Sounds.rate)
            var pcm = Data(capacity: count * 2)
            for i in 0..<count {
                low = Double.random(in: -1...1) * (1 - soften) + low * soften
                let v = Int16(max(-1, min(1, shape(Double(i) / Sounds.rate, low))) * 32000)
                withUnsafeBytes(of: v.littleEndian) { pcm.append(contentsOf: $0) }
            }
            // a minimal WAVE header: one channel, 16 bits
            var wav = Data("RIFF".utf8)
            func put<T: FixedWidthInteger>(_ x: T) { withUnsafeBytes(of: x.littleEndian) { wav.append(contentsOf: $0) } }
            put(UInt32(36 + pcm.count))
            wav.append(Data("WAVEfmt ".utf8))
            put(UInt32(16)); put(UInt16(1)); put(UInt16(1)); put(UInt32(Sounds.rate)); put(UInt32(Sounds.rate * 2)); put(UInt16(2)); put(UInt16(16))
            wav.append(Data("data".utf8))
            put(UInt32(pcm.count))
            wav.append(pcm)
            return wav
        }
        let tau = 2.0 * Double.pi
        let shapes: [(Round.Sound, Double, (Double, Double) -> Double)] = [
            (.drive, 0.22, { t, n in n * exp(-t * 90) * 0.9 + sin(tau * (190 - 300 * t) * t) * exp(-t * 22) * 0.7 + sin(tau * 3400 * t) * exp(-t * 60) * 0.25 }),
            (.iron, 0.16, { t, n in n * exp(-t * 120) * 0.8 + sin(tau * 820 * t) * exp(-t * 45) * 0.5 }),
            (.putt, 0.07, { t, n in sin(tau * 1250 * t) * exp(-t * 110) * 0.6 + n * exp(-t * 300) * 0.2 }),
            (.bounce, 0.12, { t, n in sin(tau * (120 - 250 * t) * t) * exp(-t * 40) * 0.7 + n * exp(-t * 160) * 0.2 }),
            (.cup, 0.5, { t, n in
                var s = n * 0.02
                for k in 0..<4 {
                    let u = t - 0.09 * Double(k)
                    if u > 0 { s += sin(tau * (900 - 110 * Double(k)) * u) * exp(-u * 55) * (0.7 - 0.12 * Double(k)) }
                }
                return s
            }),
            (.splash, 0.8, { t, n in n * (exp(-t * 6) - exp(-t * 60)) * 0.9 }),
            (.click, 0.04, { t, _ in sin(tau * 1900 * t) * exp(-t * 160) * 0.4 }),
            (.cheer, 0.6, { t, _ in (sin(tau * 523 * t) + (t > 0.12 ? sin(tau * 659 * t) : 0) + (t > 0.24 ? sin(tau * 784 * t) : 0)) * exp(-t * 4) * 0.22 }),
        ]
        for (sound, seconds, shape) in shapes {
            if let p = try? AVAudioPlayer(data: make(seconds, shape)) {
                p.prepareToPlay()
                players[sound] = p
            }
        }
        // the island: slow surf, and a breath of wind
        let sea = make(8.0) { t, n in
            let swell = 0.5 + 0.5 * sin(tau * t / 8.0 - 1.2)
            return n * (0.05 + 0.16 * swell * swell)
        }
        if let p = try? AVAudioPlayer(data: sea) {
            p.numberOfLoops = -1
            p.volume = 0.25
            p.play()
            surf = p
        }
    }

    func play(_ sound: Round.Sound) {
        guard let p = players[sound] else { return }
        p.currentTime = 0
        p.play()
    }
}
