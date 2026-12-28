// Checks the Mac app without showing a window: drives the real queue on real
// files, and draws the real views offscreen in light and dark.
// Run by mac/qa.sh: qa <work folder> <picture folder>
import SwiftUI

@MainActor func spin(_ seconds: Double, until done: () -> Bool) -> Bool {
    let end = Date().addingTimeInterval(seconds)
    while Date() < end {
        if done() { return true }
        RunLoop.main.run(until: Date().addingTimeInterval(0.02))
    }
    return done()
}
var failures = 0
func check(_ ok: Bool, _ what: String) {
    print((ok ? "PASS " : "FAIL ") + what)
    if !ok { failures += 1 }
}

@main struct QA {
    @MainActor static func main() {
        NSApplication.shared.setActivationPolicy(.prohibited)
        let work = URL(fileURLWithPath: CommandLine.arguments[1]), pictures = CommandLine.arguments[2]
        let q = Queue.shared
        let host = NSHostingView(rootView: RootView().environmentObject(q))
        let window = NSWindow(contentRect: NSRect(x: 0, y: 0, width: 440, height: 560), styleMask: [.titled], backing: .buffered, defer: false)
        window.contentView = host

        func picture(_ name: String, _ size: NSSize = NSSize(width: 440, height: 560)) {
            for (look, tag) in [(NSAppearance.Name.aqua, "light"), (.darkAqua, "dark")] {
                let appearance = NSAppearance(named: look)!
                NSApp.appearance = appearance
                window.appearance = appearance
                host.appearance = appearance
                window.setContentSize(size)
                _ = spin(0.3) { false }
                host.layoutSubtreeIfNeeded()
                let rep = host.bitmapImageRepForCachingDisplay(in: host.bounds)!
                appearance.performAsCurrentDrawingAppearance { host.cacheDisplay(in: host.bounds, to: rep) }
                let edge = rep.colorAt(x: 4, y: 4)!.usingColorSpace(.sRGB)!.brightnessComponent
                check(tag == "dark" ? edge < 0.2 : edge > 0.9, "\(name) is drawn \(tag)")
                try! rep.representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: "\(pictures)/\(name)-\(tag).png"))
            }
        }
        func file(_ name: String) -> URL { work.appendingPathComponent(name) }
        func idle() -> Bool { q.running == nil && !q.items.contains { $0.state == .waiting } }

        q.smallest = false
        picture("empty")
        let before = try! Data(contentsOf: file("alice29.txt"))
        q.add([file("alice29.txt")])
        check(spin(20, until: idle) && q.items[0].state == .done, "packs a dropped file")
        check(q.items[0].saved?.lastPathComponent == "alice29.txt.pith" && q.items[0].ratio > 3.4, "saves it beside the original, 3.4x smaller or better")
        q.add([file("alice29.txt.pith")])
        check(spin(20, until: idle) && q.items[0].saved?.lastPathComponent == "alice29 2.txt", "unpacks without writing over the original")
        check((try? Data(contentsOf: file("alice29 2.txt"))) == before, "the unpacked file is the same, byte for byte")
        check((try? Data(contentsOf: file("alice29.txt"))) == before, "the original was not touched")

        q.smallest = true
        q.add([file("alice29.txt")])
        check(spin(30, until: idle) && q.items[0].ratio > 4.1, "Smallest gets past 4.1x")
        q.add([q.items[0].saved!])
        check(spin(30, until: idle) && (try? Data(contentsOf: q.items[0].saved!)) == before, "and that unpacks to the same bytes")
        q.smallest = false
        q.add([file("kennedy.xls"), file("broken.pith"), file("folder"), file("missing"), file("noise.bin"), file("empty.txt")])
        check(spin(30, until: idle), "a mixed queue finishes")
        func item(_ name: String) -> Item { q.items.first { $0.url.lastPathComponent == name }! }
        check(item("broken.pith").state == .failed && item("broken.pith").saved == nil, "a damaged file fails with a reason: \(item("broken.pith").message)")
        check(item("missing").state == .failed, "a missing file is refused")
        check(item("folder").state == .done && item("folder").saved?.lastPathComponent == "folder.pith" && item("folder").from == 20, "a folder packs, and counts only what is in its files")
        check(item("noise.bin").state == .done && !item("noise.bin").smaller, "random data is kept, and not called smaller")
        check(item("empty.txt").state == .done, "an empty file packs")
        mkfifo(file("odd.pith/pipe").path, 0o600)
        q.add([file("odd.pith")])
        check(spin(30, until: idle) && item("odd.pith").saved?.lastPathComponent == "odd.pith.pith" && item("odd.pith").message.hasPrefix("1 left out"),
              "a folder called .pith is packed, and says what was left out")
        q.add([item("folder").saved!])
        check(spin(30, until: idle) && q.items[0].saved?.lastPathComponent == "folder 2"
            && (try? Data(contentsOf: file("folder 2/inside.txt"))) == (try? Data(contentsOf: file("folder/inside.txt"))), "and unpacks beside itself")
        picture("list")

        // The App Store build may not write beside the original: it is given a folder.
        let other = URL(fileURLWithPath: NSTemporaryDirectory()).appendingPathComponent("pith-qa-\(UUID().uuidString)")
        try! FileManager.default.createDirectory(at: other, withIntermediateDirectories: true)
        q.into = other
        q.add([file("empty.txt")])
        check(spin(20, until: idle) && q.items[0].saved?.lastPathComponent == "empty.txt.pith"
            && q.items[0].saved?.deletingLastPathComponent().resolvingSymlinksInPath().path == other.resolvingSymlinksInPath().path,
              "saves in a chosen folder when it is given one")
        q.into = nil
        try? FileManager.default.removeItem(at: other)

        q.clearFinished()
        check(q.items.isEmpty, "Clear empties the list")
        for name in try! FileManager.default.contentsOfDirectory(atPath: work.path) where name.hasSuffix(".pith") {
            try! FileManager.default.removeItem(at: file(name))
        }
        q.add([file("alice29.txt"), file("kennedy.xls")])
        _ = spin(20, until: idle)
        let listing = try! FileManager.default.contentsOfDirectory(atPath: work.path).sorted()
        q.add([file("photos.bin")])
        // 40 MB of noise is slow to pack, and a busy Intel runner can need more than 20 seconds to get this far.
        check(spin(60) { (q.running?.part ?? 0) > 0.45 }, "progress moves")
        picture("running")
        q.add([file("alice29.txt")])
        check(q.items.contains { $0.state == .waiting }, "the next file waits its turn")
        q.cancel(q.items.first { $0.state == .waiting }!.id)
        if let r = q.running { q.cancel(r.id) }
        check(spin(10, until: idle) && q.items[0].state == .failed, "Stop stops: \(q.items[0].message)")
        check(try! FileManager.default.contentsOfDirectory(atPath: work.path).sorted() == listing, "and leaves nothing behind")
        picture("small", NSSize(width: 400, height: 440))
        q.add([file("photos.bin")])
        _ = spin(0.3) { false }
        q.shutDown()
        check(try! FileManager.default.contentsOfDirectory(atPath: work.path).sorted() == listing, "quitting mid-job leaves nothing behind")
        exit(failures == 0 ? 0 : 1)
    }
}
