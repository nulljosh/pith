#if os(iOS)
import WatchConnectivity

/// Hands the watch its latest rows. The newest set wins, so a watch that was away catches up later.
final class WatchLink: NSObject, WCSessionDelegate {
    static let shared = WatchLink()
    private let queue = DispatchQueue(label: "watch-link")
    private var latest: [String: Any]?

    private override init() {
        super.init()
        guard WCSession.isSupported() else { return }
        WCSession.default.delegate = self
        WCSession.default.activate()
    }

    func send(summary: String, rows: [[String: String]]) {
        queue.async {
            self.latest = ["summary": summary, "rows": Array(rows.prefix(25))]
            self.push()
        }
    }

    private func push() {
        guard WCSession.isSupported(), WCSession.default.activationState == .activated,
              WCSession.default.isWatchAppInstalled, let latest else { return }
        try? WCSession.default.updateApplicationContext(latest)
    }

    func session(_ session: WCSession, activationDidCompleteWith state: WCSessionActivationState, error: Error?) {
        queue.async { self.push() }
    }

    func sessionWatchStateDidChange(_ session: WCSession) {
        queue.async { self.push() }
    }

    func sessionDidBecomeInactive(_ session: WCSession) {}

    func sessionDidDeactivate(_ session: WCSession) {
        session.activate()
    }
}
#endif
