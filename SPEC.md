# AIDEN Pocket Cinema — Private Stealth Edition (`SPEC.md`)

## Overview
Adds a hidden, multi-clip **`128×64` LittleFS Video Vault** to the passive ESP32 `nRF-BOX` OLED firmware using **`PartitionScheme=no_ota`** (`2.0 MB` app + `~1.875 MB` `LittleFS` video vault), paired with a 100% offline browser converter/uploader (`aiden_cinema_studio.html`).

## `.aidv` v1 Micro-Codec
- **Native Framebuffer**: `1024 bytes` (`8` vertical pages × `128` columns), `idx = (y >> 3) * 128 + x`, `bit = 1 << (y & 7)` (direct blit to `u8g2.getBufferPtr()`).
- **File Header (`32 bytes`, LE)**:
  - `0..3`: Magic `"AIDV"`
  - `4`: `uint8_t version = 1`
  - `5`: `uint8_t fps` (`1..60`)
  - `6..7`: `uint16_t width = 128`
  - `8..9`: `uint16_t height = 64`
  - `10..13`: `uint32_t frameCount`
  - `14..15`: `uint16_t keyframeInterval` (default `15`)
  - `16..31`: `char title[16]` (null-terminated ASCII)
- **Frame Packet (`6 bytes` + `payloadLen`)**:
  - `0`: `uint8_t flags` (`bit 0`: `1` = Keyframe I-frame, `0` = XOR Delta P-frame; `bit 1`: `1` = raw `1024B`, `0` = Byte-RLE)
  - `1..3`: `uint8_t r, g, b` (Ambilight LED track)
  - `4..5`: `uint16_t payloadLen` (LE, `1..1024`)
- **Byte-RLE (`diff[1024]`)**:
  - `0x00..0x7F`: zero-run of `(ctrl + 1)` bytes (`1..128`)
  - `0x80..0xBF`: repeat-run of `(ctrl - 0x80 + 2)` copies (`2..65`) of next byte
  - `0xC0..0xFF`: literal-run of `(ctrl - 0xC0 + 1)` raw bytes (`1..64`)
  - Falls back to raw `1024` bytes (`flags |= 0x02`) if compressed length `>= 1024`.

## USB Serial Vault Protocol (`921600` baud, newline-terminated)
- `AIDV_PING` → `AIDV_PONG`
- `AIDV_INFO` → single-line JSON `{ok,total,used,files:[{name,size,title,frames,fps}]}`
- `AIDV_BEGIN <filename> <totalBytes>` → `READY` | `ERR <reason>`
- `AIDV_CHUNK <len> <sum16>` + `<len>` raw bytes → `ACK` | `NAK`
- `AIDV_END` → `DONE` | `ERR <reason>`
- `AIDV_PLAY <filename>` → `OK` | `ERR <reason>`
- `AIDV_DEL <filename>` → `OK` | `ERR <reason>`
- `AIDV_WIPE` → `OK`

## Stealth Disguise & Controls
- **Main Menu**: Normal 7-item icon menu (`Scanner`, `Analyzer`, `BLE Scan`, `WiFi Scan`, `Hardware`, `About`, `Setting`). No Vault icon visible.
- **Secret Unlock**: On **`About`**, press **`UP → DOWN → UP → RIGHT`** (`26 → 33 → 26 → 27`) to enter the hidden **Vault**.
- **Vault Screen**:
  - `UP` / `DOWN`: select clip (live animated `40×24` thumbnail preview on left)
  - `OK`: play/resume clip (Stealth LED OFF by default)
  - `RIGHT`: open quick action modal (`Play From Start` / `Delete Clip` / `Wipe All Vault` / `Cancel`)
  - `LEFT`: lock Vault and return to menu
- **Full-Screen Player**:
  - `LEFT`: **Instant Boss-Key Panic Hide (`<15 ms`)** — saves resume position, kills LED, locks Vault, switches immediately to live `2.4G Scanner` graph
  - `OK`: Play / Pause + 1.5s bottom OSD bar
  - `RIGHT`: Seek `+5s` (keyframe jump, wraps at end) + 1.2s OSD
  - `DOWN`: Cycle speed `1.0x → 1.5x → 0.5x` + 1.2s OSD
  - `UP`: Cycle visual mode `Stealth → Ambilight LED → Invert → Stealth` + 1.2s OSD
