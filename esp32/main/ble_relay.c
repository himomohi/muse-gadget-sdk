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

#include "ble_relay.h"
#include "sdkconfig.h"

#if CONFIG_MUSE_BLE_RELAY && CONFIG_BT_NIMBLE_ENABLED

#include <errno.h>
#include <fcntl.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#include <netinet/in.h>
#include <netinet/tcp.h>

#include "esp_attr.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#include "host/ble_gap.h"
#include "host/ble_hs.h"
#include "host/ble_l2cap.h"
#include "nimble/nimble_port.h"
#include "os/os_mbuf.h"

static const char *TAG = "ble.relay";

#define MSG_OPEN     0x01
#define MSG_OPEN_OK  0x02
#define MSG_OPEN_ERR 0x03
#define MSG_DATA     0x04
#define MSG_CLOSE    0x05
#define MSG_PING     0x06
#define MSG_PONG     0x07

#define FRAME_HDR_LEN  5
#define MAX_PAYLOAD    (BLE_RELAY_MTU - FRAME_HDR_LEN)
#define RX_RING_SIZE   16384
#define TX_RING_SIZE   32768
#define COC_MBUF_COUNT 16
#define COC_MBUF_BLOCK 1040

typedef struct {
    bool active;
    bool open_pending;
    bool open_ok;
    bool remote_closed;
    uint8_t open_err;
    uint16_t sid;
    int bridge_fd;
    SemaphoreHandle_t open_sem;
    size_t rx_head;
    size_t rx_tail;
    size_t rx_len;
} relay_stream_t;

static EXT_RAM_BSS_ATTR uint8_t s_rx_rings[BLE_RELAY_MAX_STREAMS][RX_RING_SIZE];
static EXT_RAM_BSS_ATTR uint8_t s_tx_ring[TX_RING_SIZE];
static EXT_RAM_BSS_ATTR uint8_t s_coc_mbuf_mem[OS_MEMPOOL_BYTES(COC_MBUF_COUNT, COC_MBUF_BLOCK)];
static EXT_RAM_BSS_ATTR uint8_t s_rx_frame_buf[BLE_RELAY_MTU + 64];

static struct os_mempool s_coc_mempool;
static struct os_mbuf_pool s_coc_mbuf_pool;
static bool s_pool_inited = false;

static relay_stream_t s_streams[BLE_RELAY_MAX_STREAMS];
static SemaphoreHandle_t s_lock = NULL;
static SemaphoreHandle_t s_tx_lock = NULL;
static size_t s_tx_head = 0;
static size_t s_tx_tail = 0;
static size_t s_tx_len = 0;
static bool s_tx_stalled = false;

static struct ble_l2cap_chan *s_chan = NULL;
static atomic_bool s_connected = ATOMIC_VAR_INIT(false);
static ble_relay_state_cb_t s_state_cb = NULL;
static uint16_t s_next_sid = 1;

static struct ble_npl_event s_tx_event;
static bool s_tx_event_inited = false;
static bool s_server_registered = false;

static int s_wake_fd = -1;
static uint16_t s_wake_port = 0;

// Frame parser state (accessed only on NimBLE host task).
static uint8_t s_parse_hdr[FRAME_HDR_LEN];
static size_t s_parse_hdr_pos = 0;
static uint8_t s_parse_type = 0;
static uint16_t s_parse_sid = 0;
static uint16_t s_parse_len = 0;
static size_t s_parse_body_pos = 0;

static void wake_bridge(void) {
    if (s_wake_fd < 0 || s_wake_port == 0) return;
    struct sockaddr_in addr = {
        .sin_family = AF_INET,
        .sin_port = htons(s_wake_port),
        .sin_addr.s_addr = htonl(INADDR_LOOPBACK),
    };
    uint8_t b = 1;
    (void)sendto(s_wake_fd, &b, 1, MSG_DONTWAIT, (struct sockaddr *)&addr, sizeof(addr));
}

static bool init_coc_pool(void) {
    if (s_pool_inited) return true;
    int rc = os_mempool_init(&s_coc_mempool, COC_MBUF_COUNT, COC_MBUF_BLOCK,
                             s_coc_mbuf_mem, "ble_relay_coc");
    if (rc != 0) {
        ESP_LOGE(TAG, "os_mempool_init failed rc=%d", rc);
        return false;
    }
    rc = os_mbuf_pool_init(&s_coc_mbuf_pool, &s_coc_mempool, COC_MBUF_BLOCK, COC_MBUF_COUNT);
    if (rc != 0) {
        ESP_LOGE(TAG, "os_mbuf_pool_init failed rc=%d", rc);
        return false;
    }
    s_pool_inited = true;
    return true;
}

static void tx_kick(void) {
    if (s_tx_event_inited && atomic_load(&s_connected)) {
        ble_npl_eventq_put(nimble_port_get_dflt_eventq(), &s_tx_event);
    }
}

static bool tx_enqueue_frame(uint8_t type, uint16_t sid, const uint8_t *payload, uint16_t len) {
    if (!atomic_load(&s_connected) || !s_tx_lock) return false;
    size_t total = FRAME_HDR_LEN + len;
    if (total > BLE_RELAY_MTU) return false;

    uint8_t hdr[FRAME_HDR_LEN] = {
        type,
        (uint8_t)(sid & 0xFF),
        (uint8_t)(sid >> 8),
        (uint8_t)(len & 0xFF),
        (uint8_t)(len >> 8),
    };

    xSemaphoreTake(s_tx_lock, portMAX_DELAY);
    if (TX_RING_SIZE - s_tx_len < total) {
        xSemaphoreGive(s_tx_lock);
        return false;
    }
    for (size_t i = 0; i < FRAME_HDR_LEN; i++) {
        s_tx_ring[s_tx_head] = hdr[i];
        s_tx_head = (s_tx_head + 1) % TX_RING_SIZE;
    }
    if (len > 0 && payload) {
        size_t first = TX_RING_SIZE - s_tx_head;
        if (first > len) first = len;
        memcpy(s_tx_ring + s_tx_head, payload, first);
        if (len > first) {
            memcpy(s_tx_ring, payload + first, len - first);
        }
        s_tx_head = (s_tx_head + len) % TX_RING_SIZE;
    }
    s_tx_len += total;
    xSemaphoreGive(s_tx_lock);

    tx_kick();
    return true;
}

static void tx_drain_on_nimble(void) {
    if (!s_chan || !atomic_load(&s_connected) || !s_tx_lock) return;
    if (s_tx_stalled) return;

    uint8_t chunk[BLE_RELAY_MTU];
    bool sent_any = false;
    for (;;) {
        xSemaphoreTake(s_tx_lock, portMAX_DELAY);
        size_t avail = s_tx_len;
        if (avail == 0) {
            xSemaphoreGive(s_tx_lock);
            break;
        }
        size_t send_len = avail > BLE_RELAY_MTU ? BLE_RELAY_MTU : avail;
        size_t first = TX_RING_SIZE - s_tx_tail;
        if (first > send_len) first = send_len;
        memcpy(chunk, s_tx_ring + s_tx_tail, first);
        if (send_len > first) {
            memcpy(chunk + first, s_tx_ring, send_len - first);
        }
        xSemaphoreGive(s_tx_lock);

        struct os_mbuf *om = os_mbuf_get_pkthdr(&s_coc_mbuf_pool, 0);
        if (!om) {
            break;
        }
        if (os_mbuf_append(om, chunk, send_len) != 0) {
            os_mbuf_free_chain(om);
            break;
        }
        int rc = ble_l2cap_send(s_chan, om);
        if (rc == 0 || rc == BLE_HS_ESTALLED) {
            // NimBLE accepted ownership of om in both 0 and BLE_HS_ESTALLED.
            xSemaphoreTake(s_tx_lock, portMAX_DELAY);
            if (s_tx_len >= send_len) {
                s_tx_tail = (s_tx_tail + send_len) % TX_RING_SIZE;
                s_tx_len -= send_len;
            }
            xSemaphoreGive(s_tx_lock);
            sent_any = true;
            if (rc == BLE_HS_ESTALLED) {
                s_tx_stalled = true;
                break;
            }
        } else {
            os_mbuf_free_chain(om);
            if (rc == BLE_HS_EBUSY || rc == BLE_HS_ENOMEM) {
                s_tx_stalled = true;
            } else {
                ESP_LOGW(TAG, "ble_l2cap_send failed rc=%d", rc);
            }
            break;
        }
    }
    if (sent_any) {
        wake_bridge();
    }
}

static void tx_event_cb(struct ble_npl_event *ev) {
    (void)ev;
    tx_drain_on_nimble();
}

static int find_stream_locked(uint16_t sid) {
    for (int i = 0; i < BLE_RELAY_MAX_STREAMS; i++) {
        if (s_streams[i].active && s_streams[i].sid == sid) return i;
    }
    return -1;
}

static void close_stream_locked(int idx) {
    relay_stream_t *st = &s_streams[idx];
    if (st->bridge_fd >= 0) {
        close(st->bridge_fd);
        st->bridge_fd = -1;
    }
    st->active = false;
    st->remote_closed = false;
    st->rx_head = st->rx_tail = st->rx_len = 0;
    if (st->open_pending) {
        st->open_pending = false;
        st->open_ok = false;
        xSemaphoreGive(st->open_sem);
    }
}

static void reset_all_streams(void) {
    if (!s_lock) return;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    for (int i = 0; i < BLE_RELAY_MAX_STREAMS; i++) {
        if (s_streams[i].active || s_streams[i].open_pending) {
            close_stream_locked(i);
        }
    }
    xSemaphoreGive(s_lock);
    wake_bridge();
}

static void handle_frame(uint8_t type, uint16_t sid, const uint8_t *body, uint16_t len) {
    if (type == MSG_PING) {
        tx_enqueue_frame(MSG_PONG, sid, body, len);
        return;
    }
    if (type == MSG_PONG) {
        return;
    }
    if (!s_lock) return;

    xSemaphoreTake(s_lock, portMAX_DELAY);
    int idx = find_stream_locked(sid);
    if (idx < 0) {
        xSemaphoreGive(s_lock);
        return;
    }
    relay_stream_t *st = &s_streams[idx];

    if (type == MSG_OPEN_OK) {
        if (st->open_pending) {
            st->open_ok = true;
            st->open_pending = false;
            xSemaphoreGive(st->open_sem);
        }
    } else if (type == MSG_OPEN_ERR) {
        if (st->open_pending) {
            st->open_ok = false;
            st->open_err = (len >= 1 && body) ? body[0] : 0;
            st->open_pending = false;
            xSemaphoreGive(st->open_sem);
        }
    } else if (type == MSG_DATA) {
        if (len > 0 && body) {
            size_t space = RX_RING_SIZE - st->rx_len;
            size_t copy = len <= space ? len : space;
            if (copy < len) {
                ESP_LOGW(TAG, "stream sid=%u RX ring overflow (%u > %u)",
                         sid, (unsigned)len, (unsigned)space);
            }
            if (copy > 0) {
                size_t first = RX_RING_SIZE - st->rx_head;
                if (first > copy) first = copy;
                memcpy(s_rx_rings[idx] + st->rx_head, body, first);
                if (copy > first) {
                    memcpy(s_rx_rings[idx], body + first, copy - first);
                }
                st->rx_head = (st->rx_head + copy) % RX_RING_SIZE;
                st->rx_len += copy;
            }
        }
    } else if (type == MSG_CLOSE) {
        st->remote_closed = true;
        if (st->open_pending) {
            st->open_ok = false;
            st->open_pending = false;
            xSemaphoreGive(st->open_sem);
        }
    }
    xSemaphoreGive(s_lock);
    wake_bridge();
}

static void rx_feed_bytes(const uint8_t *data, size_t len) {
    size_t off = 0;
    while (off < len) {
        if (s_parse_hdr_pos < FRAME_HDR_LEN) {
            size_t need = FRAME_HDR_LEN - s_parse_hdr_pos;
            size_t take = (len - off) < need ? (len - off) : need;
            memcpy(s_parse_hdr + s_parse_hdr_pos, data + off, take);
            s_parse_hdr_pos += take;
            off += take;
            if (s_parse_hdr_pos == FRAME_HDR_LEN) {
                s_parse_type = s_parse_hdr[0];
                s_parse_sid = (uint16_t)s_parse_hdr[1] | ((uint16_t)s_parse_hdr[2] << 8);
                s_parse_len = (uint16_t)s_parse_hdr[3] | ((uint16_t)s_parse_hdr[4] << 8);
                s_parse_body_pos = 0;
                if (s_parse_len == 0) {
                    handle_frame(s_parse_type, s_parse_sid, NULL, 0);
                    s_parse_hdr_pos = 0;
                } else if (s_parse_len > sizeof(s_rx_frame_buf)) {
                    ESP_LOGW(TAG, "invalid frame len=%u; resetting parser", s_parse_len);
                    s_parse_hdr_pos = 0;
                    return;
                }
            }
        } else {
            size_t need = s_parse_len - s_parse_body_pos;
            size_t take = (len - off) < need ? (len - off) : need;
            memcpy(s_rx_frame_buf + s_parse_body_pos, data + off, take);
            s_parse_body_pos += take;
            off += take;
            if (s_parse_body_pos == s_parse_len) {
                handle_frame(s_parse_type, s_parse_sid, s_rx_frame_buf, s_parse_len);
                s_parse_hdr_pos = 0;
                s_parse_body_pos = 0;
            }
        }
    }
}

static int post_rx_mbuf(struct ble_l2cap_chan *chan) {
    struct os_mbuf *om = os_mbuf_get_pkthdr(&s_coc_mbuf_pool, 0);
    if (!om) {
        ESP_LOGE(TAG, "out of CoC RX mbufs");
        return BLE_HS_ENOMEM;
    }
    int rc = ble_l2cap_recv_ready(chan, om);
    if (rc != 0) {
        os_mbuf_free_chain(om);
        ESP_LOGW(TAG, "ble_l2cap_recv_ready failed rc=%d", rc);
    }
    return rc;
}

static void notify_state(bool connected) {
    bool prev = atomic_exchange(&s_connected, connected);
    if (prev != connected && s_state_cb) {
        s_state_cb(connected);
    }
}

static int l2cap_event_cb(struct ble_l2cap_event *ev, void *arg) {
    (void)arg;
    switch (ev->type) {
    case BLE_L2CAP_EVENT_COC_ACCEPT: {
        struct ble_gap_conn_desc desc;
        if (ble_gap_conn_find(ev->accept.conn_handle, &desc) != 0 ||
            !desc.sec_state.encrypted || !desc.sec_state.authenticated) {
            ESP_LOGW(TAG, "rejecting unauthenticated L2CAP CoC accept (conn=%u)",
                     ev->accept.conn_handle);
            return BLE_HS_EAUTHEN;
        }
        return post_rx_mbuf(ev->accept.chan);
    }
    case BLE_L2CAP_EVENT_COC_CONNECTED: {
        if (ev->connect.status != 0) {
            ESP_LOGW(TAG, "L2CAP CoC connect failed status=%d", ev->connect.status);
            return 0;
        }
        s_chan = ev->connect.chan;
        s_parse_hdr_pos = 0;
        s_parse_body_pos = 0;
        xSemaphoreTake(s_tx_lock, portMAX_DELAY);
        s_tx_head = s_tx_tail = s_tx_len = 0;
        s_tx_stalled = false;
        xSemaphoreGive(s_tx_lock);
        ESP_LOGI(TAG, "L2CAP CoC relay connected (psm=0x%04x)", BLE_RELAY_PSM);
        notify_state(true);
        return 0;
    }
    case BLE_L2CAP_EVENT_COC_DISCONNECTED: {
        ESP_LOGI(TAG, "L2CAP CoC relay disconnected");
        if (s_chan == ev->disconnect.chan) {
            s_chan = NULL;
        }
        s_tx_stalled = false;
        notify_state(false);
        reset_all_streams();
        return 0;
    }
    case BLE_L2CAP_EVENT_COC_DATA_RECEIVED: {
        struct os_mbuf *om = ev->receive.sdu_rx;
        if (om) {
            uint16_t pkt_len = OS_MBUF_PKTLEN(om);
            uint8_t tmp[BLE_RELAY_MTU];
            uint16_t off = 0;
            while (off < pkt_len) {
                uint16_t chunk = (pkt_len - off) > sizeof(tmp) ? sizeof(tmp) : (pkt_len - off);
                if (os_mbuf_copydata(om, off, chunk, tmp) == 0) {
                    rx_feed_bytes(tmp, chunk);
                }
                off += chunk;
            }
            os_mbuf_free_chain(om);
        }
        if (ev->receive.chan) {
            post_rx_mbuf(ev->receive.chan);
        }
        return 0;
    }
    case BLE_L2CAP_EVENT_COC_TX_UNSTALLED: {
        s_tx_stalled = false;
        tx_drain_on_nimble();
        return 0;
    }
    default:
        return 0;
    }
}

static bool create_loopback_pair(int *client_fd_out, int *bridge_fd_out) {
    *client_fd_out = -1;
    *bridge_fd_out = -1;

    int lfd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (lfd < 0) return false;

    int one = 1;
    setsockopt(lfd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));

    struct sockaddr_in addr = {
        .sin_family = AF_INET,
        .sin_port = 0,
        .sin_addr.s_addr = htonl(INADDR_LOOPBACK),
    };
    if (bind(lfd, (struct sockaddr *)&addr, sizeof(addr)) != 0 || listen(lfd, 1) != 0) {
        close(lfd);
        return false;
    }
    socklen_t alen = sizeof(addr);
    if (getsockname(lfd, (struct sockaddr *)&addr, &alen) != 0) {
        close(lfd);
        return false;
    }

    int cfd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (cfd < 0) {
        close(lfd);
        return false;
    }
    setsockopt(cfd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
    int flags = fcntl(cfd, F_GETFL, 0);
    fcntl(cfd, F_SETFL, flags | O_NONBLOCK);
    int rc = connect(cfd, (struct sockaddr *)&addr, sizeof(addr));
    if (rc != 0 && errno != EINPROGRESS) {
        close(cfd);
        close(lfd);
        return false;
    }

    int bfd = accept(lfd, NULL, NULL);
    close(lfd);
    if (bfd < 0) {
        close(cfd);
        return false;
    }
    // Wait briefly for client connect completion, then restore blocking on cfd
    // (esp_tls adopts cfd as a normal blocking socket) and keep bfd non-blocking.
    fd_set wset;
    FD_ZERO(&wset);
    FD_SET(cfd, &wset);
    struct timeval tv = { .tv_sec = 1, .tv_usec = 0 };
    if (select(cfd + 1, NULL, &wset, NULL, &tv) <= 0) {
        close(cfd);
        close(bfd);
        return false;
    }
    fcntl(cfd, F_SETFL, flags & ~O_NONBLOCK);
    setsockopt(bfd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
    int bflags = fcntl(bfd, F_GETFL, 0);
    fcntl(bfd, F_SETFL, bflags | O_NONBLOCK);

    *client_fd_out = cfd;
    *bridge_fd_out = bfd;
    return true;
}

static void bridge_task(void *arg) {
    (void)arg;
    uint8_t buf[MAX_PAYLOAD];
    for (;;) {
        fd_set rset, wset;
        FD_ZERO(&rset);
        FD_ZERO(&wset);
        int maxfd = -1;
        if (s_wake_fd >= 0) {
            FD_SET(s_wake_fd, &rset);
            maxfd = s_wake_fd;
        }

        int fds[BLE_RELAY_MAX_STREAMS];
        uint16_t sids[BLE_RELAY_MAX_STREAMS];
        bool has_rx[BLE_RELAY_MAX_STREAMS];
        bool rclosed[BLE_RELAY_MAX_STREAMS];

        xSemaphoreTake(s_lock, portMAX_DELAY);
        for (int i = 0; i < BLE_RELAY_MAX_STREAMS; i++) {
            fds[i] = -1;
            sids[i] = 0;
            has_rx[i] = false;
            rclosed[i] = false;
            if (!s_streams[i].active || s_streams[i].open_pending || s_streams[i].bridge_fd < 0) {
                continue;
            }
            int fd = s_streams[i].bridge_fd;
            fds[i] = fd;
            sids[i] = s_streams[i].sid;
            has_rx[i] = s_streams[i].rx_len > 0;
            rclosed[i] = s_streams[i].remote_closed;
            FD_SET(fd, &rset);
            if (has_rx[i]) FD_SET(fd, &wset);
            if (fd > maxfd) maxfd = fd;
        }
        xSemaphoreGive(s_lock);

        struct timeval tv = { .tv_sec = 0, .tv_usec = 200000 };
        int n = select(maxfd + 1, &rset, &wset, NULL, &tv);
        if (n < 0) {
            vTaskDelay(pdMS_TO_TICKS(20));
            continue;
        }

        if (s_wake_fd >= 0 && FD_ISSET(s_wake_fd, &rset)) {
            uint8_t drain[16];
            while (recv(s_wake_fd, drain, sizeof(drain), MSG_DONTWAIT) > 0) {}
        }

        for (int i = 0; i < BLE_RELAY_MAX_STREAMS; i++) {
            int fd = fds[i];
            if (fd < 0) continue;

            // 1. Flush BLE RX ring -> local bridge socket -> ESP32 caller
            if (has_rx[i] && FD_ISSET(fd, &wset)) {
                bool drop = false;
                for (int burst = 0; burst < 8; burst++) {
                    size_t to_send = 0;
                    xSemaphoreTake(s_lock, portMAX_DELAY);
                    if (s_streams[i].active && s_streams[i].bridge_fd == fd && s_streams[i].rx_len > 0) {
                        size_t avail = s_streams[i].rx_len;
                        to_send = avail > sizeof(buf) ? sizeof(buf) : avail;
                        size_t first = RX_RING_SIZE - s_streams[i].rx_tail;
                        if (first > to_send) first = to_send;
                        memcpy(buf, s_rx_rings[i] + s_streams[i].rx_tail, first);
                        if (to_send > first) {
                            memcpy(buf + first, s_rx_rings[i], to_send - first);
                        }
                    }
                    xSemaphoreGive(s_lock);

                    if (to_send == 0) break;
                    ssize_t sent = send(fd, buf, to_send, MSG_DONTWAIT);
                    if (sent > 0) {
                        xSemaphoreTake(s_lock, portMAX_DELAY);
                        if (s_streams[i].active && s_streams[i].bridge_fd == fd &&
                            s_streams[i].rx_len >= (size_t)sent) {
                            s_streams[i].rx_tail = (s_streams[i].rx_tail + (size_t)sent) % RX_RING_SIZE;
                            s_streams[i].rx_len -= (size_t)sent;
                        }
                        xSemaphoreGive(s_lock);
                        if ((size_t)sent < to_send) break;
                    } else if (sent < 0 && errno != EAGAIN && errno != EWOULDBLOCK) {
                        tx_enqueue_frame(MSG_CLOSE, sids[i], NULL, 0);
                        xSemaphoreTake(s_lock, portMAX_DELAY);
                        if (s_streams[i].active && s_streams[i].bridge_fd == fd) {
                            close_stream_locked(i);
                        }
                        xSemaphoreGive(s_lock);
                        drop = true;
                        break;
                    } else {
                        break;
                    }
                }
                if (drop) continue;
            }

            // 2. If remote closed and RX ring drained, close bridge socket cleanly
            if (rclosed[i]) {
                xSemaphoreTake(s_lock, portMAX_DELAY);
                if (s_streams[i].active && s_streams[i].bridge_fd == fd && s_streams[i].rx_len == 0) {
                    close_stream_locked(i);
                    xSemaphoreGive(s_lock);
                    continue;
                }
                xSemaphoreGive(s_lock);
            }

            // 3. Read local bridge socket -> BLE TX frame
            if (FD_ISSET(fd, &rset)) {
                for (int burst = 0; burst < 8; burst++) {
                    size_t tx_free = 0;
                    xSemaphoreTake(s_tx_lock, portMAX_DELAY);
                    tx_free = TX_RING_SIZE - s_tx_len;
                    xSemaphoreGive(s_tx_lock);
                    if (tx_free < FRAME_HDR_LEN + 64) break;
                    size_t max_read = tx_free - FRAME_HDR_LEN;
                    if (max_read > MAX_PAYLOAD) max_read = MAX_PAYLOAD;
                    ssize_t r = recv(fd, buf, max_read, MSG_DONTWAIT);
                    if (r > 0) {
                        if (!tx_enqueue_frame(MSG_DATA, sids[i], buf, (uint16_t)r)) break;
                        if ((size_t)r < max_read) break;
                    } else if (r == 0 || (r < 0 && errno != EAGAIN && errno != EWOULDBLOCK)) {
                        tx_enqueue_frame(MSG_CLOSE, sids[i], NULL, 0);
                        xSemaphoreTake(s_lock, portMAX_DELAY);
                        if (s_streams[i].active && s_streams[i].bridge_fd == fd) {
                            close_stream_locked(i);
                        }
                        xSemaphoreGive(s_lock);
                        break;
                    } else {
                        break;
                    }
                }
            }
        }
    }
}

void ble_relay_init(ble_relay_state_cb_t cb) {
    s_state_cb = cb;
    if (s_lock) return;

    s_lock = xSemaphoreCreateMutex();
    s_tx_lock = xSemaphoreCreateMutex();
    for (int i = 0; i < BLE_RELAY_MAX_STREAMS; i++) {
        s_streams[i].bridge_fd = -1;
        s_streams[i].open_sem = xSemaphoreCreateBinary();
    }

    s_wake_fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s_wake_fd >= 0) {
        struct sockaddr_in addr = {
            .sin_family = AF_INET,
            .sin_port = 0,
            .sin_addr.s_addr = htonl(INADDR_LOOPBACK),
        };
        socklen_t alen = sizeof(addr);
        if (bind(s_wake_fd, (struct sockaddr *)&addr, sizeof(addr)) == 0 &&
            getsockname(s_wake_fd, (struct sockaddr *)&addr, &alen) == 0) {
            s_wake_port = ntohs(addr.sin_port);
            int flags = fcntl(s_wake_fd, F_GETFL, 0);
            fcntl(s_wake_fd, F_SETFL, flags | O_NONBLOCK);
        } else {
            close(s_wake_fd);
            s_wake_fd = -1;
        }
    }

    xTaskCreate(bridge_task, "ble_relay", 4096, NULL, 5, NULL);
}

void ble_relay_on_sync(void) {
    if (!init_coc_pool()) return;
    if (!s_tx_event_inited) {
        ble_npl_event_init(&s_tx_event, tx_event_cb, NULL);
        s_tx_event_inited = true;
    }
    if (!s_server_registered) {
        int rc = ble_l2cap_create_server(BLE_RELAY_PSM, BLE_RELAY_MTU, l2cap_event_cb, NULL);
        if (rc == 0) {
            s_server_registered = true;
            ESP_LOGI(TAG, "L2CAP CoC relay server listening on PSM 0x%04x", BLE_RELAY_PSM);
        } else {
            ESP_LOGE(TAG, "ble_l2cap_create_server(0x%04x) failed rc=%d", BLE_RELAY_PSM, rc);
        }
    }
}

void ble_relay_on_disconnect(void) {
    s_chan = NULL;
    s_tx_stalled = false;
    s_server_registered = false;
    notify_state(false);
    reset_all_streams();
}

bool ble_relay_is_connected(void) {
    return atomic_load(&s_connected);
}

int ble_relay_open(const char *host, int port, int timeout_ms) {
    if (!host || !host[0] || port <= 0 || port > 65535) return -1;
    if (!atomic_load(&s_connected) || !s_lock) return -1;
    size_t hlen = strlen(host);
    if (hlen > 255 || (2 + hlen) > MAX_PAYLOAD) return -1;

    int client_fd = -1, bridge_fd = -1;
    if (!create_loopback_pair(&client_fd, &bridge_fd)) {
        ESP_LOGW(TAG, "loopback pair failed for %s:%d (errno=%d)", host, port, errno);
        return -1;
    }

    int slot = -1;
    uint16_t sid = 0;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    for (int i = 0; i < BLE_RELAY_MAX_STREAMS; i++) {
        if (!s_streams[i].active) {
            slot = i;
            break;
        }
    }
    if (slot >= 0) {
        sid = s_next_sid++;
        if (s_next_sid == 0) s_next_sid = 1;
        relay_stream_t *st = &s_streams[slot];
        st->active = true;
        st->open_pending = true;
        st->open_ok = false;
        st->open_err = 0;
        st->remote_closed = false;
        st->sid = sid;
        st->bridge_fd = bridge_fd;
        st->rx_head = st->rx_tail = st->rx_len = 0;
        xSemaphoreTake(st->open_sem, 0);   // drain any stale signal
    }
    xSemaphoreGive(s_lock);

    if (slot < 0) {
        ESP_LOGW(TAG, "BLE relay stream table full (%d/%d) for %s:%d",
                 BLE_RELAY_MAX_STREAMS, BLE_RELAY_MAX_STREAMS, host, port);
        close(client_fd);
        close(bridge_fd);
        return -1;
    }

    uint8_t payload[2 + 256];
    payload[0] = (uint8_t)(port & 0xFF);
    payload[1] = (uint8_t)((port >> 8) & 0xFF);
    memcpy(payload + 2, host, hlen);

    if (!tx_enqueue_frame(MSG_OPEN, sid, payload, (uint16_t)(2 + hlen))) {
        xSemaphoreTake(s_lock, portMAX_DELAY);
        close_stream_locked(slot);
        xSemaphoreGive(s_lock);
        close(client_fd);
        return -1;
    }

    int wait_ms = timeout_ms > 0 ? timeout_ms : 10000;
    BaseType_t woke = xSemaphoreTake(s_streams[slot].open_sem, pdMS_TO_TICKS(wait_ms));
    bool ok = false;
    uint8_t err_code = 0;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    ok = (woke == pdTRUE) && s_streams[slot].active && s_streams[slot].open_ok;
    err_code = s_streams[slot].open_err;
    if (!ok) {
        close_stream_locked(slot);
    }
    xSemaphoreGive(s_lock);

    if (!ok) {
        ESP_LOGW(TAG, "BLE relay open %s:%d failed (sid=%u, err=%u, woke=%d)",
                 host, port, sid, err_code, (int)woke);
        tx_enqueue_frame(MSG_CLOSE, sid, NULL, 0);
        close(client_fd);
        return -1;
    }

    wake_bridge();
    ESP_LOGI(TAG, "BLE relay opened %s:%d (sid=%u)", host, port, sid);
    return client_fd;
}

#else

void ble_relay_init(ble_relay_state_cb_t cb) { (void)cb; }
void ble_relay_on_sync(void) {}
void ble_relay_on_disconnect(void) {}
bool ble_relay_is_connected(void) { return false; }
int ble_relay_open(const char *host, int port, int timeout_ms) {
    (void)host; (void)port; (void)timeout_ms;
    return -1;
}

#endif
