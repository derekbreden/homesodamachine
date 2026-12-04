import BackgroundTasks
import Foundation
import UIKit
import os

private nonisolated let log = Logger(subsystem: "com.derekbreden.SodaMachine", category: "BackgroundTransfer")

/// Keeps long-running remote firmware updates and display image uploads alive
/// across app backgrounding using iOS 26 `BGContinuedProcessingTask`, backed by
/// `UIApplication.isIdleTimerDisabled` and `beginBackgroundTask` as a safe fallback.
final class BackgroundTransferKeeper {
    static let wildcardIdentifier = "com.derekbreden.SodaMachine.transfer.*"
    static let identifierPrefix = "com.derekbreden.SodaMachine.transfer."

    private static var registeredOnce = false

    private(set) var isActive = false

    private var activeTaskID: String?
    private var continuedTask: BGContinuedProcessingTask?
    private var submitTask: Task<Void, Never>?
    private var fallbackBackgroundTask: UIBackgroundTaskIdentifier = .invalid
    private var onExpire: (() -> Void)?

    private var lastTitle = ""
    private var lastSubtitle = ""
    private var lastPercent: Int64 = 0

    /// Idempotent launch-time hook. Concrete `BGContinuedProcessingTask` handlers
    /// matching `Info.plist`'s `com.derekbreden.SodaMachine.transfer.*` wildcard
    /// are registered per transfer right before submission (exempt from the
    /// pre-launch deadline per `BGTaskScheduler.h`).
    static func register() {
        guard !registeredOnce else { return }
        registeredOnce = true
    }

    func begin(title: String, subtitle: String, onExpire: (() -> Void)? = nil) {
        Self.register()
        self.onExpire = onExpire
        lastTitle = title
        lastSubtitle = subtitle
        lastPercent = 0

        if !isActive {
            isActive = true
            setIdleTimerDisabled(true)
            beginFallbackBackgroundTask()
            startContinuedProcessingTask(title: title, subtitle: subtitle)
        } else {
            updateProgress(title: title, subtitle: subtitle, fraction: 0)
        }
    }

    func updateProgress(title: String, subtitle: String, fraction: Double) {
        guard isActive else { return }
        let clamped = max(0, min(1, fraction))
        let percent = Int64((clamped * 100).rounded())
        let titleChanged = title != lastTitle || subtitle != lastSubtitle
        let percentChanged = percent != lastPercent
        guard titleChanged || percentChanged else { return }

        lastTitle = title
        lastSubtitle = subtitle
        lastPercent = percent

        guard let task = continuedTask else { return }
        if percentChanged {
            task.progress.completedUnitCount = percent
        }
        if titleChanged {
            task.updateTitle(title, subtitle: subtitle)
        }
    }

    func end(success: Bool = true) {
        guard isActive || activeTaskID != nil || continuedTask != nil || fallbackBackgroundTask != .invalid else {
            return
        }
        isActive = false
        onExpire = nil
        submitTask?.cancel()
        submitTask = nil

        let pendingID = activeTaskID
        activeTaskID = nil

        if let task = continuedTask {
            continuedTask = nil
            if success {
                task.progress.completedUnitCount = task.progress.totalUnitCount
            }
            task.setTaskCompleted(success: success)
        } else if let pendingID {
            BGTaskScheduler.shared.cancel(taskRequestWithIdentifier: pendingID)
        }

        endFallbackBackgroundTask()
        setIdleTimerDisabled(false)
    }

    // ── BGContinuedProcessingTask lifecycle ──────────────────────────────

    private func startContinuedProcessingTask(title: String, subtitle: String) {
        let taskID = "\(Self.identifierPrefix)\(UUID().uuidString)"
        activeTaskID = taskID

        // Register on `.main` so the non-Sendable BGTask stays isolated to the main actor.
        let registered = BGTaskScheduler.shared.register(forTaskWithIdentifier: taskID, using: .main) { [weak self] task in
            MainActor.assumeIsolated {
                self?.handleTaskLaunch(task, expectedID: taskID)
            }
        }
        guard registered else {
            log.debug("BGContinuedProcessingTask not registered for \(taskID); relying on fallback background task")
            activeTaskID = nil
            return
        }

        submitTask?.cancel()
        submitTask = Task { [weak self] in
            do {
                try await Self.submitRequest(identifier: taskID, title: title, subtitle: subtitle)
                log.info("Submitted continued processing task \(taskID)")
            } catch is CancellationError {
                return
            } catch {
                guard let self, self.activeTaskID == taskID else { return }
                log.debug("BGContinuedProcessingTask unavailable (\(error.localizedDescription)); using fallback")
                self.activeTaskID = nil
            }
        }
    }

    private func handleTaskLaunch(_ task: BGTask, expectedID: String) {
        guard let continued = task as? BGContinuedProcessingTask else {
            task.setTaskCompleted(success: false)
            return
        }
        guard isActive, activeTaskID == expectedID else {
            continued.setTaskCompleted(success: true)
            return
        }

        continuedTask = continued
        continued.progress.totalUnitCount = 100
        continued.progress.completedUnitCount = lastPercent
        continued.updateTitle(lastTitle, subtitle: lastSubtitle)
        continued.expirationHandler = { [weak self] in
            Task { @MainActor in
                self?.handleTaskExpiration(taskID: expectedID)
            }
        }
        log.info("Continued processing task active: \(expectedID)")
    }

    private func handleTaskExpiration(taskID: String) {
        guard activeTaskID == taskID else { return }
        log.info("Continued processing task expired: \(taskID)")
        let callback = onExpire
        if let task = continuedTask {
            continuedTask = nil
            task.setTaskCompleted(success: false)
        }
        activeTaskID = nil
        callback?()
    }

    /// Submits off the main thread per `BGTaskScheduler.submitTaskRequest(_:)` guidance.
    @concurrent
    private nonisolated static func submitRequest(
        identifier: String,
        title: String,
        subtitle: String
    ) async throws {
        let request = BGContinuedProcessingTaskRequest(
            identifier: identifier,
            title: title,
            subtitle: subtitle
        )
        request.strategy = .queue
        try await BGTaskScheduler.shared.submitTaskRequest(request)
    }

    // ── Fallback idle-timer & short-window UIBackgroundTask ──────────────

    private func setIdleTimerDisabled(_ disabled: Bool) {
        if UIApplication.shared.isIdleTimerDisabled != disabled {
            UIApplication.shared.isIdleTimerDisabled = disabled
        }
    }

    private func beginFallbackBackgroundTask() {
        guard fallbackBackgroundTask == .invalid else { return }
        fallbackBackgroundTask = UIApplication.shared.beginBackgroundTask(withName: "RemoteMachineTransfer") { [weak self] in
            self?.endFallbackBackgroundTask()
        }
    }

    private func endFallbackBackgroundTask() {
        guard fallbackBackgroundTask != .invalid else { return }
        let id = fallbackBackgroundTask
        fallbackBackgroundTask = .invalid
        UIApplication.shared.endBackgroundTask(id)
    }
}
