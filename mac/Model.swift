import SwiftUI

/// One dropped file or folder, from waiting to done.
struct Item: Identifiable {
    enum State { case waiting, running, done, failed }
    let id = UUID()
    let url: URL
    let unpacks: Bool
    var state = State.waiting
    var part = 0.0
    var message = ""
    var saved: URL?
    var from: UInt64 = 0
    var to: UInt64 = 0

    init(url: URL) {
        self.url = url
        unpacks = pith_is_packed(url.path) != 0
    }
    var ratio: Double { Double(max(from, to)) / Double(max(1, min(from, to))) }
    /// True when the result is the smaller file, or an unpacked one.
    var smaller: Bool { to < from }
    /// The line under the name. Empty while it runs, when a bar is shown instead.
    var detail: String {
        switch state {
        case .waiting: return "Waiting"
        case .running: return ""
        case .failed: return message
        case .done:
            let sizes = "\(from.formatted()) to \(to.formatted()) bytes"
            let more = message.isEmpty ? "" : ", " + message
            if unpacks { return sizes + ", checksum matches" + more }
            return (smaller ? sizes : sizes + ", already as small as it gets") + more
        }
    }
}

/// The queue. One file runs at a time, because each one uses every core.
@MainActor final class Queue: ObservableObject {
    static let shared = Queue()
    @Published private(set) var items: [Item] = []
    /// Pack for the smallest file, about ten times slower.
    @Published var smallest = UserDefaults.standard.bool(forKey: "smallest") {
        didSet { UserDefaults.standard.set(smallest, forKey: "smallest") }
    }
    /// Where results go, or nil for beside the original. The App Store build runs in a sandbox and may not
    /// write next to a file it was handed, so it saves in Downloads.
    var into: URL? = Queue.sandboxed ? FileManager.default.urls(for: .downloadsDirectory, in: .userDomainMask).first : nil
    static let sandboxed = ProcessInfo.processInfo.environment["APP_SANDBOX_CONTAINER_ID"] != nil
    private var job: OpaquePointer?
    private var current: UUID?
    private var timer: Timer?

    var running: Item? { items.first { $0.id == current } }
    var hasFinished: Bool { items.contains { $0.state == .done || $0.state == .failed } }

    func add(_ urls: [URL]) {
        let new = urls.map { url in
            var item = Item(url: url)
            if !FileManager.default.fileExists(atPath: url.path) {
                item.state = .failed
                item.message = "This is not there any more."
            }
            return item
        }
        // All in one go: the iPhone app lets go of any file it holds that is not in the list.
        items.insert(contentsOf: new.reversed(), at: 0)
        next()
    }

    func cancel(_ id: UUID) {
        if id == current, let job { pith_stop(job) } else { items.removeAll { $0.id == id } }
    }

    func clearFinished() { items.removeAll { $0.state == .done || $0.state == .failed } }

    private func next() {
        guard job == nil, let i = items.lastIndex(where: { $0.state == .waiting }) else { return }
        items[i].state = .running
        current = items[i].id
        job = pith_start(items[i].url.path, smallest ? 1 : 0, into?.path ?? "")
        let t = Timer(timeInterval: 1.0 / 30, repeats: true) { _ in
            Task { @MainActor in Queue.shared.tick() }
        }
        RunLoop.main.add(t, forMode: .common)
        timer = t
    }

    private func tick() {
        guard let job, let i = items.firstIndex(where: { $0.id == current }) else { return }
        guard pith_finished(job) != 0 else {
            items[i].part = pith_part(job)
            return
        }
        timer?.invalidate()
        let error = String(cString: pith_error(job))
        var item = items[i]
        item.state = error.isEmpty ? .done : .failed
        item.part = 1
        item.message = error.isEmpty ? String(cString: pith_note(job)) : Self.plain(error)
        item.from = pith_in_size(job)
        item.to = pith_out_size(job)
        if error.isEmpty { item.saved = URL(fileURLWithPath: String(cString: pith_saved(job))) }
        items[i] = item  // in one go, so nobody sees it done without its sizes
        pith_free(job)
        self.job = nil
        current = nil
        next()
    }

    /// The codec's own words, put the way a person would say them.
    private static func plain(_ error: String) -> String {
        switch error {
        case "corrupt block", "truncated input", "checksum mismatch", "extra bytes after the end":
            return "This file is damaged, so nothing was unpacked."
        case "this folder is damaged": return "This folder is damaged, so nothing was unpacked."
        case "not a pith file": return "This is not a Pith file."
        case "packed by a different version of pith": return "This file was made by a different version of Pith."
        default:
            // A path is long and says little: the name is enough.
            var e = error
            func short(_ path: Substring) -> String {
                let name = (String(path) as NSString).lastPathComponent.filter { !$0.isNewline }
                return name.count > 40 ? name.prefix(38) + "\u{2026}" : name
            }
            for lead in ["cannot open ", "cannot write ", "cannot read all of ", "cannot read ", "cannot finish writing "] where e.hasPrefix(lead) {
                e = lead + short(e.dropFirst(lead.count))
                break
            }
            if e.hasSuffix(" is already there") { e = short(e.dropLast(17)) + " is already there" }
            return e.prefix(1).uppercased() + e.dropFirst() + "."
        }
    }

    /// Stop whatever is running before the app goes away. Nothing half written is left.
    func shutDown() {
        timer?.invalidate()
        if let job { pith_free(job) }
        job = nil
    }
}
