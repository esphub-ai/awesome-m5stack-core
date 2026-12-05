# awesome-m5stack-core

EspHub projects and pure ESP-IDF firmware ports for the **M5Stack Core** series (`m5stack/basic-v27`, `m5stack/fire-v27`, `m5stack/core2`, `m5stack/cores3`, `m5stack/corematrix`).

## On EspHub

[EspHub](https://esphub.ai) gives coding agents such as Claude Code, Codex, and Cursor MCP tools to build, wirelessly OTA-flash, roll back, and remotely access ESP32 boards. The projects in this repository are published to the EspHub catalog and can be installed over the air.

- **Board pages:** [M5Stack Basic v2.7](https://esphub.ai/boards/m5stack/basic-v27) · [M5Stack Fire v2.7](https://esphub.ai/boards/m5stack/fire-v27) · [M5Stack Core2](https://esphub.ai/boards/m5stack/core2) · [M5Stack CoreS3](https://esphub.ai/boards/m5stack/cores3) · [M5Stack CoreMatrix](https://esphub.ai/boards/m5stack/corematrix)
- **Project pages:** [M5Stack Basic and Fire Display Rotation](https://esphub.ai/projects/m5stack-basic-and-fire-display-rotation) · [Core2 LVGL Display](https://esphub.ai/projects/core2-lvgl-display) · [CoreMatrix User Demo](https://esphub.ai/projects/corematrix-user-demo) · [CoreS3 Factory Demo](https://esphub.ai/projects/cores3-factory-demo) · [OpenAI Live Voice Assistant](https://esphub.ai/projects/openai-live-voice-assistant) · [OpenAI Realtime Voice Assistant](https://esphub.ai/projects/openai-realtime-voice-assistant) · [Xiaozhi AI Voice Assistant](https://esphub.ai/projects/xiaozhi-ai-voice-assistant)
- **Compare:** [ESP32-S3 boards with display](https://esphub.ai/boards/best/esp32-s3-display) · [ESP32 boards for voice & AI assistants](https://esphub.ai/boards/best/esp32-voice-ai) · [ESP32 camera boards](https://esphub.ai/boards/best/esp32-camera) · [Battery-powered ESP32 boards](https://esphub.ai/boards/best/esp32-battery) · [Wi-Fi 6 / Thread / Zigbee boards](https://esphub.ai/boards/best/esp32-wifi6-thread)
- **Browse:** [All M5Stack boards](https://esphub.ai/boards/m5stack) · [All ESP32 boards](https://esphub.ai/boards) · [All projects](https://esphub.ai/projects)

## Supported Boards

| Board ID | Model | SoC | Flash | PSRAM | `m5_board_id` |
|---|---|---|---|---|---|
| `m5stack/basic-v27` | M5Stack Basic v2.7 | `esp32` | 16 MB (Quad) | — | `1` |
| `m5stack/fire-v27` | M5Stack Fire v2.7 | `esp32` | 16 MB (Quad) | — | `1` |
| `m5stack/core2` | M5Stack Core2 | `esp32` | 16 MB (Quad) | Quad | `2` |
| `m5stack/cores3` | M5Stack CoreS3 | `esp32s3` | 16 MB (Quad) | Octal | `10` |
| `m5stack/corematrix` | M5Stack CoreMatrix | `esp32c61` | 16 MB (Quad) | — | `152` |

## Projects

| Slug | Name | Boards | EspHub Project ID |
|---|---|---|---|
| `core-display-rotation` | M5Stack Basic and Fire Display Rotation | `m5stack/basic-v27`, `m5stack/fire-v27` | `08ef1e59-1f1c-4226-a080-b9222ea93bdd` |
| `core2-display` | Core2 LVGL Display | `m5stack/core2` | `5243f193-a992-4ef4-a410-2d9a77c50fd0` |
| `corematrix-demo` | CoreMatrix User Demo | `m5stack/corematrix` | `945bc15b-ad8b-4cfa-b1f0-f6f0ff399ee6` |
| `factory-demo` | CoreS3 Factory Demo | `m5stack/cores3` | `69b49af6-b147-48b5-9095-9ae51c9d732a` |
| `openai-live` | OpenAI Live Voice Assistant | `m5stack/cores3` | `4bba8893-f4e9-4dbc-8df8-7314de92c111` |
| `openai-realtime` | OpenAI Realtime Voice Assistant | `m5stack/cores3` | `a0737ab7-f2f3-4145-9b36-606d414dbe57` |
| `xiaozhi` | XiaoZhi AI Voice Assistant | `m5stack/cores3` | `a75642a4-3cf4-4cd9-aace-cf740ed79418` |

## Local Validation & Build

```bash
npm run validate
npm test
python3 scripts/build.py --all --out dist
```

## Return to EspHub Bootloader

Hold the listed button while powering on the board. Keep it pressed until the application samples it at startup.

| Board | Button |
|---|---|
| `m5stack/corematrix` | KEY2 |

For an in-app **Return to EspHub Bootloader** action, include `eh_agent.h` and call `eh_enter_bootloader()` after `eh_agent_start()` succeeds. The device restarts on success. If the call returns an error, report it in the application.
