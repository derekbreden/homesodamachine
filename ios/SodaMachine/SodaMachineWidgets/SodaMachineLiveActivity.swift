import ActivityKit
import SwiftUI
import WidgetKit

struct SodaMachineLiveActivity: Widget {
    var body: some WidgetConfiguration {
        ActivityConfiguration(for: SodaMachineActivityAttributes.self) { context in
            LockScreenLiveActivityView(
                attributes: context.attributes,
                state: context.state
            )
            .activityBackgroundTint(Theme.navy.opacity(0.92))
            .activitySystemActionForegroundColor(Theme.ice)
            .widgetURL(URL(string: context.state.deepLinkURL))
        } dynamicIsland: { context in
            DynamicIsland {
                DynamicIslandExpandedRegion(.leading) {
                    Image(systemName: context.state.symbol)
                        .font(.title3.weight(.semibold))
                        .foregroundStyle(LiveActivityStyle.tint(for: context.state))
                        .padding(.leading, 4)
                }
                DynamicIslandExpandedRegion(.trailing) {
                    LiveActivityTrailingMetric(state: context.state, compact: false)
                        .padding(.trailing, 4)
                }
                DynamicIslandExpandedRegion(.center) {
                    VStack(alignment: .leading, spacing: 2) {
                        Text(context.state.title)
                            .font(.subheadline.weight(.semibold))
                            .foregroundStyle(Theme.textPrimary)
                            .lineLimit(1)
                        Text(context.state.subtitle)
                            .font(.caption)
                            .foregroundStyle(Theme.ice)
                            .lineLimit(1)
                    }
                    .frame(maxWidth: .infinity, alignment: .leading)
                }
                DynamicIslandExpandedRegion(.bottom) {
                    LiveActivityProgressBar(state: context.state)
                        .padding(.horizontal, 4)
                        .padding(.top, 4)
                }
            } compactLeading: {
                Image(systemName: context.state.symbol)
                    .font(.caption.weight(.semibold))
                    .foregroundStyle(LiveActivityStyle.tint(for: context.state))
            } compactTrailing: {
                LiveActivityTrailingMetric(state: context.state, compact: true)
            } minimal: {
                Image(systemName: context.state.symbol)
                    .font(.caption.weight(.semibold))
                    .foregroundStyle(LiveActivityStyle.tint(for: context.state))
            }
            .keylineTint(LiveActivityStyle.tint(for: context.state))
            .widgetURL(URL(string: context.state.deepLinkURL))
        }
    }
}

// MARK: - Lock Screen / StandBy Banner

private struct LockScreenLiveActivityView: View {
    let attributes: SodaMachineActivityAttributes
    let state: SodaMachineActivityAttributes.ContentState

    var body: some View {
        VStack(alignment: .leading, spacing: 10) {
            HStack(alignment: .center, spacing: 10) {
                ZStack {
                    Circle()
                        .fill(LiveActivityStyle.tint(for: state).opacity(0.22))
                        .frame(width: 34, height: 34)
                    Image(systemName: state.symbol)
                        .font(.callout.weight(.semibold))
                        .foregroundStyle(LiveActivityStyle.tint(for: state))
                }

                VStack(alignment: .leading, spacing: 2) {
                    Text(attributes.machineName)
                        .font(.caption2.weight(.semibold))
                        .foregroundStyle(Theme.ice.opacity(0.85))
                        .lineLimit(1)
                    Text(state.title)
                        .font(.headline)
                        .foregroundStyle(Theme.textPrimary)
                        .lineLimit(1)
                }

                Spacer(minLength: 6)

                LiveActivityTrailingMetric(state: state, compact: false)
            }

            if !state.subtitle.isEmpty {
                Text(state.subtitle)
                    .font(.subheadline)
                    .foregroundStyle(Theme.ice)
                    .lineLimit(2)
            }

            LiveActivityProgressBar(state: state)
        }
        .padding(.horizontal, 16)
        .padding(.vertical, 14)
    }
}

// MARK: - Trailing Metric & Progress Bar

private struct LiveActivityTrailingMetric: View {
    let state: SodaMachineActivityAttributes.ContentState
    let compact: Bool

    var body: some View {
        let now = Date()
        if state.isFinished {
            if compact {
                Image(systemName: state.isUrgent ? "exclamationmark.triangle.fill" : "checkmark.circle.fill")
                    .font(.caption.weight(.semibold))
                    .foregroundStyle(LiveActivityStyle.tint(for: state))
            } else {
                Text(state.outcomeLabel ?? "Done")
                    .font(.caption.weight(.semibold))
                    .foregroundStyle(state.isUrgent ? Color.white : Theme.onAccent)
                    .padding(.horizontal, 9)
                    .padding(.vertical, 4)
                    .background(LiveActivityStyle.tint(for: state), in: Capsule())
            }
        } else if let targetDate = state.targetDate, targetDate > now {
            let startDate = min(state.elapsedStartDate ?? now, targetDate)
            Text(timerInterval: startDate...targetDate, countsDown: true)
                .font(compact ? .caption2.weight(.semibold) : .headline)
                .monospacedDigit()
                .foregroundStyle(Theme.textPrimary)
                .multilineTextAlignment(.trailing)
                .frame(maxWidth: compact ? 52 : nil, alignment: .trailing)
        } else if let progress = state.progress {
            let percent = Int((min(max(progress, 0), 1) * 100).rounded())
            Text("\(percent)%")
                .font(compact ? .caption2.weight(.semibold) : .headline)
                .monospacedDigit()
                .foregroundStyle(LiveActivityStyle.tint(for: state))
        } else if compact {
            Image(systemName: "ellipsis")
                .font(.caption2)
                .foregroundStyle(Theme.ice)
        }
    }
}

private struct LiveActivityProgressBar: View {
    let state: SodaMachineActivityAttributes.ContentState

    var body: some View {
        let now = Date()
        let tint = LiveActivityStyle.tint(for: state)
        if state.isFinished {
            ProgressView(value: state.isUrgent ? (state.progress ?? 1.0) : 1.0)
                .progressViewStyle(.linear)
                .tint(tint)
        } else if let targetDate = state.targetDate,
                  let startDate = state.elapsedStartDate,
                  startDate < targetDate,
                  targetDate > now,
                  state.progress == nil {
            ProgressView(timerInterval: startDate...targetDate, countsDown: false) {
                EmptyView()
            } currentValueLabel: {
                EmptyView()
            }
            .progressViewStyle(.linear)
            .tint(tint)
        } else if let progress = state.progress {
            ProgressView(value: min(max(progress, 0), 1))
                .progressViewStyle(.linear)
                .tint(tint)
        } else if let targetDate = state.targetDate, targetDate > now {
            let startDate = min(state.elapsedStartDate ?? now, targetDate)
            ProgressView(timerInterval: startDate...targetDate, countsDown: false) {
                EmptyView()
            } currentValueLabel: {
                EmptyView()
            }
            .progressViewStyle(.linear)
            .tint(tint)
        }
    }
}

private enum LiveActivityStyle {
    static func tint(for state: SodaMachineActivityAttributes.ContentState) -> Color {
        if state.isUrgent { return .red }
        if state.isFinished { return .green }
        return Theme.accent
    }
}
