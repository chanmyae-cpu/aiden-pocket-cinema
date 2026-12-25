# AIDEN Pocket Cinema

> **60 FPS `"AIDEN"` OLED intro, `.aidv` v1 XOR-delta RLE micro-codec, hidden `1.875 MB` LittleFS multi-clip video vault, and zero-trace offline browser studio for ESP32 (`SSD1306 128×64`).**

## Live Studio
- **GitHub Pages (Chrome / Edge WebSerial):** https://chanmyae-cpu.github.io/aiden-pocket-cinema/
- **Local USB Bridge (Brave / Any Browser):** Run `start_studio.bat` → opens `http://127.0.0.1:8765` (also works automatically when using the `.html` file directly or GitHub Pages alongside `studio_server.py`).

## Features
- **`.aidv` v2 Temporal 3-Shade Grayscale** — Two-plane (`Plane A` / `Plane B`) `~55 Hz` flickering grayscale with local contrast enhancement for richer faces and shadows, plus full backward compatibility with `.aidv` v1 (`1024 B/frame` XOR-delta Byte-RLE).
- **Hidden Multi-Clip LittleFS Vault (`1.875 MB`)** — Uses ESP32 `no_ota` partitioning (`2 MB` app + `1.875 MB` LittleFS) with animated `40×24` preview thumbnails inside the vault.
- **Phone Companion Hub & Synced Audio** — Connect to your home Wi-Fi with password (via **Phone Setup AP** `AIDEN-CINEMA / aiden1234` or the **On-OLED Mini-Keyboard**). Built-in mobile web app (`http://<ESP32-IP>` or `http://aiden.local`) supports wireless `.aidv` upload/download, LAN sharing, and **phone-synced stereo audio** locked to the ESP32 OLED timestamp.
- **Phone / PC Camera Viewfinder & Recorder** — Open the Studio over HTTPS (GitHub Pages) or `http://127.0.0.1:8765` to preview your camera live on the OLED and record clips straight into the ESP32 Vault.
- **Local `/24` LAN Device & Service Scanner** — Built into **`LAN Hub → Scan LAN Devices`** to discover local network devices and common sharing/web ports (`80, 443, 8080, 8765, 8000, 445, 22`).
- **60 FPS `"AIDEN"` Boot Intro** — Glowing eyes rush + blink → slash splatter → viscous dripping blood curtain → `"AIDEN"` revealed (`800 kHz` auto-probed I2C, press `OK` or `LEFT` to skip).
- **Stealth Disguise & Instant Boss-Key** — Normal 8-item passive RF menu (`Scanner`, `Analyzer`, `BLE Scan`, `WiFi Scan`, `LAN Hub`, `Hardware`, `About`, `Setting`). No Vault icon is shown in the main menu.

## Hardware Pinout (`ESP32` / `Node32s`)
| Part | Pins |
| :--- | :--- |
| **OLED (`SSD1306 128×64`, `0x3C`)** | `SDA = 21`, `SCL = 22` (`3.3V`, `GND`) |
| **WS2812 NeoPixel** | `GPIO 14` |
| **5 Buttons (`INPUT_PULLUP`)** | `UP = 26`, `OK = 32`, `DOWN = 33`, `RIGHT = 27`, `LEFT = 25` |
| **nRF24L01 (SPI: `18/19/23`, passive RX)** | `A: CE=5, CSN=17` · `B: CE=16, CSN=4` · `C: CE=15, CSN=2` |

## Stealth Controls
- **Unlock Hidden Vault:** Open **`About`** → press **`UP` → `DOWN` → `UP` → `RIGHT`** (`26 → 33 → 26 → 27`).
- **Vault Screen:** `UP`/`DOWN` browse · `OK` play/resume · `RIGHT` options (`Play From Start`, `Delete Clip`, `Wipe All Vault`, `Cancel`) · `LEFT` lock & exit.
- **Video Player:**
  - **`LEFT` — Instant Boss-Key Panic Hide (`<15 ms`)**: saves resume frame in RAM, kills LED, locks Vault, switches straight to live `2.4G Scanner`.
  - **`OK`**: Play / Pause (+ bottom progress OSD)
  - **`RIGHT`**: Seek `+5s` forward (keyframe jump)
  - **`DOWN`**: Cycle speed (`1.0×` → `1.5×` → `0.5×`)
  - **`UP`**: Cycle mode (`Stealth` LED OFF → `Ambilight LED` → `Invert`)

## Uploading Videos
### Option 1 — Brave / Firefox / Any Browser (Recommended)
1. Install `pyserial` once if needed: `pip install pyserial`
2. Double-click **`start_studio.bat`** (or run `python tools/studio_server.py`).
3. It automatically connects to your ESP32 (`COM6` @ `921600` baud) with zero DTR/RTS reset.
4. Drop any `.mp4` / `.webm` / `.mov` / `.gif`, trim & tweak sliders, and click **`Shrink & Send to ESP32`**.

### Option 2 — Chrome / Edge Direct WebSerial
Open https://chanmyae-cpu.github.io/aiden-pocket-cinema/ (or `index.html`), click **`Connect ESP32`**, select `COM6`, drop a video, and click **`Shrink & Send to ESP32`**.

## Flashing Firmware (2 Easy Options)
### Option A — 1-Click Flasher (Fastest, pre-built `no_ota` binaries included)
1. Close any browser tab or Arduino Serial Monitor using `COM6`.
2. Double-click **`flash_firmware.bat`** — OR open `http://127.0.0.1:8765` (via `start_studio.bat`) and click **`Flash Firmware`**.

### Option B — Arduino IDE
1. Open `firmware/aiden_pocket_cinema/aiden_pocket_cinema.ino`.
2. Libraries: `U8g2`, `RF24`, `Adafruit NeoPixel` (built-in: `Wire`, `SPI`, `EEPROM`, `LittleFS`, `WiFi`, `BLE`).
3. Board settings: **`Node32s`**, ESP32 Core **`2.0.11`**, Partition Scheme: **`No OTA (Large APP)`**.
4. Select your COM port and click **Upload**.

## Troubleshooting Locked COM Ports / Missing Vault
- If the Studio opens `COM6` but reports **`AIDV_PING timeout`**, a different firmware (such as `nRFBox_V2`) is currently on the ESP32 — the Vault and `About` secret combo (`UP → DOWN → UP → RIGHT`) require **AIDEN Pocket Cinema** (`no_ota`) firmware.
- WebSerial automatically closes and releases the port on handshake failure (and on tab close), so `COM6` won't stay stuck open. If an older tab is still holding `COM6`, close/refresh it before flashing.

## Running Codec Unit Tests
```bash
python tests/test_aidv_codec.py
```

## Repo Structure
```text
├── index.html                        # Offline/GitHub Pages Studio (Bridge + WebSerial)
├── start_studio.bat                  # One-click Windows launcher for local USB bridge
├── flash_firmware.bat                # One-click pre-built ESP32 flasher (no_ota)
├── tools/
│   ├── studio_server.py              # Python USB serial bridge (127.0.0.1:8765)
│   ├── flash_firmware.py             # Standalone esptool wrapper for firmware/bin/
│   └── aidv_codec.py                 # Reference Python .aidv v1 encoder/decoder
├── tests/
│   └── test_aidv_codec.py            # Codec unit tests
├── firmware/
│   ├── bin/                          # Pre-built no_ota binaries (2MB app + 1.875MB FS)
│   └── aiden_pocket_cinema/
│       ├── aiden_pocket_cinema.ino   # ESP32 main firmware + 60fps AIDEN intro
│       ├── aidv_vault.h              # LittleFS Vault, v1/v2 grayscale player & USB server
│       ├── lan_companion.h           # Wi-Fi manager, Phone Hub web app & LAN scanner
│       └── icon.h                    # Monochrome XBMP menu icons
└── SPEC.md                           # .aidv v1 binary format & serial protocol spec
```

*Note: Firmware includes strictly passive receive-only RF tools (`Scanner`, `Analyzer`, `BLE Scan`, `WiFi Scan`), hardware diagnostics, and the local OLED video vault — no RF jamming or spoofing modules.*
