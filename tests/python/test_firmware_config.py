import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]


class FirmwareConfigTests(unittest.TestCase):
    def test_wifi_producer_and_main_consumer_use_separate_cores(self):
        defaults = (ROOT / "firmware" / "sdkconfig.defaults").read_text(encoding="utf-8")

        self.assertIn("CONFIG_ESP_WIFI_TASK_PINNED_TO_CORE_0=y", defaults)
        self.assertIn("CONFIG_ESP_MAIN_TASK_AFFINITY_CPU1=y", defaults)


if __name__ == "__main__":
    unittest.main()
