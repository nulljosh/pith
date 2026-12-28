// The moving picture of the app on the landing page: the real views, drawn
// offscreen while they pack, saved as a GIF in light and in dark.
// Run by mac/gif.sh: gif <work folder> <picture folder>
import SwiftUI
import ImageIO
import UniformTypeIdentifiers

@main struct Moving {
    @MainActor static func main() {
        NSApplication.shared.setActivationPolicy(.prohibited)
        let work = URL(fileURLWithPath: CommandLine.arguments[1]), out = CommandLine.arguments[2]
        let q = Queue.shared
        let host = NSHostingView(rootView: RootView().environmentObject(q))
        let window = NSWindow(contentRect: NSRect(x: 0, y: 0, width: 440, height: 560), styleMask: [.titled], backing: .buffered, defer: false)
        window.contentView = host
        let looks: [(NSAppearance.Name, String)] = [(.aqua, "light"), (.darkAqua, "dark")]
        var frames: [[(CGImage, Double)]] = [[], []]

        func wait(_ seconds: Double) { RunLoop.main.run(until: Date().addingTimeInterval(seconds)) }
        // One frame of each look, shown for `hold` seconds.
        func take(_ hold: Double) {
            for (i, look) in looks.enumerated() {
                let appearance = NSAppearance(named: look.0)!
                NSApp.appearance = appearance
                window.appearance = appearance
                host.appearance = appearance
                window.setContentSize(NSSize(width: 440, height: 560))
                wait(0.03)
                host.layoutSubtreeIfNeeded()
                let rep = host.bitmapImageRepForCachingDisplay(in: host.bounds)!
                appearance.performAsCurrentDrawingAppearance { host.cacheDisplay(in: host.bounds, to: rep) }
                frames[i].append((rep.cgImage!, hold))
            }
        }
        func idle() -> Bool { q.running == nil && !q.items.contains { $0.state == .waiting } }

        q.smallest = false
        q.into = nil
        wait(0.4)
        take(1.2)
        // Text, a song, a picture and film: one of each new thing.
        for name in ["alice.txt", "march.wav", "orange.bmp", "gertie.y4m"] {
            q.add([work.appendingPathComponent(name)])
            let end = Date().addingTimeInterval(120)
            repeat {
                take(0.12)
                wait(0.12)
            } while !idle() && Date() < end
            take(0.9)
        }
        take(3.0)

        for (i, look) in looks.enumerated() {
            let url = URL(fileURLWithPath: "\(out)/app-\(look.1).gif") as CFURL
            let gif = CGImageDestinationCreateWithURL(url, UTType.gif.identifier as CFString, frames[i].count, nil)!
            CGImageDestinationSetProperties(gif, [kCGImagePropertyGIFDictionary: [kCGImagePropertyGIFLoopCount: 0]] as CFDictionary)
            for (image, hold) in frames[i] {
                CGImageDestinationAddImage(gif, image, [kCGImagePropertyGIFDictionary: [kCGImagePropertyGIFUnclampedDelayTime: hold]] as CFDictionary)
            }
            guard CGImageDestinationFinalize(gif) else { fatalError("could not write \(look.1)") }
            print("made app-\(look.1).gif, \(frames[i].count) frames")
        }
    }
}
