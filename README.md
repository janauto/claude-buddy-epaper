# claude-buddy-epaper

A port of Anthropic's [claude-desktop-buddy](https://github.com/anthropics/claude-desktop-buddy)
desk pet to the **Waveshare ESP32-S3-ePaper-1.54G** board (200×200 4-grayscale
e-paper), running on **ESP-IDF** instead of the original M5StickC Plus / Arduino stack.

The buddy connects to the Claude desktop apps over BLE (Nordic UART Service),
shows your pet reacting to Claude sessions, and lets you approve/deny permission
prompts from the device.

## Hardware

- Waveshare ESP32-S3-ePaper-1.54G (ESP32-S3, 200×200 4-gray e-paper, BOOT button, LED on GPIO3)

## Why this is a re-implementation, not a port

The original targets a 135×240 **color** TFT with fast refresh, an IMU, and three
buttons. This board has a 200×200 **4-gray e-paper** panel whose full refresh
takes ~2 seconds — so real-time animation is impossible. Each pet state renders as
a **single static frame**, redrawn only when the state changes. Shake / face-down
(IMU) features are dropped; the single BOOT button drives everything.

## Pet states

| State       | Trigger                     |
| ----------- | --------------------------- |
| `sleep`     | bridge not connected        |
| `idle`      | connected, nothing urgent   |
| `busy`      | sessions actively running   |
| `attention` | approval pending (LED on)   |
| `celebrate` | level up (every 50K tokens) |
| `dizzy`     | (unused on this board)      |
| `heart`     | approved quickly            |

18 ASCII pet species, ported unmodified from the original.

## Controls (single BOOT button)

A 4-color e-paper full refresh takes ~20s, so the buddy is a "static
character that changes pose," not an animation. The BOOT button drives
everything; the LED (GPIO3) gives the instant feedback the panel can't.

| Situation        | BOOT tap            | BOOT hold (>0.8s) |
| ---------------- | ------------------- | ----------------- |
| Approval pending | **approve** (`once`)| **deny**          |
| Otherwise        | next pet species    | —                 |

The LED blinks while an approval is pending. Chosen species persists to NVS.

## Build & flash

```bash
. $IDF_PATH/export.sh
idf.py set-target esp32s3
idf.py build
idf.py -p <PORT> flash monitor
```

## Pairing

Enable developer mode in Claude desktop (**Help → Troubleshooting → Enable
Developer Mode**), then **Developer → Open Hardware Buddy… → Connect**, and pick
the `Claude-XXXX` device.

See the upstream [REFERENCE.md](https://github.com/anthropics/claude-desktop-buddy/blob/main/REFERENCE.md)
for the BLE wire protocol.

## Credits

Pet art and protocol from [anthropics/claude-desktop-buddy](https://github.com/anthropics/claude-desktop-buddy) (see its LICENSE).
