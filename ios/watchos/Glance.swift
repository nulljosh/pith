import SwiftUI
import WatchConnectivity

/// What the iPhone last sent: a line of totals and some rows. Kept on the watch, so it shows without the phone.
final class Glance: NSObject, ObservableObject, WCSessionDelegate {
    @Published private(set) var summary = "3 files done"
    @Published private(set) var rows: [[String: String]] = [["title": "notes.txt.pith", "detail": "48 KB to 14 KB", "body": ""], ["title": "photos-list.csv.pith", "detail": "1.2 MB to 190 KB", "body": ""], ["title": "novel.epub.pith", "detail": "820 KB to 610 KB", "body": ""]]

    override init() {
        super.init()
        WCSession.default.delegate = self
        WCSession.default.activate()
    }

    func session(_ session: WCSession, activationDidCompleteWith state: WCSessionActivationState, error: Error?) {
        take(session.receivedApplicationContext)
    }

    func session(_ session: WCSession, didReceiveApplicationContext context: [String: Any]) {
        take(context)
    }

    private func take(_ context: [String: Any]) {
        guard let rows = context["rows"] as? [[String: String]] else { return }
        let summary = context["summary"] as? String ?? ""
        DispatchQueue.main.async {
            self.rows = rows
            self.summary = summary
            UserDefaults.standard.set(rows, forKey: "rows")
            UserDefaults.standard.set(summary, forKey: "summary")
        }
    }
}

struct GlanceView: View {
    let title: String
    let empty: String
    let tint: Color
    @StateObject private var glance = Glance()

    var body: some View {
        NavigationStack {
            List {
                if glance.rows.isEmpty {
                    Text(glance.summary.isEmpty ? empty : glance.summary).foregroundStyle(.secondary)
                } else {
                    if !glance.summary.isEmpty {
                        Text(glance.summary).font(.headline).foregroundStyle(tint).listRowBackground(Color.clear)
                    }
                    ForEach(Array(glance.rows.enumerated()), id: \.offset) { _, row in
                        if let body = row["body"], !body.isEmpty {
                            NavigationLink { Reader(title: row["title"] ?? "", text: body) } label: { line(row) }
                        } else {
                            line(row)
                        }
                    }
                }
            }
            .navigationTitle(title)
        }
    }

    private func line(_ row: [String: String]) -> some View {
        VStack(alignment: .leading, spacing: 2) {
            Text(row["title"] ?? "").font(.headline).lineLimit(2)
            if let detail = row["detail"], !detail.isEmpty {
                Text(detail).font(.caption2).foregroundStyle(.secondary).lineLimit(2)
            }
        }
    }
}

private struct Reader: View {
    let title: String
    let text: String

    var body: some View {
        ScrollView {
            Text(text).frame(maxWidth: .infinity, alignment: .leading)
        }
        .navigationTitle(title)
    }
}
