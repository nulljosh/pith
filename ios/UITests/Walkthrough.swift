import XCTest

// Drives the real app, tap by tap, while the simulator's screen is recorded for App Review.
final class Walkthrough: XCTestCase {
    let app = XCUIApplication()

    func pause(_ s: Double = 1.5) { Thread.sleep(forTimeInterval: s) }
    func note(_ what: String) { print("STEP \(Date().timeIntervalSince1970) \(what)") }
    func tap(_ e: XCUIElement) {
        if e.isHittable { e.tap() } else { e.coordinate(withNormalizedOffset: CGVector(dx: 0.5, dy: 0.5)).tap() }
    }
    @discardableResult func step(_ name: String, _ e: XCUIElement, wait: Double = 12) -> Bool {
        let there = e.waitForExistence(timeout: wait)
        note((there ? "ok   " : "MISS ") + name)
        if there { tap(e) } else { print(app.debugDescription); XCTFail(name) }
        pause()
        return there
    }
    func named(_ start: String) -> NSPredicate { NSPredicate(format: "label BEGINSWITH %@ OR identifier BEGINSWITH %@", start, start) }

    // In the system file picker: go to the app's own folder if the file is not already on screen.
    func choose(_ files: [String]) {
        step("Choose Files", app.buttons["Choose Files"])
        pause(1)
        let first = app.cells.matching(named(files[0])).firstMatch
        if !first.waitForExistence(timeout: 5) {
            let browse = app.buttons["Browse"].firstMatch
            if browse.waitForExistence(timeout: 4) { tap(browse); pause() }
            for place in ["On My iPhone", "Pith"] where !first.exists {
                let spot = app.cells.matching(named(place)).firstMatch
                if spot.waitForExistence(timeout: 4) { note("ok   " + place); tap(spot); pause() }
            }
        }
        for f in files { step("pick " + f, app.cells.matching(named(f)).firstMatch) }
        let open = app.buttons["Open"].firstMatch
        if open.waitForExistence(timeout: 3) { note("ok   Open"); tap(open); pause() }
    }

    func testWalkthrough() {
        continueAfterFailure = true
        note("launch")
        app.launch()
        pause(4)
        choose(["alice", "orange"])                       // pack a text and a picture
        pause(6)
        if step("Share the packed file", app.buttons.matching(named("Share")).firstMatch, wait: 60) {
            pause(2)
            let close = app.buttons["Close"].firstMatch
            if close.waitForExistence(timeout: 4) { tap(close) } else { app.swipeDown(velocity: .fast) }
            pause(2)
        }
        choose(["march"])                                 // a .pith file unpacks to the original
        pause(6)
        step("Smallest", app.switches.matching(named("Smallest")).firstMatch)
        choose(["alice"])
        pause(8)
        step("Clear", app.buttons["Clear"], wait: 60)
        pause(3)
    }
}
