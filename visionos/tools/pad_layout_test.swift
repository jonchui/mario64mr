// Tests of what a gamepad's buttons do (PadLayout.swift), on a Mac:
//   swiftc -o /tmp/pad_layout_test -parse-as-library visionos/tools/pad_layout_test.swift visionos/Mario64MR/PadLayout.swift && /tmp/pad_layout_test
import Foundation

@main
struct PadLayoutTest {
    static var failures = 0
    static func check(_ passed: Bool, _ what: String) {
        print(passed ? "  ok   \(what)" : "  FAIL \(what)")
        if !passed { failures += 1 }
    }

    static func main() {
        let a: UInt16 = 0x8000, b: UInt16 = 0x4000, z: UInt16 = 0x2000, start: UInt16 = 0x1000, l: UInt16 = 0x0020, r: UInt16 = 0x0010
        let standard = PadLayout.standard

        print("The standard layout:")
        // (button, N64 buttons in a diorama, and elsewhere)
        let expected: [(PadButton, UInt16, UInt16)] = [
            (.cross, a, a), (.circle, b, b), (.square, b, b), (.triangle, start, start), (.l1, l, l), (.r1, 0, r),
            (.l2, z, z), (.r2, r, r), (.l3, 0, 0), (.r3, 0, 0),
        ]
        for (button, inDiorama, elsewhere) in expected {
            check(standard.n64Buttons(pressed: [button], inDiorama: true) == inDiorama
                  && standard.n64Buttons(pressed: [button], inDiorama: false) == elsewhere, "\(button)")
        }
        check(expected.count == PadButton.allCases.count, "every button")
        check(standard.does(.dioramaZoom, pressed: [.r1]) && !standard.does(.dioramaZoom, pressed: [.l1, .l3]), "R1 zooms a diorama, not L1 or L3")
        check(standard.does(.dioramaCentre, pressed: [.r3]), "R3 brings Mario to its centre")
        check(standard.n64Buttons(pressed: [.cross, .l2], inDiorama: true) == a | z, "two at once")

        print("One of your own:")
        var values: [UInt32] = [1, 2, 2, 6, 4, 7, 3, 5, 0, 8]
        check(PadLayout(values: values) == standard, "the options' defaults are the standard layout")
        values[PadButton.l3.rawValue] = PadAction.jump.rawValue
        values[PadButton.r1.rawValue] = PadAction.l.rawValue
        let own = PadLayout(values: values)
        check(own.n64Buttons(pressed: [.l3], inDiorama: true) == a && own.n64Buttons(pressed: [.r1], inDiorama: true) == l, "L3 jumps, R1 is L")
        check(!own.does(.dioramaZoom, pressed: Set(PadButton.allCases)), "nothing zooms")
        check(PadLayout(values: []) == standard && PadLayout(values: [99]) == standard, "missing or unknown values are the standard ones")

        print(failures == 0 ? "all passed" : "\(failures) failed")
        exit(failures == 0 ? 0 : 1)
    }
}
