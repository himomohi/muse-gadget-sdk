# Muse BLE Bridge (`Muse 브리지`)

Waveshare ESP32-S3-Touch-AMOLED-1.75C에서 **Wi-Fi / 개인용 핫스팟이 꺼지거나 연결할 수 없을 때 자동으로 블루투스 모드(L2CAP CoC)로 전환**해 공식 Muse 앱 및 Muse AI와 실시간으로 연동되도록 중계하는 iOS 백그라운드 브리지 앱입니다.

## 동작 방식 (하이브리드 우선순위)
1. **Wi-Fi / 개인용 핫스팟 우선**: 저장된 Wi-Fi(최대 8개, 집 Wi-Fi + 아이폰 개인용 핫스팟 포함)가 켜져 있고 범위 내에 있으면 Wi-Fi로 자동 연결합니다.
2. **자동 블루투스 폴백**: 기기 Wi-Fi를 끄거나 저장된 Wi-Fi가 주변에 없으면, 인증된 BLE L2CAP CoC(`PSM 0x0081`)를 통해 이 앱이 최대 8개의 동시 TCP 스트림을 허용된 클라우드 호스트(`*.metaaivm.com`, `*.muse.ai`, `*.hatch.ai`, `hatch.host`, 포트 `443`/`8443`)로 중계합니다.
3. **종단간 보안 유지**: TLS와 Noise 암호화는 전량 ESP32 내부에서 수행되며, iOS 앱은 암호화된 바이트만 중계합니다.

## 빌드 및 실기기 설치
```bash
cd ios/MuseBLEBridge
xcodegen generate
xcodebuild -project MuseBLEBridge.xcodeproj -scheme MuseBLEBridge \
  -destination 'id=00008160-000655020A80000A' \
  -allowProvisioningUpdates build
```
