import SwiftUI

final class Delegate: NSObject, NSApplicationDelegate {
    func application(_ app: NSApplication, open urls: [URL]) {
        Queue.shared.add(urls.filter(\.isFileURL))
    }
    func applicationShouldTerminateAfterLastWindowClosed(_ app: NSApplication) -> Bool { true }
    func applicationWillTerminate(_ note: Notification) { Queue.shared.shutDown() }
}

@main struct PithApp: App {
    @NSApplicationDelegateAdaptor(Delegate.self) var delegate

    var body: some Scene {
        Window("Pith", id: "main") {
            RootView().environmentObject(Queue.shared)
        }
        .defaultSize(width: 440, height: 560)
        .commands {
            CommandGroup(replacing: .newItem) {
                Button("Open\u{2026}") { choose() }.keyboardShortcut("o")
            }
            CommandGroup(replacing: .help) {
                Link("Pith Help", destination: URL(string: "https://github.com/nulljosh/pith/blob/main/docs/usage.md")!)
            }
        }
    }
}
