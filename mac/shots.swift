// App Store pictures: the real views, drawn offscreen, on a plain 2560x1600 page.
// Run by mac/shots.sh: shots <work folder> <picture folder>
import SwiftUI

@MainActor func spin(_ seconds: Double, until done: () -> Bool) {
    let end = Date().addingTimeInterval(seconds)
    while Date() < end && !done() { RunLoop.main.run(until: Date().addingTimeInterval(0.02)) }
}

@main struct Shots {
    @MainActor static func main() {
        NSApplication.shared.setActivationPolicy(.prohibited)
        let work = URL(fileURLWithPath: CommandLine.arguments[1]), out = CommandLine.arguments[2]
        let q = Queue.shared
        let host = NSHostingView(rootView: RootView().environmentObject(q))
        let window = NSWindow(contentRect: NSRect(x: 0, y: 0, width: 440, height: 560), styleMask: [.titled], backing: .buffered, defer: false)
        window.contentView = host

        func render(_ dark: Bool) -> NSImage {
            let a = NSAppearance(named: dark ? .darkAqua : .aqua)!
            NSApp.appearance = a; window.appearance = a; host.appearance = a
            window.setContentSize(NSSize(width: 440, height: 560))
            spin(0.4) { false }
            host.layoutSubtreeIfNeeded()
            let rep = host.bitmapImageRepForCachingDisplay(in: host.bounds)!
            a.performAsCurrentDrawingAppearance { host.cacheDisplay(in: host.bounds, to: rep) }
            let i = NSImage(size: host.bounds.size); i.addRepresentation(rep); return i
        }
        func page(_ name: String, _ title: String, _ sub: String, _ app: NSImage, dark: Bool = false) {
            let rep = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: 2560, pixelsHigh: 1600, bitsPerSample: 8,
                samplesPerPixel: 4, hasAlpha: true, isPlanar: false, colorSpaceName: .deviceRGB, bytesPerRow: 0, bitsPerPixel: 0)!
            NSGraphicsContext.saveGraphicsState()
            NSGraphicsContext.current = NSGraphicsContext(bitmapImageRep: rep)
            (dark ? NSColor.black : NSColor.white).setFill()
            NSRect(x: 0, y: 0, width: 2560, height: 1600).fill()
            let ink: NSColor = dark ? .white : .black
            let p = NSMutableParagraphStyle(); p.lineSpacing = 6
            (title as NSString).draw(in: NSRect(x: 180, y: 720, width: 1100, height: 380), withAttributes:
                [.font: NSFont.systemFont(ofSize: 112, weight: .bold), .foregroundColor: ink, .paragraphStyle: p, .kern: -2.4])
            (sub as NSString).draw(in: NSRect(x: 184, y: 400, width: 1040, height: 290), withAttributes:
                [.font: NSFont.systemFont(ofSize: 48, weight: .regular), .foregroundColor: ink.withAlphaComponent(0.62), .paragraphStyle: p])
            let r = NSRect(x: 1340, y: 100, width: 1100, height: 1400)
            let card = NSBezierPath(roundedRect: r, xRadius: 36, yRadius: 36)
            NSGraphicsContext.saveGraphicsState()
            let shadow = NSShadow(); shadow.shadowColor = NSColor.black.withAlphaComponent(dark ? 0.9 : 0.18)
            shadow.shadowBlurRadius = 70; shadow.shadowOffset = NSSize(width: 0, height: -24); shadow.set()
            (dark ? NSColor(white: 0.11, alpha: 1) : .white).setFill(); card.fill()
            NSGraphicsContext.restoreGraphicsState()
            card.addClip()
            app.draw(in: r, from: .zero, operation: .sourceOver, fraction: 1, respectFlipped: true, hints: [.interpolation: NSImageInterpolation.high.rawValue])
            NSColor.gray.withAlphaComponent(0.35).setStroke(); card.lineWidth = 3; card.stroke()
            NSGraphicsContext.restoreGraphicsState()
            // The store refuses a picture with an alpha channel, so it goes out through a context without one.
            let flat = CGContext(data: nil, width: 2560, height: 1600, bitsPerComponent: 8, bytesPerRow: 0,
                space: CGColorSpace(name: CGColorSpace.sRGB)!, bitmapInfo: CGImageAlphaInfo.noneSkipLast.rawValue)!
            flat.draw(rep.cgImage!, in: CGRect(x: 0, y: 0, width: 2560, height: 1600))
            try! NSBitmapImageRep(cgImage: flat.makeImage()!).representation(using: .png, properties: [:])!
                .write(to: URL(fileURLWithPath: "\(out)/\(name).png"))
            print("made \(name)")
        }
        func idle() -> Bool { q.running == nil && !q.items.contains { $0.state == .waiting } }
        func file(_ n: String) -> URL { work.appendingPathComponent(n) }

        q.smallest = false
        q.into = nil  // the words of the store build, but the files stay in the work folder
        let empty = render(false)
        let names = ["alice.txt", "kennedy.xls", "hohohorde.wasm", "wrench.stl", "orange.stl"]
        for n in names { q.add([file(n)]); spin(90, until: idle) }
        page("1-list", "Smaller files,\nnothing lost.", "Drop a file or a folder. Get it back later, byte for byte.", render(false))
        page("2-drop", "Just drop it\non the window.", "Files and whole folders. The original stays as it is.", empty)
        page("3-dark", "Made for 3D\nmodels, too.", "Our four test models pack to an eighth of their size.", render(true), dark: true)
        for i in q.items { if let s = i.saved { q.add([s]); spin(90, until: idle) } }
        page("4-back", "And back\nagain.", "Every unpacked file is checked before Pith calls it done.", render(false))
    }
}
