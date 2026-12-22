# TouchDeck

A touch control deck for two boards: the Guition JC3248W535 (3.5") and the Waveshare ESP32-P4-WIFI6-Touch-LCD-7B (7"). Pages of tiles switch and read Home Assistant entities, show live PC stats from the TouchDeck Companion and follow Bambu Lab printers. Everything is set up from a web portal on the device. No cloud, no accounts: it talks to Home Assistant over its local WebSocket API and receives PC metrics over UDP on the LAN.

> A personal project built around my own desk setup, shared as is. Expect features that only make sense for that setup, and rough edges.

**Install from the browser:** [touchdeck.stolaris.dev](https://touchdeck.stolaris.dev) flashes the latest release over USB from desktop Chrome or Edge, sets up WiFi in the same tab and walks through Home Assistant and the PC companion.

**Full feature guide:** [GUIDE.md](GUIDE.md).

## Hardware

Two boards are supported. Nothing to wire on either.

- **[Guition JC3248W535](https://aliexpress.com/item/1005007566315926.html):** 3.5" 320x480 IPS, ESP32-S3 with 16 MB flash and 8 MB PSRAM, AXS15231B panel over QSPI, AXS15231B touch on I2C. 3D printed case: [MakerWorld model 3463113](https://makerworld.com/models/3463113). USB-C cable I use: [AliExpress](https://aliexpress.com/item/1005007148475800.html).
- **[Waveshare ESP32-P4-WIFI6-Touch-LCD-7B](https://docs.waveshare.com/ESP32-P4-WIFI6-Touch-LCD-7B):** 7" 1024x600 MIPI-DSI, GT911 touch, ES8311 speaker, WiFi through the on-board ESP32-C6. Builds for P4 chip revision v3.x only, tested on v3.2. 3D printed case: [MakerWorld model 3622177](https://makerworld.com/en/models/3622177). Known issues and open checks are listed in the release notes.

| | |
|:---:|:---:|
| ![TouchDeck on the Guition JC3248W535 in its printed case](docs/images/case-front.jpg) | ![TouchDeck on the Waveshare ESP32-P4 7B in its printed case](docs/images/deck-7b.jpg) |

Optional: a single-colour status LED on a free GPIO ([wiring](GUIDE.md#wiring-the-led)), a [vibration motor](GUIDE.md#vibration-motor) for tile taps and a microSD card for wallpapers and brand icons.

### Community boards

Ported and tested by other users. I do not own these boards, so I cannot test them: they are not in the web flasher or the releases and are built from source.

- **Freenove FNK0104N:** 3.5" 320x480 ESP32-S3 board with an ST77922 panel, ES8311 speaker and microSD. Ported by Samartcev166. Build, flash and known limits: [GUIDE](GUIDE.md#freenove-fnk0104n).

## Animations

Videos of the deck in use on YouTube: [7" Waveshare 7B](https://www.youtube.com/watch?v=jGc4jFswauU) and [3.5" Guition](https://youtube.com/shorts/eh1_8pJR3-M).

Recorded frame by frame from the display of the 7B. The wallpapers clip is a time lapse.

![7B: a main page with music, the visualizer, a running print and two lights being switched](docs/img/anim/7b-main.webp)

A full 7B page: music with the visualizer, PC charts, a running print, two lights switched.

| | |
|:---:|:---:|
| ![7B clock tiles: Breakout, Rocks, Falling Blocks and Orbit changing from 19:59 to 20:00](docs/img/anim/7b-clocks.webp) | ![7B weather tiles going through sun, rain, snow and thunderstorm](docs/img/anim/7b-weather.webp) |
| Clock styles at 20:00: Breakout, Rocks, Falling Blocks and Orbit | Weather: animated sun, rain, snow and thunderstorm, by day and by hour |
| ![7B tiles with a flat glass edge, then the liquid edge, then no glass](docs/img/anim/7b-glass.webp) | ![7B built-in wallpapers: Moonlit lake from dawn to night, then Aurora and Ribbons](docs/img/anim/7b-walls.webp) |
| Glass: flat edge, liquid edge, then No glass | Built-in wallpapers: the light follows the time of day |
| ![7B music page: the current track with its cover, a spectrum and an oscilloscope](docs/img/anim/7b-music.webp) | ![7B Bambu Lab H2C page during a print: camera, nozzles, all AMS units](docs/img/anim/7b-printer.webp) |
| Music: the current track, a spectrum and a scope | Bambu Lab printer: camera, temperatures and every AMS slot |

On the 3.5" Guition. Pick an animation set under **Appearance > Animations** (Classic, Calm, Water, Glass, Heavy, or Custom to choose each effect).

| | | |
|:---:|:---:|:---:|
| ![Water: drop rings, the on colour flooding out of the finger, a water edge between pages](docs/img/anim/water.webp) | ![Heavy: the tile bending like water, aurora colours, pages changing column by column](docs/img/anim/heavy.webp) | ![Photo frame: the tiles step aside for a full screen picture and a clock, a tap brings them back](docs/img/anim/frame.webp) |
| Water | Heavy | Photo frame |

## Screenshots

Captured from the device (`/screen.bmp`), Glass theme unless noted.

| | |
|:---:|:---:|
| ![Main page: Home Assistant switches, media, PC volume, CPU chart and sensors](docs/images/deck-main.png) | ![PC stats: CPU and GPU charts, RAM, temperatures, power and fans](docs/images/deck-pc.png) |
| Home Assistant tiles, media and PC volume | PC stats from the companion |
| ![Main page in the Midnight theme](docs/images/deck-main-midnight.png) | ![Main page in the Daylight theme](docs/images/deck-main-daylight.png) |
| Midnight theme | Daylight theme |
| ![Bambu Lab printer page during a print](docs/images/deck-printer.png) | ![AMS units with humidity, temperature and spools](docs/images/deck-ams.png) |
| Bambu Lab printer page | AMS units and all slots |
| ![Home lab page: Proxmox and pfSense from Home Assistant](docs/images/deck-lab.png) | ![Quick panel with brightness and link status](docs/images/deck-panel.png) |
| Home lab: Proxmox and pfSense | Quick panel |

## What it does

- **Pages of tiles** up to 6x4 (8x6 on the 7B), sized in half-cell steps, stacked into columns: swipe sideways between columns, up and down within one. [More](GUIDE.md#pages-and-tiles)
- **Home Assistant:** switches, sliders, scenes and scripts, sensors with history charts and warning thresholds, a detail card on long press. Material Design Icons, plus optional [animated icons](GUIDE.md#animated-icons) and [brand icons](GUIDE.md#brand-icons).
- **PC stats and control** from the [TouchDeck Companion](GUIDE.md#pc-stats-and-control-touchdeck-companion) (Windows, Linux): metric tiles, media keys, volume, now playing, hotkeys, sleep and shut down.
- **Bambu Lab printers:** up to two, over the LAN or through Home Assistant, with printer and AMS pages. [More](GUIDE.md#bambu-lab-printers)
- **Weather:** now and the next days or hours with animated icons, from Open-Meteo without an account, or from a Home Assistant weather entity. [More](GUIDE.md#pages-and-tiles)
- **Cameras** from Home Assistant: the latest picture on a tile, a live view on a tap, and a doorbell popup. [More](GUIDE.md#camera-streams)
- **HTTP buttons and sensors** for LAN devices without Home Assistant (Tasmota, Node-RED, your own projects). [Buttons](GUIDE.md#buttons), [sensors](GUIDE.md#http-sensors)
- **Conditional tiles and pages:** shown only while a PC is on or off, or while an entity is in a state; sub-pages that only a Go to page tile opens. [More](GUIDE.md#conditional-tiles)
- **Themes:** Midnight, Daylight and Glass over built-in wallpapers, your own pictures or daily Windows Spotlight ones, per-tile colours and icon styles. [Wallpapers](GUIDE.md#wallpapers-and-microsd)
- **Screen sleep** on Home Assistant presence, night schedules for the backlight and the status LED. [More](GUIDE.md#screen-sleep)
- **MQTT discovery:** the deck shows up in Home Assistant with its screen, page, night mode and messages. [More](GUIDE.md#mqtt-home-assistant-discovery)
- **Notifications** from Home Assistant or a script: a banner over the live page or the full screen with a big icon, over HTTP or MQTT, optionally with a sound or a spoken line on the speaker. [More](GUIDE.md#notifications)
- **AI agent (Waveshare 7B):** tap a tile and talk to Home Assistant Assist or your own xiaozhi voice server, such as the self-hosted [TouchDeck-TARS](https://github.com/Keralots/TouchDeck-TARS), through the deck's microphones. [More](GUIDE.md#ai-agent-waveshare-7b)
- **Rotary encoders (Waveshare 7B):** up to two knobs for lights, media, PC volume and thermostats. [More](GUIDE.md#rotary-encoders-waveshare-7b)
- **Edit on the device:** long press an empty spot to move, resize, add or remove tiles. A quick panel from the top edge has brightness, volume, night mode and link status. A [PIN](GUIDE.md#pin) can lock the portal, changes on the screen and single tiles.

## Getting started

1. Flash from [touchdeck.stolaris.dev](https://touchdeck.stolaris.dev), or see [Flashing without the web flasher](GUIDE.md#flashing-without-the-web-flasher).
2. Set up WiFi over USB in the same tab, or join the deck's **`TouchDeck-XXXX`** network (password `touchdeck1234`, setup page at `http://192.168.4.1`).
3. Open the device IP. On a new deck the [setup guide](GUIDE.md#setup-guide) walks you through the name, the weather place, icons, Home Assistant, the PC companion and printers; then build your pages.

Updating a deck that already runs TouchDeck: upload `TouchDeck-<version>-ota.bin` from [Releases](https://github.com/Keralots/TouchDeck/releases) in **Maintenance > Firmware update**. Building from source: [GUIDE.md](GUIDE.md#building-from-source).

## Credits

Built on [LVGL](https://lvgl.io/), [ArduinoJson](https://github.com/bblanchon/ArduinoJson), [arduinoWebSockets](https://github.com/Links2004/arduinoWebSockets), [GFX Library for Arduino](https://github.com/moononournation/Arduino_GFX) (AXS15231B init table), [Improv WiFi](https://www.improv-wifi.com/) (vendored under `lib/ImprovWiFi`), the [Opus](https://opus-codec.org/) codec through [codec-opus](https://github.com/pschatzmann/codec-opus), Espressif's ES7210 driver (vendored under `lib/es7210`), Pololu's [VL53L0X library](https://github.com/pololu/vl53l0x-arduino) for the optional proximity sensor and Adafruit's [DHT sensor library](https://github.com/adafruit/DHT-sensor-library) for the optional temperature and humidity sensor. Fonts: Montserrat (SIL OFL 1.1) with the LVGL symbol set (Font Awesome Free); icons: Material Design Icons, installed on the device by the user. Weather data by [Open-Meteo](https://open-meteo.com/) ([CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)).

The owl wallpaper in the clips is a Windows Spotlight photo by Rainard Pearson P / 500px / Getty Images. It is not part of TouchDeck.

## License

MIT, see [LICENSE](LICENSE). The vendored Improv WiFi library keeps its own MIT license in `lib/ImprovWiFi/LICENSE`. The Opus codec (BSD-3-Clause) and the ES7210 driver (Espressif MIT) are built into the 7B firmware, the VL53L0X library (MIT, with ST code under BSD-3-Clause) and the DHT sensor library (MIT) into every firmware; their notices are in [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md).
