# 기능 맵

| 기능 | 진입점 | 핵심 파일 | 데이터·의존성 | 검증 |
| --- | --- | --- | --- | --- |
| 1.75C 햄스터 캐릭터 | 기기 메인 화면, 음성 상태, 화면 터치 | `avatar/hamster/muse_pixel.c`의 `muse_pixel_render`·`muse_pixel_cell_rgb565`, `components/muse/muse_ui.c` | `CONFIG_MUSE_AVATAR_HAMSTER`, 64×64 절차형 렌더러 및 셀 단위 차분(`direct`) 갱신 지원. 사용자 지정 `components/muse/avatar/muse_pixel.c`가 우선한다. | `tests/test_hamster_renderer.py`, `tools/muse/make_gifs.py --src avatar/hamster/muse_pixel.c /tmp/hamster-gifs`, 기기 화면 확인 |
| 1.75C 아비시니안 고양이 | 기기 메인 화면, 음성 상태, 화면 터치 | `avatar/abyssinian/muse_pixel.c`의 `muse_pixel_render`·`muse_pixel_cell_rgb565`, `components/muse/muse_ui.c`, `boards/board_waveshare_s3_175c.c` | 1.75C 프로필에서 `CONFIG_MUSE_AVATAR_ABYSSINIAN=y` 및 `33 ms` 프레임 주기(60 Hz AMOLED TE 동기화)를 적용한다. 64×64 Q12 절차형 픽셀 캐릭터와 셀 단위 차분 갱신(`muse_pixel_cell_rgb565`)으로 변경 셀만 재드로잉한다. | `tests/test_abyssinian_renderer.py`, `tools/muse/make_gifs.py --src avatar/abyssinian/muse_pixel.c`, 한국어 시뮬레이터 `-DMUSE_SIM_ABYSSINIAN=ON`의 `muse_simulator_headless`, 1.75C 실기기 `33 ms frames` 확인 |
| 1.75C 도구 | 홈에서 왼쪽 스와이프 후 설정 → 도구 | `components/muse/muse_settings_ui.c`, `muse_desk_tools.c`, `muse_input.c` | 24시간제 시계를 HHMM으로 맞춘다(재부팅 시 재설정). 30초·5분·10분·25분 타이머, 배터리·Wi-Fi 신호 상태와 함께 답변 `글자 크기` 슬라이더를 제공한다. | 시뮬레이터 `-DMUSE_SIM_DESK_TOOLS=ON`, CTest `muse_settings_desk_tools`와 1.75C 펌웨어 빌드 |
| QSPI 화면 전송 완료 대기 | LVGL 화면 갱신 | `components/muse/boards/muse_lcd_bands.c`: `queue_band`, `wait_band`, `band_failed`, `on_chunk_sent` | 원본 업데이트의 완료 세마포어와 busy 상태 확인을 사용한다. 전송 오류에서도 LVGL과 busy 상태를 함께 해제한다. | `python3 -m unittest discover -s tests -p 'test_lcd_*.py'`, 1.75C 빌드. 이번 업데이트의 실기기 검사는 미실시. |
| 한국어 UI와 답변 | 메인 상태, 버튼 메뉴, 터치 설정, 답변과 UTF-8 입력 표시 | `components/muse/muse_lang.c`, `muse_locale.c`, `muse_locale_ui.c`, `translations/ko.json` | `CONFIG_MUSE_UI_LANG_KO=y`, 전체 한글 24 px 글꼴과 작은 UI 20 px 글꼴. 프로토콜·사용자 SSID는 번역하지 않는다. | `tests/test_muse_locale.py`, 한국어 시뮬레이터 CTest, 1.75C 빌드. 키패드 한글 조합 입력은 미구현. |
| 기기 설명과 가이드 | Link `device.guide` 명령, 기기 등록 | `main/noise_control.cpp`, `cmake/device_guide.cmake`, `main/guide.md`, `devices/guides/` | 기기 종류와 보드 설정으로 가이드를 구성한다. 1.75C는 `devices/guides/muse-waveshare-s3-175c.md`를 쓴다. 계약은 `../protocols/DEVICE.md`에 정의한다. | `python3 -m unittest discover -s tests -p 'test_link_device_description.py'` |
| 답변 자막과 진행 표시 | 음성 대화 중 기기 화면 | `components/muse/muse_ui.c`, `muse_chat_session.cpp`, `components/muse/translations/ko.json`, `simulator/tests/caption_layout_harness.c` | 대화 상태와 화면 크기에 따라 자막·진행 상태를 표시한다. 한국어 빌드에서는 5단계 `글자 크기`를 LVGL 배율(`ANSWER_READ` 160~512, `ANSWER_HEARD` 160~256)로 실제 적용하고, Muse 전송·응답 대기 중에는 안내 문구 대신 `.` → `..` → `...` 로딩 애니메이션만 표시하며 20초 `turn_detach()` 영문 임시 답변을 억제해 실제 응답이 바로 보이도록 한다. | 한국어 시뮬레이터 CTest `muse_caption_layout`, `tests/test_muse_locale.py`, `tests/test_muse_reply_progress.py` |
| Muse 음성 메모·텍스트와 지연 | 버튼 음성 메모, 시리얼 `chat`, Wi-Fi/BLE 릴레이 | `components/muse/muse_voice.c`, `muse_chat_session.cpp`, `muse_chat_priv.h`, `muse_chat_text.c`, `boards/board_waveshare_s3_175c.c`, `main/muse_glue.c`, `main/ble_relay.c`, `tools/muse/chat.py` | 음성 메모(`MUSE_NOTE_FIELDS`)는 별도 턴별 텍스트 컨텍스트 없이 오디오(`voice_note.wav`)만 전송하고, 한국어 1.75C 빌드에서는 녹음을 PSRAM에 모은 뒤 `muse_hatch_turn_begin_sized()`로 정식 `RIFF`/`data` 길이 헤더를 채워 `0:00` 재생 시간 표시를 바로잡는다. 1.75C 기본 마이크 게인은 실측(`30 dB` 기준 `loud1s -31.1 dBFS, peak -14.5 dBFS`) 바탕으로 `36 dB`를 적용하며, Wi-Fi 연결 중에는 BLE 광고를 끄고 BLE 릴레이(`ble_relay.c`)는 버스트 송수신을 쓴다. | `tests/test_muse_locale.py`, `tests/test_muse_voice_note.py`, `tests/test_muse_chat_session.py`, `tests/test_ble_relay.py`, `tests/test_muse_wifi_keeper.py`, 실기기 `wifi=up ble=off` 부팅 및 `mic.gain` `36 dB` 확인 |
| 최근 답변·볼륨 제스처 | 1.75C 메인 화면 오른쪽 스와이프, 아바타 위아래 스와이프 | `components/muse/muse_latest_reply.c`, `muse_ui.c`, `muse_volume_swipe.h` | 최근 답변은 재부팅 전까지 PSRAM에 보관한다. 볼륨은 기존 사운드 설정과 동기화한다. | 시뮬레이터 CTest `muse_latest_reply`, `muse_volume_swipe`, `muse_settings_volume_sync` |
| 1.75C 자동 절전 | 설정의 자동 절전 시간, 오른쪽 아래 버튼 | `components/muse/muse_input.c`, `muse_ui.c`, `boards/board_waveshare_s3_175c.c` | 유휴 시간이 지나면 화면을 끈다. 패널에는 표시 끄기 후 절전 진입을 보내고, 복귀 시 120ms 후 표시를 켠다. 배터리 절전에서는 터치도 쉬므로 버튼으로 깨운다. | `python3 -m unittest discover -s tests -p 'test_waveshare_175c_panel_sleep.py'`, 1.75C 펌웨어 빌드와 실기기 화면 소등·복귀 확인 |
| 1.75C 모션 동작 | 설정 → 자동 절전의 들어서 깨우기, 뒤집으면 소리 끄기 | `components/muse/muse_motion.c`, `muse_motion_core.c`, `boards/qmi8658_motion.c`, `muse_settings.c` | QMI8658 센서를 읽고 기능별 켜기 설정을 NVS에 보관한다. 두 동작은 기본값이 꺼짐이다. | `tests/test_motion.py`, 1.75C 펌웨어 빌드와 실기기 모션 확인 |
| Wi-Fi 재연결 | 기기 부팅 또는 기존 Wi-Fi 연결 끊김 | `main/wifi_mgr.c`, `main/app.c` | 마지막 AP로 빠르게 다시 접속하고 AP를 찾지 못하면 검색으로 돌아간다. 부팅 시 연결에 실패해도 재시도한다. | `tests/test_link_wifi_rejoin.py`, `tests/test_wifi_reconnect_unpin.py`, `tests/test_wifi_rejoin_shortcut.py` |
| Muse Link 재연결 | Wi-Fi 복구 후 VM WebSocket 재연결 | `main/noise_control.cpp`의 `tls_resume_failed` | DNS·TCP 단계에서 실패하면 같은 서버의 세션을 보관한다. TLS 단계에서 실패하면 새로 협상한다. | `tests/test_link_tls_resume.py`, 실제 네트워크 복구 시간 측정 |
| 1.75C 한국어 펌웨어 크기 | 1.75C 보드 프로필 빌드 | `CMakeLists.txt`, `devices/sdkconfig.muse-waveshare-s3-175c`, `components/muse/CMakeLists.txt`, `main/CMakeLists.txt`, `partitions_muse.csv` | 1.75C 프로필에서 전역 `CONFIG_COMPILER_OPTIMIZATION_SIZE=y`와 비실시간 모듈 `-Os`를 적용해 한글 폰트·BLE 릴레이를 포함한 앱이 4 MiB OTA 슬롯(`0x400000`)에 들어가게 한다. 오디오·LCD·UI(`muse_ui.c`, `muse_home.c`, `muse_touch.c`)·아바타(`abyssinian/muse_pixel.c`)·음성(`muse_voice*.c`, `muse_chat_session.cpp`)·터널/릴레이(`ble_relay.c`, `noise_*.cpp`)·LVGL(`lv_refr.c`, `draw/sw/*.c`)·AES(`aes.c`)는 `-O2`를 유지한다. | ESP-IDF 6.0.3 빌드에서 `app_check_size` 통과 및 서명 앱 `0x3f1000`바이트(`0xf000`바이트 여유) 확인 |
| 페어링 승인 | 페어링 안내 후 기기 버튼 입력 | `main/link_pairing.c`, `main/app.c`, `components/muse/muse_ui.c` | 현재 승인 안내 이후 시작된 입력만 받는다. | `python3 -m unittest discover -s tests -p 'test_pairing_fresh_press.py'` |
| 답변 선택지 | Muse가 선택지를 보냈을 때 기기 화면 터치 | `components/muse/muse_options_ui.c`, `muse_options.c`, `muse_options_json.c` | 서버에서 수신한 선택지와 현재 대화 상태를 사용한다. | 시뮬레이터 CTest `muse_options_ui`, `muse_options_round_466`, `muse_options_rectangle` |
| 하이브리드 BLE L2CAP CoC 릴레이 | Wi-Fi 미연결 또는 이탈 시 폰(`MuseBLEBridge`) 자동 폴백 | `main/ble_relay.c`, `main/ble_relay.h`, `main/muse_glue.c`, `main/app.c`, `components/network_proxy/network_proxy_tls.{c,h}`, `ios/MuseBLEBridge/` | `CONFIG_MUSE_BLE_RELAY=y`, L2CAP PSM `0x00C3`, `bridge_task()` 스트림당 최대 8청크 버스트 송수신 및 TX 해제 즉시 `wake_bridge()`. Wi-Fi 연결 중에는 BLE 광고를 끄고(`wifi=up ble=off`) 미연결 시에만 자동 재활성화한다. | `tests/test_ble_relay.py`, `tests/test_link_ble_lifecycle_contract.py`, 실기기 `wifi=up ble=off` 힙 확인. iOS 실릴레이 연동은 미실시. |

---

## 포크 전용 커스터마이징 보존 목록 (`upstream/main` 대비)

이 포크(`himomohi/muse-gadget-sdk`, 기본 브랜치 `main`)는 원본 `facebookincubator/muse-gadget-sdk`(`upstream/main`) 위에 아래 커스터마이징을 유지합니다. **원본 병합 시 아래 항목(`F01`~`F10`) 중 어느 것도 덮어쓰거나 누락하면 안 됩니다.**

| ID | 커스텀 기능 | 핵심 파일·심볼 | 반드시 유지할 계약·근거 | 검증 명령/대상 |
| --- | --- | --- | --- | --- |
| `F01` | 한국어 UI·번역·한글 글꼴 | `components/muse/translations/ko.json`, `muse_locale.{c,h}`, `muse_locale_ui.{c,h}`, `muse_lang.c`, `fonts/muse_font_ko_*.c.gz`, `fonts/muse_font_cjk_pre_korean.c.gz`, `tools/muse/gen_locale.py`, `gen_korean_fonts.py`, `muse_settings_ui.c:page()` | `CONFIG_MUSE_UI_LANG_KO` → `select MUSE_LANGUAGE_KOREAN`. `muse_settings_ui.c:page()`에서 `LV_SYMBOL_LEFT " "` 결합 **전에** `T(title)`로 먼저 번역한다. 원본 신규 영문 키 추가 시 `ko.json`에 번역 추가 후 `gen_locale.py` 실행. | `python3 -m unittest tests/test_muse_locale.py`, CTest `muse_settings_korean_*` |
| `F02` | 아비시니안·햄스터 절차형 아바타 + 셀 차분 + 33 ms 프레임 | `avatar/abyssinian/muse_pixel.c`, `avatar/hamster/muse_pixel.c`, `boards/board_waveshare_s3_175c.c`, `simulator/CMakeLists.txt`, `simulator/avatar_theme_tests.cmake` | `CONFIG_MUSE_AVATAR_ABYSSINIAN=y`, `muse_pixel_cell_rgb565(x, y)` 심볼 유지(macOS 시뮬레이터 `-Wl,-U,_muse_pixel_cell_rgb565`), 1.75C `.frame_ms = 33`(60 Hz AMOLED TE 동기). | `tests/test_abyssinian_renderer.py`, `tests/test_hamster_renderer.py`, `-DMUSE_SIM_ABYSSINIAN=ON` |
| `F03` | 1.75C `도구(TOOLS)` & 글자 크기 슬라이더 | `components/muse/muse_desk_tools.{c,h}`, `muse_settings_ui.c`, `muse_keypad.{c,h}`, `Kconfig` | `CONFIG_MUSE_DESK_TOOLS=y`. `build_tools_page()`에 시계(`HHMM`)·타이머·배터리·Wi-Fi 신호 + `글자 크기` 슬라이더(`s_tool_text_sl`, `on_tool_text_size`) 유지. `drop()`/`drop_all_but()`에서 `&s_tools` 및 포인터 정리. | CTest `muse_settings_desk_tools` (`-DMUSE_SIM_DESK_TOOLS=ON`) |
| `F04` | 한국어 5단계 답변 글자 크기 배율 스케일링 | `components/muse/muse_ui.c`, `simulator/tests/caption_layout_harness.c` | `answer_layout_t`의 `scale` 필드와 함께 `zoom` / `layout_zoom()` 유지. 한국어 1.75C에서 `KO_READ_ZOOM = {160, 200, 256, 336, 512}`, `KO_HEARD_ZOOM = {160, 184, 208, 232, 256}`로 5단계 전부 실제 확대·축소(`XLARGE` 기본 `scale=2, zoom=512`로 `caption_layout_harness` 호환 유지). | CTest `muse_caption_layout` (`-DMUSE_SIM_KOREAN=ON`) |
| `F05` | 전송·대기 중 `...` 3 Hz 로딩 애니메이션 & 영문 안내 억제 | `components/muse/muse_ui.c`, `muse_chat_session.cpp`, `translations/ko.json` | `MUSE_MODE_THINKING` 중 `is_waiting_caption()` 해당 문구 대신 `.` → `..` → `...` (3 Hz, `s_loading_phase`) 표시, 실답변 수신 시 즉시 전환. `muse_chat_session.cpp`에서 20초 `turn_detach()`(`"Muse is working on it..."`) 정의·호출을 `#if !CONFIG_MUSE_LANGUAGE_KOREAN`으로 억제. | CTest `muse_caption_layout`, `tests/test_muse_chat_session.py` |
| `F06` | 오디오 전용 음성 메모 + 정식 WAV 길이 헤더 + `36 dB` 게인 | `components/muse/muse_chat_priv.h`, `muse_chat_text.c`, `muse_chat.h`, `muse_chat_session.cpp`, `muse_chat_link.c`, `muse_voice.c`, `boards/board_waveshare_s3_175c.c`, `muse_settings.c` | `MUSE_NOTE_FIELDS`는 추가 텍스트 컨텍스트 없이 `"message":""`와 `voice_note.wav`만 전송. 한국어 `HOLD_NOTES` 빌드(`NOTE_SIZED_WAV=1`)는 `muse_chat_turn_begin_sized()`와 `muse_chat_wav_header_sized()`로 정식 `RIFF`/`data` 길이 헤더 전송(`0:00` 방지). 1.75C `mic_gain_speech_max_db` 및 기본 게인 `MUSE_MIC_GAIN_MAX`(36 dB). | `tests/test_muse_voice_note.py`, `tests/test_muse_locale.py`, `tests/test_muse_chat_link_errors.py`, 실기기 `mic_gain=36` |
| `F07` | 하이브리드 BLE L2CAP CoC 릴레이 & Wi-Fi 우선 BLE 해제 | `main/ble_relay.{c,h}`, `main/muse_glue.{c,h}`, `main/app.c`, `main/ble_server.c`, `components/muse/muse_ble.c`, `components/muse/muse_link.{c,h}`, `components/network_proxy/network_proxy_tls.{c,h}`, `ios/MuseBLEBridge/` | `CONFIG_MUSE_BLE_RELAY=y`, 원본 `CONFIG_MUSE_GADGET_BLE_*` 비활성 유지. 부팅 시 stale `ble_on` 정리 및 Wi-Fi 연결 중 BLE 광고 중단(`ble=off`), 미연결 시 자동 복구. `ble_relay.c` 8청크 버스트 + `wake_bridge()`. | `tests/test_ble_relay.py`, `tests/test_link_ble_lifecycle_contract.py`, 실기기 `wifi=up ble=off` |
| `F08` | 1.75C AMOLED 명시적 패널 절전 | `components/muse/boards/board_waveshare_s3_175c.c` | `panel_sleep()`에서 `#if CONFIG_MUSE_BOARD_WAVESHARE_S3_175C`일 때 `DISPOFF` → `SLPIN` → `120 ms` → `SLPOUT` → `120 ms` → `DISPON` 순서 유지. | `tests/test_waveshare_175c_panel_sleep.py` |
| `F09` | 1.75C 4 MiB OTA 슬롯 fitting + 핫패스 `-O2` | `devices/sdkconfig.muse-waveshare-s3-175c`, `esp32/CMakeLists.txt`, `components/muse/CMakeLists.txt`, `main/CMakeLists.txt` | 전역 `CONFIG_COMPILER_OPTIMIZATION_SIZE=y`, NimBLE 데모 GATT 비활성화, 미사용 LVGL 예제·모노 테마·위젯 13종 비활성화 유지. 오디오·LCD·UI(`muse_ui`, `muse_home`, `muse_touch`)·아비시니안·음성·`ble_relay`·`noise_*`·LVGL(`lv_refr`, `draw/sw/*.c`)·AES(`aes.c`)만 `-O2` 유지. | ESP-IDF v6.0.3 `app_check_size` (`<= 0x400000`) |
| `F10` | 1.75C 장치 가이드 정책 & 보안 규칙 | `devices/guides/muse-waveshare-s3-175c.md`, `.gitignore`, `.sdk-token`(비추적) | 장치 가이드는 2,048바이트 정책 한도 내 유지(한국어 기본 응답 규칙 포함). `.sdk-token`, `sdkconfig`, 시리얼 로그는 절대 커밋·출력하지 않음. | `tests/test_link_device_description.py`, `tools/redact.py` |

---

## 원본 병합 시 충돌 주의 파일 (`Merge Hotspots`)

`upstream/main` 병합 시 아래 파일에서 충돌이 잦으며, 충돌 해결 시 반드시 우측 기준을 따릅니다.

1. `esp32/components/muse/muse_ui.c`: 원본 레이아웃/테마 변경을 수용하되 `KO_READ_ZOOM`, `KO_HEARD_ZOOM`, `layout_zoom()`, `is_waiting_caption()`, `s_loading_phase`를 반드시 유지합니다.
2. `esp32/components/muse/muse_settings_ui.c`: 원본 페이지 구조는 유지하되 `page()` 내 `T(title)` 선번역, `drop()`/`drop_all_but()`의 `&s_tools` 및 포인터 초기화, `build_tools_page()`/`tick_tools()`의 `s_tool_text_sl`을 유지합니다.
3. `esp32/components/muse/muse_voice.c` · `muse_chat_session.cpp` · `muse_chat_priv.h` · `muse_chat_text.c` · `muse_chat_link.c` · `muse_chat.h`: 오디오 전용 `MUSE_NOTE_FIELDS`, `muse_chat_wav_header_sized()`, `muse_chat_turn_begin_sized()`, `NOTE_SIZED_WAV`, `#if !CONFIG_MUSE_LANGUAGE_KOREAN` `turn_detach()` 가드를 유지합니다.
4. `esp32/components/muse/boards/board_waveshare_s3_175c.c` · `muse_settings.c`: 원본 보드/전원 계약(`early_power`, `safe_display_off`, `muse_audio_attach_tx`, `3300 mV`)은 수용하되 `.frame_ms = 33`, `panel_sleep()`, `.mic_gain_speech_max_db = MUSE_MIC_GAIN_MAX`, 1.75C 기본 게인 `36 dB`를 유지합니다.
5. `esp32/CMakeLists.txt` · `components/muse/CMakeLists.txt` · `main/CMakeLists.txt` · `devices/sdkconfig.muse-waveshare-s3-175c`: 4 MiB OTA 슬롯(`0x400000`) 초과를 막기 위해 `-Os` 기본 + 선별 `-O2` 핫패스 목록을 함께 갱신하고, 신규 C 파일이 추가되면 `-Os` 또는 `-O2` 성격을 구분해 배치합니다.
6. `esp32/main/app.c` · `main/ble_server.c` · `main/muse_glue.c` · `components/muse/muse_ble.c` · `components/muse/muse_link.{c,h}`: 원본 페어링·보안·세션 개선은 유지하고 `CONFIG_MUSE_BLE_RELAY` 훅과 Wi-Fi 연결 시 BLE 자동 해제를 보존합니다.
7. `esp32/simulator/CMakeLists.txt` · `simulator/avatar_theme_tests.cmake`: `-Wl,-U,_muse_pixel_cell_rgb565`와 `MUSE_SIM_KOREAN` / `MUSE_SIM_DESK_TOOLS` 타깃 분리를 유지합니다.

---

## 원본(`upstream/main`) 업데이트 및 검증 표준 절차

1. **백업 & 병합:**
   - 백업 태그 생성(`git tag backup/pre-upstream-YYYYMMDD`) 후 `git fetch upstream && git merge upstream/main`.
   - 충돌 해결 시 위 **보존 목록(`F01`~`F10`)** 과 **Merge Hotspots** 대조.
2. **번역·호스트 테스트:**
   - `python3 esp32/tools/muse/gen_locale.py`
   - `cd esp32 && PYTHONPATH=tests python3 -m unittest` (최소 `test_muse_locale`, `test_muse_voice_note`, `test_muse_chat_session`, `test_muse_chat_link_note`, `test_muse_chat_link_errors`, `test_chat_stream_bodies`, `test_abyssinian_renderer`, `test_hamster_renderer`, `test_ble_relay`, `test_link_ble_lifecycle_contract`, `test_waveshare_175c_panel_sleep`, `test_link_device_description`, `test_muse_wifi_keeper`, `test_lcd_*`)
3. **한국어 시뮬레이터 CTest:**
   - `cmake -S esp32/simulator -B /tmp/muse-sim -DMUSE_SIM_KOREAN=ON -DMUSE_SIM_ABYSSINIAN=ON -DMUSE_SIM_DESK_TOOLS=ON && cmake --build /tmp/muse-sim -j && ctest --test-dir /tmp/muse-sim --output-on-failure`
4. **1.75C ESP-IDF v6.0.3 빌드 & 슬롯 검사:**
   - `umask 077` 상태에서 `.sdk-token` 주입(`sdkconfig` `0600`), `idf.py build` 후 `app_check_size` (`<= 0x400000`) 및 `No SDK token` 경고 없음 확인.
5. **실기기 플래시 & 부팅 확인:**
   - `esptool` 플래시 → `power-on` 부팅, `wifi=up ws=up ble=off`, `33 ms frames`, `mic_gain=36`, 내부 힙 정상 확인. (로그는 `tools/redact.py` 통과)
6. **원격 푸시 규칙:**
   - 사용자 개인 포크(`origin` = `himomohi/muse-gadget-sdk`)는 사용자가 메인테이너이므로 **PR 대신 `git push origin main`으로 직접 푸시**한다 (`upstream`에는 절대 푸시하지 않음, 저장소 로컬 `user.email`은 GitHub noreply 유지).
   - 병합 결과를 `docs/upstream-update-YYYYMMDD.md`와 본 `FEATURE_MAP.md`에 갱신한다.
