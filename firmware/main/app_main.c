#include "esp_log.h"
#include "sensing_core.h"

static const char *TAG = "wifi_sensing";

void app_main(void)
{
#if CONFIG_SENSING_ROLE_RECEIVER
    const char *role = "receiver";
#else
    const char *role = "coordinator";
#endif

    ESP_LOGI(TAG, "sensing_core_api_version=%d role=%s",
             sensing_core_api_version(), role);
}
