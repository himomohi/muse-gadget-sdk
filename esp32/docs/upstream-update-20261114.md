# 원본 업데이트 검증 (2026-11-14)

- 원본 `facebookincubator/muse-gadget-sdk`의 `463bd2a`에서 `4fcf478`까지 58개 커밋을 반영했다. 기존 한국어, 햄스터 및 iOS 브리지 파일은 유지했다.
- 갱신 전 추적 파일 변경은 `Before upstream update 2026-11-14` Git stash에 보관했다. 갱신 후 작업 파일은 별도 통합본과 비교했다.
- ESP-IDF 6.0.3으로 1.75C 한국어·햄스터 설정을 별도 빌드했다. 앱 이미지 0x3f1000바이트, 앱 슬롯 0x400000바이트로 0xf000바이트(61,440바이트, 약 1.46%)가 남았다. 검증 빌드에 SDK 토큰은 넣지 않았다.
- 한국어·햄스터 시뮬레이터의 CTest 36개와 웹 플래셔의 `node --test web-flasher/tests/*.test.mjs` 46개가 통과했다. 한국어 문구와 햄스터 화면도 headless 이미지로 확인했다.
- 기기 설명 검사 12개는 macOS의 `sprintf` 폐기 경고가 `-Werror`로 처리되어 처음 실패했다. `CC='cc -Wno-error=deprecated-declarations'`로 다시 실행해 12개가 통과했다.
- 아바타 설치 검사를 제외한 호스트 검사 1,093개는 최초 실행에서 실패 12건, 오류 7건, 건너뜀 4건이었다. 기기 설명 검사 재실행 외에 로컬 포트 허용 후 HTTP 검사 7개, 기존 FreeInk 소스와 Ninja를 지정한 e-ink·아바타 선택 검사 45개, macOS 경고를 보정한 음성 통화 검사 80개가 각각 통과했다. 최초 실행과 재검사 결과를 구분한다.
- 별도 전체 검사에서 앞선 보드 검사 9개와 아바타 설치·복구 검사 65개의 성공 표시를 확인했다. 이후 이미 별도 실행한 검사가 중복되므로 실행을 중단했다. 따라서 이 전체 실행의 최종 종료 코드는 성공이 아니다.
- 로컬 웹 플래셔에 `bombadil browser test --headless --time-limit 20s --output-path /private/tmp/mus-bombadil-escalated-20261114 file:///private/tmp/mus-sdk-upstream-20261114/web-flasher/index.html`을 실행했다. 기기 연결 없이 탐색했으며 종료 코드 2, `noUnhandledPromiseRejections` 위반 2건이 나왔다. 둘 다 외부 `esp-web-tools@10.4.0`의 `_handleClose`에서 `removeChild` 대상이 null인 예외였다. 파일 URL과 외부 스크립트 계측 경고가 있어 실제 배포 환경 재현 여부는 미확인이다. 임시 재현 기록: `/private/tmp/mus-bombadil-escalated-20261114/trace.jsonl`.
- LVGL 기기 UI는 Bombadil의 웹·터미널 대상에 해당하지 않아 시뮬레이터 검사로 보완했다. 기기 플래시와 실기기 입력·음성 검사는 하지 않았다.
- 임시 ESP-IDF 준비 중 기존 Python 환경의 `tree-sitter`, `esp-coredump`, `esp-idf-monitor`가 갱신되어 각 기존 버전 0.26.0, 1.17.2, 1.10.0으로 복구했다. 패키지 버전과 `pip check`를 확인했다.
