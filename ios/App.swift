// Pith on iPhone and iPad: the Mac app's queue and marks, with screens for touch.
import SwiftUI
import UniformTypeIdentifiers

@main struct PithApp: App {
    init() { _ = WatchLink.shared }

    var body: some Scene {
        WindowGroup {
            PhoneView().environmentObject(Queue.shared)
        }
    }
}

struct PhoneView: View {
    @EnvironmentObject var queue: Queue
    @State private var choosing = false
    /// The finished file whose Before and After are on screen.
    @State private var opened: Item?
    /// A file chosen on its own: its result opens by itself.
    @State private var only: UUID?
    /// Files lent to us by another app, held open while they are in the list, so Before can be shown.
    @State private var held: Set<URL> = []

    var body: some View {
        NavigationStack {
            Group {
                if queue.items.isEmpty { welcome } else { list }
            }
            .frame(maxWidth: .infinity, maxHeight: .infinity)
            .background(Color.page.ignoresSafeArea())
            .navigationTitle(queue.items.isEmpty ? "" : "Files").navigationBarTitleDisplayMode(.inline)
            .toolbar {
                if queue.hasFinished {
                    ToolbarItem(placement: .primaryAction) { Button("Clear") { queue.clearFinished() }.tint(.accent) }
                }
            }
        }
        .fileImporter(isPresented: $choosing, allowedContentTypes: [.item, .folder], allowsMultipleSelection: true) { result in
            if case .success(let urls) = result { take(urls) }
        }
        .sheet(item: $opened) { ResultView(item: $0) }
        .onOpenURL { if $0.isFileURL { take([$0]) } }
#if targetEnvironment(simulator)
        // For the store pictures (ios/shots.sh) and ios/uitests: -add packs a file in the app's folder, or at a full path.
        .onAppear {
            let args = CommandLine.arguments
            let folder = FileManager.default.urls(for: .documentDirectory, in: .userDomainMask)[0]
            take(zip(args, args.dropFirst()).compactMap { $0 != "-add" ? nil : $1.hasPrefix("/") ? URL(fileURLWithPath: $1) : folder.appendingPathComponent($1) })
        }
#endif
        .onReceive(queue.$items) { items in
            letGo(items)
            tellWatch(items)
            if let done = items.first(where: { $0.id == only && $0.state == .done }) {
                only = nil
                opened = done
            }
        }
    }

    private var welcome: some View {
        GeometryReader { room in ScrollView {
            VStack(spacing: 0) {
                Slice().frame(width: 176, height: 176)
                Text("Make a file smaller").font(.title2.bold()).padding(.top, 24)
                Text("Choose a file or a folder and Pith packs it. Choose a .pith file to get the original back.")
                    .multilineTextAlignment(.center).lineSpacing(3).foregroundColor(.second).padding(.top, 8)
                choose.padding(.top, 24)
                smallest.padding(.top, 24)
            }
            .padding(24).frame(maxWidth: 440).frame(maxWidth: .infinity, minHeight: room.size.height)
        } }
    }

    private var choose: some View {
        Button { choosing = true } label: { Text(queue.items.isEmpty ? "Choose Files" : "Choose More Files").wide(filled: true) }
    }

    private var smallest: some View {
        Toggle(isOn: $queue.smallest) {
            VStack(alignment: .leading, spacing: 2) {
                Text("Squeeze harder")
                Text("A bit smaller, but about ten times slower.").font(.footnote).foregroundColor(.second)
            }
        }
        .tint(.accent)
    }

    private var list: some View {
        ScrollView {
            LazyVStack(spacing: 0) {
                ForEach(queue.items) { item in
                    PhoneRow(item: item) { opened = item }
                    Divider().padding(.leading, 16)
                }
            }
        }
        .safeAreaInset(edge: .bottom) {
            VStack(spacing: 16) {
                smallest
                choose
            }
            .padding(.horizontal, 24).padding(.vertical, 12).frame(maxWidth: 640).frame(maxWidth: .infinity)
            .background(Color.page.ignoresSafeArea())
        }
    }

    @MainActor private func take(_ urls: [URL]) {
        // An app here may not write beside a file it was handed, so results go in its own folder.
        queue.into = FileManager.default.urls(for: .documentDirectory, in: .userDomainMask).first
        for url in urls where !held.contains(url) {
            if url.startAccessingSecurityScopedResource() { held.insert(url) }
        }
        queue.add(urls)
        only = urls.count == 1 ? queue.items.first?.id : nil
    }

    /// The watch lists the files just packed or unpacked.
    private func tellWatch(_ items: [Item]) {
        let done = items.filter { $0.state == .done }
        guard !done.isEmpty else { return }
        WatchLink.shared.send(summary: done.count == 1 ? "1 file done" : "\(done.count) files done",
                              rows: done.reversed().map { ["title": $0.saved?.lastPathComponent ?? $0.url.lastPathComponent, "detail": $0.detail] })
    }

    private func letGo(_ items: [Item]) {
        for url in held where !items.contains(where: { $0.url == url }) {
            url.stopAccessingSecurityScopedResource()
            held.remove(url)
        }
    }
}

struct PhoneRow: View {
    let item: Item
    let open: () -> Void
    @EnvironmentObject var queue: Queue

    var body: some View {
        if item.state == .done {
            Button(action: open) {
                HStack(spacing: 12) {
                    words
                    Image(systemName: "chevron.right").font(.footnote.weight(.semibold)).foregroundColor(.second).accessibilityHidden(true)
                }
                .padding(16).contentShape(Rectangle())
            }
            .buttonStyle(.plain).accessibilityHint("Shows before and after")
        } else {
            HStack(spacing: 12) {
                words
                Button { queue.cancel(item.id) } label: {
                    Image(systemName: "xmark").foregroundColor(.second).frame(width: 44, height: 44).contentShape(Rectangle())
                }
                .accessibilityLabel(item.state == .running ? "Stop" : "Remove")
            }
            .padding(.leading, 16).padding(.trailing, 4).padding(.vertical, 10)
        }
    }

    private var words: some View {
        VStack(alignment: .leading, spacing: 4) {
            Text(item.url.lastPathComponent).fontWeight(.medium).lineLimit(1).truncationMode(.middle)
            switch item.state {
            case .running:
                MiddleBar(part: item.part).frame(height: 16)
                    .accessibilityElement().accessibilityLabel(item.unpacks ? "Unpacking" : "Packing")
                    .accessibilityValue("\(Int(item.part * 100)) percent")
            case .done:
                Text(item.verdict).font(.callout.weight(.semibold)).foregroundColor(.accent)
                Text(item.sizes).font(.callout).monospacedDigit().foregroundColor(.second)
            default:
                Text(item.detail).font(.callout).foregroundColor(.second).fixedSize(horizontal: false, vertical: true)
            }
        }
        .frame(maxWidth: .infinity, alignment: .leading)
    }
}
