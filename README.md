# awesome-m5stack-core

EspHub projects and firmware examples for the **M5Stack Core** series (`m5stack/basic-v27`, `m5stack/fire-v27`, `m5stack/core2`, `m5stack/cores3`, `m5stack/corematrix`).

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
| `bar-graph` | Core Bar Graph | `m5stack/fire-v27`, `m5stack/cores3` | `ba03ebf7-5e8f-4b54-b21a-457c571f9fdb` |
| `heart` | CoreMatrix Heart | `m5stack/corematrix` | `a8fccaa3-8c5e-4b0c-94de-73ece2f8dc05` |
| `scroll-graph` | Core2 Scroll Graph | `m5stack/core2` | `c9959846-b771-4467-a9fc-4cb995178f4a` |
| `scroll-text` | Basic v2.7 Scroll Text | `m5stack/basic-v27` | `ccbece66-e1f7-4f84-9234-3dd2a650dcf9` |
| `touch-drag` | Core Touch Drag | `m5stack/core2`, `m5stack/cores3` | `9dd94da5-3133-45ac-bfdc-4b91313a1244` |

## Local Validation & Build

```bash
npm run validate
npm test
python3 scripts/build.py --all --out dist
```
