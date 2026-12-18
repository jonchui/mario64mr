import Foundation
import GameController

/// What visionOS gives the game of your controllers, in Documents/sm64/controllers.log (the Files app, or devicectl):
/// each one as it connects, and each of its buttons the first time it's pressed, in the window or in the room. A
/// button that does nothing and isn't in it never reached the game. Started afresh each time the app opens. Game thread.
final class ControllerLog {
    private let file: URL
    private var connected: Set<ObjectIdentifier> = []
    private var pressed: Set<String> = []
    private var lines = ""

    init(folder: URL) {
        file = folder.appendingPathComponent("controllers.log")
        add("started")
    }

    func update(inRoom: Bool) {
        let controllers = GCController.controllers()
        let now = Set(controllers.map(ObjectIdentifier.init))
        if now != connected {
            connected = now
            add("controllers: " + (controllers.isEmpty ? "none" : controllers.map(Self.describe).joined(separator: "; ")))
        }
        for controller in controllers {
            for (name, button) in controller.physicalInputProfile.buttons where button.isPressed {
                let press = "\(name) (\(inRoom ? "room" : "window"))"
                if pressed.insert(press).inserted { add("pressed: " + press) }
            }
        }
    }

    private static func describe(_ controller: GCController) -> String {
        let layout = controller.extendedGamepad == nil ? "no gamepad layout" : "gamepad layout"
        return "\(controller.vendorName ?? "unnamed"), \(controller.productCategory), \(layout)"
    }

    private func add(_ line: String) {
        lines += "\(Date.now.formatted(date: .omitted, time: .standard)) \(line)\n"
        try? lines.write(to: file, atomically: true, encoding: .utf8)
    }
}
