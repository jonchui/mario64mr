/// A gamepad's buttons that can be set in the game's options (Controls), in the order of native/fullgame's
/// UnityPadButton
enum PadButton: Int, CaseIterable {
    case cross, circle, square, triangle, l1, r1, l2, r2, l3, r3
}

/// What a button does, in the order of native/fullgame's UnityPadAction
enum PadAction: UInt32 {
    case off, jump, punch, crouch, l, r, start, dioramaZoom, dioramaCentre
}

/// What each of a gamepad's buttons does. Options, Share and the touchpad are always Start, and the menus always have
/// the standard layout, so no layout can keep you from changing it back.
struct PadLayout: Equatable, Sendable {
    private var actions: [PadAction]

    /// (UNITY_PAD_DEFAULTS)
    static let standard = PadLayout(actions: [.jump, .punch, .punch, .start, .l, .dioramaZoom, .crouch, .r, .off, .dioramaCentre])

    private init(actions: [PadAction]) { self.actions = actions }

    /// From the options' values for the buttons: one that's missing or unknown has its standard action
    init(values: [UInt32]) {
        self = .standard
        for (button, value) in values.prefix(actions.count).enumerated() {
            if let action = PadAction(rawValue: value) { actions[button] = action }
        }
    }

    func action(_ button: PadButton) -> PadAction { actions[button.rawValue] }

    /// Is a button that does `action` pressed?
    func does(_ action: PadAction, pressed: Set<PadButton>) -> Bool { pressed.contains { self.action($0) == action } }

    /// The N64 buttons (PR/os_cont.h) that `pressed` are. In a diorama the zoom works the diorama; elsewhere there's
    /// nothing to zoom, and it's R, the game's camera
    func n64Buttons(pressed: Set<PadButton>, inDiorama: Bool) -> UInt16 {
        pressed.reduce(0) { $0 | Self.n64Button(action($1), inDiorama: inDiorama) }
    }

    private static func n64Button(_ action: PadAction, inDiorama: Bool) -> UInt16 {
        switch action {
        case .jump: return 0x8000
        case .punch: return 0x4000
        case .crouch: return 0x2000
        case .start: return 0x1000
        case .l: return 0x0020
        case .r: return 0x0010
        case .dioramaZoom: return inDiorama ? 0 : 0x0010
        case .off, .dioramaCentre: return 0
        }
    }
}
