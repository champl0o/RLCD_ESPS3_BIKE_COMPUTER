![Tests](https://github.com/champl0o/RLCD_ESPS3_BIKE_COMPUTER/actions/workflows/test.yml/badge.svg)

# RLCD Bike Computer

GPS bike computer. ESP32-S3, reflective 4.2" LCD, C on ESP-IDF + FreeRTOS. Records rides as FIT, follows GPX routes, draws offline vector map, reads BLE heart rate.

<!-- TODO: photo of the device on the bike -->

## Features

- Speed, distance, moving time from GPS. Glitch filter: jumps over 80 km/h dropped, 3 fixes in a row to switch riding/standing.
- GPS diagnostics screen: per-satellite SNR, used-in-fix marks, TTFF, NMEA ok/bad counters.
- BLE heart rate (standard HR service `0x180D`).
- FIT recording to SD: start, pause, stop. Opens in COROS.
- GPX route: loads `route.gpx` from SD, shows where to go next, warns when more than 50 m off route.
- Offline map: own `.bkm` vector tiles from OpenStreetMap.
- Temperature, humidity, RTC clock, battery %, SD usage.
- 5 screens: minimal, detailed, map, route, GPS.

## Hardware

| Part     | What                                                                    |
| -------- | ----------------------------------------------------------------------- |
| Board    | Waveshare ESP32-S3-RLCD-4.2: ESP32-S3-WROOM-1-N16R8, 16 MB flash, 8 MB PSRAM |
| Display  | ST7305, 400×300, 1 bit, SPI. No backlight, readable in sun              |
| GPS      | Any NMEA module on UART0, 9600 baud. RX = GPIO44, TX = GPIO43           |
| Sensors  | SHTC3 (0x70) and PCF85063 RTC (0x51) on I2C, SDA 13 / SCL 14            |
| Battery  | 18650 on board, voltage on GPIO4 via 1:3 divider                        |
| Storage  | microSD over SDMMC, FAT                                                 |
| Buttons  | BOOT (GPIO0), KEY (GPIO18)                                              |

## Buttons

| Press       | KEY                       | BOOT              |
| ----------- | ------------------------- | ----------------- |
| short       | next screen               | first screen      |
| long        | start recording           | stop recording    |
| double      | pause / resume recording  | —                 |

Recording needs SD card and GPS time. Missing one: banner says which.

## SD card

| Path                          | What                                       |
| ----------------------------- | ------------------------------------------ |
| `/ride_YYYYMMDD_HHMMSS.fit`   | recorded rides                             |
| `/route.gpx`                  | route to follow                            |
| `/map/`                       | `.bkm` tiles from `tools/map_convert.py`   |
| `/firmware.bin`               | OTA image (update not finished, see below) |

## Architecture

```
GPS UART ─► gps task ─┐
BLE (NimBLE) ─────────┤
buttons ISR ─► queue ─┼─► event loop (esp_event) ─► handlers ─► model (mutex)
esp_timer: RTC, SHTC3,│                                │
  battery ────────────┘                                ├─► UI task (woken by task notify) ─► display
                                                       └─► recorder queue ─► recorder task ─► FIT on SD
```

- One event loop. Producers post events, handlers update model, UI task redraws on notify.
- Shared model behind one mutex.
- Recorder in own task with queue. Writes temp file, renames on stop.
- Map tiles and GPX come from SD, treated as hostile. `.bkm` parser validates whole buffer first, then never reads outside it. GPX parser skips oversized tags.

## Components

| Component            | Does                                                   |
| -------------------- | ------------------------------------------------------ |
| `app`                | model, UI task, sensor timers, event handlers          |
| `event_orchestrator` | ESP-IDF event loop and event ids                       |
| `gps`, `nmea`        | UART task; RMC, GGA, GSV, GSA parser with checksum     |
| `trip`               | distance, speed, moving time, GPS drift filter         |
| `ble_sensors`, `ble_parse` | NimBLE central, HR measurement parser            |
| `button`             | GPIO ISR to queue to task; short / long / double press |
| `recorder`, `fit`    | FIT encoder and writer, recording task                 |
| `gpx`, `navigation`  | streaming GPX parser, route model, where-to-go         |
| `map`, `map_sd`      | `.bkm` parser, tile cache in PSRAM, renderer           |
| `screen`, `ui_text`, `u8g2_hal` | screens, text layout, U8g2 over SPI         |
| `sdcard`             | SDMMC mount, FAT, usage                                |
| `shtc3`, `monitor_rtc`, `battery` | I2C drivers, calibrated ADC               |
| `ota`                | update prechecks                                       |

## Build

ESP-IDF v6.1 (same as CI).

```sh
idf.py set-target esp32s3
idf.py build
idf.py -p <port> flash monitor
```

## Tests

Host tests, no ESP-IDF, no hardware. Unity vendored in `test/unity`.

```sh
cmake -S test -B build-test
cmake --build build-test
ctest --test-dir build-test --output-on-failure
```

241 tests in 11 suites: NMEA, trip, FIT, FIT writer, GPX, route, map, map cache, gestures, BLE parse, UI text. CI (`.github/workflows/test.yml`) runs them plus full firmware build on every push.

Map converter tests:

```sh
python3 -m unittest discover -s tools -p 'test_map_convert.py'
```

## Map

Standard library only.

```sh
python3 tools/map_convert.py fetch --center 49.8397,24.0297 --radius-km 10 -o tools/out/lviv.json
python3 tools/map_convert.py convert tools/out/lviv.json -o tools/out/map
```

Copy `tools/out/map/` to `/map/` on SD.

`.bkm` = zoom 15 tiles, 4096 units per tile, delta-coded int16 points, classes: highway, street, bike path, water, rail. Douglas-Peucker simplification, ~2 m tolerance.

## OTA

Partly done.

- Done: two app slots (`ota_0`, `ota_1`, 3 MB each), bootloader rollback on, precheck before update: battery ≥ 40 %, SD mounted, no ride recording, image on SD and ≤ 3 MB.
- Not done: writing image to slot, `esp_ota_mark_app_valid_cancel_rollback()` after boot.
