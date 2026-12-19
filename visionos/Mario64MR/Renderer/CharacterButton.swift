import Foundation
import simd

/// A character figure floating just past the window's upper right corner (or, the level a diorama, on the table beside
/// its base, to your left): who Mario's played as, the game's own model of them, slowly turning, drawn by the game in
/// the room where this puts it (native/fullgame/unity_character.inc.h, sm64unity_figures). A fingertip touching it,
/// or a look at it and a pinch, opens it (and closes it again); open, everyone you can play as stands above it in
/// rows, as the treasure chest's tiles do. A pinch on one, or a look at one and a pinch, plays as them.
final class CharacterButton {
    /// How tall its figure is (metres), and the picker's: each as tall, whatever their real size
    static let buttonHeight: Float = 0.06, figureHeight: Float = 0.05
    /// The picker's cells (metres apart: wide enough apart for a look to tell them apart), and how many in a row
    static let cell: Float = 0.1, columns = 7
    /// (how far a fingertip or a pinch may be from a figure to touch it)
    static let reach: Float = 0.035

    private(set) var isOpen = false
    /// How far open it is now, 0 to 1 (eased)
    private(set) var openness: Float = 0
    /// Where it is in the room (its figure's feet, facing you)
    private(set) var pose = matrix_identity_float4x4
    private(set) var visible = false
    /// Who's played as now, and how many there are (from the game)
    var current = 0
    let count = Int(sm64unity_character_count())
    /// The figure a hand's pinch or a look is on, lit up
    private(set) var hovered: Int?
    /// Which way the picker's rows run from it: back over the window's top (left), or over a diorama's base (right)
    private var away: Float = -1

    private var touching = [false, false]
    private var wasPinching = [false, false]
    /// Hands whose pinch began on a figure: theirs until let go (the window's frame doesn't take them)
    private(set) var claimed = [false, false]
    private var lastToggle: TimeInterval = -10
    private var spin: Float = 0

    /// Each frame, before the cartridge sees the hands: where it floats, and what touches or picks from it. Returns
    /// who was picked, and the looks it used (not for the window's frame)
    func update(window: RoomPlacement, diorama: Diorama.Base? = nil, show: Bool, hands: [HandState], gazes: [GazePinch],
                eye: SIMD3<Float>, time: TimeInterval, dt: Float) -> (pick: Int?, usedGazes: Set<Int>) {
        visible = show
        spin = Float(time.truncatingRemainder(dividingBy: 2 * .pi / 0.6)) * 0.6
        let bob = Float(sin(time * 1.5 + 1)) * 0.005
        if let diorama {
            pose = Self.pose(diorama: diorama, bob: bob)
            away = 1
        } else {
            pose = Self.pose(window: window, eye: eye, bob: bob)
            away = -1
        }
        let goal: Float = isOpen ? 1 : 0
        openness += (goal - openness) * min(1, dt * 7)
        if abs(goal - openness) < 0.002 { openness = goal }
        hovered = nil
        guard show else {
            touching = [false, false]
            claimed = [false, false]
            wasPinching = (0..<2).map { $0 < hands.count && hands[$0].tracked && hands[$0].pinching }
            return (nil, [])
        }
        var pick: Int?, used = Set<Int>()

        // Pinched on a figure (open): played as
        for (i, hand) in hands.enumerated() where i < 2 {
            let began = hand.tracked && hand.pinching && !wasPinching[i]
            wasPinching[i] = hand.tracked && hand.pinching
            if !wasPinching[i] { claimed[i] = false }
            guard isOpen, openness > 0.6, hand.tracked else { continue }
            if let (c, distance) = nearestFigure(to: hand.pinch), distance < Self.reach {
                hovered = c
                if began { claimed[i] = true; pick = c }
            }
        }

        // A fingertip touching the button's figure: opens or closes it
        let middle = pose.transform(SIMD3(0, Self.buttonHeight / 2, 0))
        for (i, hand) in hands.enumerated() where i < 2 {
            let tips = hand.joints.count == HandState.jointNames.count ? [5, 10, 15, 20, 25].map { hand.joints[$0] }
                : (hand.tracked ? [hand.reach] : [])
            let inside = hand.tracked && tips.contains { simd_distance($0, middle) < Self.reach }
            if inside, !touching[i], time - lastToggle > 0.8 {
                isOpen.toggle()
                lastToggle = time
            }
            touching[i] = inside
        }

        // A look and a pinch: on the button, opens or closes it; on a figure, plays as them
        for gaze in gazes where gaze.began {
            if isOpen, openness > 0.6, let c = gazedFigure(gaze) {
                used.insert(gaze.id)
                pick = c
                continue
            }
            if Self.missed(gaze, pose.transform(SIMD3(0, Self.buttonHeight / 2, 0))) < Self.buttonHeight {
                used.insert(gaze.id)
                if time - lastToggle > 0.3 { isOpen.toggle(); lastToggle = time }
            }
        }
        if let pick { current = pick; isOpen = false; lastToggle = time }
        return (pick, used)
    }

    /// Closed at once (the room closing)
    func close() { isOpen = false }

    // ---------------------------------------------------------------- Where things are

    /// Past the window's upper right corner, a little in front of it, turned towards you
    static func pose(window: RoomPlacement, eye: SIMD3<Float>, bob: Float) -> simd_float4x4 {
        let h = window.halfSize
        let corner = window.roomFromWindow.transform(SIMD3(h.x + 0.06, h.y - buttonHeight * 0.6 + bob, 0.05))
        return facing(eye, at: corner)
    }

    /// A diorama's: on the table past its base's edge on your left (as you looked at its centre, putting it down),
    /// turned towards where you were
    static func pose(diorama base: Diorama.Base, bob: Float) -> simd_float4x4 {
        let turned = facing(base.viewedFrom, at: base.center)
        let right = SIMD3(turned.columns.0.x, turned.columns.0.y, turned.columns.0.z)
        let at = base.center - right * (Diorama.radius + 0.06) + SIMD3(0, 0.01 + bob, 0)
        return facing(base.viewedFrom, at: at)
    }

    /// At `p`, level, its front towards `eye`
    private static func facing(_ eye: SIMD3<Float>, at p: SIMD3<Float>) -> simd_float4x4 {
        var toEye = eye - p
        toEye.y = 0
        let forward = simd_length(toEye) > 1e-4 ? simd_normalize(toEye) : SIMD3(0, 0, 1)
        let right = simd_normalize(simd_cross(SIMD3(0, 1, 0), forward))
        return simd_float4x4(SIMD4(right, 0), SIMD4(0, 1, 0, 0), SIMD4(forward, 0), SIMD4(p, 1))
    }

    /// The button as a card (unit quad scaled to its figure), facing you
    var buttonModel: simd_float4x4 {
        let s = Self.buttonHeight * 1.1
        return pose * TreasureChest.translation(0, Self.buttonHeight / 2, 0) * simd_float4x4(diagonal: SIMD4(s, s, s, 1))
    }

    /// Each figure's feet in the picker (room), rising out of the button as it opens: rows upwards, each running
    /// back over the window's top (or over the base), where you're looking
    func figureFeet(_ c: Int) -> SIMD3<Float>? {
        guard c >= 0, c < count else { return nil }
        let row = c / Self.columns, column = c % Self.columns
        let x = away * Float(column) * Self.cell
        let y = Self.buttonHeight + 0.03 + Float(row) * Self.cell
        let rise = Self.ease(openness)
        return pose.transform(SIMD3(x * rise, y * rise, 0))
    }

    /// A figure's cell in the picker as a card (unit quad scaled to it), facing you
    func cellModel(_ c: Int, grow: Float = 1) -> simd_float4x4? {
        guard let feet = figureFeet(c) else { return nil }
        let s = Self.cell * 0.9 * Self.ease(openness) * grow
        var m = pose
        m.columns.3 = SIMD4(feet + SIMD3(0, Self.figureHeight / 2, 0), 1)
        return m * simd_float4x4(diagonal: SIMD4(s, s, s, 1))
    }

    private func nearestFigure(to p: SIMD3<Float>) -> (Int, Float)? {
        (0..<count).compactMap { c in
            figureFeet(c).map { (c, simd_distance($0 + SIMD3(0, Self.figureHeight / 2, 0), p)) }
        }.min { $0.1 < $1.1 }
    }

    /// The figure a look's ray passes nearest (the eyes are only so sure: the nearest one within most of a cell's
    /// width, not only one it lands squarely on)
    private func gazedFigure(_ gaze: GazePinch) -> Int? {
        let near = (0..<count).compactMap { c -> (Int, Float)? in
            guard let feet = figureFeet(c) else { return nil }
            return (c, Self.missed(gaze, feet + SIMD3(0, Self.figureHeight / 2, 0)))
        }.min { $0.1 < $1.1 }
        guard let near, near.1 < Self.cell * 0.7 else { return nil }
        return near.0
    }

    /// How far a look's ray passes from `p` (metres; behind the eyes, as far as it is)
    private static func missed(_ gaze: GazePinch, _ p: SIMD3<Float>) -> Float {
        let to = p - gaze.origin
        let along = simd_dot(to, gaze.direction)
        return along > 0 ? simd_length(to - gaze.direction * along) : simd_length(to)
    }

    /// For the game to draw (sm64unity_figures): 6 floats each, who, where their feet are (the room's game units),
    /// which way they face (the game's yaw, radians), how tall (game units). The button's turns; the picker's face you,
    /// the one a hand or a look is on turning too. None when it isn't shown
    var gameFigures: [Float] {
        guard visible else { return [] }
        let units = RoomPlacement.unitsPerMetre
        let front = SIMD3<Float>(pose.columns.2.x, pose.columns.2.y, pose.columns.2.z)
        let facing = atan2(front.x, front.z)
        func figure(_ c: Int, _ at: SIMD3<Float>, _ yaw: Float, _ height: Float) -> [Float] {
            [Float(c), at.x * units, at.y * units, at.z * units, yaw, height * units]
        }
        let at = SIMD3<Float>(pose.columns.3.x, pose.columns.3.y, pose.columns.3.z)
        var out = figure(current, at, facing + spin, Self.buttonHeight)
        if openness > 0.05 {
            let grow = Self.ease(openness)
            for c in 0..<count {
                guard let feet = figureFeet(c) else { continue }
                let lit = hovered == c
                out += figure(c, feet, facing + (lit ? spin * 2 : 0), Self.figureHeight * grow * (lit ? 1.15 : 1))
            }
        }
        return out
    }

    private static func ease(_ t: Float) -> Float { t * t * (3 - 2 * t) }
}
