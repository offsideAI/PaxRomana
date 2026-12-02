import ARKit
import Foundation
import GameController
import QuartzCore
import simd

/// Where the player's head, hands and controllers are, from ARKit.
///
/// Hands are the default. If PlayStation VR2 Sense controllers are connected they are followed too, and the
/// game prefers them, because a controller is tracked more surely than a fast-moving hand.
@MainActor
final class Tracking {
    /// A club's grip, as the game needs it: in the room's coordinates.
    struct Grip {
        var origin: SIMD3<Float>
        var direction: SIMD3<Float>        // along the shaft, towards the head
        var up: SIMD3<Float>               // the way the top of the hand or controller faces
        var velocity: SIMD3<Float>?        // of the grip, if the device reports it
        var spin: SIMD3<Float>?            // its angular velocity
        var armed: Bool
        var fromController: Bool
    }

    /// What a controller's buttons and stick are doing.
    struct Pad {
        var stick = SIMD2<Float>(0, 0)
        var trigger: Float = 0
        var a = false
        var b = false
    }

    private let session = ARKitSession()
    private let world = WorldTrackingProvider()
    private let hands = HandTrackingProvider()
    private var accessorySession: ARKitSession?
    private var accessories: AccessoryTrackingProvider?
    private var smoothed: SIMD3<Float>?
    private(set) var handsRunning = false
    private(set) var controllersRunning = false

    func start() async {
        var providers: [any DataProvider] = [world]
        if HandTrackingProvider.isSupported { providers.append(hands) }
        do {
            try await session.run(providers)
            handsRunning = HandTrackingProvider.isSupported
        } catch {
            print("ARKit session failed: \(error)")
        }
        NotificationCenter.default.addObserver(forName: .GCControllerDidConnect, object: nil, queue: .main) { [weak self] _ in
            Task { @MainActor in await self?.followControllers() }
        }
        await followControllers()
    }

    /// Starts following whatever spatial controllers are connected.
    private func followControllers() async {
        guard AccessoryTrackingProvider.isSupported else { return }
        var found: [Accessory] = []
        for controller in GCController.controllers() where controller.productCategory == GCProductCategorySpatialController {
            if let accessory = try? await Accessory(device: controller) { found.append(accessory) }
        }
        guard !found.isEmpty else { return }
        let provider = AccessoryTrackingProvider(accessories: found)
        let s = ARKitSession()
        do {
            try await s.run([provider])
            accessorySession = s
            accessories = provider
            controllersRunning = true
        } catch {
            print("Controller tracking failed: \(error)")
        }
    }

    /// The headset's position and direction in the room, if known.
    func head() -> simd_float4x4? {
        guard world.state == .running, let anchor = world.queryDeviceAnchor(atTimestamp: CACurrentMediaTime()), anchor.isTracked else { return nil }
        return anchor.originFromAnchorTransform
    }

    /// The controller in the hand that holds the club, and the one in the other hand.
    func pads(rightHanded: Bool) -> (club: Pad, other: Pad) {
        var club = Pad(), other = Pad()
        for controller in GCController.controllers() where controller.productCategory == GCProductCategorySpatialController {
            let input = controller.input
            var pad = Pad()
            if let stick = input.dpads[.thumbstick] { pad.stick = SIMD2(stick.xAxis.value, stick.yAxis.value) }
            pad.trigger = input.buttons[.trigger]?.pressedInput.value ?? 0
            pad.a = input.buttons[.a]?.pressedInput.isPressed ?? false
            pad.b = input.buttons[.b]?.pressedInput.isPressed ?? false
            let isRight = accessories?.latestAnchors.first(where: { $0.accessory.source.isDevice(controller) })
                .map { ($0.heldChirality ?? $0.accessory.inherentChirality) == .right } ?? true
            if isRight == rightHanded { club = pad } else { other = pad }
        }
        return (club, other)
    }

    /// Where the club's grip is, from a controller if one is held in the club hand, otherwise from the hands.
    func grip(rightHanded: Bool, trigger: Float) -> Grip? {
        if let provider = accessories {
            for anchor in provider.latestAnchors where anchor.isTracked {
                let side = anchor.heldChirality ?? anchor.accessory.inherentChirality
                guard (side == .right) == rightHanded else { continue }
                let m = anchor.originFromAnchorTransform
                let forward = -simd_normalize(SIMD3(m.columns.2.x, m.columns.2.y, m.columns.2.z))
                let up = simd_normalize(SIMD3(m.columns.1.x, m.columns.1.y, m.columns.1.z))
                return Grip(origin: SIMD3(m.columns.3.x, m.columns.3.y, m.columns.3.z), direction: forward, up: up,
                            velocity: anchor.velocity, spin: anchor.angularVelocity, armed: trigger > 0.4, fromController: true)
            }
        }
        guard handsRunning else { return nil }
        let both = hands.handAnchors(at: CACurrentMediaTime())
        // a right-hander's left hand is at the top of the grip, and the right hand below it, nearer the head
        let top = rightHanded ? both.leftHand : both.rightHand
        let bottom = rightHanded ? both.rightHand : both.leftHand

        func joint(_ hand: HandAnchor?, _ name: HandSkeleton.JointName) -> SIMD3<Float>? {
            guard let hand, hand.isTracked, let skeleton = hand.handSkeleton else { return nil }
            let j = skeleton.joint(name)
            guard j.isTracked else { return nil }
            let m = hand.originFromAnchorTransform * j.anchorFromJointTransform
            return SIMD3(m.columns.3.x, m.columns.3.y, m.columns.3.z)
        }

        var origin: SIMD3<Float>
        var along: SIMD3<Float>
        let topLittle = joint(top, .littleFingerKnuckle), bottomIndex = joint(bottom, .indexFingerKnuckle)
        let topMiddle = joint(top, .middleFingerKnuckle), bottomMiddle = joint(bottom, .middleFingerKnuckle)
        if let topLittle, let bottomIndex, let topMiddle, let bottomMiddle, simd_distance(topMiddle, bottomMiddle) < 0.2 {
            // both hands on the club: the shaft runs from the top hand's little finger to the bottom hand's index
            along = bottomIndex - topLittle
            origin = (topMiddle + bottomMiddle) / 2
        } else if let index = joint(bottom, .indexFingerKnuckle), let little = joint(bottom, .littleFingerKnuckle), let middle = bottomMiddle {
            along = index - little          // one hand: the shaft runs across the palm
            origin = middle
        } else if let index = joint(top, .indexFingerKnuckle), let little = joint(top, .littleFingerKnuckle), let middle = topMiddle {
            along = index - little
            origin = middle
        } else {
            smoothed = nil
            return nil
        }
        guard simd_length(along) > 0.02 else { return nil }
        along = simd_normalize(along)
        // knuckles are a short ruler for a long club: steady the direction a little
        let steady = smoothed.map { simd_normalize($0 * 0.55 + along * 0.45) } ?? along
        smoothed = steady
        let wrist = joint(bottom ?? top, .wrist) ?? origin
        var up = origin - wrist
        up -= steady * simd_dot(up, steady)
        up = simd_length(up) > 0.01 ? simd_normalize(up) : SIMD3(0, 1, 0)
        return Grip(origin: origin, direction: steady, up: up, velocity: nil, spin: nil, armed: true, fromController: false)
    }
}

private extension Accessory.Source {
    func isDevice(_ controller: GCController) -> Bool {
        if case .device(let d) = self { return (d as AnyObject) === controller }
        return false
    }
}
