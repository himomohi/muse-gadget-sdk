import CoreBluetooth
import Foundation
import Network

/// Multiplexed TCP relay over an authenticated CoreBluetooth L2CAP CoC channel.
/// End-to-end TLS and Noise remain strictly inside the ESP32; this relay only
/// forwards opaque TCP bytes to allowed Muse/Hatch cloud endpoints.
final class L2CAPRelay: NSObject, StreamDelegate {
    private enum MsgType: UInt8 {
        case open = 0x01
        case openOK = 0x02
        case openErr = 0x03
        case data = 0x04
        case close = 0x05
        case ping = 0x06
        case pong = 0x07
    }

    private enum OpenErrCode: UInt8 {
        case streamTableFull = 1
        case hostNotAllowed = 2
        case privateEndpoint = 3
        case connectFailed = 4
    }

    private final class StreamEntry {
        let sid: UInt16
        let host: String
        let port: UInt16
        let connection: NWConnection
        var opened = false
        var closed = false

        init(sid: UInt16, host: String, port: UInt16, connection: NWConnection) {
            self.sid = sid
            self.host = host
            self.port = port
            self.connection = connection
        }
    }

    private static let frameHeaderLen = 5
    private static let maxStreams = 8
    private static let maxPayload = 1019
    private static let allowedPorts: Set<UInt16> = [443, 8443]
    private static let allowedHostSuffixes = [
        "metaaivm.com",
        "muse.ai",
        "hatch.ai",
        "hatch.host",
    ]

    private let channel: CBL2CAPChannel
    private let nwQueue = DispatchQueue(label: "com.himomohi.museblebridge.nw")
    private var streams: [UInt16: StreamEntry] = [:]
    private var rxBuffer = Data()
    private var txBuffer = Data()
    private var stopped = false

    private(set) var bytesIn: UInt64 = 0
    private(set) var bytesOut: UInt64 = 0
    private(set) var lastError: String?

    var onStatsChanged: ((Int, UInt64, UInt64, String?) -> Void)?
    var onDisconnected: (() -> Void)?

    init(channel: CBL2CAPChannel) {
        self.channel = channel
        super.init()
    }

    func start() {
        DispatchQueue.main.async {
            guard !self.stopped else { return }
            self.channel.inputStream.delegate = self
            self.channel.outputStream.delegate = self
            self.channel.inputStream.schedule(in: .main, forMode: .common)
            self.channel.outputStream.schedule(in: .main, forMode: .common)
            self.channel.inputStream.open()
            self.channel.outputStream.open()
            self.notifyStats()
        }
    }

    func stop() {
        DispatchQueue.main.async {
            guard !self.stopped else { return }
            self.stopped = true
            self.channel.inputStream.delegate = nil
            self.channel.outputStream.delegate = nil
            self.channel.inputStream.close()
            self.channel.outputStream.close()
            self.channel.inputStream.remove(from: .main, forMode: .common)
            self.channel.outputStream.remove(from: .main, forMode: .common)
            for entry in self.streams.values {
                entry.closed = true
                entry.connection.cancel()
            }
            self.streams.removeAll()
            self.rxBuffer.removeAll()
            self.txBuffer.removeAll()
            self.notifyStats()
            self.onDisconnected?()
        }
    }

    // MARK: - StreamDelegate (runs on main RunLoop)

    func stream(_ aStream: Stream, handle eventCode: Stream.Event) {
        guard !stopped else { return }
        switch eventCode {
        case .hasBytesAvailable:
            if aStream === channel.inputStream {
                readAvailableL2CAP()
            }
        case .hasSpaceAvailable:
            if aStream === channel.outputStream {
                flushL2CAPTx()
            }
        case .errorOccurred, .endEncountered:
            lastError = aStream.streamError?.localizedDescription ?? "L2CAP 채널 종료"
            stop()
        default:
            break
        }
    }

    private func readAvailableL2CAP() {
        var buf = [UInt8](repeating: 0, count: 2048)
        while channel.inputStream.hasBytesAvailable {
            let n = channel.inputStream.read(&buf, maxLength: buf.count)
            if n > 0 {
                bytesIn += UInt64(n)
                rxBuffer.append(buf, count: n)
                parseFrames()
            } else if n < 0 {
                lastError = channel.inputStream.streamError?.localizedDescription ?? "L2CAP 읽기 오류"
                stop()
                return
            } else {
                break
            }
        }
        notifyStats()
    }

    private func parseFrames() {
        while rxBuffer.count >= Self.frameHeaderLen {
            let typeRaw = rxBuffer[rxBuffer.startIndex]
            let sid = UInt16(rxBuffer[rxBuffer.startIndex + 1]) |
                      (UInt16(rxBuffer[rxBuffer.startIndex + 2]) << 8)
            let len = Int(UInt16(rxBuffer[rxBuffer.startIndex + 3]) |
                          (UInt16(rxBuffer[rxBuffer.startIndex + 4]) << 8))
            let frameLen = Self.frameHeaderLen + len
            if len > 2048 {
                lastError = "잘못된 프레임 길이(\(len))"
                stop()
                return
            }
            guard rxBuffer.count >= frameLen else { break }
            let payloadStart = rxBuffer.startIndex + Self.frameHeaderLen
            let payload = rxBuffer.subdata(in: payloadStart ..< (payloadStart + len))
            rxBuffer.removeSubrange(rxBuffer.startIndex ..< (rxBuffer.startIndex + frameLen))
            if let type = MsgType(rawValue: typeRaw) {
                handleFrame(type: type, sid: sid, payload: payload)
            }
        }
    }

    private func enqueueFrame(type: MsgType, sid: UInt16, payload: Data = Data()) {
        guard !stopped else { return }
        var offset = 0
        if type == .data && payload.count > Self.maxPayload {
            while offset < payload.count {
                let end = min(offset + Self.maxPayload, payload.count)
                enqueueSingleFrame(type: type, sid: sid, payload: payload.subdata(in: offset ..< end))
                offset = end
            }
        } else {
            enqueueSingleFrame(type: type, sid: sid, payload: payload)
        }
    }

    private func enqueueSingleFrame(type: MsgType, sid: UInt16, payload: Data) {
        let len = UInt16(payload.count)
        var hdr = Data(capacity: Self.frameHeaderLen + payload.count)
        hdr.append(type.rawValue)
        hdr.append(UInt8(sid & 0xFF))
        hdr.append(UInt8(sid >> 8))
        hdr.append(UInt8(len & 0xFF))
        hdr.append(UInt8(len >> 8))
        hdr.append(payload)
        txBuffer.append(hdr)
        flushL2CAPTx()
    }

    private func flushL2CAPTx() {
        while !txBuffer.isEmpty && channel.outputStream.hasSpaceAvailable {
            let chunkSize = min(txBuffer.count, 1024)
            let written: Int = txBuffer.withUnsafeBytes { raw in
                guard let ptr = raw.bindMemory(to: UInt8.self).baseAddress else { return -1 }
                return channel.outputStream.write(ptr, maxLength: chunkSize)
            }
            if written > 0 {
                bytesOut += UInt64(written)
                txBuffer.removeFirst(written)
            } else if written < 0 {
                lastError = channel.outputStream.streamError?.localizedDescription ?? "L2CAP 쓰기 오류"
                stop()
                return
            } else {
                break
            }
        }
    }

    // MARK: - Frame handling (on main RunLoop)

    private func handleFrame(type: MsgType, sid: UInt16, payload: Data) {
        switch type {
        case .ping:
            enqueueFrame(type: .pong, sid: sid, payload: payload)
        case .pong:
            break
        case .open:
            handleOpen(sid: sid, payload: payload)
        case .data:
            guard let entry = streams[sid], !entry.closed else { return }
            entry.connection.send(content: payload, completion: .contentProcessed { [weak self] err in
                if let err {
                    DispatchQueue.main.async {
                        self?.lastError = "송신 오류(\(entry.host)): \(err.localizedDescription)"
                        self?.closeStream(sid: sid, notifyDevice: true)
                    }
                }
            })
        case .close:
            closeStream(sid: sid, notifyDevice: false)
        case .openOK, .openErr:
            break
        }
    }

    private func handleOpen(sid: UInt16, payload: Data) {
        guard payload.count >= 3 else {
            sendOpenErr(sid: sid, code: .hostNotAllowed, reason: "잘못된 OPEN 요청")
            return
        }
        let port = UInt16(payload[payload.startIndex]) | (UInt16(payload[payload.startIndex + 1]) << 8)
        let hostData = payload.subdata(in: (payload.startIndex + 2) ..< payload.endIndex)
        guard let rawHost = String(data: hostData, encoding: .utf8) else {
            sendOpenErr(sid: sid, code: .hostNotAllowed, reason: "호스트명 디코딩 실패")
            return
        }
        let host = rawHost.trimmingCharacters(in: .whitespacesAndNewlines).lowercased()

        if streams.count >= Self.maxStreams {
            sendOpenErr(sid: sid, code: .streamTableFull, reason: "동시 스트림 한도 초과(\(Self.maxStreams))")
            return
        }
        guard isAllowedDestination(host: host, port: port), let nwPort = NWEndpoint.Port(rawValue: port) else {
            sendOpenErr(sid: sid, code: .hostNotAllowed, reason: "허용되지 않은 대상(\(host):\(port))")
            return
        }

        let params = NWParameters.tcp
        params.allowLocalEndpointReuse = true
        let conn = NWConnection(host: NWEndpoint.Host(host), port: nwPort, using: params)
        let entry = StreamEntry(sid: sid, host: host, port: port, connection: conn)
        streams[sid] = entry
        notifyStats()

        conn.stateUpdateHandler = { [weak self, weak entry] state in
            DispatchQueue.main.async {
                guard let self, let entry, !self.stopped, !entry.closed else { return }
                switch state {
                case .ready:
                    if self.isPrivateEndpoint(conn) {
                        self.streams.removeValue(forKey: sid)
                        entry.closed = true
                        conn.cancel()
                        self.sendOpenErr(sid: sid, code: .privateEndpoint, reason: "사설 IP 차단(\(host))")
                        return
                    }
                    entry.opened = true
                    self.lastError = nil
                    self.enqueueFrame(type: .openOK, sid: sid)
                    self.receiveLoop(entry: entry)
                    self.notifyStats()
                case .failed(let err):
                    let wasOpened = entry.opened
                    self.lastError = "\(host):\(port) 실패 (\(err.localizedDescription))"
                    if !wasOpened {
                        self.streams.removeValue(forKey: sid)
                        entry.closed = true
                        conn.cancel()
                        self.sendOpenErr(sid: sid, code: .connectFailed, reason: self.lastError ?? "연결 실패")
                    } else {
                        self.closeStream(sid: sid, notifyDevice: true)
                    }
                case .cancelled:
                    let wasOpened = entry.opened
                    if !entry.closed {
                        if !wasOpened {
                            self.streams.removeValue(forKey: sid)
                            entry.closed = true
                            self.sendOpenErr(sid: sid, code: .connectFailed, reason: "연결 취소됨")
                        } else {
                            self.closeStream(sid: sid, notifyDevice: true)
                        }
                    }
                default:
                    break
                }
            }
        }
        conn.start(queue: nwQueue)
    }

    private func receiveLoop(entry: StreamEntry) {
        entry.connection.receive(minimumIncompleteLength: 1, maximumLength: 2048) { [weak self, weak entry] data, _, isComplete, error in
            DispatchQueue.main.async {
                guard let self, let entry, !self.stopped, !entry.closed else { return }
                if let data, !data.isEmpty {
                    self.enqueueFrame(type: .data, sid: entry.sid, payload: data)
                    self.notifyStats()
                }
                if isComplete || error != nil {
                    self.closeStream(sid: entry.sid, notifyDevice: true)
                } else {
                    self.receiveLoop(entry: entry)
                }
            }
        }
    }

    private func sendOpenErr(sid: UInt16, code: OpenErrCode, reason: String) {
        lastError = reason
        enqueueFrame(type: .openErr, sid: sid, payload: Data([code.rawValue]))
        notifyStats()
    }

    private func closeStream(sid: UInt16, notifyDevice: Bool) {
        guard let entry = streams.removeValue(forKey: sid) else { return }
        let wasOpened = entry.opened
        entry.closed = true
        entry.connection.stateUpdateHandler = nil
        entry.connection.cancel()
        if notifyDevice && wasOpened {
            enqueueFrame(type: .close, sid: sid)
        }
        notifyStats()
    }

    private func notifyStats() {
        onStatsChanged?(streams.count, bytesIn, bytesOut, lastError)
    }

    // MARK: - Destination allowlist & private-IP guard

    private func isAllowedDestination(host: String, port: UInt16) -> Bool {
        guard Self.allowedPorts.contains(port), !host.isEmpty else { return false }
        // Reject raw IPv4/IPv6 literals.
        if host.contains(":") { return false }
        var addr4 = in_addr()
        if inet_pton(AF_INET, host, &addr4) == 1 { return false }
        for suffix in Self.allowedHostSuffixes {
            if host == suffix || host.hasSuffix("." + suffix) {
                return true
            }
        }
        return false
    }

    private func isPrivateEndpoint(_ conn: NWConnection) -> Bool {
        guard let remote = conn.currentPath?.remoteEndpoint,
              case .hostPort(let host, _) = remote else {
            return false
        }
        switch host {
        case .ipv4(let v4):
            let bytes = [UInt8](v4.rawValue)
            guard bytes.count == 4 else { return false }
            let a = bytes[0], b = bytes[1]
            // Block unspecified (0/8), loopback (127/8), RFC1918 (10/8, 172.16/12, 192.168/16),
            // link-local (169.254/16), multicast/reserved (>=224/4).
            // Allow carrier CGNAT (100.64.0.0/10) used by cellular networks/VPNs.
            if a == 0 || a == 10 || a == 127 || a >= 224 { return true }
            if a == 169 && b == 254 { return true }
            if a == 172 && (b & 0xF0) == 16 { return true }
            if a == 192 && b == 168 { return true }
            return false
        case .ipv6(let v6):
            let bytes = [UInt8](v6.rawValue)
            guard bytes.count == 16 else { return false }
            // Unspecified (::) or loopback (::1)
            let prefixZero = bytes[0..<15].allSatisfy { $0 == 0 }
            if prefixZero && (bytes[15] == 0 || bytes[15] == 1) { return true }
            // ULA (fc00::/7), link-local (fe80::/10), multicast (ff00::/8)
            if (bytes[0] & 0xFE) == 0xFC { return true }
            if bytes[0] == 0xFE && (bytes[1] & 0xC0) == 0x80 { return true }
            if bytes[0] == 0xFF { return true }
            return false
        default:
            return false
        }
    }
}
