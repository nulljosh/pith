// Packs real files in the app and taps what a person would. Pictures land in /tmp/pith-ui.
import XCTest

final class ResultTests: XCTestCase {
    private let app = XCUIApplication()

    override func setUp() { continueAfterFailure = false }

    private func file(_ name: String) throws -> [String] {
        let url = FileManager.default.temporaryDirectory.appendingPathComponent(name)
        try String(repeating: "The middle comes out first, then the rest of \(name).\n", count: 4000).write(to: url, atomically: true, encoding: .utf8)
        return ["-add", url.path]
    }

    private func picture(_ name: String) {
        sleep(2)
        try? XCUIScreen.main.screenshot().pngRepresentation.write(to: URL(fileURLWithPath: "/tmp/pith-ui/\(name).png"))
    }

    private func card(_ title: String) -> XCUIElement {
        app.buttons.matching(NSPredicate(format: "label BEGINSWITH %@", title + ",")).firstMatch
    }

    /// Closes whatever is on top, by any of the names the system gives that button.
    private func close() {
        let names = NSPredicate(format: "label IN {'Done', 'Close', 'close', 'Cancel'}")
        let button = app.buttons.matching(names).allElementsBoundByIndex.last { $0.isHittable }
        XCTAssertNotNil(button, app.debugDescription)
        button?.tap()
        sleep(2)
    }

    func testOneFileOpensItsResult() throws {
        app.launchArguments = try file("story.txt")
        app.launch()
        let save = app.buttons["Save to Files"]
        XCTAssertTrue(save.waitForExistence(timeout: 60), "the result opens by itself")
        let same = app.staticTexts.matching(NSPredicate(format: "label CONTAINS 'Every byte is the same'")).firstMatch
        XCTAssertTrue(same.waitForExistence(timeout: 60), app.debugDescription)
        XCTAssertTrue(app.staticTexts.matching(NSPredicate(format: "label ENDSWITH '% smaller'")).firstMatch.exists, app.debugDescription)
        XCTAssertFalse(card("Before").label.contains("Zero"), card("Before").label)
        picture("1-result")
        for title in ["Before", "After"] {
            card(title).tap()
            picture("2-" + title)
            XCTAssertFalse(save.exists && save.isHittable, title + " did not open")
            close()
            XCTAssertTrue(save.waitForExistence(timeout: 10) && save.isHittable, title + " did not close")
        }
        save.tap()
        picture("3-save")
        XCTAssertFalse(save.exists && save.isHittable, "Save to Files did not open")
        close()
        XCTAssertTrue(save.waitForExistence(timeout: 10) && save.isHittable, "the result went away with the save screen")
        app.buttons["Share"].tap()
        picture("4-share")
    }

    func testSeveralFilesMakeAList() throws {
        app.launchArguments = try file("one.txt") + file("two.txt") + file("three.txt")
        app.launch()
        let rows = app.buttons.matching(NSPredicate(format: "label CONTAINS '.txt' AND label CONTAINS 'smaller'"))
        let all = expectation(for: NSPredicate(format: "count == 3"), evaluatedWith: rows)
        wait(for: [all], timeout: 90)
        picture("5-list")
        rows.firstMatch.tap()
        XCTAssertTrue(app.buttons["Save to Files"].waitForExistence(timeout: 10))
    }
}
