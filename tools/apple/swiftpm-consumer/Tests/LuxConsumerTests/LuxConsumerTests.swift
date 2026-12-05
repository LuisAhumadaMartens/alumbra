import Lux
import LuxConsumer
import XCTest

final class LuxConsumerTests: XCTestCase {
    @MainActor
    func testLifecycleLoop() throws {
        for _ in 0..<1000 {
            let player = try LuxPlayer()
            try player.load()
        }
    }

    @MainActor
    func testCallbacksAreDeliveredOnMainActor() async throws {
        let player = try LuxPlayer()
        let events = player.events
        let received = expectation(description: "volume change delivered")
        let task = Task { @MainActor in
            var iterator = events.makeAsyncIterator()
            let event = await iterator.next()
            guard case .volumeChange = event else {
                XCTFail("Expected a volume change, got \(String(describing: event))")
                received.fulfill()
                return
            }
            XCTAssertTrue(Thread.isMainThread)
            received.fulfill()
        }
        defer { task.cancel() }
        try player.setVolume(0.5)
        let result = await XCTWaiter.fulfillment(of: [received], timeout: 5)
        withExtendedLifetime(player) {}
        XCTAssertEqual(result, .completed)
    }
}
