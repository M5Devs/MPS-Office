// SPDX-License-Identifier: GPL-3.0-or-later
import SwiftUI

@main
struct MPSOfficeApp: App {
    var body: some Scene {
        WindowGroup {
            ContentView()
        }
    }
}

struct ContentView: View {
    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            Text("MPS-Office")
                .font(.largeTitle.bold())
            Text("Documents, sheets, slides and PDFs in one native engine.")
                .foregroundStyle(.secondary)
            Text("Core \(CoreBridge.version)")
                .font(.callout.monospaced())
        }
        .padding(24)
        .frame(minWidth: 480, minHeight: 320)
    }
}
