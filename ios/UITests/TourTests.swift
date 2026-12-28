import XCTest

/// The tour App Review asks for: Pith opened from the Home Screen, a file packed, shared and unpacked again.
/// It presses real buttons. `.github/workflows/record.yml` films it from "FILM FROM HERE" on.
final class TourTests: XCTestCase {
    let app = XCUIApplication(), home = XCUIApplication(bundleIdentifier: "com.apple.springboard")
    let slow = 90.0

    func look(_ s: Double = 2.5) { Thread.sleep(forTimeInterval: s) }
    func labelled(_ start: String) -> XCUIElement { app.descendants(matching: .any).matching(NSPredicate(format: "label BEGINSWITH %@", start)).firstMatch }
    func cell(_ start: String, with part: String = "") -> XCUIElement {
        app.cells.matching(NSPredicate(format: "label BEGINSWITH %@ AND (%@ == '' OR label CONTAINS %@)", start, part, part)).firstMatch
    }
    func press(_ e: XCUIElement, _ name: String) { XCTAssertTrue(e.waitForExistence(timeout: slow), "no \(name)"); e.tap(); look() }

    /// When a step fails, the log says what was on the screen, so the next try can be right.
    override func record(_ issue: XCTIssue) { print("ON SCREEN\n" + app.debugDescription.prefix(9000)); super.record(issue) }

    /// In the system's file picker: find the file in the Pith folder, pick it and open it.
    private func choose(_ file: String, with part: String = "") {
        press(app.buttons["Choose Files"], "Choose Files")
        if !cell(file, with: part).waitForExistence(timeout: 8) {
            if app.buttons["Browse"].exists { app.buttons["Browse"].firstMatch.tap(); look(1) }
            if labelled("On My iPhone").exists { labelled("On My iPhone").tap(); look(1) }
            if cell("Pith").exists { cell("Pith").tap(); look(1) }
        }
        press(cell(file, with: part), file + " " + part)
        if app.buttons["Open"].exists { app.buttons["Open"].firstMatch.tap(); look() }
    }

    func testTour() {
        continueAfterFailure = false
        app.launch()   // the first start on a new simulator can take minutes, so it happens off camera
        XCTAssertTrue(app.buttons["Choose Files"].waitForExistence(timeout: 300), "no first screen")
        app.terminate()
        XCUIDevice.shared.press(.home); look(3)
        print("FILM FROM HERE"); look(4)
        let icon = home.icons["Pith"].firstMatch
        for _ in 0..<3 where !icon.isHittable { home.swipeLeft(); look(1) }
        icon.tap(); look(4)

        choose("alice")
        XCTAssertTrue(app.buttons["Share"].firstMatch.waitForExistence(timeout: slow), "nothing was packed"); look(5)
        press(app.buttons["Share"].firstMatch, "Share"); look(4)
        if app.buttons["Close"].exists { app.buttons["Close"].firstMatch.tap() } else { app.coordinate(withNormalizedOffset: CGVector(dx: 0.5, dy: 0.08)).tap() }
        look()
        if app.buttons["Clear"].exists { app.buttons["Clear"].tap(); look() }

        choose("alice", with: "pith")   // the picker may write the name as "alice.txt.pith" or "alice.txt, pith"
        XCTAssertTrue(app.buttons["Share"].firstMatch.waitForExistence(timeout: slow), "nothing was unpacked"); look(6)
    }
}
