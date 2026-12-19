import Foundation

/// The side course being built on, on the game thread before each tick (native/fullgame/unity_build.inc.h): begun and
/// ended as the room says, and given what your hands did (LevelBuilder)
struct LevelBuild {
    private var toldUnsaved = false

    /// Returns whether the level's being built on now (it begins once Mario can be held still)
    mutating func update(wanted: Bool, actions: [BuildAction]) -> Bool {
        // (the last strokes first: they're part of what's played)
        for action in actions { Self.perform(action) }
        let building = sm64unity_build(wanted ? 1 : 0) != 0
        let unsaved = sm64unity_build_unsaved() != 0
        if unsaved, !toldUnsaved { print("Mario 64 MR: the level built couldn't be saved") }
        toldUnsaved = unsaved
        return building
    }

    /// Its cells now
    static func level() -> BuildLevel? {
        var left: Float = 0, columns: Int32 = 0, rows: Int32 = 0, stride: Int32 = 0
        guard let cells = sm64unity_build_cells(&left, &columns, &rows, &stride), rows > 0, stride > 0 else { return nil }
        let bytes = UnsafeRawBufferPointer(start: cells, count: Int(rows * stride))
        return BuildLevel(cells: Array(bytes), stride: Int(stride), left: left, columns: Int(columns), rows: Int(rows))
    }

    private static func perform(_ action: BuildAction) {
        switch action {
        case .press(let brush, let cell): _ = sm64unity_build_press(Int32(brush ?? 0), Int32(cell.column), Int32(cell.row))
        case .take(let piece): sm64unity_build_take(Int32(piece))
        case .drag(let cell): sm64unity_build_drag(cell == nil ? 0 : 1, Int32(cell?.column ?? 0), Int32(cell?.row ?? 0))
        case .release: sm64unity_build_release()
        case .undo: _ = sm64unity_build_undo()
        }
    }
}
