import SwiftUI
import WidgetKit

@main
struct SodaMachineWidgetsBundle: WidgetBundle {
    var body: some Widget {
        SodaMachineStatusWidget()
        SodaMachineLiveActivity()
        SwitchFlavorControl()
        SilenceLeakControl()
    }
}
