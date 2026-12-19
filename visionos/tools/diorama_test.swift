// Tests of the diorama's hands (Renderer/Diorama.swift) on a Mac, no headset: a pinch at Mario carries him and leaves
// the level alone, any other moves the level.
//   swiftc -o /tmp/diorama_test -parse-as-library visionos/tools/diorama_test.swift visionos/Mario64MR/Renderer/Diorama.swift && /tmp/diorama_test
import Foundation
import simd

// What Diorama needs of Hands.swift and SpatialControllers.swift (which need visionOS)
struct HandState {
    var tracked = false, pinching = false, grabsMario = true, palmUp = false
    var pinch = SIMD3<Float>.zero
    var steady: SIMD3<Float> { pinch }
}
struct ControllerControl { var stick = SIMD2<Float>.zero }
struct GazePinch {
    let id: Int
    var began: Bool
    let origin: SIMD3<Float>, direction: SIMD3<Float>
    let hand: Int?
    var position: SIMD3<Float>?
    func hand(in hands: [HandState]) -> Int? { hand }
}

@main
struct DioramaTest {
    static var failures = 0
    static func check(_ passed: Bool, _ what: String) {
        print(passed ? "  ok   \(what)" : "  FAIL \(what)")
        if !passed { failures += 1 }
    }

    static let eye = SIMD3<Float>(0, 1.5, 0), base = SIMD3<Float>(0, 0.8, -0.6)
    static let frame: Float = 1 / 90

    /// A diorama, risen, Mario at `mario` in the level
    static func risen(mario: SIMD3<Float>) -> Diorama {
        let diorama = Diorama(center: base, eye: eye, camera: matrix_identity_float4x4, mario: mario, levelCenter: .zero)
        for _ in 0..<120 { step(diorama, mario: mario) }
        return diorama
    }
    static func step(_ diorama: Diorama, right: HandState = HandState(), gazes: [GazePinch] = [], mario: SIMD3<Float>,
                     creatures: [SIMD4<Float>] = [], zoom: Bool = false) {
        diorama.update(hands: [HandState(), right], gazes: gazes, cameraStick: .zero, recenter: false, cycleZoom: zoom,
                       mario: mario, creatures: creatures, dt: frame)
    }
    static func inRoom(_ diorama: Diorama, _ p: SIMD3<Float>) -> SIMD3<Float> {
        let q = diorama.roomFromWorld() * SIMD4(p, 1)
        return SIMD3(q.x, q.y, q.z)
    }
    static func pinch(at p: SIMD3<Float>) -> HandState { HandState(tracked: true, pinching: true, pinch: p) }
    static func look(_ id: Int, at p: SIMD3<Float>, began: Bool) -> GazePinch {
        GazePinch(id: id, began: began, origin: eye, direction: simd_normalize(base - eye), hand: 1, position: p)
    }
    static func unmoved(_ a: simd_float4x4, _ b: simd_float4x4) -> Bool { simd_almost_equal_elements(a, b, 1e-5) }

    static func main() {
        let start = SIMD3<Float>(500, 300, -200)

        print("Carrying Mario:")
        var diorama = risen(mario: start)
        let at = inRoom(diorama, start), before = diorama.roomFromWorld()
        var mario = start, highest = start.y
        for i in 0..<180 {
            // The hand rises 10 cm; the game puts Mario at it (MarioCarrier), as the level is then
            let hand = at + SIMD3(0, min(0.1, Float(i) * 0.001), 0)
            step(diorama, right: pinch(at: hand), gazes: [look(1, at: hand, began: i == 3)], mario: mario)
            let w = diorama.roomFromWorld().inverse * SIMD4(hand, 1)
            mario = SIMD3(w.x, w.y, w.z)
            highest = max(highest, mario.y)
        }
        check(diorama.marioHand == 1, "a pinch at him carries him")
        check(diorama.holding.isEmpty && unmoved(before, diorama.roomFromWorld()), "the level stays where it is, the pinch looking at it or not")
        check(abs(highest - start.y - 3200) < 50, "he rises as far as the hand does (\(Int(highest - start.y)) units)")
        step(diorama, mario: mario)
        check(diorama.marioHand == nil, "until it lets go")

        print("The system's look and pinch first, the hand's a moment later:")
        diorama = risen(mario: start)
        step(diorama, gazes: [look(2, at: at, began: true)], mario: start)
        check(diorama.holding == [1], "it holds the level")
        step(diorama, right: pinch(at: at), gazes: [look(2, at: at, began: false)], mario: start)
        check(diorama.marioHand == 1 && diorama.holding.isEmpty, "then Mario instead")

        print("Anywhere else:")
        diorama = risen(mario: start)
        let away = base + SIMD3(0.1, 0, 0)
        step(diorama, right: pinch(at: away), mario: start)
        check(diorama.marioHand == nil && diorama.holding == [1], "a pinch on the base moves the level")
        diorama = risen(mario: start)
        let lap = SIMD3<Float>(0.15, 1, -0.2)
        step(diorama, right: pinch(at: lap), gazes: [look(3, at: lap, began: true)], mario: start)
        check(diorama.marioHand == nil && diorama.holding == [1], "so does one from afar, looking at it")
        diorama = risen(mario: start)
        var menu = pinch(at: at)
        menu.palmUp = true
        step(diorama, right: menu, mario: start)
        check(diorama.marioHand == nil, "a pinch with the palm up (Start) doesn't take him")
        diorama = risen(mario: start)
        step(diorama, right: pinch(at: lap), mario: start)
        step(diorama, right: pinch(at: at), mario: start)
        check(diorama.marioHand == nil, "nor one that began elsewhere")

        print("A creature:")
        let boss = SIMD4<Float>(-3000, 400, 2000, 300), bossAt = { inRoom(diorama, SIMD3(boss.x, boss.y, boss.z)) }
        diorama = risen(mario: start)
        step(diorama, right: pinch(at: bossAt()), gazes: [look(4, at: bossAt(), began: true)], mario: start, creatures: [boss])
        check(diorama.creatureHand == 1 && diorama.marioHand == nil && diorama.holding.isEmpty, "a pinch at it carries it, not the level")
        let still = diorama.roomFromWorld()
        for i in 0..<30 { step(diorama, right: pinch(at: bossAt() + SIMD3(0, Float(i) * 0.003, 0)), mario: start, creatures: []) }
        check(diorama.creatureHand == 1 && unmoved(still, diorama.roomFromWorld()), "until it lets go, the level staying where it is")
        step(diorama, mario: start, creatures: [boss])
        check(diorama.creatureHand == nil, "then it's let go of")
        diorama = risen(mario: start)
        step(diorama, right: pinch(at: at), mario: start, creatures: [SIMD4(start.x + 700, start.y, start.z, 50)])
        check(diorama.marioHand == 1 && diorama.creatureHand == nil, "Mario, nearer the pinch than one beside him, is the one carried")
        diorama = risen(mario: start)
        step(diorama, right: pinch(at: bossAt() + SIMD3(0.04, 0, 0)), mario: start, creatures: [boss])
        check(diorama.creatureHand == nil, "a pinch 4 cm off it isn't at it")

        print("Building:")
        diorama = risen(mario: start)
        let size = simd_length(diorama.roomFromWorld().columns.0)
        diorama.building = true
        for _ in 0..<180 { step(diorama, mario: start) }
        check(simd_length(diorama.roomFromWorld().columns.0) > size * 3.9, "it grows to the middle size")
        let built = inRoom(diorama, start), placed = diorama.roomFromWorld()
        step(diorama, right: pinch(at: built), mario: start, creatures: [SIMD4(start, 50)])
        check(diorama.marioHand == nil && diorama.creatureHand == nil, "nobody's picked up")
        step(diorama, gazes: [look(5, at: built, began: true)], mario: start)
        diorama.buildHand = 1
        for i in 0..<30 {
            let at = built + SIMD3(Float(i) * 0.003, 0, 0)
            step(diorama, right: pinch(at: at), gazes: [look(5, at: at, began: false)], mario: start)
        }
        check(diorama.holding.isEmpty && unmoved(placed, diorama.roomFromWorld()), "the building hand doesn't move it, the pinch looking at it or not")
        diorama.buildHand = nil
        step(diorama, mario: start)
        step(diorama, right: pinch(at: lap), gazes: [look(6, at: lap, began: true)], mario: start)
        check(diorama.holding == [1], "any other still does")

        print("Where you put it down from:")
        diorama = risen(mario: start)
        check(diorama.base.center == base && diorama.base.viewedFrom == eye, "kept")
        step(diorama, right: pinch(at: away), mario: start)
        step(diorama, right: pinch(at: away + SIMD3(0.1, 0.02, 0.05)), mario: start)
        check(simd_distance(diorama.base.center, base + SIMD3(0.1, 0.02, 0.05)) < 1e-5, "the base moved by a hand")
        check(simd_distance(diorama.base.viewedFrom - diorama.base.center, eye - base) < 1e-5, "it moves as far")

        print("The zoom button:")
        diorama = risen(mario: start)
        let small = simd_length(diorama.roomFromWorld().columns.0)
        diorama = risen(mario: start)
        step(diorama, mario: start, zoom: true)
        for _ in 0..<180 { step(diorama, mario: start) }
        check(simd_length(diorama.roomFromWorld().columns.0) > small * 3.9, "steps it to the middle size")

        print(failures == 0 ? "all passed" : "\(failures) failed")
        exit(failures == 0 ? 0 : 1)
    }
}
