// SPDX-License-Identifier: MIT
#include "eh_agent.h"

void core_rotation_main(void);

void app_main(void)
{
    ESP_ERROR_CHECK(eh_agent_start());
    ESP_ERROR_CHECK(eh_manage_wifi());
    core_rotation_main();
}
