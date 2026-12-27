// Draws an SVG page to a see-through PNG, at exactly the size asked for.
// swiftc -O tools/raster.swift -o build/raster && build/raster <in.svg> <out.png> <width> <height> [<in> <out> <w> <h> ...]
import WebKit

final class Raster: NSObject, WKNavigationDelegate {
    var jobs: [[String]], view: WKWebView!, window: NSWindow!
    init(_ a: [String]) { jobs = stride(from: 0, to: a.count - 3, by: 4).map { Array(a[$0..<$0 + 4]) } }
    func next() {
        guard let j = jobs.first else { exit(0) }
        let w = Double(j[2])!, h = Double(j[3])!, s = NSScreen.main?.backingScaleFactor ?? 1
        let frame = NSRect(x: 0, y: 0, width: w / s, height: h / s)
        view = WKWebView(frame: frame); view.setValue(false, forKey: "drawsBackground"); view.navigationDelegate = self
        window = NSWindow(contentRect: frame, styleMask: [.borderless], backing: .buffered, defer: false); window.isOpaque = false; window.backgroundColor = .clear
        window.contentView = view
        let svg = try! String(contentsOfFile: j[0], encoding: .utf8)
        view.loadHTMLString("<style>html,body{margin:0;background:transparent;overflow:hidden}svg{display:block;width:100vw;height:100vh}</style>" + svg, baseURL: nil)
    }
    func webView(_ v: WKWebView, didFinish n: WKNavigation!) {
        let c = WKSnapshotConfiguration(); c.afterScreenUpdates = false
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.4) { v.takeSnapshot(with: c) { [self] i, e in
            guard let i, let g = i.cgImage(forProposedRect: nil, context: nil, hints: nil) else { print("FAIL", e as Any); exit(1) }
            let j = jobs.removeFirst()
            try! NSBitmapImageRep(cgImage: g).representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: j[1]))
            print(j[1], g.width, g.height); next()
        } }
    }
}
let app = NSApplication.shared; app.setActivationPolicy(.prohibited)
let r = Raster(Array(CommandLine.arguments.dropFirst())); r.next(); app.run()
