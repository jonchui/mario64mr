// Tests of the treasure chest's hands (Renderer/TreasureChest.swift) on a Mac, no headset: open, every pinch is the
// chest's; a touch on a tile puts it near Mario, a pinch on one takes it in the hand. And beside a diorama, it and the
// character button (Renderer/CharacterButton.swift) stay put as you move.
//   swiftc -o /tmp/chest_test -parse-as-library visionos/tools/chest_test.swift visionos/Mario64MR/Renderer/TreasureChest.swift visionos/Mario64MR/Renderer/LevelBuilder.swift visionos/Mario64MR/Renderer/CharacterButton.swift && /tmp/chest_test
import Foundation
import simd

// What they need of Hands.swift, RoomPlacement.swift, Diorama.swift and the game (which need visionOS)
func sm64unity_character_count() -> Int32 { 3 }
struct HandState {
    static let jointNames = [Int](0..<26)
    var tracked = false, pinching = false, palmUp = false
    var pinch = SIMD3<Float>.zero, reach = SIMD3<Float>.zero
    var joints: [SIMD3<Float>] = []
    var steady: SIMD3<Float> { pinch }
}
struct GazePinch {
    let id: Int
    var began = true
    let origin: SIMD3<Float>, direction: SIMD3<Float>
    var hand: Int?
    func hand(in hands: [HandState]) -> Int? { hand }
    func hit(_ spaceFromRoom: simd_float4x4) -> SIMD3<Float>? {
        let o = spaceFromRoom * SIMD4(origin, 1), d = spaceFromRoom * SIMD4(direction, 0)
        guard abs(d.z) > 1e-5, -o.z / d.z > 0 else { return nil }
        let t = -o.z / d.z
        return SIMD3(o.x + d.x * t, o.y + d.y * t, 0)
    }
}
struct RoomPlacement {
    static let unitsPerMetre: Float = 100
    var halfSize = SIMD2<Float>(0.6, 0.45)
    var roomFromWindow = matrix_identity_float4x4
}
enum Diorama {
    static let radius: Float = 0.25
    struct Base { var center: SIMD3<Float>, viewedFrom: SIMD3<Float> }
}
extension SIMD4<Float> { var xyz: SIMD3<Float> { SIMD3(x, y, z) } }
extension simd_float4x4 {
    func transform(_ p: SIMD3<Float>) -> SIMD3<Float> {
        let v = self * SIMD4(p, 1)
        return SIMD3(v.x, v.y, v.z)
    }
}

/// A chest beside a diorama, opened by a look, and time going by at 90 frames a second
final class Scene {
    let chest = TreasureChest(), characters = CharacterButton()
    var eye = SIMD3<Float>(0, 1.5, 0.8)
    var base = Diorama.Base(center: SIMD3(0, 0.7, 0), viewedFrom: SIMD3(0, 1.5, 0.8))
    var time: TimeInterval = 100
    var picks: [ChestPick] = [], tools: [BuildPick] = [], usedGazes = Set<Int>()
    var shared: [HandState] = []

    init(tools: Bool = false) {
        chest.spawnable = .max
        chest.holdsTools = tools
        chest.building = tools
        run(hand: HandState(), seconds: 0.1)
        run(hand: HandState(), seconds: 0, gaze: look(at: chest.pose.transform(SIMD3(0, 0.05, 0)), id: 1))
        run(hand: HandState(), seconds: 2)
        picks = []
    }

    func look(at p: SIMD3<Float>, id: Int) -> GazePinch {
        GazePinch(id: id, origin: eye, direction: simd_normalize(p - eye), hand: 1)
    }

    /// The right hand as `hand` for a while (at least a frame), a look in the first
    func run(hand: HandState, seconds: TimeInterval, gaze: GazePinch? = nil) {
        for frame in 0..<max(1, Int(seconds * 90)) {
            time += 1 / 90
            let result = chest.update(window: RoomPlacement(), diorama: base, show: true,
                                      hands: [HandState(), hand], gazes: frame == 0 ? gaze.map { [$0] } ?? [] : [],
                                      eye: eye, time: time, dt: 1 / 90)
            picks += result.picks
            tools += result.tools
            usedGazes.formUnion(result.usedGazes)
            shared = chest.sharedHands([HandState(), hand])
            _ = characters.update(window: RoomPlacement(), diorama: base, show: true, hands: [], gazes: [], eye: eye,
                                  time: time, dt: 1 / 90)
        }
    }

    /// The right index finger, not pinching, along a straight line at `speed` metres a second
    func slide(from start: SIMD3<Float>, to end: SIMD3<Float>, speed: Float) {
        let frames = max(1, Int(simd_distance(start, end) / speed * 90))
        for frame in 0...frames { run(hand: hand(at: simd_mix(start, end, SIMD3(repeating: Float(frame) / Float(frames)))), seconds: 0) }
    }
    /// A point this far from a tile's middle: to its right, up, and off its face
    func point(_ kind: SpawnKind, _ offset: SIMD3<Float>) -> SIMD3<Float> {
        let turn = simd_float3x3(columns: (chest.pose.columns.0.xyz, chest.pose.columns.1.xyz, chest.pose.columns.2.xyz))
        return chest.tileCenter(.spawn(kind))! + turn * offset
    }

    func hand(at p: SIMD3<Float>, pinching: Bool = false) -> HandState {
        HandState(tracked: true, pinching: pinching, pinch: p, reach: p)
    }
}

@main
struct ChestTest {
    static var failures = 0
    static func check(_ passed: Bool, _ what: String) {
        print(passed ? "  ok   \(what)" : "  FAIL \(what)")
        if !passed { failures += 1 }
    }

    static func main() {
        let away = SIMD3<Float>(-0.3, 0.7, 0)

        var scene = Scene()
        check(scene.chest.isOpen, "a look and a pinch open it")
        scene.run(hand: scene.hand(at: away, pinching: true), seconds: 0.5)
        check(!scene.shared[1].pinching && scene.picks.isEmpty, "open: a pinch elsewhere moves nothing")
        scene.run(hand: HandState(), seconds: 0, gaze: scene.look(at: SIMD3(0, 0.7, 0), id: 2))
        check(scene.usedGazes.contains(2) && scene.picks.isEmpty, "open: nor does a look elsewhere")
        scene.chest.close()
        scene.run(hand: scene.hand(at: away), seconds: 1)
        scene.run(hand: scene.hand(at: away, pinching: true), seconds: 0.1)
        check(scene.shared[1].pinching, "closed: pinches are everyone's again")

        scene = Scene()
        var tile = scene.chest.tileCenter(.spawn(.goomba))!
        scene.run(hand: scene.hand(at: tile), seconds: 0.15)
        scene.run(hand: scene.hand(at: tile, pinching: true), seconds: 1, gaze: scene.look(at: tile, id: 3))
        check(scene.picks.count == 1 && scene.picks.first?.hand == 1 && scene.picks.first?.kind == .goomba,
              "a pinch on a tile takes one in the hand, once")
        check(scene.shared[1].pinching, "...and the game has that pinch, to carry it")
        scene.run(hand: scene.hand(at: away, pinching: true), seconds: 0.5)
        scene.run(hand: scene.hand(at: away), seconds: 0.5)
        check(scene.picks.count == 1, "...put down elsewhere, no more")

        scene = Scene()
        tile = scene.chest.tileCenter(.spawn(.coinBox))!
        scene.run(hand: scene.hand(at: tile), seconds: 2)
        scene.run(hand: scene.hand(at: away), seconds: 0.5)
        check(scene.picks.count == 1 && scene.picks.first?.hand == nil && scene.picks.first?.kind == .coinBox,
              "a finger resting on a tile puts one near Mario, once")

        scene = Scene()
        tile = scene.chest.tileCenter(.spawn(.coinBox))!
        scene.run(hand: scene.hand(at: tile), seconds: 0.15)
        scene.run(hand: scene.hand(at: scene.point(.coinBox, SIMD3(0, 0, 0.05))), seconds: 0.5)
        check(scene.picks.count == 1 && scene.picks.first?.hand == nil, "a tap on a tile does too")

        scene = Scene()
        scene.slide(from: scene.point(.coinBox, SIMD3(0, 0, 0.06)), to: scene.point(.coinBox, SIMD3(0, 0, -0.04)), speed: 0.4)
        scene.slide(from: scene.point(.coinBox, SIMD3(0, 0, -0.04)), to: scene.point(.coinBox, SIMD3(0, 0, 0.06)), speed: 0.4)
        check(scene.picks.count == 1, "so does a poke right through it, once (\(scene.picks.count))")

        for speed: Float in [0.1, 0.2, 0.3, 0.5, 0.8] {
            scene = Scene()
            scene.slide(from: scene.point(.goomba, SIMD3(-0.06, 0, 0)), to: scene.point(.mario, SIMD3(0.06, 0, 0)), speed: speed)
            scene.run(hand: scene.hand(at: away), seconds: 0.5)
            check(scene.picks.isEmpty, "a finger slid along a row at \(speed) m/s takes nothing (\(scene.picks.count))")
            scene = Scene()
            scene.slide(from: scene.point(.wingCapBox, SIMD3(0, 0.06, 0)), to: scene.point(.goomba, SIMD3(0, -0.04, 0)), speed: speed)
            scene.run(hand: scene.hand(at: scene.point(.goomba, SIMD3(-0.2, 0, 0))), seconds: 0.5)
            check(scene.picks.isEmpty, "nor down a column (\(scene.picks.count))")
        }

        scene = Scene()
        tile = scene.chest.tileCenter(.spawn(.coinBox))!
        scene.run(hand: scene.hand(at: tile), seconds: 0.15)
        scene.run(hand: HandState(), seconds: 0.5)
        check(scene.picks.isEmpty, "a hand lost from sight on a tile hasn't tapped it")
        scene.run(hand: scene.hand(at: tile), seconds: 1)
        scene.run(hand: HandState(), seconds: 0.1)
        scene.run(hand: scene.hand(at: tile), seconds: 1)
        check(scene.picks.count == 1, "nor, lost and back while it rests there, touched it twice (\(scene.picks.count))")

        scene = Scene()
        scene.chest.close()
        scene.run(hand: scene.hand(at: away), seconds: 1)
        scene.run(hand: scene.hand(at: away, pinching: true), seconds: 0.2, gaze: scene.look(at: SIMD3(0, 0.7, 0), id: 8))
        check(scene.shared[1].pinching && !scene.usedGazes.contains(8), "closed: something's held")
        var opening = scene.look(at: scene.chest.pose.transform(SIMD3(0, 0.05, 0)), id: 9)
        opening.hand = 0
        scene.run(hand: scene.hand(at: away, pinching: true), seconds: 0.2, gaze: opening)
        var held = scene.look(at: SIMD3(0, 0.7, 0), id: 8)
        held.began = false
        scene.run(hand: scene.hand(at: away, pinching: true), seconds: 0, gaze: held)
        check(scene.chest.isOpen && !scene.shared[1].pinching, "opened with the other hand: it's let go of")
        check(scene.usedGazes.contains(8), "...held by a look too")

        scene = Scene()
        tile = scene.chest.tileCenter(.spawn(.goomba))!
        scene.run(hand: scene.hand(at: tile, pinching: true), seconds: 0.2)
        scene.chest.close()
        scene.run(hand: scene.hand(at: away, pinching: true), seconds: 1)
        opening = scene.look(at: scene.chest.pose.transform(SIMD3(0, 0.05, 0)), id: 10)
        opening.hand = 0
        scene.run(hand: scene.hand(at: away, pinching: true), seconds: 0.2, gaze: opening)
        check(scene.chest.isOpen && scene.shared[1].pinching, "but not what came out of it")

        scene = Scene()
        let chestBefore = scene.chest.pose, buttonBefore = scene.characters.pose
        for eye in [SIMD3<Float>(0.3, 1.4, 0.7), SIMD3(0.9, 1.6, -0.1), SIMD3(-0.4, 1.2, -0.9)] {
            scene.eye = eye
            scene.run(hand: HandState(), seconds: 0.7)
            check(simd_almost_equal_elements(scene.chest.pose, chestBefore, 1e-5), "beside a diorama, it stays put as you move")
            check(simd_almost_equal_elements(scene.characters.pose, buttonBefore, 0.011), "...so does the character button, but for its bob")
        }
        let moved = SIMD3<Float>(0.2, 0.05, -0.1)
        scene.base.center += moved
        scene.base.viewedFrom += moved
        scene.run(hand: HandState(), seconds: 0.1)
        check(simd_distance(scene.chest.pose.columns.3.xyz, chestBefore.columns.3.xyz + moved) < 1e-5, "...and moves with the base")

        scene = Scene(tools: true)
        check(scene.chest.tileCenter(.spawn(.goomba)) == nil, "building: it holds tools, and nothing else")
        tile = scene.chest.tileCenter(.build(.plank))!
        scene.run(hand: scene.hand(at: tile, pinching: true), seconds: 0.5, gaze: scene.look(at: tile, id: 4))
        check(scene.tools.count == 1 && scene.tools.first?.tool == .plank && scene.tools.first?.hand == 1 && scene.picks.isEmpty,
              "building: a pinch on a tile takes one in the hand, once")
        check(scene.chest.claimed[1] && scene.usedGazes.contains(4), "building: ...and that pinch moves nothing")
        scene.run(hand: scene.hand(at: away), seconds: 0.1)
        scene.run(hand: scene.hand(at: away, pinching: true), seconds: 0.5, gaze: scene.look(at: SIMD3(0, 0.7, 0), id: 5))
        check(scene.shared[1].pinching && !scene.usedGazes.contains(5), "building: a pinch elsewhere is the level's")
        scene.run(hand: HandState(), seconds: 0, gaze: scene.look(at: scene.chest.tileCenter(.build(.eraser))!, id: 6))
        check(scene.tools.last?.tool == .eraser && scene.tools.last?.hand == nil && scene.usedGazes.contains(6),
              "building: a look at a tile and a pinch picks its tool")
        scene.chest.building = false
        scene.run(hand: HandState(), seconds: 0, gaze: scene.look(at: scene.chest.tileCenter(.build(.eraser))!, id: 7))
        check(scene.tools.count == 2, "not until the level can be built on")

        print(failures == 0 ? "All passed" : "\(failures) failed")
        exit(failures == 0 ? 0 : 1)
    }
}
