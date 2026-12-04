import CoreBluetooth
import Foundation

struct MuseDeviceStatus {
    var name: String = ""
    var wifiOn: Bool = false
    var wifiState: String = ""
    var wifiSSID: String = ""
    var linkState: String = ""
    var hatchState: String = ""
    var relayActive: Bool = false
    var battery: Int = -1
}

final class MuseBridgeManager: NSObject, ObservableObject {
    static let serviceUUID = CBUUID(string: "4D757365-0001-4000-8000-6A6F6C6C7900")
    static let cmdUUID = CBUUID(string: "4D757365-0002-4000-8000-6A6F6C6C7900")
    static let statusUUID = CBUUID(string: "4D757365-0003-4000-8000-6A6F6C6C7900")
    static let relayPSMUUID = CBUUID(string: "4D757365-0004-4000-8000-6A6F6C6C7900")

    private static let savedPeripheralKey = "saved_muse_peripheral_uuid"
    private static let restoreIdentifier = "com.himomohi.museblebridge.central"

    @Published var stateText: String = "블루투스 준비 중..."
    @Published var isConnected: Bool = false
    @Published var isRelayActive: Bool = false
    @Published var deviceName: String = "연결된 기기 없음"
    @Published var status = MuseDeviceStatus()
    @Published var activeStreams: Int = 0
    @Published var bytesIn: UInt64 = 0
    @Published var bytesOut: UInt64 = 0
    @Published var lastError: String?

    private var central: CBCentralManager!
    private var peripheral: CBPeripheral?
    private var statusChar: CBCharacteristic?
    private var relayPSMChar: CBCharacteristic?
    private var relayPSM: CBL2CAPPSM = 0x0081
    private var relay: L2CAPRelay?
    private var l2capOpening = false

    override init() {
        super.init()
        central = CBCentralManager(
            delegate: self,
            queue: .main,
            options: [CBCentralManagerOptionRestoreIdentifierKey: Self.restoreIdentifier]
        )
    }

    func rescan() {
        lastError = nil
        disconnectCurrent()
        startDiscoveryOrReconnect(forceScan: true)
    }

    func forgetDevice() {
        UserDefaults.standard.removeObject(forKey: Self.savedPeripheralKey)
        disconnectCurrent()
        deviceName = "연결된 기기 없음"
        status = MuseDeviceStatus()
        startDiscoveryOrReconnect(forceScan: true)
    }

    private func disconnectCurrent() {
        relay?.stop()
        relay = nil
        l2capOpening = false
        isRelayActive = false
        if let p = peripheral {
            central.cancelPeripheralConnection(p)
        }
        peripheral = nil
        statusChar = nil
        relayPSMChar = nil
        isConnected = false
    }

    private func startDiscoveryOrReconnect(forceScan: Bool = false) {
        guard central.state == .poweredOn else { return }

        if !forceScan,
           let uuidStr = UserDefaults.standard.string(forKey: Self.savedPeripheralKey),
           let uuid = UUID(uuidString: uuidStr) {
            let known = central.retrievePeripherals(withIdentifiers: [uuid])
            if let target = known.first {
                peripheral = target
                target.delegate = self
                deviceName = target.name ?? "Muse 기기"
                stateText = "저장된 기기 자동 연결 중..."
                central.connect(target, options: nil)
                return
            }
        }

        // Also check already-connected peripherals carrying the Muse service.
        let connected = central.retrieveConnectedPeripherals(withServices: [Self.serviceUUID])
        if let existing = connected.first {
            connect(to: existing)
            return
        }

        stateText = "Muse 기기 검색 중..."
        central.scanForPeripherals(withServices: [Self.serviceUUID], options: [
            CBCentralManagerScanOptionAllowDuplicatesKey: false,
        ])
    }

    private func connect(to p: CBPeripheral) {
        central.stopScan()
        peripheral = p
        p.delegate = self
        deviceName = p.name ?? "Muse 기기"
        UserDefaults.standard.set(p.identifier.uuidString, forKey: Self.savedPeripheralKey)
        stateText = "연결 중: \(deviceName)"
        central.connect(p, options: nil)
    }

    private func openL2CAPIfNeeded() {
        guard let p = peripheral, p.state == .connected, relay == nil, !l2capOpening else { return }
        l2capOpening = true
        stateText = "블루투스 릴레이 채널 여는 중..."
        p.openL2CAPChannel(relayPSM)
    }

    private func parseStatusJSON(_ data: Data) {
        guard let obj = try? JSONSerialization.jsonObject(with: data) as? [String: Any] else { return }
        var s = status
        if let name = obj["name"] as? String { s.name = name; deviceName = name }
        if let bat = obj["battery"] as? Int { s.battery = bat }
        if let rel = obj["relay"] as? Bool { s.relayActive = rel }
        if let wifi = obj["wifi"] as? [String: Any] {
            s.wifiOn = (wifi["on"] as? Bool) ?? false
            s.wifiState = (wifi["state"] as? String) ?? ""
            s.wifiSSID = (wifi["ssid"] as? String) ?? ""
        }
        if let link = obj["link"] as? [String: Any] {
            s.linkState = (link["state"] as? String) ?? ""
        }
        if let hatch = obj["hatch"] as? [String: Any] {
            s.hatchState = (hatch["state"] as? String) ?? ""
        }
        status = s
    }
}

extension MuseBridgeManager: CBCentralManagerDelegate {
    func centralManager(_ central: CBCentralManager, willRestoreState dict: [String: Any]) {
        if let peripherals = dict[CBCentralManagerRestoredStatePeripheralsKey] as? [CBPeripheral],
           let p = peripherals.first {
            peripheral = p
            p.delegate = self
            deviceName = p.name ?? "Muse 기기"
        }
    }

    func centralManagerDidUpdateState(_ central: CBCentralManager) {
        switch central.state {
        case .poweredOn:
            if let p = peripheral, p.state == .connected {
                isConnected = true
                p.discoverServices([Self.serviceUUID])
            } else {
                startDiscoveryOrReconnect()
            }
        case .poweredOff:
            stateText = "아이폰 블루투스가 꺼져 있습니다"
            isConnected = false
            isRelayActive = false
        case .unauthorized:
            stateText = "블루투스 권한이 필요합니다"
        default:
            stateText = "블루투스 초기화 중..."
        }
    }

    func centralManager(_ central: CBCentralManager, didDiscover peripheral: CBPeripheral,
                        advertisementData: [String: Any], rssi RSSI: NSNumber) {
        connect(to: peripheral)
    }

    func centralManager(_ central: CBCentralManager, didConnect peripheral: CBPeripheral) {
        isConnected = true
        deviceName = peripheral.name ?? deviceName
        stateText = "연결됨 · 서비스 탐색 중..."
        peripheral.discoverServices([Self.serviceUUID])
    }

    func centralManager(_ central: CBCentralManager, didFailToConnect peripheral: CBPeripheral, error: Error?) {
        isConnected = false
        isRelayActive = false
        l2capOpening = false
        lastError = error?.localizedDescription
        stateText = "연결 재시도 중..."
        DispatchQueue.main.asyncAfter(deadline: .now() + 2.0) { [weak self] in
            self?.startDiscoveryOrReconnect()
        }
    }

    func centralManager(_ central: CBCentralManager, didDisconnectPeripheral peripheral: CBPeripheral, error: Error?) {
        relay?.stop()
        relay = nil
        l2capOpening = false
        isConnected = false
        isRelayActive = false
        activeStreams = 0
        stateText = "연결 끊김 · 자동 재연결 대기 중..."
        if peripheral === self.peripheral {
            central.connect(peripheral, options: nil)
        } else {
            startDiscoveryOrReconnect()
        }
    }
}

extension MuseBridgeManager: CBPeripheralDelegate {
    func peripheral(_ peripheral: CBPeripheral, didDiscoverServices error: Error?) {
        if let error {
            lastError = error.localizedDescription
            return
        }
        guard let svc = peripheral.services?.first(where: { $0.uuid == Self.serviceUUID }) else { return }
        peripheral.discoverCharacteristics([Self.statusUUID, Self.relayPSMUUID], for: svc)
    }

    func peripheral(_ peripheral: CBPeripheral, didDiscoverCharacteristicsFor service: CBService, error: Error?) {
        if let error {
            lastError = error.localizedDescription
            return
        }
        guard let chars = service.characteristics else { return }
        for c in chars {
            if c.uuid == Self.statusUUID {
                statusChar = c
                peripheral.readValue(for: c)
                peripheral.setNotifyValue(true, for: c)
            } else if c.uuid == Self.relayPSMUUID {
                relayPSMChar = c
                peripheral.readValue(for: c)
            }
        }
        if relayPSMChar == nil {
            openL2CAPIfNeeded()
        }
    }

    func peripheral(_ peripheral: CBPeripheral, didUpdateValueFor characteristic: CBCharacteristic, error: Error?) {
        if let error {
            // Pairing prompt or transient encryption retry
            lastError = error.localizedDescription
            DispatchQueue.main.asyncAfter(deadline: .now() + 1.5) { [weak self] in
                guard let self, peripheral.state == .connected else { return }
                peripheral.readValue(for: characteristic)
            }
            return
        }
        guard let data = characteristic.value else { return }
        if characteristic.uuid == Self.statusUUID {
            parseStatusJSON(data)
        } else if characteristic.uuid == Self.relayPSMUUID, data.count >= 2 {
            let psm = UInt16(data[data.startIndex]) | (UInt16(data[data.startIndex + 1]) << 8)
            if psm != 0 {
                relayPSM = CBL2CAPPSM(psm)
            }
            openL2CAPIfNeeded()
        }
    }

    func peripheral(_ peripheral: CBPeripheral, didOpen channel: CBL2CAPChannel?, error: Error?) {
        l2capOpening = false
        if let error {
            lastError = "L2CAP 열기 실패: \(error.localizedDescription)"
            stateText = "릴레이 재연결 중..."
            DispatchQueue.main.asyncAfter(deadline: .now() + 2.0) { [weak self] in
                self?.openL2CAPIfNeeded()
            }
            return
        }
        guard let channel else { return }
        let newRelay = L2CAPRelay(channel: channel)
        newRelay.onStatsChanged = { [weak self] streams, rx, tx, err in
            self?.activeStreams = streams
            self?.bytesIn = rx
            self?.bytesOut = tx
            if let err { self?.lastError = err }
        }
        newRelay.onDisconnected = { [weak self] in
            guard let self else { return }
            self.relay = nil
            self.isRelayActive = false
            self.activeStreams = 0
            if self.peripheral?.state == .connected {
                self.stateText = "릴레이 재연결 중..."
                DispatchQueue.main.asyncAfter(deadline: .now() + 1.5) { [weak self] in
                    self?.openL2CAPIfNeeded()
                }
            }
        }
        relay = newRelay
        isRelayActive = true
        lastError = nil
        stateText = "블루투스 릴레이 활성 (자동 폴백 대기)"
        newRelay.start()
        if let sc = statusChar {
            peripheral.readValue(for: sc)
        }
    }
}
