import Foundation
import simd

/// What the treasure chest holds while the side course is built on (docs/build-mode.md)
enum BuildTool: Int32, CaseIterable, Sendable {
    case earth, plank, coin, goomba
    case eraser, undo

    /// What it puts in a cell, as a level's file has it (native/fullgame/course_level.h)
    var cell: UInt8? {
        switch self {
        case .earth: return UInt8(ascii: "#")
        case .plank: return UInt8(ascii: "=")
        case .coin: return UInt8(ascii: "o")
        case .goomba: return UInt8(ascii: "g")
        case .eraser: return UInt8(ascii: ".")
        case .undo: return nil
        }
    }
    /// Is it something that can be held, to put down?
    var isPiece: Bool { self != .eraser && self != .undo }
}

/// A tool taken from the chest: by a pinch on its tile (that hand's), or a touch, or a look and a pinch
struct BuildPick: Sendable {
    var tool: BuildTool
    var hand: Int?
    var at: SIMD3<Float>
}

/// The side course's cells, as the game has them while they're built on (sm64unity_build_cells)
struct BuildLevel: Sendable {
    struct Cell: Equatable, Sendable { var column, row: Int }
    static let cellSize: Float = 150, halfDepth: Float = 150
    static let empty = UInt8(ascii: ".")

    var cells: [UInt8]  // (the lowest row first)
    var stride: Int     // (how many to a row of `cells`)
    var left: Float     // (the first column's left side, game units)
    var columns: Int, rows: Int

    func piece(_ cell: Cell) -> UInt8 { cells[cell.row * stride + cell.column] }
    func contains(_ cell: Cell) -> Bool { cell.column >= 0 && cell.column < columns && cell.row >= 0 && cell.row < rows }

    /// A point of the game's world in columns and rows
    func inCells(_ p: SIMD3<Float>) -> SIMD2<Float> { SIMD2(p.x - left, p.y) / Self.cellSize }
    func cell(at p: SIMD3<Float>) -> Cell? { cell(at: inCells(p)) }
    func cell(at: SIMD2<Float>) -> Cell? {
        let cell = Cell(column: Int(at.x.rounded(.down)), row: Int(at.y.rounded(.down)))
        return contains(cell) ? cell : nil
    }
    func middle(_ cell: Cell) -> SIMD3<Float> {
        SIMD3(left + (Float(cell.column) + 0.5) * Self.cellSize, (Float(cell.row) + 0.5) * Self.cellSize, 0)
    }
}

/// What the builder tells the game (sm64unity_build_press, _take, _drag, _release, _undo), in order
enum BuildAction: Equatable, Sendable {
    case press(brush: UInt8?, BuildLevel.Cell)
    case take(UInt8)
    case drag(BuildLevel.Cell?)  // (nil: outside the level)
    case release
    case undo
}

/// Your hands building the side course in a diorama, on the room's render thread: which pinches are for its cells, and
/// the strokes they make. A pinch at a piece moves it; with a brush (a tool's tile touched), one where there's nothing
/// lays that. Any other pinch is the diorama's.
final class LevelBuilder {
    /// The hand making a stroke (0 left, 1 right): neither the diorama's nor the game's until it lets go
    private(set) var hand: Int?
    /// The tool the next pinch in an empty cell uses
    private(set) var brush: BuildTool?
    /// What's in that hand with no place in the level now, to be seen there
    private(set) var carried: (piece: UInt8, at: SIMD3<Float>)?

    /// The piece it carries; nil while it lays a row
    private var piece: UInt8?
    private var cell: BuildLevel.Cell?
    /// From the pinch to the piece it picked up beside it, in cells: it moves as the hand does, and doesn't jump to it
    private var offset = SIMD2<Float>.zero
    /// Taken from this tile, and not yet away from it: let go of there, it was only touched
    private var untouched: (tool: BuildTool, at: SIMD3<Float>)?
    private var wasPinching = [false, false]

    /// How near a piece, and how far in front of the level or behind it, a pinch can begin, metres
    private static let pinchReach: Float = 0.012
    /// How far in front of it or behind a stroke can stray, metres
    private static let strayReach: Float = 0.08
    /// How far into the next cell a stroke has to go to be in it, in cells (a hand on the line between them trembles)
    private static let cellMargin: Float = 0.15
    /// Let go of this near where it was taken, it wasn't carried off, metres
    private static let tapReach: Float = 0.03

    /// Each frame, with the level (nil: not being built on), where the diorama has it, what was taken from the chest, and
    /// the hands already busy
    func update(level: BuildLevel?, roomFromWorld: simd_float4x4, hands: [HandState], picks: [BuildPick],
                busy: Set<Int>) -> [BuildAction] {
        defer { wasPinching = (0..<2).map { hands.indices.contains($0) && hands[$0].tracked && hands[$0].pinching } }
        guard let level else {
            stop()
            brush = nil
            return []
        }
        let worldFromRoom = roomFromWorld.inverse
        let metresPerUnit = simd_length(SIMD3(roomFromWorld.columns.0.x, roomFromWorld.columns.0.y, roomFromWorld.columns.0.z))
        func world(_ i: Int) -> SIMD3<Float> {
            let p = worldFromRoom * SIMD4(hands[i].steady, 1)
            return SIMD3(p.x, p.y, p.z)
        }
        var actions: [BuildAction] = []

        if let i = hand, !(hands.indices.contains(i) && hands[i].tracked && hands[i].pinching) {
            if let untouched { choose(untouched.tool) }
            stop()
            actions.append(.release)
        }
        for pick in picks { actions += use(pick) }
        if hand == nil {
            for i in hands.indices where i < 2 && !busy.contains(i) && hands[i].tracked && hands[i].pinching
                && !wasPinching[i] && !hands[i].palmUp {
                guard let press = press(at: world(i), in: level, reach: Self.pinchReach / metresPerUnit) else { continue }
                hand = i
                actions.append(press)
                break
            }
        }
        if let i = hand { actions += drag(to: world(i), hand: hands[i].steady, in: level, metresPerUnit: metresPerUnit) }
        return actions
    }

    private func stop() {
        hand = nil
        piece = nil
        cell = nil
        offset = .zero
        carried = nil
        untouched = nil
    }

    private func choose(_ tool: BuildTool) { brush = brush == tool ? nil : tool }

    private func use(_ pick: BuildPick) -> [BuildAction] {
        if pick.tool == .undo { return hand == nil ? [.undo] : [] }
        guard let i = pick.hand, pick.tool.isPiece, let cell = pick.tool.cell else {
            choose(pick.tool)
            return []
        }
        guard hand == nil else { return [] }
        hand = i
        piece = cell
        untouched = (pick.tool, pick.at)
        return [.take(cell)]
    }

    /// What a pinch that begins there does; nil if it isn't the level's. With nothing in its own cell, a piece just
    /// beside it will do
    private func press(at p: SIMD3<Float>, in level: BuildLevel, reach: Float) -> BuildAction? {
        guard abs(p.z) <= BuildLevel.halfDepth + reach else { return nil }
        let here = level.cell(at: p)
        if let target = here.flatMap({ level.piece($0) == BuildLevel.empty ? nil : $0 })
            ?? (brush == nil ? nearestPiece(to: p, in: level, reach: reach) : nil) {
            piece = brush == .eraser ? nil : level.piece(target)
            cell = target
            let at = level.inCells(p), low = SIMD2(Float(target.column), Float(target.row))
            offset = simd_clamp(at, low + 0.1, low + 0.9) - at
            return .press(brush: brush?.cell, target)
        }
        guard let brush, let here else { return nil }
        cell = here
        return .press(brush: brush.cell, here)
    }

    private func nearestPiece(to p: SIMD3<Float>, in level: BuildLevel, reach: Float) -> BuildLevel.Cell? {
        let at = level.inCells(p), reach = reach / BuildLevel.cellSize
        let column = Int(at.x.rounded(.down)), row = Int(at.y.rounded(.down)), most = Int(reach.rounded(.up))
        var nearest: (cell: BuildLevel.Cell, distance: Float)?
        for r in (row - most)...(row + most) {
            for c in (column - most)...(column + most) {
                let cell = BuildLevel.Cell(column: c, row: r)
                guard level.contains(cell), level.piece(cell) != BuildLevel.empty else { continue }
                let off = simd_max(simd_abs(at - SIMD2(Float(c) + 0.5, Float(r) + 0.5)) - 0.5, .zero)
                let distance = simd_length(off)
                if distance <= reach, distance < nearest?.distance ?? .infinity { nearest = (cell, distance) }
            }
        }
        return nearest?.cell
    }

    private func drag(to p: SIMD3<Float>, hand at: SIMD3<Float>, in level: BuildLevel, metresPerUnit: Float) -> [BuildAction] {
        if let from = untouched?.at, simd_distance(from, at) > Self.tapReach { untouched = nil }
        let near = untouched == nil && abs(p.z) <= BuildLevel.halfDepth + Self.strayReach / metresPerUnit
        let now = near ? steadyCell(at: p, in: level) : nil
        carried = now == nil ? piece.map { ($0, at) } : nil
        guard now != cell else { return [] }
        cell = now
        return [.drag(now)]
    }

    /// The cell there, or the last one until it's well out of that
    private func steadyCell(at p: SIMD3<Float>, in level: BuildLevel) -> BuildLevel.Cell? {
        if let cell {
            let off = simd_abs(level.inCells(p) + offset - SIMD2(Float(cell.column) + 0.5, Float(cell.row) + 0.5))
            if simd_reduce_max(off) <= 0.5 + Self.cellMargin { return cell }
        }
        return level.cell(at: level.inCells(p) + offset)
    }
}
