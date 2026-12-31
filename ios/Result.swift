// One finished file: what it was, what it is now, and the two ways to take it somewhere.
import QuickLook
import QuickLookThumbnailing
import SwiftUI

extension Item {
    /// "2.8 MB to 500 KB".
    var sizes: String { "\(Self.size(from)) to \(Self.size(to))" }
    /// "82% smaller", rounded down so it never claims too much.
    var verdict: String {
        if unpacks { return "Unpacked" }
        guard smaller else { return "Already as small as it gets" }
        let percent = Int(Double(from - to) / Double(from) * 100)
        return percent < 1 ? "Under 1% smaller" : "\(percent)% smaller"
    }
    var isFolder: Bool { (try? (unpacks ? saved ?? url : url).resourceValues(forKeys: [.isDirectoryKey]))?.isDirectory == true }
    static func size(_ bytes: UInt64) -> String { Int64(clamping: bytes).formatted(.byteCount(style: .file)) }
}

/// Opens a packed file into a temporary folder, so the After picture is what really comes out of it.
@MainActor final class Peek: ObservableObject {
    enum State { case idle, working, ready(URL, same: Bool), failed }
    @Published private(set) var state = State.idle
    private let folder = FileManager.default.temporaryDirectory.appendingPathComponent("peek-" + UUID().uuidString)

    /// Stops, and leaves nothing behind, when the task around it is cancelled.
    func open(_ packed: URL, original: URL) async {
        guard case .idle = state else { return }
        state = .working
        do {
            // Two jobs at once could run a phone out of memory, so the queue goes first.
            while Queue.shared.running != nil { try await Task.sleep(nanoseconds: 200_000_000) }
            try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
            guard let job = pith_start(packed.path, 0, folder.path) else { state = .failed; return }
            defer { Task.detached { pith_free(job) } }  // it waits for the thread to stop, so not on the main one
            while pith_finished(job) == 0 { try await Task.sleep(nanoseconds: 50_000_000) }
            guard String(cString: pith_error(job)).isEmpty else { state = .failed; return }
            let out = URL(fileURLWithPath: String(cString: pith_saved(job)))
            let same = await Task.detached { FileManager.default.contentsEqual(atPath: out.path, andPath: original.path) }.value
            try Task.checkCancellation()
            state = .ready(out, same: same)
        } catch is CancellationError {
            state = .idle
        } catch {
            state = .failed
        }
    }

    /// Not when the screen goes away: the full preview covers it while still showing the file.
    deinit { try? FileManager.default.removeItem(at: folder) }
}

struct ResultView: View {
    let item: Item
    @StateObject private var peek = Peek()
    @State private var looking: URL?
    @State private var saving = false
    @State private var wanted = false
    @Environment(\.dismiss) private var dismiss
    @Environment(\.dynamicTypeSize) private var type

    /// A bigger file is opened only when asked, because it takes a while and needs the room.
    private var opens: Bool { !item.unpacks && !item.isFolder && (wanted || item.from <= 50_000_000) }

    var body: some View {
        NavigationStack {
            ScrollView {
                VStack(spacing: 24) {
                    VStack(spacing: 4) {
                        Text(item.verdict).font(.title.bold()).multilineTextAlignment(.center)
                        if !item.message.isEmpty {
                            Text(item.message).font(.callout).foregroundColor(.second).multilineTextAlignment(.center)
                        }
                    }
                    cards
                    if let note { Text(note).font(.callout).foregroundColor(.second).multilineTextAlignment(.center) }
                }
                .padding(24).frame(maxWidth: 640).frame(maxWidth: .infinity)
            }
            .background(Color.page.ignoresSafeArea())
            .safeAreaInset(edge: .bottom) { actions }
            .navigationTitle(item.url.lastPathComponent).navigationBarTitleDisplayMode(.inline)
            .toolbar { ToolbarItem(placement: .confirmationAction) { Button("Done") { dismiss() }.tint(.accent) } }
        }
        .quickLookPreview($looking)
        .sheet(isPresented: $saving) { if let saved = item.saved { SaveCopy(url: saved).ignoresSafeArea() } }
        .task(id: opens) { if opens, let saved = item.saved { await peek.open(saved, original: item.url) } }
    }

    @ViewBuilder private var cards: some View {
        // At the largest text sizes the two stack, so nothing is cut.
        let layout = type.isAccessibilitySize ? AnyLayout(VStackLayout(spacing: 12)) : AnyLayout(HStackLayout(spacing: 12))
        layout {
            Card(title: "Before", size: item.from, picture: item.url, busy: false,
                 action: item.unpacks || item.isFolder ? nil : { looking = item.url })
            Card(title: "After", size: item.to, picture: after, busy: busy, action: afterAction)
        }
    }

    private var after: URL? {
        if item.unpacks || item.isFolder { return item.saved }
        if case .ready(let url, _) = peek.state { return url }
        return nil
    }
    private var busy: Bool { if case .working = peek.state { return true } else { return false } }
    private var afterAction: (() -> Void)? {
        if item.isFolder { return nil }
        if let after { return { looking = after } }
        return opens ? nil : { wanted = true }
    }

    private var note: String? {
        if item.unpacks { return item.isFolder ? nil : "Tap After to look at it." }
        if item.isFolder { return "The original folder is untouched." }
        switch peek.state {
        case .idle: return opens ? nil : "Tap After to open the packed file and compare."
        case .working: return "Opening the packed file to compare."
        case .failed: return "The packed file could not be opened here to compare."
        case .ready(_, let same):
            return same ? "After was opened from the packed file. Every byte is the same. Tap either one to look closer."
                        : "After was opened from the packed file. Tap either one to look closer."
        }
    }

    private var actions: some View {
        VStack(spacing: 8) {
            Button { saving = true } label: { Text("Save to Files").wide(filled: true) }
            if let saved = item.saved { ShareLink(item: saved) { Text("Share").wide(filled: false) } }
            Text("Pith keeps a copy too, in its own folder in Files.")
                .font(.footnote).foregroundColor(.second).multilineTextAlignment(.center).padding(.top, 4)
        }
        .padding(.horizontal, 24).padding(.vertical, 12).frame(maxWidth: 640).frame(maxWidth: .infinity)
        .background(Color.page.ignoresSafeArea())
    }
}

/// Before or After: a picture of the file with its size.
private struct Card: View {
    let title: String
    let size: UInt64
    let picture: URL?
    let busy: Bool
    let action: (() -> Void)?

    var body: some View {
        Button { action?() } label: {
            VStack(spacing: 8) {
                Text(title).font(.subheadline.weight(.semibold)).foregroundColor(.second)
                ZStack {
                    if let picture { Thumbnail(url: picture) }
                    else if busy { ProgressView() }
                    else { Image(systemName: "eye").font(.title).foregroundColor(.second) }
                }
                .frame(height: 160).frame(maxWidth: .infinity)
                Text(Item.size(size)).font(.title3.weight(.semibold)).monospacedDigit().foregroundColor(.primary)
            }
            .padding(12).frame(maxWidth: .infinity)
            .background(RoundedRectangle(cornerRadius: 14).fill(Color.card))
        }
        .buttonStyle(.plain).allowsHitTesting(action != nil)
        .accessibilityElement(children: .ignore)
        .accessibilityLabel("\(title), \(Item.size(size))")
        .accessibilityHint(action == nil ? "" : "Opens a preview")
        .accessibilityAddTraits(action == nil ? [] : .isButton)
        .accessibilityAction { action?() }
    }
}

/// The picture the Files app would show, or the file's icon when there is none.
private struct Thumbnail: View {
    let url: URL
    @State private var image: UIImage?
    @Environment(\.displayScale) private var scale

    var body: some View {
        Group {
            if let image { Image(uiImage: image).resizable().scaledToFit() }
            else { Image(systemName: "doc").font(.largeTitle).foregroundColor(.second) }
        }
        .task(id: url) {
            let ask = QLThumbnailGenerator.Request(fileAt: url, size: CGSize(width: 240, height: 160), scale: scale, representationTypes: .all)
            image = try? await QLThumbnailGenerator.shared.generateBestRepresentation(for: ask).uiImage
        }
    }
}

/// The system's own "where should this go" screen.
private struct SaveCopy: UIViewControllerRepresentable {
    let url: URL
    func makeUIViewController(context: Context) -> UIDocumentPickerViewController {
        UIDocumentPickerViewController(forExporting: [url], asCopy: true)
    }
    func updateUIViewController(_ controller: UIDocumentPickerViewController, context: Context) {}
}

extension View {
    /// The 48 point capsule from the brand kit, black when it is the main one.
    func wide(filled: Bool) -> some View {
        fontWeight(.semibold).foregroundColor(filled ? Color(0xffffff, 0x000000) : .primary)
            .frame(maxWidth: .infinity, minHeight: 48)
            .background(Capsule().fill(filled ? Color(0x000000, 0xffffff) : Color.card))
    }
}
