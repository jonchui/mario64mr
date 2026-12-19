// Tests of building the side course by hand (Renderer/LevelBuilder.swift) on a Mac, no headset: which pinches are the
// level's, and what they tell the game.
//   swiftc -o /tmp/builder_test -parse-as-library visionos/tools/builder_test.swift visionos/Mario64MR/Renderer/LevelBuilder.swift && /tmp/builder_test
import Foundation
import simd

// What LevelBuilder needs of Hands.swift (which needs visionOS)
struct HandState {
    var tracked = false, pinching = false, palmUp = false
    var pinch = SIMD3<Float>.zero
    var steady: SIMD3<Float> { pinch }
}

typealias Cell = BuildLevel.Cell

/// A level 20 cells long, its ground the lowest row and a coin at (4, 2), in a diorama a cell to 2 cm
final class Scene {
    let builder = LevelBuilder()
    var level: BuildLevel? = Scene.makeLevel()
    let metresPerUnit: Float = 0.02 / 150
    var actions: [BuildAction] = []

    static func makeLevel() -> BuildLevel {
        var cells = [UInt8](repeating: BuildLevel.empty, count: 100 * 24)
        for column in 0..<20 { cells[column] = UInt8(ascii: "#") }
        cells[2 * 100 + 4] = UInt8(ascii: "o")
        return BuildLevel(cells: cells, stride: 100, left: -1500, columns: 20, rows: 24)
    }
    var roomFromWorld: simd_float4x4 {
        let s = metresPerUnit
        return simd_float4x4(SIMD4(s, 0, 0, 0), SIMD4(0, s, 0, 0), SIMD4(0, 0, s, 0), SIMD4(0.1, 1, -0.6, 1))
    }
    /// Where a cell is in the room, `off` metres from its middle
    func at(_ column: Int, _ row: Int, off: SIMD3<Float> = .zero) -> SIMD3<Float> {
        let p = roomFromWorld * SIMD4(Self.makeLevel().middle(Cell(column: column, row: row)), 1)
        return SIMD3(p.x, p.y, p.z) + off
    }
    /// A frame with the right hand there, pinching or not; what it told the game
    @discardableResult
    func frame(_ p: SIMD3<Float>, pinching: Bool = true, picks: [BuildPick] = [], busy: Set<Int> = [], palmUp: Bool = false) -> [BuildAction] {
        let hand = HandState(tracked: true, pinching: pinching, palmUp: palmUp, pinch: p)
        let now = builder.update(level: level, roomFromWorld: roomFromWorld, hands: [HandState(), hand], picks: picks, busy: busy)
        actions += now
        return now
    }
    func open(_ p: SIMD3<Float>) { frame(p, pinching: false) }
    func touch(_ tool: BuildTool) { frame(.zero, pinching: false, picks: [BuildPick(tool: tool, hand: nil, at: .zero)]) }
}

@main
struct BuilderTest {
    static var failures = 0
    static func check(_ passed: Bool, _ what: String) {
        print(passed ? "  ok   \(what)" : "  FAIL \(what)")
        if !passed { failures += 1 }
    }
    static let earth = UInt8(ascii: "#"), coin = UInt8(ascii: "o"), eraser = UInt8(ascii: ".")

    static func testMoving() {
        print("Moving what's there:")
        var scene = Scene()
        scene.open(scene.at(4, 2))
        check(scene.frame(scene.at(4, 2)) == [.press(brush: nil, Cell(column: 4, row: 2))] && scene.builder.hand == 1, "a pinch at a piece picks it up")
        check(scene.frame(scene.at(5, 2)) == [.drag(Cell(column: 5, row: 2))], "it goes with the hand")
        check(scene.frame(scene.at(5, 2, off: SIMD3(0.0115, 0, 0))).isEmpty, "not to the next cell for a tremble")
        check(scene.builder.carried == nil, "in the level, it's seen there")
        let out = scene.at(5, 2, off: SIMD3(0, 0, 0.2))
        check(scene.frame(out) == [.drag(nil)] && scene.builder.carried?.piece == coin, "out of the level, it's in the hand")
        scene.frame(scene.at(6, 3))
        check(scene.frame(scene.at(6, 3), pinching: false) == [.release] && scene.builder.hand == nil, "let go of, it's put down")

        scene = Scene()
        scene.open(.zero)
        check(scene.frame(scene.at(4, 2, off: SIMD3(0, 0.018, 0))) == [.press(brush: nil, Cell(column: 4, row: 2))], "a pinch just beside it will do")
        check(scene.frame(scene.at(5, 2, off: SIMD3(0, 0.018, 0))) == [.drag(Cell(column: 5, row: 2))], "and moves it as the hand moves")
        scene = Scene()
        scene.open(.zero)
        check(scene.frame(scene.at(10, 8)).isEmpty && scene.builder.hand == nil, "one where there's nothing is the diorama's")
        scene.frame(scene.at(4, 2))
        check(scene.builder.hand == nil, "and it stays so, over a piece")
        scene = Scene()
        scene.open(.zero)
        scene.frame(scene.at(4, 2, off: SIMD3(0, 0, 0.06)))
        check(scene.builder.hand == nil, "nor is one 6 cm in front of it the level's")
        scene = Scene()
        scene.open(.zero)
        scene.frame(scene.at(4, 2), palmUp: true)
        check(scene.builder.hand == nil, "nor one with the palm up (Start)")
        scene = Scene()
        scene.open(.zero)
        scene.frame(scene.at(4, 2), busy: [1])
        check(scene.builder.hand == nil, "nor a busy hand's")
    }

    static func testBrush() {
        print("A brush:")
        var scene = Scene()
        scene.touch(.earth)
        check(scene.builder.brush == .earth, "a touched tile is the brush")
        check(scene.frame(scene.at(10, 8)) == [.press(brush: earth, Cell(column: 10, row: 8))], "a pinch where there's nothing lays it")
        check(scene.frame(scene.at(13, 8)) == [.drag(Cell(column: 13, row: 8))] && scene.builder.carried == nil, "and on along the row")
        scene.open(.zero)
        check(scene.frame(scene.at(4, 2)) == [.press(brush: earth, Cell(column: 4, row: 2))], "at a piece, it still moves that")
        scene.open(.zero)
        scene.touch(.eraser)
        check(scene.builder.brush == .eraser, "another tile is another brush")
        check(scene.frame(scene.at(4, 2)) == [.press(brush: eraser, Cell(column: 4, row: 2))], "the eraser rubs out")
        scene.frame(scene.at(4, 2, off: SIMD3(0, 0, 0.2)))
        check(scene.builder.carried == nil, "and carries nothing")
        scene.open(.zero)
        scene.touch(.eraser)
        check(scene.builder.brush == nil, "touched again, no brush")
        scene = Scene()
        scene.touch(.undo)
        check(scene.actions == [.undo] && scene.builder.brush == nil, "undo undoes, and is no brush")
    }

    static func testTaking() {
        print("Taking a new piece:")
        let tile = SIMD3<Float>(0.6, 0.9, -0.3)
        var scene = Scene()
        scene.open(tile)
        check(scene.frame(tile, picks: [BuildPick(tool: .coin, hand: 1, at: tile)], busy: [1]) == [.take(coin)], "a pinch at its tile takes one")
        scene.frame(tile + SIMD3(0, 0.1, 0), busy: [1])
        check(scene.builder.carried?.piece == coin, "seen in the hand")
        check(scene.frame(scene.at(8, 5), busy: [1]) == [.drag(Cell(column: 8, row: 5))] && scene.builder.carried == nil, "then in the level")
        check(scene.frame(scene.at(8, 5), pinching: false) == [.release] && scene.builder.brush == nil, "let go of there, it's put down")
        scene = Scene()
        scene.open(tile)
        scene.frame(tile, picks: [BuildPick(tool: .coin, hand: 1, at: tile)], busy: [1])
        scene.frame(tile, pinching: false)
        check(scene.actions == [.take(coin), .release] && scene.builder.brush == .coin, "let go of at the tile, it's the brush")
        scene.level = nil
        scene.frame(tile, pinching: false)
        check(scene.builder.brush == nil, "done building, there's no brush")
    }

    static func main() {
        testMoving()
        testBrush()
        testTaking()
        print(failures == 0 ? "all passed" : "\(failures) failed")
        exit(failures == 0 ? 0 : 1)
    }
}
