"""Contract and lifecycle tests for the authenticated BLE L2CAP CoC relay."""

from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
BLE_RELAY_H = ROOT / "main" / "ble_relay.h"
BLE_RELAY_C = ROOT / "main" / "ble_relay.c"
NET_PROXY_C = ROOT / "components" / "network_proxy" / "network_proxy_tls.c"
MUSE_GLUE_C = ROOT / "main" / "muse_glue.c"
APP_C = ROOT / "main" / "app.c"


class BleRelayContractTest(unittest.TestCase):
    def test_l2cap_accept_requires_encrypted_and_authenticated_link(self) -> None:
        src = BLE_RELAY_C.read_text()
        self.assertIn("BLE_L2CAP_EVENT_COC_ACCEPT", src)
        self.assertIn("desc.sec_state.encrypted", src)
        self.assertIn("desc.sec_state.authenticated", src)
        self.assertIn("BLE_HS_EAUTHEN", src)

    def test_npl_event_init_deferred_until_on_sync_and_eight_streams(self) -> None:
        hdr = BLE_RELAY_H.read_text()
        src = BLE_RELAY_C.read_text()
        self.assertIn("#define BLE_RELAY_MAX_STREAMS 8", hdr)
        init_body = src.split("void ble_relay_init(")[1].split("void ble_relay_on_sync(")[0]
        sync_body = src.split("void ble_relay_on_sync(")[1].split("void ble_relay_on_disconnect(")[0]
        self.assertNotIn("ble_npl_event_init", init_body)
        self.assertIn("ble_npl_event_init", sync_body)

    def test_network_proxy_fallback_and_auto_wifi_ble_failover(self) -> None:
        proxy_src = NET_PROXY_C.read_text()
        app_src = APP_C.read_text()
        glue_src = MUSE_GLUE_C.read_text()
        self.assertIn("network_proxy_set_fallback(", proxy_src)
        self.assertIn("network_proxy_has_custom_route(", proxy_src)
        self.assertIn("network_proxy_set_fallback(ble_relay_fallback_ready, ble_relay_open)", app_src)
        self.assertIn("Wi-Fi restored; switching VM session back from BLE relay", app_src)
        self.assertIn("muse_hatch_config_changed()", glue_src)


if __name__ == "__main__":
    unittest.main()
