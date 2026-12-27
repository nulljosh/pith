import SwiftUI
import UniformTypeIdentifiers

extension Color {
    /// The brand colours, from brand/BRAND.md.
    init(_ light: UInt32, _ dark: UInt32) {
        self.init(nsColor: NSColor(name: nil) { look in
            let hex = look.bestMatch(from: [.aqua, .darkAqua]) == .darkAqua ? dark : light
            return NSColor(srgbRed: CGFloat(hex >> 16 & 255) / 255, green: CGFloat(hex >> 8 & 255) / 255,
                           blue: CGFloat(hex & 255) / 255, alpha: 1)
        })
    }
    static let accent = Color(0xbd4b00, 0xff9a3d)
    static let page = Color(0xffffff, 0x000000)
    static let card = Color(0xf5f5f7, 0x161719)
    static let second = Color(0x565b66, 0xa3a8b3)
    static let line = Color(0xe3e5e9, 0x2a2d33)
    static let peel = Color(0xff7a00, 0xff7a00)
}

/// The eight segments of the mark, in the same proportions as icon.svg.
struct Segments: Shape {
    func path(in r: CGRect) -> Path {
        let c = CGPoint(x: r.midX, y: r.midY), unit = r.width / 46
        var p = Path()
        for i in 0..<8 {
            let a = Double(i) * 45 - 90, inner = 4.6 * unit, outer = 17.2 * unit
            p.move(to: point(c, inner, a + 6))
            p.addLine(to: point(c, outer, a + 3.2))
            p.addArc(center: c, radius: outer, startAngle: .degrees(a + 3.2), endAngle: .degrees(a + 41.8), clockwise: false)
            p.addLine(to: point(c, inner, a + 39))
            p.addArc(center: c, radius: inner, startAngle: .degrees(a + 39), endAngle: .degrees(a + 6), clockwise: true)
            p.closeSubpath()
        }
        return p
    }
    private func point(_ c: CGPoint, _ radius: Double, _ degrees: Double) -> CGPoint {
        CGPoint(x: c.x + radius * cos(degrees * .pi / 180), y: c.y + radius * sin(degrees * .pi / 180))
    }
}

/// The slice. While a file is being worked on it fills with colour from the middle out.
struct Slice: View {
    var part: Double?

    var body: some View {
        GeometryReader { g in
            let size = min(g.size.width, g.size.height)
            let flesh = RadialGradient(colors: [Color(0xffd257, 0xffd257), Color(0xff9a1f, 0xff9a1f)], center: .center,
                                       startRadius: 0, endRadius: size * 0.38)
            ZStack {
                Circle().fill(Color.peel)
                Circle().fill(.white).padding(size * 0.0565)
                Segments().fill(Color(0xffe3bd, 0xffe3bd))
                Segments().fill(flesh).mask(Circle().scale(reveal))
            }
            .frame(width: size, height: size)
            .frame(maxWidth: .infinity, maxHeight: .infinity)
        }
        .accessibilityHidden(true)
    }
    /// Area, not radius, follows the progress.
    private var reveal: Double { part.map { max(0.1, 0.76 * $0.squareRoot()) } ?? 1 }
}

/// A bar that fills from the middle outwards.
struct MiddleBar: View {
    var part: Double
    var body: some View {
        GeometryReader { g in
            ZStack {
                Capsule().fill(Color.line)
                Capsule().fill(Color.peel).frame(width: max(4, g.size.width * part))
            }
        }
        .frame(height: 4)
    }
}

struct Row: View {
    let item: Item
    @EnvironmentObject var queue: Queue

    var body: some View {
        HStack(spacing: 12) {
            Image(nsImage: NSWorkspace.shared.icon(forFile: (item.saved ?? item.url).path))
                .resizable().frame(width: 32, height: 32).accessibilityHidden(true)
            VStack(alignment: .leading, spacing: 4) {
                Text(item.saved?.lastPathComponent ?? item.url.lastPathComponent)
                    .fontWeight(.medium).lineLimit(1).truncationMode(.middle)
                if item.state == .running {
                    MiddleBar(part: item.part).frame(height: 16)
                } else {
                    Text(detail).font(.callout).monospacedDigit().foregroundColor(.second)
                        .fixedSize(horizontal: false, vertical: true)
                }
            }
            Spacer(minLength: 8)
            if item.state == .done && item.smaller {
                Text("\(item.ratio, specifier: "%.2f")x").fontWeight(.semibold).monospacedDigit().foregroundColor(.accent)
                    .accessibilityLabel("\(item.ratio, specifier: "%.2f") times smaller")
            }
            button
        }
        .padding(.horizontal, 16).padding(.vertical, 10)
        .frame(minHeight: 56)
        .contentShape(Rectangle())
        .onTapGesture(count: 2) { show() }
    }

    private var detail: String {
        switch item.state {
        case .waiting: return "Waiting"
        case .running: return ""
        case .failed: return item.message
        case .done:
            let sizes = "\(item.from.formatted()) to \(item.to.formatted()) bytes"
            let more = item.message.isEmpty ? "" : ", " + item.message
            if item.unpacks { return sizes + ", checksum matches" + more }
            return (item.smaller ? sizes : sizes + ", already as small as it gets") + more
        }
    }

    @ViewBuilder private var button: some View {
        switch item.state {
        case .done: icon("magnifyingglass", "Show in Finder", show)
        case .running: icon("xmark", "Stop") { queue.cancel(item.id) }
        default: icon("xmark", "Remove") { queue.cancel(item.id) }
        }
    }
    private func icon(_ name: String, _ label: String, _ action: @escaping () -> Void) -> some View {
        Button(action: action) {
            Image(systemName: name).font(.system(size: 13, weight: .medium)).foregroundColor(.second)
                .frame(width: 28, height: 28).contentShape(Rectangle())
        }
        .buttonStyle(.plain).help(label).accessibilityLabel(label)
    }
    private func show() {
        if let saved = item.saved { NSWorkspace.shared.activateFileViewerSelecting([saved]) }
    }
}

struct RootView: View {
    @EnvironmentObject var queue: Queue
    @State private var over = false
    @Environment(\.accessibilityReduceMotion) private var still

    var body: some View {
        VStack(spacing: 0) {
            drop
            if !queue.items.isEmpty { list }
        }
        .frame(maxWidth: .infinity, maxHeight: .infinity)
        .background(Color.page.ignoresSafeArea())
        .onDrop(of: [.fileURL], isTargeted: $over, perform: take)
        .frame(minWidth: 400, minHeight: 440)
    }

    private var drop: some View {
        VStack(spacing: 0) {
            Slice(part: queue.running?.part)
                .frame(width: queue.items.isEmpty ? 176 : 112, height: queue.items.isEmpty ? 176 : 112)
                .scaleEffect(over && !still ? 1.08 : 1)
            Text(title).font(.system(size: queue.items.isEmpty ? 24 : 17, weight: .bold))
                .lineLimit(1).truncationMode(.middle).padding(.top, queue.items.isEmpty ? 24 : 16)
            if queue.items.isEmpty {
                Text("Drop a .pith file to unpack it again.\n" + (Queue.sandboxed ? "Results go to your Downloads folder." : "The original is always kept."))
                    .multilineTextAlignment(.center).lineSpacing(3).foregroundColor(.second).padding(.top, 8)
                Button("Choose Files") { choose() }
                    .buttonStyle(Capsuled()).padding(.top, 24)
                Smallest().padding(.top, 20)
            }
        }
        .padding(24)
        .frame(maxWidth: .infinity, maxHeight: queue.items.isEmpty ? .infinity : nil)
        .overlay(RoundedRectangle(cornerRadius: 14).strokeBorder(Color.accent, lineWidth: 2).padding(12).opacity(over ? 1 : 0))
        .animation(still ? nil : .spring(response: 0.3, dampingFraction: 0.7), value: over)
        .contentShape(Rectangle())
    }

    private var title: String {
        if let r = queue.running { return (r.unpacks ? "Unpacking " : "Packing ") + r.url.lastPathComponent }
        return queue.items.isEmpty ? "Drop a file or a folder" : "Drop another"
    }

    private var list: some View {
        VStack(spacing: 0) {
            Divider()
            ScrollView {
                LazyVStack(spacing: 0) {
                    ForEach(queue.items) { item in
                        Row(item: item)
                        Divider().padding(.leading, 60)
                    }
                }
            }
            Divider()
            HStack {
                Button("Choose Files") { choose() }
                Spacer()
                Smallest()
                Spacer()
                Button("Clear") { queue.clearFinished() }.disabled(!queue.hasFinished)
            }
            .buttonStyle(Quiet()).padding(12)
        }
        .frame(maxHeight: .infinity)
    }

    private func take(_ providers: [NSItemProvider]) -> Bool {
        for p in providers {
            _ = p.loadObject(ofClass: URL.self) { url, _ in
                if let url { DispatchQueue.main.async { queue.add([url]) } }
            }
        }
        return !providers.isEmpty
    }
}

/// The switch for the small mode.
struct Smallest: View {
    @EnvironmentObject var queue: Queue
    var body: some View {
        Toggle("Smallest", isOn: $queue.smallest).toggleStyle(.switch).controlSize(.mini).tint(.accent)
            .help("Packs text about 9 percent smaller. Takes about ten times as long.")
    }
}

@MainActor func choose() {
    let panel = NSOpenPanel()
    panel.allowsMultipleSelection = true
    panel.canChooseDirectories = true
    if panel.runModal() == .OK { Queue.shared.add(panel.urls) }
}

/// The second button: card grey, same shape.
struct Quiet: ButtonStyle {
    @Environment(\.isEnabled) private var on
    func makeBody(configuration: Configuration) -> some View {
        configuration.label.fontWeight(.medium).foregroundColor(on ? .primary : .second.opacity(0.6))
            .padding(.horizontal, 16).frame(height: 32)
            .background(Capsule().fill(Color.card)).opacity(configuration.isPressed ? 0.7 : 1)
            .contentShape(Capsule())
    }
}

/// The 48 point capsule from the brand kit, at Mac size.
struct Capsuled: ButtonStyle {
    func makeBody(configuration: Configuration) -> some View {
        configuration.label.fontWeight(.semibold).foregroundColor(Color(0xffffff, 0x000000))
            .padding(.horizontal, 20).frame(height: 36)
            .background(Capsule().fill(Color(0x000000, 0xffffff))).opacity(configuration.isPressed ? 0.8 : 1)
    }
}
