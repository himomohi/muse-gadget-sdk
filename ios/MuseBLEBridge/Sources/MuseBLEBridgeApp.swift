import SwiftUI

@main
struct MuseBLEBridgeApp: App {
    @StateObject private var manager = MuseBridgeManager()

    var body: some Scene {
        WindowGroup {
            ContentView(manager: manager)
        }
    }
}

struct ContentView: View {
    @ObservedObject var manager: MuseBridgeManager

    var body: some View {
        NavigationStack {
            List {
                Section("연결 상태") {
                    HStack {
                        Image(systemName: manager.isRelayActive ? "bolt.horizontal.circle.fill" :
                                (manager.isConnected ? "antenna.radiowaves.left.and.right" : "dot.radiowaves.left.and.right"))
                            .foregroundStyle(manager.isRelayActive ? .green : (manager.isConnected ? .blue : .secondary))
                            .font(.title2)
                        VStack(alignment: .leading, spacing: 4) {
                            Text(manager.deviceName)
                                .font(.headline)
                            Text(manager.stateText)
                                .font(.subheadline)
                                .foregroundStyle(.secondary)
                        }
                    }
                    if let err = manager.lastError, !err.isEmpty {
                        Text("최근 오류: \(err)")
                            .font(.caption)
                            .foregroundStyle(.orange)
                    }
                }

                Section("기기 상태") {
                    LabeledContent("Wi-Fi", value: manager.status.wifiOn ?
                                   (manager.status.wifiSSID.isEmpty ? manager.status.wifiState : "\(manager.status.wifiSSID) (\(manager.status.wifiState))") :
                                   "꺼짐 (블루투스 모드)")
                    LabeledContent("Muse 링크", value: manager.status.linkState.isEmpty ? "-" : manager.status.linkState)
                    LabeledContent("Hatch 채팅", value: manager.status.hatchState.isEmpty ? "-" : manager.status.hatchState)
                    if manager.status.battery >= 0 {
                        LabeledContent("배터리", value: "\(manager.status.battery)%")
                    }
                }

                Section("블루투스 릴레이") {
                    LabeledContent("활성 스트림", value: "\(manager.activeStreams) / 8")
                    LabeledContent("수신 / 송신", value: "\(formatBytes(manager.bytesIn)) / \(formatBytes(manager.bytesOut))")
                }

                Section {
                    Button("다시 검색 및 연결") {
                        manager.rescan()
                    }
                    Button("저장된 기기 지우기", role: .destructive) {
                        manager.forgetDevice()
                    }
                } footer: {
                    Text("Wi-Fi나 개인용 핫스팟이 연결돼 있으면 Wi-Fi를 우선 사용하고, Wi-Fi가 꺼지거나 범위 밖이면 자동으로 이 브리지를 통해 공식 Muse 앱 및 AI와 연동됩니다.")
                }
            }
            .navigationTitle("Muse 브리지")
        }
    }

    private func formatBytes(_ n: UInt64) -> String {
        if n < 1024 { return "\(n) B" }
        if n < 1024 * 1024 { return String(format: "%.1f KB", Double(n) / 1024.0) }
        return String(format: "%.2f MB", Double(n) / (1024.0 * 1024.0))
    }
}
