/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// Authenticated BLE L2CAP CoC TCP relay (PSM 0x0081).
// End-to-end TLS and Noise run strictly inside the ESP32; the companion iOS
// app (MuseBLEBridge) only relays opaque TCP bytes for allowed cloud hosts
// when Wi-Fi is off or unavailable.

#define BLE_RELAY_PSM         0x0081
#define BLE_RELAY_MTU         1024
#define BLE_RELAY_MAX_STREAMS 8

typedef void (*ble_relay_state_cb_t)(bool connected);

// Initialize relay state, loopback bridge task, and synchronization primitives.
// Safe to call before nimble_port_init(); NimBLE NPL events are initialized in
// ble_relay_on_sync().
void ble_relay_init(ble_relay_state_cb_t cb);

// Called from ble_server on_sync() after NimBLE host is ready. Registers the
// authenticated L2CAP CoC server on BLE_RELAY_PSM.
void ble_relay_on_sync(void);

// Called on NimBLE reset / stack shutdown. Tears down any active L2CAP channel
// and unblocks pending stream opens.
void ble_relay_on_disconnect(void);

// True while an authenticated L2CAP CoC relay channel is connected.
bool ble_relay_is_connected(void);

// Opens a relayed TCP stream to host:port over the active BLE L2CAP channel.
// Returns a connected local TCP socket fd (caller owns and closes it), or -1.
int ble_relay_open(const char *host, int port, int timeout_ms);

#ifdef __cplusplus
}
#endif
