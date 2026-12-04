# 원본 업데이트 검증 (2026-12-04)

- 원본 `facebookincubator/muse-gadget-sdk`의 `a05373b`에서 `8b20ea3`까지 82개 커밋(`upstream/main`)을 `main`(`5430167`)에 병합했다. 병합 직전 상태는 태그 `backup/pre-upstream-20261204`로 보존했다.
- 기존 Waveshare 1.75C 로컬 커스터마이징은 모두 유지했다:
  - 한국어 UI (`CONFIG_MUSE_LANGUAGE_KOREAN`, `muse_locale.c`, `translations/ko.json` 총 506개 항목, `muse_font_ko_24.c.gz`, `muse_font_ko_ui_20.c.gz` 재생성)
  - 아비시니안 고양이 v2·햄스터 절차형 아바타 (`avatar/abyssinian/muse_pixel.c`, `avatar/hamster/muse_pixel.c`)
  - 1.75C 도구 (`CONFIG_MUSE_DESK_TOOLS`, `muse_desk_tools.c`, `muse_keypad_show_digits`, `muse_desk_timer_wait`)
  - 하이브리드 Wi-Fi + BLE L2CAP CoC 인터넷 릴레이 폴백 (`CONFIG_MUSE_BLE_RELAY`, `esp32/main/ble_relay.{c,h}`, `network_proxy_tls.{c,h}`, `ios/MuseBLEBridge/`) 및 원본 `MUSE_GADGET_BLE` 비활성화 유지
  - 1.75C 명시적 패널 절전 (`LCD_CMD_DISPOFF` / `SLPIN` / `SLPOUT` / `LCD_CMD_DISPON`)
- 주요 원본 반영 사항:
  - `#525`~`#537` 보드·BLE·전원·오디오 개선(`early_power`, `safe_key`, `safe_display_off`, 30ms I2S DMA + `muse_audio_attach_tx`, `muse_lvgl_hold`, `draw_windows`, `3.30V` `battery_shutdown_mv`, `muse_ble_gate`, `muse_home.c`/`muse_type.c`/`muse_touch.c`/`muse_icons.c`/`muse_passcode_ui.c`, `scale_geometry()`, `stacked_rows()`, `BENCH_PAGES`)
  - `#493` CJK 폴백, `#505`/`#564`/`#565`/`#589`/`#595` 호스트·토큰·소유자 데이터 초기화 강화, `#539`/`#562`/`#566`/`#572` 아바타·메모리·재시작 안정화, `#451`/`#538`/`#555`/`#567` 신규 보드 지원
- 주요 병합 충돌 및 호환성 해결:
  - `components/muse/boards/board_waveshare_s3_175c.c`, `components/muse/CMakeLists.txt`, `components/muse/muse_ble.c`, `components/muse/muse_link.h`, `components/muse/muse_lang.c`, `components/muse/muse_input.c`, `components/muse/muse_ui.c`, `components/muse/muse_settings_ui.c`, `main/app.c`, `main/ble_server.c`에서 원본 구조와 1.75C 한국어·도구·BLE 릴레이·보안 게이트를 통합했다.
  - `muse_settings_ui.c`에서 `page()` 제목이 `LV_SYMBOL_LEFT " "` 접두사 결합 전에 `T(title)`로 번역되도록 수정하고, `drop_all_but()`에 `&s_tools`를 추가했다.
  - `simulator/CMakeLists.txt`와 `simulator/avatar_theme_tests.cmake`에서 macOS Apple 링커용 `-Wl,-U,_muse_pixel_cell_rgb565`를 유지하고, 영문 원문 검증(`muse_settings_text_test`)과 한국어·도구 검증(`muse_settings_korean_test`)을 분리했다.
- 1.75C 4 MiB OTA 슬롯 최적화 및 ESP-IDF v6.0.3 빌드 결과:
  - 초기 `-O2` 기본 빌드에서는 서명된 `muse-gadget.bin`이 `4,263,936`바이트(`0x411000`)로 `0x400000` 앱 슬롯을 `0x11000`바이트(69,632바이트) 초과했다.
  - `devices/sdkconfig.muse-waveshare-s3-175c`에 `# CONFIG_COMPILER_OPTIMIZATION_PERF is not set` 및 `CONFIG_COMPILER_OPTIMIZATION_SIZE=y`를 설정하고 `main/CMakeLists.txt`·`components/muse/CMakeLists.txt`의 `-Os` 목록을 확장하되, 실시간 오디오·LCD 핫패스(`muse_audio.c`, `muse_spk_dsp.c`, `muse_audio_dma.c`, `muse_audio_tx.c`, `muse_audio_tx_esp.c`, `muse_adpcm.c`, `boards/muse_lcd_bands.c`)는 `-O2`를 유지했다.
  - 최종 ESP-IDF v6.0.3 빌드(`esp32/build-upstream-20261204-175c`)에서 서명된 `muse-gadget.bin` `4,132,864`바이트(`0x3f1000`, 비서명 `4,128,768`바이트)로 `0x400000`(`4,194,304`바이트) 파티션에 `0xf000`바이트(`61,440`바이트, `1%`) 여유를 두고 `app_check_size`를 통과했다. 검증 빌드에는 SDK 토큰을 포함하지 않았다.
- 최종 수정 후 검증 통과 내역:
  - 한국어·아비시니안·도구 시뮬레이터(`/tmp/muse-sim-20261204`, `-DMUSE_SIM_KOREAN=ON -DMUSE_SIM_ABYSSINIAN=ON -DMUSE_SIM_DESK_TOOLS=ON`) CTest `72/72` 통과
  - 호스트 단위 테스트 1차 묶음(`PYTHONPATH=tests CC='cc -Wno-error=deprecated-declarations'`, `test_muse_locale.py`, `test_ble_relay.py`, `test_link_ble_lifecycle_contract.py`, `test_waveshare_175c_panel_sleep.py`, `test_lcd_flush_wait.py`, `test_abyssinian_renderer.py`, `test_muse_caption_hint.py`, `test_stopwatch_controls.py`, `test_muse_chat_session.py`) 95건 통과
  - 호스트 단위 테스트 2차 묶음(`PYTHONPATH=tests CC='cc -Wno-error=deprecated-declarations'`, `test_lcd_flush_wait.py`, `test_lcd_band_wait.py`, `test_lcd_bands_recovery.py`, `test_lcd_tearing_effect.py`, `test_motion.py`, `test_hamster_avatar_selection.py`, `test_hamster_renderer.py`, `test_link_vm_api.py`, `test_link_tls_resume.py`, `test_muse_ble_gate.py`, `test_owner_data.py`, `test_owner_reset.py`, `test_muse_voice_note.py`) 66건 통과
- 미검증 경계:
  - 실기기 플래시, 1.75C 실기기 터치·음성·모션·패널 절전, BLE L2CAP CoC iOS 릴레이 실연동, `ios/MuseBLEBridge` Xcode 빌드는 이번 업데이트에서 실행하지 않았다.

## 병합 후 1.75C 후속 개선 및 실기기 검증 (2026-12-04 오후)

- `80e2f5d` (33 ms 프레임·셀 차분·Wi-Fi/BLE 공존·BLE 릴레이 8청크 버스트·-O2 핫패스 복원): 호스트 113건·시뮬레이터 72/72 통과, 1.75C 실기기 플래시·정상 부팅(`wifi=up ble=off`, `33 ms frames`, `corr 0.98`) 확인.
- `89191e4` (도구 `글자 크기` 슬라이더·한국어 5단계 배율 스케일링·대기 중 3 Hz `.`→`..`→`...` 로딩 애니메이션·한국어 `turn_detach()` 영문 임시 안내 억제·누락 번역 3건 추가): 시뮬레이터 72/72 통과 및 실기기 플래시 확인.
- `41ef62b` · `b17d17c` (음성 메모 오디오 전용 전송 + 한국어 1.75C 정식 `RIFF`/`data` WAV 길이 헤더 `muse_hatch_turn_begin_sized`로 `0:00` 해결 + 실측 `loud1s -31.1 dBFS, peak -14.5 dBFS @ 30 dB` 기반 `mic_gain` `36 dB` 튜닝): 호스트 91건·시뮬레이터 72/72 통과, 1.75C 서명 이미지 `0x3f1000`바이트(`0xf000` 여유), 실기기 플래시 및 USB 콘솔 `>mic.gain=36` / `hatch: Connected` / `wifi=up ws=up ble=off` 확인.
- 향후 `upstream/main` 병합 시 위 모든 커스터마이징을 누락 없이 유지하기 위한 기준표는 [`FEATURE_MAP.md`](FEATURE_MAP.md)의 **포크 전용 커스터마이징 보존 목록 (`F01`~`F10`)** 과 **Merge Hotspots**를 따른다.
