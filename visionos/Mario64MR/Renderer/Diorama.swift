import Foundation
import simd

/// The level as a diorama on a table (README, "Diorama"): put down by letting go of the window, held by its lower
/// part, over the glowing circle on a plane. On the room's render thread.
/// - The level, about 50 cm across at first (its smallest), stands on the circle, its base (no longer drawn); no sky, no HUD; what's below
///   the table cut away.
/// - It follows Mario up and down, keeping him about 10 cm below your eyes as they were when you put it down (and
///   as far above or below that as you've moved it).
/// - Pinch while looking at it (from anywhere), or pinch its base: with one hand it moves with the hand, up and down
///   too; with two it turns (about the level's middle) and scales. The camera stick turns it (left / right) and zooms
///   it (up / down); clicked in (R3), it brings Mario back to the base's centre, and from then on it turns about
///   there. R1 (GamePad.zoomPressed) steps its zoom: smallest, middle, largest, and round again. It ends with the room (the Digital Crown).
/// - Pinch Mario himself and he's carried (marioHand; MarioCarrier puts him where the hand is), the level staying
///   as it is meanwhile. So is any creature, a boss too (creatureHand).
/// - It goes on through the whole game: out of a level (the star select, the title, the file select) the game's in a
///   window where you look (ImmersiveRenderer.screenWindow), the level gone meanwhile; into the next, and from level
///   to level and area to area, each rises out of the base again with Mario at its centre (newLevel).
final class Diorama {
    /// The base's radius, metres (the same whatever the diorama's scale)
    static let radius: Float = 0.25
    /// Metres a game unit, smallest and largest: a level ±8000 units across is about 50 cm to 8 m. It starts at
    /// the smallest.
    static let minScale: Float = 1 / 32000, maxScale: Float = 1 / 2000
    /// R1's zoom steps: the smallest, the middle (about 2 m across) and the largest
    static let zoomSteps: [Float] = [minScale, 1 / 8000, maxScale]

    /// Where the base is, for what stands beside it (the treasure chest, the character button): its centre on the table,
    /// and where your eyes were as you put it down, moved with it. Not where they are now: what's beside it on the table
    /// stays there as you look about
    struct Base {
        var center: SIMD3<Float>, viewedFrom: SIMD3<Float>
    }
    private(set) var base: Base
    var center: SIMD3<Float> { base.center }
    var table: Float { center.y }
    private var yaw: Float            // the level's turn about the base, radians
    private var scale = Diorama.minScale
    private var marioHeight: Float    // where Mario stays: 10 cm below your eyes when you put it down, moved with it
    private var followY: Float?       // Mario's height, smoothed, game units
    private var anchor: SIMD2<Float>  // the level's point (x, z) on the base's centre
    private var pivot: SIMD2<Float>   // the level's point (x, z) it turns about: its middle, or where R3 recentred it
    private var appear: Float = 0     // 0 to 1: rising out of the circle
    private var recentering: Float = 0  // seconds left gliding Mario back to the base's centre
    private static let recenterTime: Float = 0.6
    private var wasRecentering = false
    private var zoomTarget: Float?    // the scale it's gliding to, after R1
    private var wasCyclingZoom = false

    /// A hand holding it: by a pinch on the base (followed by hand tracking) or one looking at it (the system's)
    private struct Grip { var from: SIMD3<Float>; let gaze: Int? }
    private var grips: [Int: Grip] = [:]
    private var twoFrom: (angle: Float, distance: Float, yaw: Float, scale: Float)?
    private var wasPinching = [false, false]
    /// The hand whose pinch carries Mario (0 left, 1 right): it doesn't move the level
    private(set) var marioHand: Int?
    /// The hand whose pinch carries a creature
    private(set) var creatureHand: Int?
    /// The side course is being built on (LevelBuilder): Mario and the creatures stay put. And the hand building it
    var building = false {
        didSet { if building && !oldValue { zoomIn() } }
    }
    var buildHand: Int?
    /// How near a pinch has to be to a creature, metres (besides its own size)
    private static let creatureReach: Float = 0.015
    /// How near a pinch has to be to him, metres (more as he's drawn bigger), and half his height, game units
    private static let marioReach: Float = 0.04, marioHalfHeight: Float = 80

    /// Put down at `center` (on the table), the level turned so you look along the game camera's view, Mario at the
    /// base's centre
    init(center: SIMD3<Float>, eye: SIMD3<Float>, camera: simd_float4x4, mario: SIMD3<Float>?,
         levelCenter: SIMD2<Float>?) {
        base = Base(center: center, viewedFrom: eye)
        marioHeight = eye.y - 0.1
        anchor = mario.map { SIMD2($0.x, $0.z) } ?? .zero
        pivot = levelCenter ?? anchor
        followY = mario?.y
        // The camera's forward in the world, turned onto your forward in the room
        let cameraForward = -SIMD3(camera.columns.0.z, camera.columns.1.z, camera.columns.2.z)
        let lookForward = SIMD3(center.x - eye.x, 0, center.z - eye.z)
        yaw = Self.heading(lookForward) - Self.heading(cameraForward)
    }

    /// The game's world (units) into the room (metres)
    func roomFromWorld() -> simd_float4x4 {
        let s = scale * (0.05 + 0.95 * appear * appear * (3 - 2 * appear))  // (smoothstep: it rises out)
        let marioY = followY ?? 0
        // Mario's height (smoothed) at his height in the room, once it's risen
        let lift = (marioHeight - center.y) * appear
        let rotate = simd_float4x4(simd_quatf(angle: yaw, axis: SIMD3(0, 1, 0)))
        let toAnchor = simd_float4x4(SIMD4(1, 0, 0, 0), SIMD4(0, 1, 0, 0), SIMD4(0, 0, 1, 0),
                                     SIMD4(-anchor.x, -marioY, -anchor.y, 1))
        let place = simd_float4x4(SIMD4(1, 0, 0, 0), SIMD4(0, 1, 0, 0), SIMD4(0, 0, 1, 0),
                                  SIMD4(center.x, center.y + lift, center.z, 1))
        return place * rotate * simd_float4x4(diagonal: SIMD4(s, s, s, 1)) * toAnchor
    }

    /// Another level or area (into a course, back to the castle, through a door): it rises out of the base again,
    /// turned and sized as it was, Mario on the base's centre and his height where it was kept, turning about the
    /// level's middle
    func newLevel(mario: SIMD3<Float>, levelCenter: SIMD2<Float>?) {
        anchor = SIMD2(mario.x, mario.z)
        pivot = levelCenter ?? anchor
        followY = mario.y
        appear = 0
        recentering = 0
    }

    /// Your forward (where you look, flattened) in the game's world: the stick moves Mario that way
    func forwardInWorld(eyeForward: SIMD3<Float>) -> SIMD3<Float> {
        let f = simd_quatf(angle: -yaw, axis: SIMD3(0, 1, 0)).act(SIMD3(eyeForward.x, 0, eyeForward.z))
        return simd_length(f) > 1e-4 ? simd_normalize(f) : SIMD3(0, 0, -1)
    }

    /// How far the level reaches from the base's centre, metres (about: a level is ±8000 units)
    private var reach: Float { max(Self.radius, 8000 * scale) }

    /// Whether a ray (from your eyes) meets the level: an upright cylinder about the base, from the table to above
    /// your eyes
    func hit(origin: SIMD3<Float>, direction: SIMD3<Float>) -> Bool {
        let r = reach, bottom = table - 0.05, top = max(marioHeight + 0.4, table + r)
        let o = SIMD2(origin.x - center.x, origin.z - center.z), d = SIMD2(direction.x, direction.z)
        var t0: Float = 0, t1: Float = 20  // (the ray's stretch inside the cylinder's walls)
        let a = simd_length_squared(d)
        if a < 1e-8 {
            guard simd_length(o) <= r else { return false }
        } else {
            let b = simd_dot(o, d), c = simd_length_squared(o) - r * r, disc = b * b - a * c
            guard disc >= 0 else { return false }
            t0 = max(t0, (-b - disc.squareRoot()) / a)
            t1 = min(t1, (-b + disc.squareRoot()) / a)
        }
        guard t0 <= t1 else { return false }
        let y0 = origin.y + direction.y * t0, y1 = origin.y + direction.y * t1
        return max(y0, y1) >= bottom && min(y0, y1) <= top
    }

    /// Big enough for a hand to build in, if it isn't: the middle size at least, Mario at the base's centre
    private func zoomIn() {
        zoomTarget = max(zoomTarget ?? scale, Self.zoomSteps[1])
        recentering = Self.recenterTime
    }

    /// The hands holding the base
    var holding: Set<Int> { Set(grips.keys) }

    func update(hands: [HandState], gazes: [GazePinch], cameraStick: SIMD2<Float>, recenter: Bool, cycleZoom: Bool = false,
                mario: SIMD3<Float>?, creatures: [SIMD4<Float>] = [], dt: Float, controls: [Int: ControllerControl] = [:]) {
        appear = min(1, appear + dt / 0.8)
        // (carried, he's where the hand is: a level that followed him would sink from under it)
        if let mario, marioHand == nil {  // (follow his height smoothly: jumps barely move it)
            followY = followY.map { $0 + (mario.y - $0) * min(1, dt * 1.5) } ?? mario.y
        }
        // R3: the level glides so Mario stands on the base's centre again (turned and sized as it is), and turns
        // about there from then on
        if recenter && !wasRecentering { recentering = Self.recenterTime }
        wasRecentering = recenter
        if recentering > 0, let mario, marioHand == nil {
            recentering -= dt
            let target = SIMD2(mario.x, mario.z)
            pivot = target
            anchor = recentering > 0 ? anchor + (target - anchor) * min(1, dt * 8) : target
        }
        // R1: the next zoom step up from where it is (from the largest, back to the smallest), glided to
        if cycleZoom && !wasCyclingZoom {
            let from = zoomTarget ?? scale
            zoomTarget = Self.zoomSteps.first { $0 > from * 1.05 } ?? Self.zoomSteps[0]
        }
        wasCyclingZoom = cycleZoom
        if let target = zoomTarget {
            let k = min(1, dt * 6), next = exp(log(scale) + (log(target) - log(scale)) * k)
            scale = abs(log(next / target)) < 0.01 ? target : next
            if scale == target { zoomTarget = nil }
        }
        var hands = Array(hands.prefix(2))
        while hands.count < 2 { hands.append(HandState()) }
        for i in hands.indices { hands[i].pinch = hands[i].steady }  // (without the tracking's jitter)
        let gazeById = Dictionary(uniqueKeysWithValues: gazes.map { ($0.id, $0) })
        /// Where hand `i` is now: tracked, or where the system says its pinch is
        func position(_ i: Int) -> SIMD3<Float>? {
            if hands[i].tracked { return hands[i].pinch }
            return grips[i]?.gaze.flatMap { gazeById[$0]?.position }
        }
        // Let go: a pinch on the base when the hand opens, one looking at it when the system ends it
        for (i, grip) in grips {
            let held = grip.gaze.map { gazeById[$0] != nil } ?? (hands[i].tracked && hands[i].pinching)
            if !held { grips[i] = nil; twoFrom = nil }
        }
        carry(hands: hands, mario: mario, creatures: creatures)
        // Take hold: pinching the base
        for (i, hand) in hands.enumerated() {
            let pinching = hand.tracked && hand.pinching
            if pinching && !wasPinching[i] && grips[i] == nil && !carries(i) {
                let p = hand.pinch, flat = SIMD2(p.x - center.x, p.z - center.z)
                if simd_length(flat) < Self.radius + 0.06, abs(p.y - table) < 0.12 {
                    grips[i] = Grip(from: p, gaze: nil); twoFrom = nil
                }
            }
            wasPinching[i] = pinching
        }
        // Take hold: pinching while looking at it (or anywhere, with the other hand already on it)
        for gaze in gazes where gaze.began {
            guard grips.count == 1 || hit(origin: gaze.origin, direction: gaze.direction) else { continue }
            // (which hand: as the system says, else the tracked pinch nearest it, else whichever is free)
            guard let i = gaze.hand(in: hands) ?? (0..<2).first(where: { grips[$0] == nil && !carries($0) }),
                  grips[i]?.gaze == nil, !carries(i) else { continue }
            guard let from = hands[i].tracked ? hands[i].pinch : gaze.position else { continue }
            grips[i] = Grip(from: from, gaze: gaze.id); twoFrom = nil
        }
        turnAndZoom(cameraStick, dt: dt)
        let held = grips.keys.sorted()
        if held.count == 2 {
            // Turned about the pivot (the level's middle, or where R3 recentred it) and scaled about the base's
            // centre, as the two pinches turn and part
            guard let a = position(held[0]), let b = position(held[1]) else { return }
            let d = SIMD3(b.x - a.x, 0, b.z - a.z), distance = max(simd_length(d), 0.01), angle = Self.heading(d)
            zoomTarget = nil  // (the hands scale it now)
            if twoFrom == nil { twoFrom = (angle, distance, yaw, scale) }
            turn(by: twoFrom!.yaw + angle - twoFrom!.angle - yaw)
            scale = min(max(twoFrom!.scale * distance / twoFrom!.distance, Self.minScale), Self.maxScale)
        } else if let i = held.first, let p = position(i) {
            // Moved as the hand moves: across, and up and down (the base, where it cuts the level, and Mario); a
            // controller's stick in it turns and scales it
            let from = grips[i]!.from
            if let stick = controls[i]?.stick { turnAndZoom(stick, dt: dt) }
            base.center += p - from
            base.viewedFrom += p - from
            marioHeight += p.y - from.y
            grips[i]!.from = p
        }
    }

    /// Does hand `i` carry something in the level, rather than the level?
    func carries(_ i: Int) -> Bool { i == marioHand || i == creatureHand || i == buildHand }

    /// A pinch that begins at Mario or a creature (the game world's middle of it and its size) picks up the nearest
    /// of them, until it ends. (The system may have said first that it was one looking at the level: the level is let
    /// go of)
    private func carry(hands: [HandState], mario: SIMD3<Float>?, creatures: [SIMD4<Float>]) {
        func ended(_ i: Int) -> Bool { !(hands[i].tracked && hands[i].pinching) }
        if let i = marioHand, ended(i) { marioHand = nil }
        if let i = creatureHand, ended(i) { creatureHand = nil }
        if let i = buildHand, grips[i] != nil { grips[i] = nil; twoFrom = nil }
        guard !building else { return }
        let roomFromWorld = roomFromWorld()
        /// How far a pinch is from something's edge, metres
        func distance(_ pinch: SIMD3<Float>, to middle: SIMD3<Float>, size: Float) -> Float {
            let p = roomFromWorld * SIMD4(middle, 1)
            return max(0, simd_distance(pinch, SIMD3(p.x, p.y, p.z)) - size * scale)
        }
        for (i, hand) in hands.enumerated() where hand.tracked && hand.pinching && !wasPinching[i] && !hand.palmUp {
            guard !carries(i) else { continue }
            var toMario = Float.infinity
            if marioHand == nil, hand.grabsMario, let mario {
                let d = distance(hand.pinch, to: mario + SIMD3(0, Self.marioHalfHeight, 0), size: Self.marioHalfHeight)
                if d < Self.marioReach { toMario = d }
            }
            var toCreature = Float.infinity
            if creatureHand == nil {
                let d = creatures.map { distance(hand.pinch, to: SIMD3($0.x, $0.y, $0.z), size: $0.w) }.min() ?? .infinity
                if d < Self.creatureReach { toCreature = d }
            }
            guard min(toMario, toCreature) < .infinity else { continue }
            if toMario <= toCreature { marioHand = i } else { creatureHand = i }
            grips[i] = nil
            twoFrom = nil
        }
    }

    /// Turns per second, and doublings of the scale per second, with the camera stick pushed all the way
    private static let stickTurn: Float = .pi / 2, stickZoom: Float = 1

    /// The camera stick: left / right turns the level about its pivot (the pivot staying where it is on the table,
    /// the base under another part of it), up / down zooms it in / out about the base's centre (between its smallest
    /// and largest, as two hands do)
    private func turnAndZoom(_ stick: SIMD2<Float>, dt: Float) {
        func dead(_ v: Float) -> Float { abs(v) < 0.15 ? 0 : (v - 0.15 * (v > 0 ? 1 : -1)) / 0.85 }
        let x = dead(stick.x), y = dead(stick.y)
        guard x != 0 || y != 0 else { return }
        if y != 0 { zoomTarget = nil }  // (the stick zooms it now, not R1's glide)
        let turn = -x * abs(x) * Self.stickTurn * dt  // (pushed right, the level turns clockwise seen from above)
        let zoom = exp2(y * abs(y) * Self.stickZoom * dt)
        let newScale = min(max(scale * zoom, Self.minScale), Self.maxScale)
        // (both hands holding it too: what they've done so far stays, plus the stick's)
        if let from = twoFrom { twoFrom = (from.angle, from.distance, from.yaw + turn, from.scale * newScale / scale) }
        self.turn(by: turn)
        scale = newScale
    }

    /// Turned about the pivot, which stays put: the point on the base moves round it the other way
    private func turn(by angle: Float) {
        let fromPivot = anchor - pivot
        let turned = simd_quatf(angle: -angle, axis: SIMD3(0, 1, 0)).act(SIMD3(fromPivot.x, 0, fromPivot.y))
        anchor = pivot + SIMD2(turned.x, turned.z)
        yaw += angle
    }

    /// A direction's heading about the up axis, 0 along -z, as simd_quatf(angle:axis: +y) turns it
    private static func heading(_ v: SIMD3<Float>) -> Float { atan2(-v.x, -v.z) }
}
