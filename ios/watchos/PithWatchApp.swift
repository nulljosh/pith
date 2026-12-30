import SwiftUI

@main
struct PithWatchApp: App {
    var body: some Scene {
        WindowGroup {
            GlanceView(title: "Pith", empty: "Pack a file on your iPhone and it shows here.", tint: .orange)
        }
    }
}
