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
    /// Files lent to us by another app, held open until the queue is through with them.
    @State private var held: Set<URL> = []

    var body: some View {
        VStack(spacing: 0) {
            top
            if !queue.items.isEmpty { list }
        }
        .frame(maxWidth: .infinity, maxHeight: .infinity)
        .background(Color.page.ignoresSafeArea())
        .fileImporter(isPresented: $choosing, allowedContentTypes: [.item, .folder], allowsMultipleSelection: true) { result in
            if case .success(let urls) = result { take(urls) }
        }
        .onOpenURL { if $0.isFileURL { take([$0]) } }
#if targetEnvironment(simulator)
        // For the store pictures (ios/shots.sh): -add <name> packs a file already in the app's folder.
        .onAppear {
            let args = CommandLine.arguments
            let folder = FileManager.default.urls(for: .documentDirectory, in: .userDomainMask)[0]
            take(zip(args, args.dropFirst()).compactMap { $0 == "-add" ? folder.appendingPathComponent($1) : nil })
        }
#endif
        .onReceive(queue.$items) { letGo($0); tellWatch($0) }
    }

    private var top: some View {
        VStack(spacing: 0) {
            Slice(part: queue.running?.part)
                .frame(width: queue.items.isEmpty ? 176 : 112, height: queue.items.isEmpty ? 176 : 112)
            Text(title).font(.system(size: queue.items.isEmpty ? 24 : 17, weight: .bold))
                .lineLimit(1).truncationMode(.middle).padding(.top, queue.items.isEmpty ? 24 : 16)
            if queue.items.isEmpty {
                Text("Choose a .pith file to unpack it again.\nResults are saved in the Files app, in the Pith folder.")
                    .multilineTextAlignment(.center).lineSpacing(3).foregroundColor(.second).padding(.top, 8)
            }
            Button { choosing = true } label: {
                Text("Choose Files").fontWeight(.semibold).foregroundColor(Color(0xffffff, 0x000000))
                    .padding(.horizontal, 24).frame(height: 48)
                    .background(Capsule().fill(Color(0x000000, 0xffffff)))
            }
            .padding(.top, queue.items.isEmpty ? 24 : 16)
            // Packs text about 9 percent smaller, and takes about ten times as long.
            Toggle("Smallest", isOn: $queue.smallest).tint(.accent).fixedSize().padding(.top, 16)
        }
        .padding(24)
        .frame(maxWidth: .infinity, maxHeight: queue.items.isEmpty ? .infinity : nil)
    }

    private var title: String {
        if let r = queue.running { return (r.unpacks ? "Unpacking " : "Packing ") + r.url.lastPathComponent }
        return queue.items.isEmpty ? "Choose a file or a folder" : "Choose another"
    }

    private var list: some View {
        VStack(spacing: 0) {
            Divider()
            ScrollView {
                LazyVStack(spacing: 0) {
                    ForEach(queue.items) { item in
                        PhoneRow(item: item)
                        Divider().padding(.leading, 16)
                    }
                }
            }
            if queue.hasFinished {
                Divider()
                Button("Clear") { queue.clearFinished() }.tint(.accent).frame(height: 44)
            }
        }
        .frame(maxHeight: .infinity)
    }

    @MainActor private func take(_ urls: [URL]) {
        // An app here may not write beside a file it was handed, so results go in its own folder.
        queue.into = FileManager.default.urls(for: .documentDirectory, in: .userDomainMask).first
        for url in urls where !held.contains(url) {
            if url.startAccessingSecurityScopedResource() { held.insert(url) }
        }
        queue.add(urls)
    }

    /// The watch lists the files just packed or unpacked.
    private func tellWatch(_ items: [Item]) {
        let done = items.filter { $0.state == .done }
        guard !done.isEmpty else { return }
        WatchLink.shared.send(summary: done.count == 1 ? "1 file done" : "\(done.count) files done",
                              rows: done.reversed().map { ["title": $0.saved?.lastPathComponent ?? $0.url.lastPathComponent, "detail": $0.detail] })
    }

    private func letGo(_ items: [Item]) {
        for url in held where !items.contains(where: { $0.url == url && ($0.state == .waiting || $0.state == .running) }) {
            url.stopAccessingSecurityScopedResource()
            held.remove(url)
        }
    }
}

struct PhoneRow: View {
    let item: Item
    @EnvironmentObject var queue: Queue

    var body: some View {
        HStack(spacing: 12) {
            VStack(alignment: .leading, spacing: 4) {
                Text(item.saved?.lastPathComponent ?? item.url.lastPathComponent)
                    .fontWeight(.medium).lineLimit(1).truncationMode(.middle)
                if item.state == .running {
                    MiddleBar(part: item.part).frame(height: 16)
                } else {
                    Text(item.detail).font(.callout).monospacedDigit().foregroundColor(.second)
                        .fixedSize(horizontal: false, vertical: true)
                }
            }
            Spacer(minLength: 8)
            if item.state == .done && item.smaller {
                Text("\(item.ratio, specifier: "%.2f")x").fontWeight(.semibold).monospacedDigit().foregroundColor(.accent)
                    .accessibilityLabel("\(item.ratio, specifier: "%.2f") times smaller")
            }
            if let saved = item.saved {
                ShareLink(item: saved) { icon("square.and.arrow.up") }.accessibilityLabel("Share")
            } else {
                Button { queue.cancel(item.id) } label: { icon("xmark") }
                    .accessibilityLabel(item.state == .running ? "Stop" : "Remove")
            }
        }
        .padding(.horizontal, 16).padding(.vertical, 10)
        .frame(minHeight: 64)
    }

    private func icon(_ name: String) -> some View {
        Image(systemName: name).foregroundColor(.second).frame(width: 44, height: 44).contentShape(Rectangle())
    }
}
