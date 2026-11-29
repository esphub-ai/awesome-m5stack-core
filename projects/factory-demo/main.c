// SPDX-License-Identifier: Apache-2.0
#include "eh_agent.h"

extern void cores3_factory_main(void);

void app_main(void)
{
    ESP_ERROR_CHECK(eh_agent_start());
    ESP_ERROR_CHECK(eh_manage_wifi());
    cores3_factory_main();
}
