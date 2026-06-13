import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]


class FirmwareConfigTests(unittest.TestCase):
    def test_wifi_producer_and_main_consumer_use_separate_cores(self):
        defaults = (ROOT / "firmware" / "sdkconfig.defaults").read_text(encoding="utf-8")

        self.assertIn("CONFIG_ESP_WIFI_TASK_PINNED_TO_CORE_0=y", defaults)
        self.assertIn("CONFIG_ESP_MAIN_TASK_AFFINITY_CPU1=y", defaults)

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
            1: "e0:72:a1:f3:bb:f4",
            2: "e0:72:a1:f4:ba:e8",
            3: "e0:72:a1:f5:2e:bc",
        }
        for node_id, mac in expected.items():
            with self.subTest(node_id=node_id):
                self.assertIn(
                    f'CONFIG_SENSING_RECEIVER_{node_id}_MAC="{mac}"',
                    coordinator,
                )


if __name__ == "__main__":
    unittest.main()
