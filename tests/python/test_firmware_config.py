import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]


class FirmwareConfigTests(unittest.TestCase):
    def test_default_wifi_channel_is_field_isolated_channel(self):
        defaults = (ROOT / "firmware" / "sdkconfig.defaults").read_text(encoding="utf-8")
        kconfig = (ROOT / "firmware" / "main" / "Kconfig.projbuild").read_text(
            encoding="utf-8"
        )

        self.assertIn("CONFIG_SENSING_WIFI_CHANNEL=1", defaults)
        self.assertIn("default 1", kconfig)

    def test_wifi_producer_and_main_consumer_use_separate_cores(self):
        defaults = (ROOT / "firmware" / "sdkconfig.defaults").read_text(encoding="utf-8")

        self.assertIn("CONFIG_ESP_WIFI_TASK_PINNED_TO_CORE_0=y", defaults)
        self.assertIn("CONFIG_ESP_MAIN_TASK_AFFINITY_CPU1=y", defaults)

    def test_field_calibration_accepts_moderate_packet_rate(self):
        defaults = (ROOT / "firmware" / "sdkconfig.defaults").read_text(encoding="utf-8")
        kconfig = (ROOT / "firmware" / "main" / "Kconfig.projbuild").read_text(
            encoding="utf-8"
        )

        self.assertIn("CONFIG_SENSING_TARGET_PPS=100", defaults)
        self.assertIn("CONFIG_SENSING_MIN_CALIBRATION_PPS=50", defaults)
        self.assertIn("Runtime quality and\n            loss scores still down-weight", kconfig)

    def test_receiver_reports_calibration_carrier_health(self):
        app_main = (ROOT / "firmware" / "main" / "app_main.c").read_text(
            encoding="utf-8"
        )

        self.assertIn(
            '",healthy=%u,dead=%u,saturated=%u,noisy=%u\\n"',
            app_main,
        )

    def test_three_receiver_configs_have_unique_node_ids(self):
        expected = {
            "sdkconfig.receiver1": 1,
            "sdkconfig.receiver2": 2,
            "sdkconfig.receiver3": 3,
        }

        for name, node_id in expected.items():
            with self.subTest(name=name):
                text = (ROOT / "firmware" / name).read_text(encoding="utf-8")
                self.assertIn("CONFIG_SENSING_ROLE_RECEIVER=y", text)
                self.assertIn("# CONFIG_SENSING_ROLE_COORDINATOR is not set", text)
                self.assertIn(f"CONFIG_SENSING_NODE_ID={node_id}", text)

    def test_receiver_configs_only_differ_by_node_id(self):
        def normalized_config(name):
            lines = (ROOT / "firmware" / name).read_text(encoding="utf-8").splitlines()
            return [
                line
                for line in lines
                if not line.startswith("CONFIG_SENSING_NODE_ID=")
            ]

        receiver2 = normalized_config("sdkconfig.receiver2")
        for name in ("sdkconfig.receiver1", "sdkconfig.receiver3"):
            with self.subTest(name=name):
                self.assertEqual(receiver2, normalized_config(name))

    def test_node_id_kconfig_is_limited_to_three_receivers(self):
        kconfig = (ROOT / "firmware" / "main" / "Kconfig.projbuild").read_text(
            encoding="utf-8"
        )

        self.assertIn('config SENSING_NODE_ID\n        int "Receiver node ID"\n        range 1 3', kconfig)

    def test_coordinator_binds_all_three_receiver_factory_macs(self):
        coordinator = (ROOT / "firmware" / "sdkconfig.coordinator").read_text(
            encoding="utf-8"
        )

        expected = {
            1: "e0:72:a1:d2:58:38",
            2: "e0:72:a1:d3:6b:dc",
            3: "e0:72:a1:d2:6a:ac",
        }
        for node_id, mac in expected.items():
            with self.subTest(node_id=node_id):
                self.assertIn(
                    f'CONFIG_SENSING_RECEIVER_{node_id}_MAC="{mac}"',
                    coordinator,
                )


if __name__ == "__main__":
    unittest.main()
