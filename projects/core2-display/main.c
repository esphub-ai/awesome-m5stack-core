// SPDX-License-Identifier: MIT
#include "eh_agent.h"

void core2_display_main(void);

void app_main(void)
{
    ESP_ERROR_CHECK(eh_agent_start());
    ESP_ERROR_CHECK(eh_manage_wifi());
    core2_display_main();
}
