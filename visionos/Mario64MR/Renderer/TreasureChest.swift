import Foundation
import simd

/// What the treasure chest holds, in native/fullgame/unity_spawn.inc.h's order (its kinds)
enum SpawnKind: Int32, CaseIterable, Sendable {
    case goomba, bobomb, koopa, chuckya, bully
    case wingCapBox, metalCapBox, vanishCapBox, coinBox, oneUpBox
    case mario
    case shell

    /// The game's pictures for its tile (two: its left and right halves, side by side)
    var pictures: [String] {
        let a = "gfx/actors/"
        switch self {
        case .goomba: return [a + "goomba/goomba_face.rgba16.png"]
        case .bobomb: return [a + "bobomb/bob-omb_left_side.rgba16.png", a + "bobomb/bob-omb_right_side.rgba16.png"]
        case .koopa: return [a + "koopa/koopa_shell_front.rgba16.png"]
        case .chuckya: return [a + "chuckya/chuckya_eyes.rgba16.png"]
        case .bully: return [a + "bully/bully_left_side.rgba16.png", a + "bully/bully_right_side.rgba16.png"]
        case .wingCapBox: return [a + "exclamation_box/wing_cap_box_front.rgba16.png"]
        case .metalCapBox: return [a + "exclamation_box/metal_cap_box_front.rgba16.png"]
        case .vanishCapBox: return [a + "exclamation_box/vanish_cap_box_front.rgba16.png"]
        case .coinBox: return [a + "exclamation_box/exclamation_box_front.rgba16.png"]
        case .oneUpBox: return [a + "mushroom_1up/1-up_mushroom.rgba16.png"]
        case .mario: return ["gfx/textures/segment2/segment2.05A00.rgba16.png"]  // (the HUD's head)
        case .shell: return [a + "koopa_shell/koopa_shell_back.rgba16.png"]
        }
    }
}

/// The chest for the game to draw: room game units, radians
struct ChestPose: Sendable {
    var at: SIMD3<Float>
    var yaw: Float
    var lid: Float
    var scale: Float
}

/// Something taken out of the chest: by a pinch on its tile (held by that hand, at the pinch, room metres), or by a
/// fingertip's touch or a look and a pinch (into the level, near Mario)
struct ChestPick: Sendable {
    var kind: SpawnKind
    var hand: Int?
    var at: SIMD3<Float>
}

/// A tile over the open chest: something to spawn, or, the side course being built on, a tool
enum ChestTile: Hashable, Sendable {
    case spawn(SpawnKind)
    case build(BuildTool)
}

/// Where a fingertip is to the chest's tiles
enum FingerPlace: Equatable {
    /// On a tile's face, or pushed through it
    case on(ChestTile)
    /// In front of the tiles
    case lifted
    /// As near as the tiles are, but on none: between two, or past the last
    case beside
    /// The hand isn't tracked
    case unseen
}

/// One hand's fingertip on the chest's tiles, telling a touch from the start of a pinch (which brings the finger to the
/// tile too) and from a finger sliding over them: a touch is a tap (the finger lifted off its face again) or a rest on
/// it, with no pinch
struct TileTouch {
    /// On a tile this long is a rest; less than a tap's, the finger was only passing through
    static let rest: TimeInterval = 0.4, shortestTap: TimeInterval = 0.06
    /// Moved farther than this over the tiles, it isn't resting but sliding, metres
    static let still: Float = 0.015

    private var tile: ChestTile?
    private var since: TimeInterval = 0
    /// Since when it's been still, and where
    private var resting: (since: TimeInterval, at: SIMD2<Float>) = (0, .zero)
    /// This touch has done its work (or was a pinch's): nothing more until the finger leaves the tiles
    private var spent = false

    /// Each frame: where the finger is (and at which point of the tiles' plane), and whether it may touch now (the tiles
    /// still, no pinch). Returns the tile it touched, once a touch
    mutating func update(finger: FingerPlace, at point: SIMD2<Float>, ready: Bool, time: TimeInterval) -> ChestTile? {
        let touched = tile, held = time - since
        tile = nil
        switch finger {
        case .unseen:  // (gone from sight isn't lifted, and back again isn't another touch)
            return nil
        case .beside:
            spent = false
            return nil
        case .lifted:
            spent = false
            return ready && held >= Self.shortestTap ? touched : nil
        case .on(let now):
            if !ready { spent = true }
            if spent { return nil }
            if now != touched { since = time }
            if now != touched || simd_distance(point, resting.at) > Self.still {
                resting = (time, point)
            } else if time - resting.since >= Self.rest {
                spent = true
                return now
            }
            tile = now
            return nil
        }
    }
}

/// A treasure chest floating just past the window's lower right corner (or, the level a diorama, on the table beside
/// its base, to your right): the game's own (Jolly Roger Bay's), drawn by
/// the game in the room where this puts it (native/fullgame/unity_chest.inc.h, sm64unity_chest). A fingertip touching it, or a look at it and
/// a pinch, opens it (and closes it again); open, what it holds floats above it as tiles: enemies, power-up boxes and
/// another Mario. A pinch on a tile takes one out held in that hand (MarioCarrier carries it on, into the room or
/// through the window into the level); a fingertip touching one, or a look at it and a pinch, puts it in the level near
/// Mario. While it's open every pinch is the chest's: none moves the window, the diorama or Mario.
/// The side course a diorama, it holds tools to build it with instead (docs/build-mode.md), open for as long as it's
/// built on; and then only pinches on its tiles are its own.
final class TreasureChest {
    /// The game's chest, in its units: its base's width, height (to the lid's hinge, along the back of its top) and
    /// depth, and how high the lid rises over it
    static let gameSize = SIMD3<Float>(184, 102, 153), gameLidHeight: Float = 46
    /// Metres to its game units: 15 cm wide
    static let metresPerUnit: Float = 0.15 / gameSize.x
    /// Its base (metres): width, height, depth; and its lid's height over it
    static let size = gameSize * metresPerUnit
    static let lidHeight = gameLidHeight * metresPerUnit
    /// Its scale in the room's game units (RoomPlacement.unitsPerMetre), for the game to draw it at
    static let gameScale = metresPerUnit * RoomPlacement.unitsPerMetre
    /// How far the lid opens, radians
    static let lidOpen: Float = 1.95

    /// The tiles: rows above the chest, enemies and Mario nearer it, the boxes above them. Each row starts at the
    /// chest's left end (the window's side) and runs away from the window, so none is near its edge
    static let spawnRows: [[ChestTile]] = [
        [.goomba, .bobomb, .koopa, .chuckya, .bully, .mario].map { .spawn($0) },
        [.wingCapBox, .metalCapBox, .vanishCapBox, .coinBox, .oneUpBox, .shell].map { .spawn($0) },
    ]
    static let buildRows: [[ChestTile]] = [
        [.earth, .plank, .coin, .goomba].map { .build($0) },
        [.eraser, .undo].map { .build($0) },
    ]
    private var rows: [[ChestTile]] { holdsTools ? Self.buildRows : Self.spawnRows }
    /// The tiles it has now
    var tiles: [ChestTile] { rows.flatMap { $0 } }
    static let tileSize: Float = 0.042, tileGap: Float = 0.024

    private(set) var isOpen = false
    /// How far open it is now, 0 to 1 (eased)
    private(set) var openness: Float = 0
    /// Where it is in the room (its body's bottom middle, facing you)
    private(set) var pose = matrix_identity_float4x4
    private(set) var visible = false
    /// Which kinds the level can spawn now (bits by SpawnKind), from the game thread
    var spawnable: UInt32 = 0
    /// Does it hold the tools to build the side course with? And is that being built on, for them to work?
    var holdsTools = false, building = false
    /// The tile a hand's pinch or a look is on, lit up
    private(set) var hovered: ChestTile?

    private var touching = [false, false]
    private var wasPinching = [false, false]
    /// Hands whose pinch took something out: the game's until let go (the window's frame doesn't take them)
    private(set) var claimed = [false, false]
    /// Hands pinching while the chest was open, on a tile or not, or already as it opened: the chest's until let go
    private var captured = [false, false]
    private var tileTouches = [TileTouch(), TileTouch()]
    /// How near a tile's middle a pinch takes it, metres
    private static let pinchReach: Float = 0.06
    private var lastToggle: TimeInterval = -10
    private var bob: Float = 0

    /// Each frame, before the cartridge sees the hands: where it floats, and what touches or picks from it. Returns
    /// what was taken out, and the looks it used (not for the window's frame)
    func update(window: RoomPlacement, diorama: Diorama.Base? = nil, show: Bool, hands: [HandState], gazes: [GazePinch],
                eye: SIMD3<Float>, time: TimeInterval, dt: Float)
        -> (picks: [ChestPick], tools: [BuildPick], usedGazes: Set<Int>) {
        visible = show
        bob = Float(sin(time * 1.7)) * 0.006
        pose = diorama.map { Self.pose(diorama: $0) } ?? Self.pose(window: window, eye: eye, bob: bob)
        let goal: Float = isOpen ? 1 : 0
        openness += (goal - openness) * min(1, dt * 7)
        if abs(goal - openness) < 0.002 { openness = goal }
        hovered = nil
        guard show else {
            touching = [false, false]
            claimed = [false, false]
            captured = [false, false]
            tileTouches = [TileTouch(), TileTouch()]
            wasPinching = hands.indices.map { hands[$0].tracked && hands[$0].pinching }
            if wasPinching.count < 2 { wasPinching += [false, false] }
            return ([], [], [])
        }
        var picks: [ChestPick] = [], tools: [BuildPick] = [], used = Set<Int>()
        func pick(_ tile: ChestTile, hand: Int?, at: SIMD3<Float> = .zero) {
            switch tile {
            case .spawn(let kind): picks.append(ChestPick(kind: kind, hand: hand, at: at))
            case .build(let tool): tools.append(BuildPick(tool: tool, hand: hand, at: at))
            }
        }
        let chestFromRoom = pose.inverse

        // Pinched on a tile (open): taken out, held by that hand. Pinched anywhere else, nothing
        var nearTile = [false, false]
        for (i, hand) in hands.enumerated() where i < 2 {
            let began = hand.tracked && hand.pinching && !wasPinching[i]
            wasPinching[i] = hand.tracked && hand.pinching
            if !wasPinching[i] { claimed[i] = false; captured[i] = false }
            if wasPinching[i], isOpen, !holdsTools { captured[i] = true }
            guard isOpen, openness > 0.6, hand.tracked else { continue }
            if let (tile, distance) = nearestTile(to: hand.pinch), distance < Self.pinchReach {
                nearTile[i] = true
                if began { captured[i] = true }
                guard available(tile) else { continue }
                hovered = tile
                if began {
                    claimed[i] = true
                    pick(tile, hand: i, at: hand.pinch)
                }
            }
        }

        // A fingertip touching a tile, no pinch: put in the level near Mario
        for (i, hand) in hands.enumerated() where i < 2 {
            let settled = isOpen && openness == 1  // (not as the tiles rise through the hand that opened it)
            let tip = chestFromRoom.transform(hand.reach), finger = hand.tracked ? fingerPlace(tip) : .unseen
            if case .on(let tile) = finger, settled, available(tile) { hovered = tile }
            let touched = tileTouches[i].update(finger: finger, at: SIMD2(tip.x, tip.y),
                                                ready: settled && !wasPinching[i], time: time)
            if let touched, available(touched) { pick(touched, hand: nil) }
        }

        // A fingertip touching the chest: opens it, or closes it (only the index finger's, not pinching: the others
        // brush it as you reach for a tile)
        for (i, hand) in hands.enumerated() where i < 2 {
            let tips = !isOpen && hand.joints.count == HandState.jointNames.count ? [5, 10, 15, 20, 25].map { hand.joints[$0] }
                : (hand.tracked && !(isOpen && wasPinching[i]) ? [hand.reach] : [])
            let inside = hand.tracked && tips.contains { Self.inChest(chestFromRoom.transform($0)) }
            if inside, !touching[i], time - lastToggle > 0.8 {
                isOpen.toggle()
                lastToggle = time
            }
            touching[i] = inside
        }

        // A look and a pinch: on the chest, opens or closes it; on a tile, puts one in the level near Mario. Open, it
        // uses them all, so a look past it moves nothing, nor one already holding something (but with tools, when the
        // diorama's still moved)
        if isOpen, !holdsTools { used.formUnion(gazes.map(\.id)) }
        for gaze in gazes where gaze.began {
            // (a hand at the tiles pinches them itself: not a second one for the look)
            if let i = gaze.hand(in: hands), i < 2, isOpen, nearTile[i] || claimed[i] { used.insert(gaze.id); continue }
            if isOpen, openness > 0.6, let tile = gazedTile(gaze) {
                used.insert(gaze.id)
                if available(tile) { pick(tile, hand: nil) }
                continue
            }
            if gazedChest(gaze) {
                used.insert(gaze.id)
                if time - lastToggle > 0.3 { isOpen.toggle(); lastToggle = time }
            }
        }
        return (picks, tools, used)
    }

    /// `hands` as everything but the chest may use them: no pinch while it's open, nor that one after, but one that
    /// took something out (the game's, to carry it)
    func sharedHands(_ hands: [HandState]) -> [HandState] {
        var shared = hands
        for i in shared.indices where i < 2 && captured[i] && !claimed[i] { shared[i].pinching = false }
        return shared
    }

    func available(_ tile: ChestTile) -> Bool {
        switch tile {
        case .spawn(let kind): return spawnable & (1 << UInt32(kind.rawValue)) != 0
        case .build: return building
        }
    }

    /// Closed at once (the room closing, a diorama)
    func close() { isOpen = false }

    // ---------------------------------------------------------------- Where things are

    /// Past the window's lower right corner, a little in front of it, turned towards you
    static func pose(window: RoomPlacement, eye: SIMD3<Float>, bob: Float) -> simd_float4x4 {
        let h = window.halfSize
        let corner = window.roomFromWindow.transform(SIMD3(h.x + size.x * 0.5 + 0.10, -h.y - 0.02 + bob, 0.05))
        return facing(eye, at: corner)
    }

    /// A diorama's: just over the table, past its base's edge on your right (as you looked at its centre, putting it
    /// down), turned towards where you were; it stays there, not bobbing, and moves only with the base
    static func pose(diorama base: Diorama.Base) -> simd_float4x4 {
        let turned = facing(base.viewedFrom, at: base.center)
        let right = SIMD3(turned.columns.0.x, turned.columns.0.y, turned.columns.0.z)
        let at = base.center + right * (Diorama.radius + size.x * 0.5 + 0.08) + SIMD3(0, 0.015, 0)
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

    /// A point in the chest's space inside it (with a little margin to touch)
    private static func inChest(_ p: SIMD3<Float>) -> Bool {
        let m: Float = 0.012
        return abs(p.x) <= size.x / 2 + m && abs(p.z) <= size.z / 2 + m && p.y >= -m && p.y <= size.y + lidHeight + m
    }

    /// Each tile's middle (room), facing the same way as the chest
    func tileCenter(_ tile: ChestTile) -> SIMD3<Float>? {
        for (r, row) in rows.enumerated() {
            guard let c = row.firstIndex(of: tile) else { continue }
            let step = Self.tileSize + Self.tileGap
            let x = -Self.size.x / 2 + Self.tileSize / 2 + Float(c) * step
            // (rising out of the chest as it opens)
            let y = Self.size.y + Self.lidHeight + 0.04 + Float(r) * step
            let rise = Self.ease(openness)
            return pose.transform(SIMD3(x * rise, Self.size.y + (y - Self.size.y) * rise, 0))
        }
        return nil
    }

    /// A tile's quad in the room (unit quad scaled to the tile)
    func tileModel(_ tile: ChestTile, grow: Float = 1) -> simd_float4x4? {
        guard let c = tileCenter(tile) else { return nil }
        let s = Self.tileSize * Self.ease(openness) * grow
        var m = pose
        m.columns.3 = SIMD4(c, 1)
        return m * simd_float4x4(diagonal: SIMD4(s, s, s, 1))
    }

    private func nearestTile(to p: SIMD3<Float>) -> (ChestTile, Float)? {
        tiles.compactMap { tile in tileCenter(tile).map { (tile, simd_distance($0, p)) } }
            .min { $0.1 < $1.1 }
    }

    /// How near a tile's face a fingertip is on it, and how far it can push through, metres
    private static let touchReach: Float = 0.02, pokeDepth: Float = 0.06

    /// Where a fingertip (in the chest's space) is: on a tile within its square and a couple of centimetres of its face,
    /// or through it
    private func fingerPlace(_ tip: SIMD3<Float>) -> FingerPlace {
        let chestFromRoom = pose.inverse
        if tip.z > Self.touchReach { return .lifted }  // (the tiles stand at the chest's middle, z = 0)
        guard tip.z >= -Self.pokeDepth else { return .beside }
        let reach = Self.tileSize / 2 + 0.006
        let touched = tiles.first { tile in
            guard let center = tileCenter(tile) else { return false }
            let offset = simd_abs(tip - chestFromRoom.transform(center))
            return offset.x <= reach && offset.y <= reach
        }
        return touched.map { .on($0) } ?? .beside
    }

    private func gazedTile(_ gaze: GazePinch) -> ChestTile? {
        for tile in tiles {
            guard let model = tileModel(tile), let hit = gaze.hit(model.inverse) else { continue }
            if abs(hit.x) <= 0.78, abs(hit.y) <= 0.78 { return tile }  // (out to halfway to the next tile)
        }
        return nil
    }

    private func gazedChest(_ gaze: GazePinch) -> Bool {
        // (its front, as a plane through its middle; and its top, seen from above)
        let front = pose * TreasureChest.translation(0, 0, Self.size.z / 2)
        if let hit = gaze.hit(front.inverse), abs(hit.x) <= Self.size.x / 2 + 0.02,
           hit.y >= -0.02, hit.y <= Self.size.y + Self.lidHeight + 0.02 { return true }
        let top = pose * TreasureChest.translation(0, Self.size.y + Self.lidHeight, 0)
            * simd_float4x4(SIMD4(1, 0, 0, 0), SIMD4(0, 0, -1, 0), SIMD4(0, 1, 0, 0), SIMD4(0, 0, 0, 1))
        if let hit = gaze.hit(top.inverse), abs(hit.x) <= Self.size.x / 2 + 0.02, abs(hit.y) <= Self.size.z / 2 + 0.02 {
            return true
        }
        return false
    }

    /// How far the lid's turned open about its hinge, radians
    var lidAngle: Float { Self.lidOpen * Self.ease(openness) }

    /// For the game to draw it (sm64unity_chest): where, in the room's game units; which way its front faces (the
    /// game's yaw, radians); its lid's angle; nil when it isn't shown
    var gamePose: ChestPose? {
        guard visible else { return nil }
        let front = SIMD3<Float>(pose.columns.2.x, pose.columns.2.y, pose.columns.2.z)
        let at = SIMD3<Float>(pose.columns.3.x, pose.columns.3.y, pose.columns.3.z) * RoomPlacement.unitsPerMetre
        return ChestPose(at: at, yaw: atan2(front.x, front.z), lid: lidAngle, scale: Self.gameScale)
    }

    private static func ease(_ t: Float) -> Float { t * t * (3 - 2 * t) }
    static func translation(_ x: Float, _ y: Float, _ z: Float) -> simd_float4x4 {
        var m = matrix_identity_float4x4
        m.columns.3 = SIMD4(x, y, z, 1)
        return m
    }
}
