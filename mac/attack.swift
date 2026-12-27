// Tries to break the Mac app: drops files made to do harm on the real queue and
// checks that each is refused, nothing lands outside, and the app is still
// standing. Run by mac/attack.sh: attack <work> <frames> <tiny disk> <outside>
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

@main struct Attack {
    @MainActor static func main() {
        NSApplication.shared.setActivationPolicy(.prohibited)
        let a = CommandLine.arguments, fm = FileManager.default
        let work = URL(fileURLWithPath: a[1]), frames = a[2], tiny = URL(fileURLWithPath: a[3]), outside = a[4]
        let q = Queue.shared
        q.smallest = false
        let host = NSHostingView(rootView: RootView().environmentObject(q))
        let window = NSWindow(contentRect: NSRect(x: 0, y: 0, width: 520, height: 640), styleMask: [.titled], backing: .buffered, defer: false)
        window.contentView = host
        var frame = 0
        func snap() {
            _ = spin(0.25) { false }
            host.layoutSubtreeIfNeeded()
            let rep = host.bitmapImageRepForCachingDisplay(in: host.bounds)!
            host.cacheDisplay(in: host.bounds, to: rep)
            try! rep.representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: String(format: "%@/f%03d.png", frames, frame)))
            frame += 1
        }
        func file(_ name: String) -> URL { work.appendingPathComponent(name) }
        func idle() -> Bool { q.running == nil && !q.items.contains { $0.state == .waiting } }
        func listing() -> [String] { (try! fm.contentsOfDirectory(atPath: work.path)).sorted() }
        func item(_ name: String) -> Item? { q.items.first { $0.url.lastPathComponent == name } }
        let before = listing()
        snap()

        // Each of these must fail, with a reason, and leave nothing.
        let refused = ["bomb.pith", "climbs out.pith", "full path.pith", "through a link.pith", "link for a root.pith", "20,000 deep.pith",
                       "1,500 deep.pith", "not ours.pith", "future.pith", "cut short.pith", "pipe.pith", "pipe", "locked.txt"]
        for name in refused {
            q.add([file(name)])
            let ended = spin(30, until: idle)
            let it = item(name)
            check(ended && it?.state == .failed && it?.saved == nil && !(it?.message.isEmpty ?? true), "\(name) is refused: \(it?.message ?? "still running")")
            snap()
            if !ended { print("FAIL the app hung on \(name)"); exit(1) }
        }
        check(listing() == before, "and none of them left anything behind")
        check((try! fm.contentsOfDirectory(atPath: outside)).isEmpty && !fm.fileExists(atPath: work.deletingLastPathComponent().appendingPathComponent("evil").path), "nothing was written outside the folder")

        // 150 real files with a few bits changed or the end cut off.
        q.clearFinished()
        let fuzz = before.filter { $0.hasPrefix("fuzz ") }
        q.add(fuzz.map(file))
        snap()
        check(spin(120, until: idle), "150 changed files all finish")
        let wrong = q.items.filter { $0.state == .done }
        check(wrong.isEmpty, "every one is refused, none unpacks to something else (\(wrong.count) got through)")
        check(listing() == before, "and they leave nothing behind")
        snap()

        // A small file that holds more than the disk has room for.
        q.clearFinished()
        q.into = tiny
        q.add([file("thirty megabytes.pith")])
        check(spin(60, until: idle) && q.items[0].state == .failed && q.items[0].message.contains("MB"), "30 MB into an 8 MB disk is refused before it starts: \(q.items[0].message)")
        check((try! fm.contentsOfDirectory(atPath: tiny.path)).filter { !$0.hasPrefix(".") }.isEmpty, "and the small disk is still empty")
        q.into = nil
        snap()

        // Someone puts a file where ours is going, while we work.
        q.add([file("planted.pith")])
        let planted = spin(20) { (q.running?.part ?? 0) > 0.02 }
        try! Data("theirs".utf8).write(to: file("planted"))
        check(planted && spin(60, until: idle) && q.items[0].state == .failed, "a file planted at our name mid-job is not written over: \(q.items[0].message)")
        check((try? Data(contentsOf: file("planted"))) == Data("theirs".utf8), "it still holds what they put there")
        try! fm.removeItem(at: file("planted"))
        check(listing() == before, "and we left nothing half written")
        snap()

        // Odd names, and a folder with links that lead back into itself.
        q.clearFinished()
        let odd = before.filter { $0.hasPrefix("xxxx") || $0.hasPrefix("line") }
        q.add(odd.map(file) + [file("loop")])
        check(spin(60, until: idle), "odd names and a looping folder finish")
        check(item("loop")?.state == .done && item("loop")!.from == 6, "the loop is packed once, links kept as links")
        check(q.items.filter { $0.state == .failed }.allSatisfy { !$0.message.isEmpty }, "a name too long to add .pith to fails with a reason")
        snap()
        for i in q.items { if let s = i.saved { try? fm.removeItem(at: s) } }

        // The same file 300 times, then stop everything.
        q.clearFinished()
        q.add(Array(repeating: file("planted.pith"), count: 300))
        _ = spin(1.5) { false }
        snap()
        for i in q.items where i.state == .waiting { q.cancel(i.id) }
        if let r = q.running { q.cancel(r.id) }
        check(spin(30, until: idle), "300 drops, all stopped")
        _ = spin(0.5) { false }
        for i in q.items { if let s = i.saved { try? fm.removeItem(at: s) } }
        check(listing() == before, "and nothing is left behind")
        snap()
        q.shutDown()
        print(failures == 0 ? "ALL PASS" : "\(failures) FAILED")
        exit(failures == 0 ? 0 : 1)
    }
}
