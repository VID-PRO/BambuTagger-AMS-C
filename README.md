<p align="center">
  <img src="Logo/klein.png" alt="BambuTagger" width="220">
</p>

<h1 align="center">BambuTagger-AMS-C</h1>

<p align="center">
  <strong>Multi-spool NFC tag reader for Bambu Lab printers</strong><br>
  4× RC522 · live AMS sync over MQTT · 240×240 TFT · embedded React/Vite web UI
</p>

<p align="center">
  <a href="https://www.bambutagger.de"><img alt="BambuTagger" src="https://img.shields.io/badge/BambuTagger-Project-00C64D?style=flat-square"></a>
  <img alt="Platform" src="https://img.shields.io/badge/Platform-ESP32-2D2D2D?style=flat-square">
  <img alt="Framework" src="https://img.shields.io/badge/Framework-Arduino-2D2D2D?style=flat-square">
  <img alt="Web UI" src="https://img.shields.io/badge/Web_UI-React_%2B_Vite-61DAFB?style=flat-square">
  <a href="LICENSE"><img alt="License" src="https://img.shields.io/badge/License-AGPL--3.0-blue?style=flat-square"></a>
  <a href="https://ko-fi.com/bambutagger"><img alt="Ko-fi" src="https://img.shields.io/badge/Ko--fi-Support-FF5E5B?style=flat-square&logo=ko-fi&logoColor=white"></a>
</p>

<p align="center">
  <a href="docs/screenshots/overview.png"><img src="docs/screenshots/overview.png" alt="BambuTagger-AMS-C overview with NFC slot cards, climate readings, printer AMS trays and LED brightness" width="760"></a><br>
  <sub><b>Web UI · Overview</b> — NFC slots, AMS trays, climate readings and LED brightness (demo mode).</sub>
</p>

> [!NOTE]
> Independent community project — not affiliated with or endorsed by Bambu Lab. Bambu Lab trademarks and spool tag data formats are the property of their respective owners.

---

## Screenshots

<table>
  <tr>
    <td align="center" width="50%">
      <a href="docs/screenshots/printer.png"><img src="docs/screenshots/printer.png" alt="Printer configuration with IP, access code, serial number, AMS unit and MQTT settings" width="380"></a><br>
      <sub><b>Printer &amp; MQTT</b> — IP, access code, serial number, AMS unit and MQTT settings</sub>
    </td>
    <td align="center" width="50%">
      <a href="docs/screenshots/network.png"><img src="docs/screenshots/network.png" alt="Network configuration with WiFi credentials, device name and hotspot info" width="380"></a><br>
      <sub><b>Network &amp; device name</b> — WiFi credentials, device name (mDNS / hotspot SSID) and captive-portal info</sub>
    </td>
  </tr>
  <tr>
    <td align="center" colspan="2">
      <a href="docs/screenshots/firmware.png"><img src="docs/screenshots/firmware.png" alt="Firmware page with device info, memory usage, GitHub release check and factory reset" width="380"></a><br>
      <sub><b>Firmware &amp; OTA</b> — device info, memory, GitHub release check, OTA update and factory reset</sub>
    </td>
  </tr>
</table>

Screenshots are taken from the built-in demo mode (`?demo=1`) of the embedded web UI.

---

## Features

| Category | Details |
|----------|---------|
| **RFID** | 4x RC522 on shared SPI bus; MIFARE Classic 1K (Bambu Lab) + NTAG (SpoolEase/TigerTag/OpenTag3D/OpenSpool) auto-detection |
| **Key derivation** | HKDF-SHA256 with Bambu Lab salt — no hardcoded keys |
| **Tag parsers** | TigerTag v2.1 binary, OpenTag3D MIME binary, OpenSpool JSON, SpoolEase NDEF URI, nested NDEF recursion |
| **Live AMS sync** | Reads tray data (material, color, type) from printer over MQTT |
| **BMCU support** | Sends `ams_filament_setting` with correct `tray_type`, `tray_color`, `nozzle_temp_min/max` |
| **TFT display** | 240×240 1.3" ST7789VW with boot splash, live AMS tray data, OTA progress, BME280 temp/humidity; dark BambuTagger/SpoolBuddy colour scheme (`#1A1A1A`, `#2D2D2D`, `#3D3D3D`, `#00C64D`) |
| **LEDs** | 4x WS2812 addressable LEDs with per-slot color from printer AMS tray data |
| **Web UI** | Embedded React/Vite app in the BambuTagger-Knomi/Status style (German, demo mode, live status rail, slot & AMS cards, LED brightness, GitHub OTA, reboot/reset) |
| **MQTT bridge** | Subscribes to printer status, publishes `ams_filament_setting` commands |
| **WiFi** | Auto-STA on boot; AP fallback `192.168.4.1` with captive portal |
| **OTA updates** | GitHub-release one-click update and local firmware upload (`BambuTagger-AMS.bin` / `.bin`) directly in the web UI, with TFT progress bar |
| **CI/CD** | GitHub Actions: build on commit, release on version tags |

---

## Hardware

<p align="center">
  <img src="docs/images/display/vertical.png" alt="BambuTagger-AMS-C TFT display" width="300">
  <img src="docs/images/display/grid.png" alt="BambuTagger-AMS-C TFT display" width="300">
</p>

### Bill of Materials

| Component | Notes | Buy |
|-----------|-------|------|
| **ESP32** Dev Module | Base board | https://de.aliexpress.com/item/1005006589341221.html |
| **4x RC522** RFID/NFC readers | SPI interface, shared bus | https://de.aliexpress.com/item/1005006233005745.html |
| **4x WS2812** addressable LEDs | Daisy-chained, single data pin | https://de.aliexpress.com/item/32560280169.html |
| **240×240 1.3" TFT** | ST7789VW SPI display | https://www.aliexpress.com/item/1005007094147766.html |
| **BME280** sensor | Temperature/humidity, I2C | https://de.aliexpress.com/item/1005006824236173.html |
| **PCB** | DIY PCB from JLPCB<br/>only > v1.2 | https://oshwlab.com/bambutagger/project_hdkkdlsn |

### Pin Assignments

**SPI Bus (shared by all RC522 readers)**

| Signal | GPIO |
|--------|------|
| MOSI | 23 |
| MISO | 19 |
| SCK | 18 |

**RC522 Readers**

| Reader | SS Pin | RST Pin | Slot | WS2812 Pixel |
|--------|--------|---------|------|--------------|
| #1 | 13 | 26 | 1 | 0 |
| #2 | 12 | 25 | 2 | 1 |
| #3 | 14 | 33 | 3 | 2 |
| #4 | 27 | 32 | 4 | 3 |

**TFT Display (ST7789VW SPI)**

| Signal | GPIO |
|--------|------|
| SDA (MOSI) | 17 |
| SCL (SCK) | 16 |
| DC | 4 |
| RES | 5 |
| BLK (Backlight) | 2 |

**WS2812 LEDs**

| Signal | GPIO |
|--------|------|
| Data | 15 |

**BME280**

| Signal | GPIO |
|--------|------|
| SCL | 21 |
| SDA | 22 |

---

## Software

### Required Libraries (Arduino Library Manager)

| Library | Version | Notes |
|---------|---------|-------|
| `MFRC522-spi-i2c-uart-async` | latest | Multi-reader SPI sharing (not standard MFRC522) |
| `Adafruit NeoPixel` | ≥ 1.12 | WS2812 LED control |
| `Adafruit GFX Library` | ≥ 1.11 | Graphics primitives |
| `Adafruit ST7735 and ST7789 Library` | ≥ 1.10 | TFT display driver |
| `PubSubClient` | ≥ 2.8 | MQTT client |
| `ArduinoJson` | ≥ 6.x or 7.x | JSON parsing |
| `Adafruit BME280 Library` | latest | Temperature/humidity sensor |
| `mbedTLS` | Built-in | HKDF-SHA256 key derivation |

### Board Settings (Arduino IDE)

| Setting | Value |
|---------|-------|
| Board | **ESP32 Dev Module** |
| Flash Size | **4 MB** |
| Partition Scheme | **Minimal SPIFFS (1.9MB APP with OTA / 190KB SPIFFS)** (`min_spiffs.csv`) |
| Upload Speed | 921600 |
| Monitor Speed | **115200** |

### Building

The web UI in `web/` is a React + TypeScript + Vite app. Its production build is
gzip-compressed and embedded into the firmware by `scripts/embed_web.py`
(generating `src/ui/web_assets.h` / `src/ui/web_assets.cpp`).

```bash
# 1. Build the web UI and embed it
cd web
npm install
npm run build
cd ..
python scripts/embed_web.py

# 2. Build and flash with PlatformIO (partition table: min_spiffs.csv)
pio run -e esp32-ams-c
pio run -e esp32-ams-c -t upload --upload-port COM5
```

> [!NOTE]
> The embedded web UI needs the `min_spiffs.csv` partition scheme
> (two 1.875 MB OTA slots). Existing devices flashed with the old default
> partition table must be flashed once via USB with the new layout; afterwards
> OTA updates work as usual.

For Arduino IDE: install the **ESP32 board package** (≥ 3.x), install the
libraries listed above, copy `src/` into the sketch folder, select **ESP32 Dev
Module** with **Partition Scheme → Minimal SPIFFS**, and flash.

---

## WiFi & AP Mode

| Scenario | Behavior |
|----------|----------|
| No WiFi configured | Opens AP immediately |
| WiFi connection fails | Opens AP after 15 seconds |
| AP active, credentials exist | Retries STA connection every 30 seconds |
| STA connects while AP active | Closes AP, switches to normal mode |

**AP Details:**
- **SSID**: Device name (default: `bambutagger-ams`)
- **Security**: WPA2 (password `987654321`)
- **IP**: `192.168.4.1`
- **Captive portal**: DNS redirects all domains to the config page

---

## Web Interface

Open a browser to `http://<device-name>.local` (default `http://bambutagger-ams.local`) or the ESP32's IP (shown on the TFT), or `http://192.168.4.1` in AP mode.

| Page | Hash route | Description |
|------|------------|-------------|
| **Übersicht** | `#/` | Connection status, BME280 climate, 4 NFC slot cards (color, material, UID, remaining grams, batch), printer AMS units with trays, scan/send/sync actions, LED brightness |
| **Drucker** | `#/printer` | Printer IP, port, access code, serial, AMS unit (A–D), MQTT enabled/TLS/interval, TFT layout |
| **Netzwerk** | `#/network` | WLAN SSID/password, device name (mDNS / hotspot SSID), captive-portal info |
| **Firmware** | `#/firmware` | Device info, memory, GitHub release check + OTA update, reboot, factory reset |

The interface starts in demo mode when no device answers (or with `?demo=1`)
and offers **Gerät verbinden** to point it at a device on the network.

### HTTP API (excerpt)

| Method & path | Description |
|---------------|-------------|
| `GET /api/meta` | Device info (version, chip, MAC, memory) |
| `GET /api/status` | Live status (slots, AMS units/trays, BME280, connection state) |
| `GET /api/config` / `POST /api/config` | Read / update config as nested JSON (`printer`, `wifi`, `display`, `led`) |
| `GET/POST /api/led/brightness` | Read / set LED brightness (`{ "value": 0-255 }`) |
| `POST /api/scan`, `/api/send`, `/api/sync`, `/api/ams-get-rfid?tray=N` | Slot rescan, send spool data, request printer status, request AMS RFID |
| `GET /api/ota-check`, `POST /api/ota` | GitHub release check / OTA update |
| `POST /api/ota/upload` | Local firmware upload (multipart field `firmware`), flashes and reboots with TFT progress |
| `POST /api/system/reboot`, `/api/system/reset` | Reboot / factory reset (`{ "confirm": "RESET" }`) |

---

## TFT Display (240×240 1.3" ST7789VW)

The display uses the dark BambuTagger/SpoolBuddy colour scheme: `#1A1A1A` background, `#2D2D2D` status bar, `#3D3D3D` separators, `#F5F5F5` text, `#00C64D` green accent, `#E0A030` amber warnings and `#F44336` red errors.

```
┌────────────────────────────────────────┐
│ Device Name                      WiFi  │  ← status bar (#2D2D2D, white text)
├────────────────────────────────────────┤
│ 1: PLA          [■] #FF6C2FFF   100%   │  ← colour swatch + percentage
│ 2: empty                               │
│ 3: empty                               │
│ 4: empty                               │
├────────────────────────────────────────┤
│ 24C        35%                         │  ← BME280 (green/amber/red)
│ MQTT:OK                         PTR:OK │  ← status line
└────────────────────────────────────────┘
```

<table>
  <tr>
    <td align="center" width="50%">
      <a href="docs/images/display/grid.png"><img src="docs/images/display/grid.png" alt="AMS-C 240x240 TFT slot grid with dark background, green accents, colour swatches, hex codes and remaining percentages" width="240"></a><br>
      <sub><b>Slot grid</b> — four NFC spools with colour swatch, hex code and remaining percentage</sub>
    </td>
    <td align="center" width="50%">
      <a href="docs/images/display/printer-ams.png"><img src="docs/images/display/printer-ams.png" alt="AMS-C TFT printer AMS mode with live tray materials, colours and remaining percentages" width="240"></a><br>
      <sub><b>Printer AMS mode</b> — live AMS trays synced over MQTT with material, colour and remaining percentage</sub>
    </td>
  </tr>
  <tr>
    <td align="center" width="50%">
      <a href="docs/images/display/vertical.png"><img src="docs/images/display/vertical.png" alt="AMS-C TFT vertical layout with four colour columns, vertical material labels and percentage bars" width="240"></a><br>
      <sub><b>Vertical layout</b> — four colour columns with percentage bars and labels</sub>
    </td>
    <td align="center" width="50%">
      <a href="docs/images/display/ota.png"><img src="docs/images/display/ota.png" alt="AMS-C TFT OTA update progress screen with status bar, progress bar, percentage and footer" width="240"></a><br>
      <sub><b>OTA progress</b> — update status, progress bar and percentage with header/footer preserved</sub>
    </td>
  </tr>
</table>

Display screenshots show the 240×240 on-device UI layout (demo data); the firmware renders the live screens with the dark BambuTagger/SpoolBuddy palette above.

OTA progress shown on TFT with header/footer preserved:  
"OTA Update" → "Downloading..." → "Flashing... 45%" → auto-reboot

---

## Printer Communication

### Subscribe

- **Topic**: `device/<serial>/report`
- **Data**: `push_status` (periodic, ~3KB), `get_version` responses

### Publish

- **Topic**: `device/<serial>/request`

**`ams_filament_setting`** structure:

```json
{
  "print": {
    "sequence_id": "0",
    "command": "ams_filament_setting",
    "ams_id": 0,
    "tray_id": 0,
    "tray_info_idx": "GFA00",
    "tray_color": "RRGGBBFF",
    "nozzle_temp_min": 190,
    "nozzle_temp_max": 230,
    "tray_type": "PLA"
  }
}
```

- `tray_type` derived from filament index prefix (GFA→PLA, GFG→PETG, etc.)
- `tray_color` forced to RRGGBBFF format
- `nozzle_temp_min/max` from tag block 6

---

## Tag Format & Reading

### Supported Tag Types

| Tag Type | Format | Example |
|----------|--------|---------|
| **Bambu Lab** | MIFARE Classic 1K | `Bambu - PLA · C12E1FFF · 1000g/1000g` |
| **SpoolEase** | NTAG, NDEF URI | `SpoolEase - PLA · 000000FF · 1000g/1036g` |
| **TigerTag** | NTAG, binary v2.1 | `TigerTag - ASA-AF · F078B4FF · 1000g/1000g` |
| **OpenSpool** | NTAG, NDEF JSON | `OpenSpool - ASA-AF · F078B4FF · 1000g/1000g` |
| **OpenTag3D** | NTAG, MIME binary | `OpenTag3D - ASA-AF · F078B4FF · 1000g/1000g` |

### Bambu Lab (MIFARE Classic 1K)

| Block | Content |
|-------|---------|
| 0 | UID (4 bytes) |
| 1 | Variant ID + Material index (e.g. "GFA00") |
| 2 | Filament type short name |
| 4 | Detailed type string (e.g. "PLA Basic") |
| 5 | RGBA color (bytes 0-3) + spool weight LE (bytes 4-5) |
| 6 | Nozzle temps (bytes 8-11 LE) |

### SpoolEase (NTAG, NDEF URI)

URL format: `https://tag.spoolease.io/S1/?TG=...&M=PLA&CC=000000FF&SC=GFL99&WL=1000&WE=179&WF=1215&NN=190&NX=240`

| Param | Field | Description |
|-------|-------|-------------|
| `M=` | display type | e.g. "PLA", "PETG" |
| `SC=` | `materialType` | Bambu index for MQTT (e.g. "GFL99") |
| `CC=` | `colorHex` | RGBA hex (e.g. "000000FF") |
| `B=` | `manufacturer` | Brand name (e.g. "Jayo") |
| `WL=` | `remainingGrams` | Remaining filament weight |
| `WE=` | empty spool | Empty spool weight |
| `WF=` | full spool | `totalGrams = WF - WE` |
| `NN=` | `nozzleTempMin` | Min nozzle temp °C |
| `NX=` | `nozzleTempMax` | Max nozzle temp °C |

### TigerTag (NTAG, binary v2.1)

| Offset | Size | Field |
|--------|------|-------|
| +0 | 4 | ID TigerTag magic (0x5BF59264/0xBC0FCB97/0x6C41A2E1) |
| +4 | 4 | Product ID |
| +8 | 2 | Material ID → lookup table (PLA/PETG/ABS/TPU...) |
| +14 | 2 | Brand ID |
| +16 | 4 | Color 1 RGBA |
| +20 | 3 | Measure (u24 BE) |
| +24 | 2 | Nozzle Temp Min |
| +26 | 2 | Nozzle Temp Max |
| +76 | 3 | Measure Available |

Known material IDs: PLA=38219, PETG=38256, ABS=20562, etc.

### Authentication & Reading

- **Tag auto-detect**: SAK-based type detection (MIFARE 1K vs NTAG)
- **HKDF-SHA256** derives 16 per-sector Key A/B from 4-byte UID
- Bambu KDF salt/info vectors from reverse-engineered firmware
- Falls back to default key `0xFF...FF` for blank sectors
- Failed auth re-wakes tag via antenna power-cycle
- Dead readers auto-skipped (version register 0x92/0x91/0xB2 check)
- SPI: 1 MHz via `MFRC522_SPI`
- NTAG: page-level reads (page+=4, 4 pages per MIFARE_Read)

### Filament Type Mapping

| Prefix | Type |
|--------|------|
| GFA-GFE, GFL | PLA |
| GFG | PETG |
| GFH, GFI | ABS |
| GFJ | ASA |
| GFK | TPU |

---

## OTA Updates

- **Button**: "Update Firmware" on Status page (shows "Update to vX.Y.Z" or "up to date")
- **Overlay**: full-screen progress overlay with spinner, status text, progress bar
- **Endpoint**: `POST /api/ota` triggers GitHub update, `GET /api/ota-check` checks for newer version, `POST /api/ota/upload` accepts a local firmware file (multipart field `firmware`)
- Downloads `BambuTagger-AMS.bin` from GitHub Releases, flashes via `Update.h`
- 3 retry attempts with 5s stall detection, fresh HTTP client per attempt
- TFT shows "Checking version..." → "Downloading..." → "Flashing..." with percentage
- Device auto-reboots after successful flash, web UI auto-reloads

---

## CI / CD

Workflow at `.github/workflows/release.yml`:

- **On push/PR**: compiles sketch, uploads artifacts
- **On release tag**: creates merged flash binary + OTA binary (`BambuTagger-AMS.bin`), attaches to GitHub Release
- Arduino cache for fast rebuilds, pinned esp32:esp32@3.0.7 core

---

## Configuration Defaults

| Setting | Default |
|---------|---------|
| WiFi SSID | (empty) |
| WiFi Password | (empty) |
| Device Name | bambutagger-ams |
| Printer IP | 192.168.1.100 |
| Printer Port | 8883 |
| Access Code | (empty) |
| Printer Serial | (empty) |
| AMS Unit | A (0) |
| MQTT Enabled | Yes |
| MQTT TLS | No |
| MQTT Update Interval | 3000 ms |
| RFID Poll Interval | 100 ms |
| Firmware Version | 1.0.8 |

---

## Credits & References

- [RFID-Tag-Guide](https://github.com/Bambu-Research-Group/RFID-Tag-Guide)
- Display library: [Adafruit ST7735/ST7789](https://github.com/adafruit/Adafruit-ST7735-Library)
- RFID library: [MFRC522-spi-i2c-uart-async](https://github.com/miguelbalboa/rfid)
- OpenTag3D spec: [opentag3d.info](https://opentag3d.info)

---

## License & Disclaimer

This project is licensed under the **GNU Affero General Public License v3.0 (AGPL-3.0)** — see [LICENSE](LICENSE).

Independent community project — not affiliated with or endorsed by Bambu Lab. Bambu Lab trademarks and spool tag data formats are the property of their respective owners. Use at your own risk; no warranty is provided.

---

<p align="center">
  <sub>Built with ♥ for the 3D-printing community · <a href="https://www.bambutagger.de">bambutagger.de</a> · <a href="https://ko-fi.com/bambutagger">Support on Ko-fi</a></sub>
</p>
