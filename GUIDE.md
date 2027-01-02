# TouchDeck guide

Full reference for the deck's features. For installing and first-time setup, see the [web flasher](https://touchdeck.stolaris.dev); for an overview, the [README](README.md).

- [Pages and tiles](#pages-and-tiles)
- [Web portal](#web-portal)
- [Setup guide](#setup-guide)
- [Setup problems](#setup-problems)
- [PIN](#pin)
- [Home Assistant](#home-assistant)
- [Animated icons](#animated-icons)
- [Brand icons](#brand-icons)
- [Conditional tiles](#conditional-tiles)
- [Screen sleep](#screen-sleep)
- [Wallpapers and microSD](#wallpapers-and-microsd)
- [MQTT (Home Assistant discovery)](#mqtt-home-assistant-discovery)
- [Buttons](#buttons)
- [HTTP sensors](#http-sensors)
- [Camera streams](#camera-streams)
- [Bambu Lab printers](#bambu-lab-printers)
- [PC stats and control: TouchDeck Companion](#pc-stats-and-control-touchdeck-companion)
- [AI agent (Waveshare 7B)](#ai-agent-waveshare-7b)
- [Status LED](#status-led)
- [Rotary encoders (Waveshare 7B)](#rotary-encoders-waveshare-7b)
- [Flashing without the web flasher](#flashing-without-the-web-flasher)
- [Building from source](#building-from-source)

## Pages and tiles

A new deck starts with a Home page (clock, weather for London as an example place), a Clocks page, and PC stats that appear once the companion connects. Change or remove any of it in the portal or in edit mode; the weather place is in the Weather card under the editor.

- **Grid:** up to 6x4 cells per page (8x6 on the Waveshare 7B). Tiles are placed and sized in half-cell steps (1x1.5, 1.5x1, 0.5x0.5...); text and icons scale with the tile, so small tiles shrink instead of overlapping.
- **Columns:** pages stacked into a column. Swipe left and right between columns, up and down between the pages of a column.
- **Home Assistant tiles:** live state over the WebSocket API, optimistic toggles, scenes / scripts / buttons, a detail card on long press with a level slider (light brightness, cover position, fan speed, volume, numbers). Icons come from Material Design Icons, the set Home Assistant uses (the font is installed from the portal).
- **Sensor history:** `style: "chart"` and `hours` (1..168, default 24) show Home Assistant history; the detail card includes min / max / now. Optional `warn` and `crit` thresholds colour the value and line amber or red; `crit` below `warn` makes lower values worse, such as battery levels. `"iconLevel": true` (Icon colour: Follows thresholds) colours the icon the same way, and `okColor` (OK colour) is the colour of the reading, and such an icon, while no threshold is reached. `"iconFromHa": true` (Icon colour: From Home Assistant) takes the icon colour from the entity's `icon_color` attribute (`#RRGGBB` or `[r, g, b]`), which a template sensor can set with its `attributes:`; without it the icon keeps its own colour. `"format": "duration"` shows a reading in s, min, h or d as `1h 49m` or `3d 2h` (uptime, time left on a print, a battery runtime). `decimals` (0..3, Decimals in the portal) fixes the decimal places; by default a value shows one decimal, two below 1 (`0.13`).
- **Climate tiles:** a thermostat shows its mode and setpoint ("Heat 21.5°"); **Temperatures on the tile** can show the room temperature instead or as well ("Heat 21° • 19.5°", `"temps": "current"`, `"both"`, `"none"`; `"stacked"` puts the room temperature on a second line under the setpoint, on a button tile). Tap or hold opens the card (its button turns the thermostat on or off, left out when the mode row has Off) with - / + to move the setpoint in the entity's own step (0.5° when it reports none, within its min / max), the room temperature and what it is doing ("Now 20.5° • Heating"), and its HVAC modes as buttons. **Modes on the card** (`"modes": ["heat", "off"]`) keeps only those, in that order, for a thermostat that reports modes it cannot do. Taps in a row are sent as one `set_temperature` once they stop; a heat/cool range moves low and high together. **Big setpoint** (in the tile's settings, off by default) puts the setpoint big on a tile of about 2x2 or more, with the mode, room temperature and humidity under it (a smaller tile shows the setpoint alone, large, with the mode under it where it fits); with it on, **Tint by mode** (also on smaller tiles that show the plain setpoint), **- / + keys** and **Mode chips** (tiles of about 3x2 or more, words or icons) can be added (`"climate": {"big": true, "tint": true, "keys": true, "modes": true, "modeIcons": true}`).
- **Deck metrics:** "+ Add tile > Deck metric" shows the deck's own readings with the PC metric styles, no companion needed (`"pc": "@deck"`, `"metric"`: 1 CPU, 2 CPU core 0, 3 CPU core 1, 4 internal RAM in use, 5 PSRAM in use, 6 uptime, 7 WiFi signal in dBm), sampled once a second.
- **Metric icons:** the round button left of a metric tile's name picks its icon, standard or animated. It sits small before the name; a tile with the style Number, Chart or Bar can show it large (**Icon size**, `"iconStyle": "large"`): left of the name and the number, or above the number on a tall Number tile. A chart or bar gets a little shorter for it; where that leaves too little, the icon stays small. An animated icon plays larger changes of the value and is active while the value warns; a fan or pump icon turns while its speed in RPM is above 0. On a Rows tile the icon follows the first row. **Icon state** can also keep it active above or below a value of your own (`"iconState": { "above": 60 }`, `"below"`), all the time, or by a Home Assistant entity. Many PC icons (CPU, GPU, RAM, network) only play a change; fan, pump, SSD and hard drive icons keep moving while active.
- **Metric warning:** **Warn at** and **Critical at** (`"warn"`, `"crit"`) colour the number, in the unit the PC sends; Critical lower than Warn means that low is bad. Without them the warning threshold on the PC page counts, and a battery warns at 20 % or less.
- **Rows:** a metric tile with the style "Rows" lists up to four metrics of one source (a PC or the deck) as label, bar and value lines, with up to three more values in a small line under them (`"style": "rows"`, `"rows": [2, 3, 4, 5]`, `"detail": [6, 7]`). Rows that do not fit the tile are left out whole.
- **Slider tiles:** a light, cover, fan, media player or number as a tile that fills to its level; drag sideways on it to change the level (the page does not swipe there), tap to toggle, hold for the card. Pick "Slider" as the tile type in the portal.
- **Light presets:** a switch or slider tile of a light can carry up to four round keys (in the tile's settings, Presets), each a colour or a white shade (warm 2700 K, daylight 5000 K...). A tap turns the light on in it, keeping its brightness; a ring marks the key the light shows now. Taller tiles get the keys under the name, wide short ones beside it, small tiles none; the card (hold) has them too. On a slider tile, drag sideways for brightness. In deck.json: `"presets": [{ "color": "#FF8800" }, { "kelvin": 2700 }]`.
- **Cover tiles:** a blind, shade or garage door (`"type": "cover"`, picked automatically for a `cover` entity) shows its state ("Opening", "45%", "Closed") with the closed part shaded from the top. Taller tiles get up / stop / down buttons under the name, wide short ones beside it; a button the cover does not support is left out, and one with nothing to do (up while fully open) is dimmed. A tap opens or closes it, or stops it while it moves; hold opens the card with the same buttons and a position slider when the cover reports a position. For several blinds at once, make a cover group in Home Assistant and use the group.
- **Clock styles:** a clock tile shows the plain time or one of the drawn styles, picked in its row. Roll: the changed digits roll in. Orbit: a comet runs round the border once a minute, gliding or ticking. Falling blocks: block digits are rebuilt dot by dot over a block game that plays itself. Breakout: a ball knocks the changing digit apart and the new one is assembled from its pieces. Rocks: a small ship drifts between rocks and shoots the changing digit. The last three need a tile of 2x1 or bigger (a smaller one shows Roll) and show no date. "Sunrise and sunset" in the tile's settings puts both times in the bottom corners of the plain, Roll and Orbit clocks, for the weather place, when they fit clear of the time and date. "Moon phase" adds the moon as it is tonight after the date.
- **Clock card:** tap a clock tile for its card. Timer: pick 1 to 30 minutes, or any time up to 180 with - and + (hold them to run faster), then Start; the clock tiles show the time left. Tap again to pause, add a minute or cancel. At the end the screen wakes, "Time's up" opens over any page with Stop and +5 min, and with the speaker on a melody repeats until stopped, for 60 seconds at most. There is one timer per deck and a restart drops it. Style: pick the clock style on the deck; styles the tile is too small for are greyed out. A long press on the tile opens the page editor.
- **Attention:** a tile with an entity can remind you of something left as it is, for example a door open for 10 minutes: in the tile's settings, **Attention** (Appearance) takes a state and a time (`"attention": {"state": "open", "min": 10}`, `"!locked"` = any other state). From then on the edge of the tile glows softly every few seconds until the state changes. The time is Home Assistant's own, so a restart of the deck does not reset it (a restart of Home Assistant may). There is no sound, and a dark screen stays dark.
- **Progress ring:** a tile with an entity can show how far something is as a ring round its edge, for example a dishwasher or a battery: in the tile's settings, **Progress ring** (Appearance) follows the tile's own value or another entity, so the tile can show the time left while the ring follows the percentage (`"progress": {"entity": "sensor.dishwasher_progress"}`, `{}` = the tile's own value). **Empty at** and **Full at** set the range, 0 to 100 by default, or a number helper's own range (`"min"`, `"max"`; a value that counts down takes the higher number as Empty at; brightness, position and volume count in percent). **Ring colour** (`"ringColor": "#FF8800"`) is the tile's accent colour unless set; on a sensor that shows its own value, the warn and critical levels colour the ring. There is no ring at the empty value or without one.
- **Weather tiles:** "+ Add tile > Weather" shows the weather now, and the next days or the next hours when the tile has room: a small tile is the icon and the temperature, a wide one adds the condition under the icon, the place name and today's high and low beside it, bigger ones add the forecast as columns or as a list with a bar from each day's low to its high, and the biggest add feels like, humidity and wind. A tap on a tile with a forecast flips days and hours; **Days and hours** can flip it back after 10, 30 or 60 seconds (`"flipBack": 30`) or keep turning by itself (`"flipEvery": 30`). **Forecast days** (2 to 6, `"days": 3`) shows fewer days with larger text and icons. **High / low on one line** (`"hiLo": "inline"`) writes a day's high and low as "5°/0°" under its column, which leaves the icons more room; columns too narrow for it keep them one under the other. **Forecast layout** picks rows (`"layout": "rows"`, a day per line with a bar from its low to its high) or columns (`"layout": "columns"`, the days side by side); Auto chooses rows on narrow or very tall tiles. Set the place once in the **Weather** card under the editor in Pages & tiles (search a city or enter coordinates, Celsius or Fahrenheit); every weather tile, the wallpapers' sky and the photo frame use it. The forecast comes straight from [Open-Meteo](https://open-meteo.com/) every 15 minutes, with no account, key or Home Assistant needed. **Source** can instead pick a Home Assistant weather entity (`"weather": {"entity": "weather.home"}`), so the deck shows the same forecast as your dashboard, refreshed every 10 minutes; values the integration does not give (Met.no has no feels like) are left out, and the forecast shows as many days as it provides. The place then only sets sunrise, sunset, the moon and the sky; **Home** next to Find takes it from Home Assistant's home zone. The icons are animated (sun rays, drifting clouds, rain, snow, fog, lightning); "Animated icons" off keeps them still. "Sunrise and sunset" and "Moon phase" (the moon and how much of it is lit) join feels like, humidity and wind in a column on the right; "Feels like", "Humidity" and "Wind" can each be turned off (`"feels": false`, `"humidity": false`, `"wind": false`). Where not every line fits, the tile keeps sunrise and sunset, the moon, feels like and wind first.
- **Photo tiles:** "+ Add tile > Photo" shows one picture, for example a room, with an optional caption ("Office"). Upload it in the tile's settings; click the preview to choose the part that stays in view when the tile's shape crops it. **On tap** can open that room's page. **Value** and **Second value** put Home Assistant states in a small line under the caption, such as the room's temperature (`"values": ["sensor.office_temperature", "light.office"]`). Pictures of photo tiles are kept apart from the wallpapers: up to 100 on a microSD card, or 12 on internal storage while it has room, until you delete them there. Turning the microSD card on or off changes which of the two is used, so upload them again after that; a configuration backup does not hold the pictures. "+ Add tile > Slideshow" turns the tile into a small photo frame: My pictures, Daily (Windows Spotlight), Both or Built-in, the galleries of the **Wallpapers** page (My pictures can be added in the tile's settings too; while a gallery is empty the tile says so), a new picture every 1 to 60 minutes, in order or shuffled. While a slideshow uses Daily, the deck downloads the daily pictures even when the wallpaper does not. A tap shows the next one unless **On tap** says otherwise. The pictures change only while the tile is on screen. In deck.json: `{"id": "office", "type": "photo", "photo": "0000001a.jpg", "focus": [50, 30], "label": "Office", "caption": "bottom-left", "captionSize": "large", "tap": {"action": "page", "page": "office"}}` and `{"id": "slides", "type": "photo", "source": "daily", "every": 15, "order": "shuffle"}`.
- **Now playing from Home Assistant:** set the source of a "+ Add tile > Now playing" tile to "Home Assistant player" and pick a `media_player` (a speaker, a streamer, a TV) to show its title, artist, progress and cover and to control it with previous / play-pause / next, without a PC. The cover comes through Home Assistant's own image proxy and is decoded on the device (JPEG, including progressive; a PNG cover, such as an input icon, shows the music icon instead).
- **Now playing size:** the tile grows with its size. From 2x2 the buttons get bigger with play in a circle; a taller tile (2x3) puts a big cover over the title with an upright volume bar beside it, a wider one (3x2, 4x2) puts the volume bar beside the buttons. Drag along the bar to set the level, tap its + or - half for a 5 % step, or hold a half to keep going. Smaller tiles show the track and tap to play or pause. Volume works for both sources; a slider tile for the same player is the other way.
- **Now playing auto source:** "Auto: PC ... or HA player" shows whichever of the two plays and sends the buttons there; when both play, the PC wins. A Home Assistant player playing one of its own inputs (optical, HDMI: often the PC itself) does not count as playing. With nothing playing the tile stays on the last source.
- **Player card:** when the Home Assistant player has a source list (inputs such as HDMI ARC and Optical, presets) and the cover is big enough, a small badge sits on the cover. Tap the cover for the player card: a big cover, the track, progress, previous / play-pause / next and the sources as chips (a tap sends `media_player.select_source`).
- **BluOS players (Bluesound, NAD):** set "BluOS player" in the tile's settings to the player's address (`"bluos": "192.168.0.64"`). The deck then asks the player itself (port 11000) for what Home Assistant does not pass on: the player card lists the play queue (tap a track to play it; "Earlier" / "Later tracks" page through long queues), and gets shuffle, repeat (off, queue, track) and, for services that offer them, love and ban. On the tile, a heart sits by the title; tiles narrower than 300 px put shuffle and repeat beside the transport, and tall ones show the next track (tap it for the card). One player is followed at a time: the open card's, else the first tile with an address.
- **Knobs and the player card:** while the card is open the first knob moves through the queue (a press plays the marked track, or pauses the playing one) and the second sets the volume. With "Knob on this tile" set to "Browse the queue" (`"knob": "tracks"`), turning a knob that follows the tile opens the card at the playing track; a card opened this way closes after 8 s without input.
- **Tap and hold:** in a tile's settings, "On tap" and "On hold" pick what a tap or a long press does: Toggle, Open its card, Go to page or Nothing; Default keeps the tile type's own behaviour; a button without an entity (Go to page, Start screensaver, a PC command) does nothing on hold by default. In deck.json: `"tap": { "action": "more-info" }`, `"hold": { "action": "page", "page": "lights" }`, `"action": "none"` for nothing. A switch whose tap opens its card or a page still turns on and off from the card's button. "Icon style" there also has No icon, and for buttons, switches and sliders Name only, centred: the name in the middle of the tile, as large as it fits, with the state under it (`"iconStyle": "text"`).
- **Confirm before acting:** a tile can ask on the device before it turns something off (a printer mid-print) or before every action, or only with the [PIN](#pin). Set it in the tile's settings in the portal. It covers the HVAC mode buttons of a climate card and the up and down buttons of a cover (down counts as off); stop never asks. The temperature steps and sliders do not ask.
- **Tile colours:** per tile, the accent, icon (off and on), text, off background and on fill colours, and in Glass its own glass and on opacity, all optional on top of the theme (a tile's settings in Pages & tiles). **No glass** in the Opacity row (`"clear": true`, tiles and frames, Glass only) shows the sharp wallpaper under the tile; a tint comes back only where the automatic text colour would not read.
- **Tile name:** an empty name field gives the automatic name: the Home Assistant name, or none for an action tile with no entity. To hide the name, type a single space as the name (`"label": ""` in deck.json). A button, switch or slider without a name shows its icon alone, centred and up to 48 px; its fill still shows on and off. Climate and cover tiles keep their layout, a sensor its reading.
- **State text:** a switch, slider, cover or entity button can go without its "On", "Off" or "62%" (Appearance in the tile's settings, or Style for several selected tiles; `"stateText": "hide"`): the name takes the room, and on a tile about as wide as tall the icon sits in the middle with the name under it. "Unavailable" still shows.
- **Icon style:** buttons, switches, sliders and sensors show their icon in a circle or without one (then it fills its place). Number sensors, buttons, switches and sliders can also take `"iconStyle": "large"` (Large): a big icon left of the name and the reading or state where the tile has room for it, such as a 2x1 tile on a small screen. On a smaller tile, and on a narrow tile no wider than tall (a square on a small screen), a button, switch or slider keeps the normal layout with the big icon in its corner where it fits; a sensor keeps the normal layout. **Icons > Large icon size** sets how big these icons are on the whole deck (`"largeIcon"` next to `"pages"`, 32 to 56 px, 48 without it); a tile too low for a bigger one shows it as large as it fits. **Name size** below it (`"nameSize"`) keeps the names on these tiles even: `"small"` is 14 px, `"medium"` 17 px, `"large"` 20 px where it fits; without it each name takes the largest font it fits. A sensor with its name left empty gets a larger reading; a switch whose name needs two lines drops the state line (the tile fill still shows on and off). A switch can show a different icon while on, and a light's icon can follow the light's own colour and brightness. The grid editor shows each tile's icon style and colour.
- **Quick panel:** pull down from the top edge for screen and LED brightness, the speaker volume (while the speaker or the AI agent is on), link status, screen off, night mode, the top bar switch (off on a new install) and the page editor. On the **General** page it can ask for the [PIN](#pin) first or be turned off, for a wall panel nobody changes by hand.
- **Edit on the device:** long press an empty spot of a page (or Edit in the quick panel) to move (swap works as in the portal), resize or remove its tiles, or add one with + (a list of Home Assistant entities by group, from the list cached with "Update from HA" in the portal); Done saves the page.
- **System screens** for start-up, WiFi setup (with a QR code to join the setup network), connecting, and a firmware update screen with progress.

## Web portal

Open the device IP (or `http://<hostname>.local`) in a browser:

- **Pages & tiles:** pages (Duplicate copies one as a plain page), tiles, entity and icon pickers (None leaves a tile without an icon; for no name see Tile name above), columns, and a grid editor: drag tiles to move them (on a touch screen hold a tile until it lifts; dropped onto another tile, that tile jumps to the dragged one's old place if it fits there), resize from the corner (half-cell steps), separately for landscape and portrait. The editor shows the layout of the deck's rotation; to edit the other one, turn the deck in **Appearance > Rotation**. Click a tile for its settings: they open beside the grid, on a phone from the bottom of the screen. With no tile selected the same place lists the page's tiles and holds the page's settings. The tiles show their current values; a new tile gets its value once it is saved. **Undo** and **Redo** (Ctrl+Z, Ctrl+Y) go back over the last 60 changes, also after a save; Save sends the result to the deck. **Preview as if** shows the page with the PC off, without sound and so on. The icon font is below the editor.
- **PC:** the live data of the companion, the scales and the warning of PC metric tiles.
- **Home Assistant:** address and token, MQTT discovery.
- **Appearance:** rotation, theme (Midnight, Daylight, or Glass: tinted glass tiles over a wallpaper, the default on a new install), the Glass look (opacity, blur, dimming, and **Edge**: Flat, or Liquid for thick glass that bends the picture along the edge of a tile, as far as **Edge bend** says), animations (Page change also offers **Tiles fly in**, the screensaver's wake animation: the page you leave fades and the new page's tiles come in one by one; a swipe starts it once recognised, so the page does not follow the finger). On the Waveshare 7B also **Frame rate**:
  - **Weather icons**, **Charts and printer effects** and **Clock animations at 60 fps:** animate on every screen refresh instead of every second one. Smoother, uses more CPU time.
- **Wallpapers:** pictures for the Glass theme and the photo frame: your own uploads, daily pictures the deck downloads from Windows Spotlight once a day, both mixed, or the built-in ones, and how often they change behind the tiles and in the photo frame. See [Wallpapers and microSD](#wallpapers-and-microsd).
- **Printers:** Bambu Lab printers, their errors and alerts, the energy of a print. Shown once printers are turned on under General. See [Bambu Lab printers](#bambu-lab-printers).
- **Brightness & sleep:** day brightness and the night schedule, screen sleep and presence.
- **Hardware:** the speaker, the status LED and its Home Assistant entity, the vibration motor, proximity wake (VL53L0X), temperature and humidity sensor, rotary encoders (Waveshare 7B, see [Rotary encoders](#rotary-encoders-waveshare-7b)).
- **AI Agent:** the voice assistant, on a board with microphones (the Waveshare 7B). See [AI agent](#ai-agent-waveshare-7b).
- **Time:** 12/24 h clock, timezone, and where the time comes from: network time (pool.ntp.org, the default) or Home Assistant, for a deck on a network that reaches only Home Assistant. With Home Assistant the deck reads its clock over the WebSocket on every connection and then hourly; the timezone is still the deck's own. A new deck runs in UTC until the first browser opens the portal, which sets its own timezone (a place with irregular clock changes gets its present offset only).
- **Network:** WiFi, hostname / mDNS, static IP. A new deck is `touchdeck.local`, or `touchdeck-<mac>.local` when another deck on the network already has that name.
- **General:** the touch screen and optional features. **Features** lists Home Assistant, PC (TouchDeck Companion), Bambu Lab printers and, on the 7B, the AI Agent: turning one off hides its portal page and its entries under "+ Add tile" (printers also close their connections; for the others what is set up keeps working on the deck). **Quick panel:** opens with a pull from the top edge (the default), asks for the PIN first (without a PIN set it opens), or off (the top edge then swipes pages like the rest of the screen). How soon the PIN is asked again is set on the Security page. **Show the top bar** and **Show the page dots** (off suits a deck that moves between pages with Go to page tiles; swiping still works). **Swipe between pages** (on by default): off, only Go to page tiles and Back to the home page change the page, so give every page a tile that leads back. The quick panel still opens from the top edge. **Show entity ids on cards**: the grey entity id line under a detail card's name (on by default). **Back to the home page** after 30 seconds to 1 hour without a touch (never by default); it waits while a card, the quick panel or the editor is open, and an "auto" page stays while it is shown. Bambu Lab printers, off by default. **Language** of everything the deck draws itself (English, Deutsch, Polski): dates, weather, tile states such as On / Off, the quick panel, cards, the page editor on the device, knob popups, printer tiles and print stages, messages and the setup and update screens. The portal stays in English, and names from Home Assistant, the printer or the PC show as they arrive. To add a language see [src/lang/README.md](src/lang/README.md).
- **Maintenance:** microSD card, configuration backup (pages and settings; WiFi and the Home Assistant token are never included), firmware update, screenshot, factory reset.

## Setup guide

The first browser that opens a new deck gets a short guide: which features to use (Home Assistant, PC, Bambu Lab printers), the deck's name on the network, the language on its screen, the city and units for the weather, the speaker (with a test sound) and the microSD card, the animations (**Test** plays them on the screen) and the wallpapers, the icon sets, then a step for each chosen feature with its live connection state. At the end it can make a page from up to 12 Home Assistant entities and a page for each printer that is online. Every step can be passed with Next, and **Skip setup** closes it for good and says where to find it again.

It opens by itself only on a new install or after a factory reset, not after an update or a restored backup. **General > Run the setup guide again** opens it any time; it starts from the present settings and only adds pages. A new name works at once, without a restart: a page opened under the old `.local` name goes on under the IP address.

## Setup problems

- **The installer finds no serial port, or the connection drops:** use a data cable, not a charge-only one, and on the Waveshare 7B the port marked USB TO UART. Close the TouchDeck Companion and any serial monitor. Still looping: hold BOOT while plugging in USB, then release it.
- **No WiFi question after the install:** join the deck's own network **`TouchDeck-XXXX`** (password `touchdeck1234`) from a phone or laptop, or scan the QR code on its screen. The setup page is at `http://192.168.4.1`.
- **The deck does not see or join your WiFi:** both boards use 2.4 GHz only, a 5 GHz network does not show up.
- **`touchdeck.local` does not open:** use the IP address. The deck shows it when it connects, and your router lists it. The browser must be on the same network as the deck.
- **The guide does not open:** it opens by itself only on a new install. Start it under **General > Run the setup guide again**.
- **Home Assistant does not connect:** enter the address with the port, such as `http://192.168.0.7:8123`, and copy the whole token. Home Assistant shows a token only once, so make a new one when in doubt.
- **The PC does not show up:** the companion has to run on the PC, with the deck's address on its Connection page, on the same network. For temperatures on Windows it also needs LibreHardwareMonitor with its web server on. Allow the companion in the firewall.
- **A printer stays offline:** check that it is on and that the IP address, serial number and access code are right.

## PIN

The **Security** page sets a PIN of 4 to 8 digits; there is none by default. With a PIN the portal asks for it, in setup mode too, and everything that changes the device or shows its settings, pictures or screen needs a sign-in. State that controls nothing, such as `/api/status`, stays readable without it. A browser can stay signed in until it closes, for 7 or for 30 days; changing the PIN signs all the others out. Five wrong tries lock the sign-in for a minute, each further one for twice as long, up to 32 minutes.

Scripts send the PIN as the password of HTTP Basic, with any user name: `curl -u x:1234 http://<device-ip>/api/config`. The companion has a field for it on its Connection page: the screen preview and the wallpapers need it, sensor readings and PC control do not.

**Editing on the device** decides what the touch screen may change while a PIN is set: ask for the PIN (the default), allowed, or off. It covers the page editor, the top bar switch and the clock style; brightness, volume, night, screen off and the timer stay free, unless the quick panel asks for the PIN too (General page). Unlocked with the PIN, the screen locks again when it sleeps, when the photo frame starts or after 2 minutes without a touch, and an open editor closes without saving. **Ask for the PIN again: Every time** locks it as soon as the editor, quick panel or card the PIN opened is closed. With editing off, a hold on the page does nothing; the Edit button in the quick panel says the screen is locked. Unless editing is allowed, pairing a PC needs the PIN in the companion as well.

**A tile with the PIN** ("Confirm on the device: With the PIN" in its settings, `"confirm": "pin"`) does nothing without it: tap, hold, slider and buttons first ask. Once entered, that tile stays open for 30 s after its last use, as long as the screen is on. With **Ask for the PIN again: Every time** it asks again for each use: its card stays open until it is closed, a button or slider only until a few seconds after the touch. A rotary encoder that follows the tapped tile works on it only while it is open; an encoder bound to its entity on the Hardware page still works, and so does another tile with the same entity. While no PIN is set the tile asks before every action.

The PIN is not part of a backup, and a factory reset removes it. **Forgotten:** close the companion, open the device's USB serial port in a terminal at 115200 baud and send the line `@TD {"pin":"clear"}`. The device answers `@TD {"pin":"cleared"}` and keeps all other settings.

It keeps guests and children from changing things. It does not stop someone who records the traffic of your network (the portal is plain HTTP) or holds the device and a USB cable.

## Home Assistant

On the **Home Assistant** page, enter the Home Assistant address (for example `http://192.168.0.7:8123`) and a long-lived access token (HA profile, Security tab). The token is stored only on the device. Install the icon font, click "Update from HA" to cache the entity list, then add tiles from the entity picker.

## Animated icons

[Tweenicons](https://github.com/Keralots/Tweenicons) play a change of state: a lock opens, a blind rolls up, a fan starts to turn. They are not bundled with the firmware. In **Pages & tiles > Icons > Animated icons**, "Install latest from GitHub" downloads the newest pack in your browser and sends it to the deck; "Upload .pack file" takes the same file by hand. No microSD card is needed. Then open a tile's icon picker (the round icon button) and choose **Animated**.

The icon follows the tile's entity. On a sensor it plays when the value changes (at most twice a minute; **Temperature** sinks and turns blue when the reading drops), on a scene, button or tag each time that is used, and on a tile without an entity when you tap it.

**Motion** says how much they move: **Continuous** plays the change, and icons such as a fan keep moving while the thing works; **Once** plays the change and then stands still; **Off** changes without movement. The setting on the Icons card is for the whole deck (`"motion": "once"` next to `"pages"`), and a tile can have its own (Appearance in the tile's settings, `"motion"` in the tile). Without one, the Waveshare 7B uses Continuous and the S3 boards Once, because every moving icon costs some speed. **Icon state: Always on** (`"iconState": "on"`) keeps a tile's icon in its active state, for a tile whose value says nothing about it, such as the time a dishwasher ends. **By another entity** (`"iconState": { "entity": "sensor.dishwasher_state", "state": "Run" }`, `"!Run"` for any other state) keeps it active only while that entity is in the state. While the entity is unavailable the icon rests.

The deck keeps the pack compressed and unpacks only the icons in use. When the old and the new pack do not both fit, the old one is removed before the new one is stored; if that upload fails, install again.

## Brand icons

Optional [Custom Brand Icons by elax46](https://github.com/elax46/custom-brand-icons), available under the [MIT license](https://github.com/elax46/custom-brand-icons/blob/main/LICENSE), complement the MDI icon font. They require a mounted microSD card: enable **Maintenance > microSD card > Use the microSD card** first (the deck restarts). In **Pages & tiles > Icons > Brand icons**, install the latest GitHub release or upload the `.js` files: a single `custom-brand-icons.js` (also a subset from the upstream Icon Finder), or the release's `dist` loader together with its `cbi-*.js` chunks. The browser converts and installs the set on the card under `/touchdeck/icons/`; no brand icons are bundled with the firmware. Use `phu:<name>` in tiles or Home Assistant entity icons, or select one in the portal's icon picker.

## Conditional tiles

In **Pages & tiles**, a tile's settings have "Show" (Visibility): Always, Only while the PC is on, Only while the PC is off, Only while an entity is (or is not) in a state, or Only while a printer is on or printing. A tile whose condition does not hold takes no cell, so a tile with the opposite condition can share it: volume buttons while the PC runs, a "PC power" switch in the same place while it is off. The page is laid out again when a condition changes (once nothing is being touched). When a page has conditional tiles, "Preview" above the grid switches each condition so you can place the tiles for both cases.

```json
{ "id": "vol", "type": "action", "when": "pc-on",
  "tap": { "action": "pc", "cmd": "volume_up" },
  "pos": { "landscape": { "x": 3, "y": 0 } } },
{ "id": "pcpow", "type": "toggle", "entity": "switch.pc_power",
  "when": { "entity": "switch.pc_power", "state": "!on" },
  "pos": { "landscape": { "x": 3, "y": 0 } } }
```

- `"pc-on"` / `"pc-off"` follow the tile's own PC (the PC of its command or metric, otherwise the first known PC). The PC counts as off about a minute after its companion stops sending, so a companion restart does not rearrange the page; it counts as on again with the first packet.
- `"sound-on"` / `"sound-off"` follow the audio a companion streams for the visualizer (its Audio visualizer switch must be on). Sound counts after 2 s without a break, so a notification sound does not count; silence counts after 30 s, so a pause between tracks does not rearrange the page.
- `"music-on"` / `"music-off"` add the Home Assistant players of the deck's Now playing tiles to that: music plays while the PC plays sound or one of those players is `playing` something that is not one of its inputs (an input such as Optical is fed by the PC or a TV, so PC sound covers it). Silence counts 30 s after the last play.
- `{ "entity": ..., "state": ... }` compares the state Home Assistant reports (`on`, `off`, `home`, `playing`...); a leading `!` means "is not". The tile stays hidden until Home Assistant has reported the entity; while Home Assistant is unreachable the last known state stands.
- `{ "printer": "h2c", "state": "on" }` shows the tile while the printer is powered and reports. `{ "printer": "h2c", "state": "printing", "idle": 30 }` shows it while a job runs (preparing, printing or paused) and for `idle` minutes after it ends (0 = only during the job). After a restart a printer counts as idle until its next job. `"printer": "*"` (Any printer) holds while it holds for any of them, for example a page with tiles of both printers or an exhaust fan tile shown while either prints.

A whole page can follow a condition the same way ("Page shown" in the page settings; its PC is the first known one). With "Switch to it when it appears" (`"auto": true`) the deck slides to the page when the condition starts to hold, for example a PC stats page when the PC comes on, and back to the page shown before when it stops:

```json
{ "id": "pcstats", "name": "PC", "when": "pc-on", "auto": true, "tiles": [ ... ] }
```

A page that goes away while it is shown always hands over to another page first; a slide waits until nothing is being touched and no card is open.

"Only when a Go to page tile opens it" (`"when": "button"`) keeps a page out of the swipes and the page dots: a sub-page behind a button. A Go to page tile slides to it and it sits next to the page that opened it: below it when the page is ticked "Below the previous page", else in the column to its right. A swipe back returns to that page, also through several such pages opened one from another. It goes again once you leave it (a swipe back, another Go to page tile, or Back to the home page).

For example a lights tile on the main page that opens a page with every lamp, stacked below it:

```json
"pages": [
  { "id": "main", "name": "Home", "home": true, "group": "main", "tiles": [
    { "id": "lamps", "type": "action", "label": "Lamps", "icon": "mdi:lightbulb-group",
      "tap": { "action": "page", "page": "lamps" } } ] },
  { "id": "lamps", "name": "Lamps", "when": "button", "group": "main", "tiles": [ ... ] }
]
```

The same `"group"` as the page before it is "Below the previous page"; without it the lamps page opens in the column to the right.

**Home page** in the page settings (`"home": true`, one page only) is the page the deck starts on after power-on or a restart, and the one it falls back to when a shown page goes away with no page to go back to. The order of the pages does not change. While the home page is hidden (its condition does not hold, its printer is off) the first page takes its place.

## Screen sleep

On the **Brightness & sleep** page, the Sleep card sets the time without touch and without presence after which the screen fades out or dims (the night level still applies when it is lower), and what counts as presence:

- Up to four Home Assistant entities (motion, occupancy, a person); one counts as present while its state is `on` or `home`. Optionally any PC sending metrics, and any printer preparing, printing or paused. Presence starting wakes the screen, also after Off in the quick panel.
- A touch always wakes it; that first touch does nothing else. With a night brightness of 0 a touch lights the screen at 10% until a minute after the last touch.
- **A page** (When asleep): instead of the photo frame, a chosen page of the deck shows live while the deck sleeps, for example a clock or a page of sensors. Its tiles come in with the photo frame's animation; swipes and taps on it only wake the deck. A page set to "Only when a Go to page tile opens it" also works and shows only as the screensaver (and from its Go to page tiles); a page hidden by another condition at the time turns the screen off instead. **Dim the page** shows it at the Dim level (and its night level) instead of the normal brightness.
- **After waking show** (Photo frame and A page): the page in use, or a chosen page; its tiles come in over the picture. A chosen page that is hidden at the time leaves the deck on the page in use.
- **Another level at night** (under Dim, also for a dimmed page): while the night schedule is on, the sleeping screen dims to this level instead; 0% turns it off. Manual night from the quick panel counts as night.
- **Night wake brightness** (off by default): during the night schedule, presence lights the screen at its own level, held for the sleep time after presence ends. Manual night from the quick panel is not affected. While it is lit this way, the quick panel's Screen slider sets the night wake level.

## Wallpapers and microSD

The **Wallpapers** page (used by the Glass theme and the photo frame) picks the pictures: My pictures (uploaded in the portal, cropped in the browser), Daily (Windows Spotlight, downloaded by the deck at a set hour), Both or Built-in: six scenes the deck draws itself, at any size and without using storage. While the chosen gallery is empty the built-in pictures are shown, in the photo frame too. They follow the time of day (on by default): sky, sun and moon for the place of the weather tile, redrawn every 5 to 10 minutes. Internal storage fits a few dozen pictures, and Daily replaces its set every day. The photo frame shows the same pictures as the wallpaper unless its own **Pictures** (Photo frame card on the same page) picks My pictures, Daily, Both or Built-in; Daily keeps downloading while only the frame uses it. The same card sets the frame's clock and date: **Clock position** (a corner, bottom left by default), **Clock size** (Large reads from across the room) and **Show weather under the date**, the weather now for the place set in a Weather tile.

Daily runs at the set hour while the deck is on; a day missed while it was off waits for the next one, and **Download now** on the Wallpapers page fetches at once. During the download Home Assistant and MQTT are paused, because the pictures need the memory their connections hold: tiles keep their last state for a few minutes. A note at the top of the screen shows the progress; a tap on it skips the rest for today.

With a microSD card in the slot, turn on **Maintenance > microSD card > Use the microSD card** (the deck restarts). It is off by default. Both galleries then live on the card under `/touchdeck/wall/` (`l`, `p` = own landscape / portrait, `dl`, `dp` = daily), Daily downloads up to 32 new pictures a day and keeps an archive (50 to 500 per orientation) from which the oldest are removed. Pinned pictures and the one on screen are never removed. The card must be FAT formatted; pictures already on internal storage stay there. **Maintenance > microSD card** shows how the card is connected: "SD 1-bit" is the normal mode, "SPI" is a slower fallback that a card left in from an older firmware uses until the deck is powered off and on. When a card is not mounted, the same card shows why. If the card is found but its file system is not accepted, **Format card** erases it and creates one FAT partition the deck can read (copy anything you need off the card first).

The companion's **Wallpapers** page does this on the PC, much faster than on the deck: it downloads Spotlight pictures into the daily archive (microSD only), or crops a folder of your photos and sends them to My pictures, skipping pictures the deck already has. The folder itself is only read.

For scripts, `tools/wall_tool.py` (Python 3 + Pillow) does the same from the command line:

```
python tools/wall_tool.py prepare <photos> <out>              # your photos -> out/l, out/p
python tools/wall_tool.py spotlight 100 <out>                 # 100 Spotlight pictures -> out/dl
python tools/wall_tool.py upload <out> <deck-ip>              # out/l, out/p into My pictures
python tools/wall_tool.py upload <out> <deck-ip> --daily      # out/dl, out/dp into the daily archive
```

Or copy the folders straight onto the card under `/touchdeck/wall/` and restart the deck.

## MQTT (Home Assistant discovery)

On the **Home Assistant** page, enable **Connect to an MQTT broker**, enter its host and port (plain TCP, default 1883), and optional username/password. Broker accepts `host`, `host:port` or `mqtt://host:port`. Leave the discovery prefix as `homeassistant` unless your MQTT integration uses another one. Save the form; its status line shows the connection. The deck appears under **Settings > Devices > MQTT** with the configured hostname. Home Assistant needs its MQTT integration and a broker such as the Mosquitto add-on.

- **Screen (light):** wake or turn off the display, and set the current day/night brightness.
- **Page (select):** choose a currently visible page; duplicate names get numbered suffixes.
- **Night (switch):** turn manual night mode on or off.
- **Touch (occupancy):** on for 60 seconds after the last touch.
- **Message ([MQTT notify](https://www.home-assistant.io/integrations/notify.mqtt/)):** wake and show a wrapped toast for 6 seconds, up to 200 bytes; punctuation is cleaned for the fonts. A message that is a JSON object is a [notification](#notifications) instead.
- **LED (light):** control the day level; available only when the LED is enabled with a valid pin. Night and follow-display rules still apply.
- **RSSI (sensor):** WiFi signal strength in dBm, every 60 seconds.
- **IP (sensor):** the current IP address, updated on change.
- **Restart (button):** restart the deck after about half a second.
- **Volume (number):** the speaker volume, 0 to 100, the same value as on the Hardware page; only while the speaker is on.
- **Temperature (sensor):** air temperature in °C with one decimal, every 30 s; only when the optional temperature/humidity sensor is enabled. See [Temperature and humidity](#temperature-and-humidity).
- **Humidity (sensor):** relative humidity in % as an integer, every 30 s; only when the optional temperature/humidity sensor is enabled. See [Temperature and humidity](#temperature-and-humidity).

`<id>` is the last three bytes of the STA MAC, as six lowercase hex digits. Discovery lives at `<prefix>/<component>/touchdeck_<id>/<object>/config`; device states and commands use `touchdeck/<id>/<object>/state` and `touchdeck/<id>/<object>/set`. Availability is retained at `touchdeck/<id>/status` (`online` / `offline`). States and discovery are retained and replayed after reconnect or Home Assistant's `online` birth message. Commands should not be retained.

Example automation (replace the entity IDs with yours):

```yaml
alias: Wake the deck on motion
triggers:
  - trigger: state
    entity_id: binary_sensor.office_motion
    to: "on"
actions:
  - action: light.turn_on
    target:
      entity_id: light.touchdeck_screen
  - action: notify.send_message
    target:
      entity_id: notify.touchdeck_message
    data:
      message: "Welcome back"
```

A blank password keeps the saved one; **Clear password** removes it. Backups contain MQTT settings but never the password. Import preserves that password only when the broker host and username are unchanged; older backups leave MQTT off.

## Notifications

A notification is a short message for the people in the room: bins tomorrow, the washer is done, the door is open. Send it from Home Assistant or a script; the deck shows it as a **banner** at the top while the page stays live, or on the **full screen** with a big icon and the clock at the top. A tap closes it. Several in a row wait their turn ("1 of 3"), up to five; the same `id` (or, without an id, the same title) sent again [updates](#live-values) the one on screen or in the queue instead of adding another. A notification only shows: the PIN does not hold it back and it never runs anything.

`POST /api/deck/notify` with a JSON body (with a PIN set, add it as HTTP Basic, see [PIN](#pin)):

```json
{ "title": "Tomorrow", "message": "Paper", "icon": "trash-can", "color": "#E5484D", "look": "full" }
```

| Field | Meaning |
|---|---|
| `id` | Optional name for updating or dismissing it later, up to 64 bytes. Without an id, the title plays that part. |
| `title` | First line (in capitals on the full screen). Optional when there is a message. |
| `message` | The text. Up to 200 bytes; punctuation is cleaned for the fonts. |
| `icon` | A [Material Design icon](https://pictogrammers.com/library/mdi/) name, like on tiles. Default `bell`. |
| `color` | `#RRGGBB` of the icon and the time line. |
| `look` | `banner` or `full`. Default: **Notifications** on the General page (banner on a new install). A `look` in the message wins over that setting, so leave it out to follow the General page. |
| `timeout` | Seconds on screen, `0` = until tapped. Default: 15 for a banner, until tapped on the full screen. `-1` counts as left out, so a template can always send the field. |
| `wake` | Lights a sleeping or dimmed screen and ends the photo frame, as presence does. `false` leaves the screen as it is (under the photo frame the notification waits for it to end). Default `true`, but `false` for an update. |
| `dismiss` | `true` closes the notification with this `id` (or title) or takes it out of the queue. Nothing else is needed. |
| `update` | `true` only changes a notification with this `id` (or title) that is still on screen or waiting. If it is already closed, the message is ignored. Default `false`. |
| `camera` | A `camera.*` entity, or the `id` of its tile: its live picture opens full screen in place of the banner, see [Doorbell popup](#doorbell-popup). |
| `sound` | Plays a sound when the notification arrives: `finished`, `error`, `cooled`, `timer`, `doorbell` or `click` (the built-in sounds), or the name of a WAV under [Your sounds](#speaker), like `doorbell.wav`. A file that is not there plays the `cooled` sound. |
| `say` | Speaks this text when the notification arrives, up to 400 bytes, after the `sound`. Needs the [Home Assistant connection](#home-assistant) and a voice assistant with text-to-speech there, see [Spoken notifications](#spoken-notifications). |
| `volume` | 0 to 100 for this sound and speech. Default: the speaker volume; `-1` counts as left out. |

From Home Assistant, a `rest_command`:

```yaml
rest_command:
  touchdeck_notify:
    url: http://touchdeck.local/api/deck/notify
    method: POST
    content_type: application/json
    payload: >-
      {{ {"id": id | default(''), "title": title | default(''), "message": message | default(''),
          "icon": icon | default(''), "look": look | default(''), "timeout": timeout | default(-1),
          "dismiss": dismiss | default(false), "update": update | default(false),
          "sound": sound | default(''), "say": say | default(''), "volume": volume | default(-1),
          "camera": camera | default('')} | to_json }}
```

and in an automation, here a reminder the evening before the bin collection, full screen until tapped (replace the entity IDs with yours):

```yaml
alias: Bins reminder on the deck
triggers:
  - trigger: time
    at: "19:00:00"
conditions:
  - condition: template
    value_template: "{{ states('sensor.waste_tomorrow') not in ['', 'none', 'unknown', 'unavailable'] }}"
actions:
  - action: rest_command.touchdeck_notify
    data:
      title: Tomorrow
      message: "{{ states('sensor.waste_tomorrow') }}"
      icon: trash-can
      look: full
```

With [MQTT](#mqtt-home-assistant-discovery) on, the deck's **Message** entity takes the same JSON as its message, so no `rest_command` is needed; plain text stays the old toast. Fixed text, for example:

```yaml
actions:
  - action: notify.send_message
    target:
      entity_id: notify.touchdeck_message
    data:
      message: '{"title": "Washer", "message": "The laundry is done", "icon": "washing-machine"}'
```

For a message built from a template, the `rest_command` above is the safer path: Home Assistant may turn a rendered JSON text into an object before it is sent.

From a script or another computer:

```sh
curl -X POST http://touchdeck.local/api/deck/notify -H "Content-Type: application/json" \
  -d '{"title": "Backup", "message": "Finished without errors", "icon": "check-circle", "timeout": 30}'
```

### Spoken notifications

With the speaker on (Hardware > Speaker), `sound` and `say` make a notification heard as well as seen. They play when the message arrives, even when the screen is off or the notification still waits its turn; an update of one that is still on screen or waiting stays silent. "Quiet at night" keeps them silent during the night schedule, and the notification still shows. A message with only `sound` or `say`, and no title or message, plays without showing anything.

`say` asks Home Assistant to speak the text with the voice of its preferred voice assistant (Settings > Voice assistants: the one marked preferred, with its text-to-speech engine, language and voice), so set that up there first; Piper works locally. The deck fetches the speech as WAV over the same connection as its tiles, so it needs the Home Assistant address and token from the Home Assistant page. Up to three lines wait their turn. If nothing is heard, GET `/api/audio` shows the last problem in `say_error`.

```yaml
actions:
  - action: rest_command.touchdeck_notify
    data:
      title: Window
      message: The bedroom window is still open
      icon: window-open-variant
      sound: error
      say: The bedroom window is still open.
```

### Live values

A notification can follow a value: send it again with the same `id` whenever the value changes. While the look stays the same, the deck changes the text in place, with no new slide-in. Fields left out or empty keep their value. The time on screen keeps running unless the update names a `timeout`, and an update does not wake the screen unless it sends `"wake": true`. Once the notification is closed (tapped, timed out or dismissed), the next update shows it again as a new one. To keep it closed, send the updates with `"update": true`: for example, one automation shows it with `timeout: 3600` (a calendar event), another sends the new value with the same `id` and `update: true` whenever the sensor changes. After a tap or the hour, the updates are ignored.

For example, the washer's remaining time while it runs, gone when it ends (replace the entity IDs with yours):

```yaml
alias: Washer time on the deck
triggers:
  - trigger: state
    entity_id:
      - sensor.washer_remaining
      - sensor.washer_state
actions:
  - if:
      - condition: state
        entity_id: sensor.washer_state
        state: "running"
    then:
      - action: rest_command.touchdeck_notify
        data:
          id: washer
          title: Washer
          message: "{{ states('sensor.washer_remaining') }} min left"
          icon: washing-machine
          look: banner
          timeout: 0
    else:
      - action: rest_command.touchdeck_notify
        data:
          id: washer
          dismiss: true
```

## Buttons

"+ Add tile > Button" in **Pages & tiles** adds a button tile; its settings say what a tap does: toggle or open the card of a Home Assistant entity, go to a page, send an HTTP request, send a PC command, or **Start screensaver**. Start screensaver puts the screen to sleep at once as the Sleep card says (screen off, dim, the photo frame or a page), also when the sleep timer is off; the next touch wakes it.

### HTTP requests

A button can send an HTTP request instead of calling Home Assistant, for devices and services on the LAN that take commands over plain http (Tasmota, Node-RED, your own ESP projects): set "On tap" to "HTTP request". Fill in the method, URL and optionally a body and headers; "Test" sends the request from the device and shows the answer. On the device a tap shows a short toast: "OK" for a 2xx answer, otherwise the status code or why it failed.

Example, toggling a Tasmota relay ([Tasmota docs](https://tasmota.github.io/docs/Commands/), spaces as `%20`):

```json
{ "id": "plug", "type": "action", "label": "Plug", "icon": "mdi:power",
  "confirm": "always",
  "tap": { "action": "http", "url": "http://192.168.0.50/cm?cmnd=Power%20Toggle" } }
```

The full action: `"method"` (GET, POST, PUT, PATCH, DELETE; GET by default, POST when there is a body), `"url"` (http only, no https), `"body"` (text, or a JSON object), `"contentType"` (automatic: a body starting with `{` or `[` is sent as application/json, other text as text/plain) and `"headers"` (`{ "Name": "value" }`). The request lives in the deck configuration, which anyone on your network can read through the portal, so keep important passwords out of it.

## HTTP sensors

Use "+ Add tile > HTTP sensor" to poll a LAN JSON endpoint and show one value. Test fetches the reply from the device; click a JSON leaf to select its path. For example, a UPS endpoint returning `{"ups":{"load":18,"runtime_min":95}}`:

```json
{ "type": "sensor", "label": "UPS load", "icon": "mdi:battery-charging",
  "http": { "url": "http://192.168.0.10:8080/status",
            "path": "ups.load", "poll": 60 },
  "unit": "%", "style": "chart", "warn": 70, "crit": 90,
  "detail": "runtime {ups.runtime_min|min}" }
```

`http.url` uses plain http and GET only. `http.path` selects dot-separated keys; numeric segments index arrays (`items.0.value`). An empty path reads a bare number or string. `http.poll` is seconds, 5..3600, default 30. Optional `http.headers` is a `{"Name":"value"}` object, with the same visibility as the headers of an HTTP request button. Tasmota's `http://<ip>/cm?cmnd=<command>` URL form is another possible source; choose a path from that command's actual reply.

Optional `unit` is appended only to JSON numbers, formatted with at most one decimal. Strings display as received, booleans as On/Off. `style` is `number` or `chart`; charts keep the last 48 numeric readings since boot. `warn` and `crit` use the same numeric thresholds as HA sensors, including lower-is-worse. Tiles sharing a URL and headers share one request at their shortest poll interval. A missing path shows `--`; failed first polls or replies older than three poll intervals show `--` at half opacity. Polling runs only with WiFi, with a 32 KB response limit. Tiles are read-only by default; explicit `tap` and `hold` actions still work, without a default HA card.

`"format": "duration"` reads `unit` as the input unit (s, min, h, d) and shows the number as `1h 49m` instead.

`detail` adds a small line under the name, built from the same reply: `{path}` inserts a value, `{path|min}` shows a number of minutes as a duration (also `s`, `h`, `d`), anything else is literal text, for example `"{StatusSNS.ENERGY.Voltage} V  {StatusSNS.ENERGY.Current} A"`. In the portal, Test shows "+ Detail" next to each value. The line gives way on tiles too small for it.

`rows` shows up to four values from the same reply under the name, one line each with a label, a bar and the value, instead of one big reading. The bar spans 0..`scaleMax` (default 100) and is left out when the tile is too narrow for it. `unit`, `format`, `warn` and `crit` apply to every row; `http.path` and `style` are ignored. For example, disk usage from a NAS endpoint returning `{"disks":{"system":{"used":42,"free_gb":58},"data":{"used":81,"free_gb":740}}}`:

```json
{ "type": "sensor", "label": "NAS", "icon": "mdi:nas",
  "http": { "url": "http://192.168.0.10:8080/status", "poll": 60 },
  "unit": "%", "warn": 80, "crit": 95,
  "rows": [ { "label": "Sys:", "path": "disks.system.used" },
            { "label": "Data:", "path": "disks.data.used" } ] }
```

A row's optional `value` is a template like `detail`: the bar still follows `path`, the text shows the template, and the row falls back to the plain reading when the bar would not fit beside it. `{path}` fields also work in the tile's `label`. For example, a 1x1 tile named "NAS 81%" with the free space next to each disk's bar:

```json
{ "type": "sensor", "label": "NAS {disks.data.used}%", "icon": "none",
  "http": { "url": "http://192.168.0.10:8080/status", "poll": 60 },
  "unit": "%", "warn": 80, "crit": 95,
  "rows": [ { "label": "Sys:", "path": "disks.system.used",
              "value": "{disks.system.free_gb} GB" },
            { "label": "Data:", "path": "disks.data.used",
              "value": "{disks.data.free_gb} GB" } ] }
```

The portal keeps `rows` when a tile is edited but has no editor for them yet; add them in the JSON.

## Camera streams

A tile with a Home Assistant `camera.*` entity shows the latest still, cut to the shape of the tile, and a tap opens a full-screen live view. The picture comes through Home Assistant's camera proxy with the stored access token, so any camera Home Assistant can show as JPEG or MJPEG works. How smooth it is depends on the camera: a decode of a 1280x720 picture takes the deck 0.3 to 0.6 s.

Add an **action** tile with a `camera.*` entity; its tap defaults to "Open its card". Under **Camera**:

- **Frames per second:** 1 to 15, default 5. Frames over that are dropped before decoding.
- **Tile picture every (s):** 0 to 600, default 10; 0 shows no picture on the tile. The stills pause while a live view is open or the screen sleeps.

The live view closes with its X, when the deck sleeps, and after 30 seconds without a touch. When Home Assistant has no working stream for the camera, the deck fetches its stills instead, about one per second, and tries the stream again now and then. "Not live" in the corner means that no new picture came for 10 seconds, for example from a battery camera that sleeps.

**Confirm before acting: With the PIN** on a camera tile guards the live view, also from notifications. The still on the tile stays visible; set its interval to 0 to hide it.

In the tile's JSON these live under `"camera"`; defaults are left out: `{"entity": "camera.front_door", "type": "action", "camera": {"fps": 8, "snapSecs": 30}}`.

### Doorbell popup

A [notification](#notifications) with a `camera` field opens that camera live on the whole screen, with the title and message in the corner. No camera tile is needed on the deck. A Home Assistant automation over MQTT:

```yaml
alias: Doorbell shows on the deck
triggers:
  - trigger: state
    entity_id: binary_sensor.doorbell
    to: "on"
actions:
  - action: mqtt.publish
    data:
      topic: touchdeck/a1b2c3/message/set
      payload: '{"message": "Who is at the door?", "camera": "camera.front_door", "sound": "doorbell"}'
```

It stays for 30 seconds, or for the `timeout` of the message (`0` = until closed), and a touch gives it that time again. A second ring while it is open keeps it open and stays silent. When a tile of that camera asks for the PIN, or with `"wake": false` on a dark screen, the notification shows as text; a tap on it opens the camera, after the PIN where there is one.

### Getting the camera into Home Assistant

Try the camera entity you already have first. If it shows no picture, or a large one makes it slow, Home Assistant's **ffmpeg camera platform** can make a small MJPEG stream of any RTSP source. Add it in `configuration.yaml` and restart Home Assistant:

```yaml
camera:
  - platform: ffmpeg
    name: Front Door
    input: rtsp://192.168.1.10:554/stream1
    extra_arguments: "-vf scale=640:-2 -q:v 6"
```

- `extra_arguments` is one string, not a list.
- The first picture takes a few seconds: Home Assistant starts an ffmpeg for each new connection.
- `input` can be any RTSP source. Cameras without RTSP need a bridge that speaks RTSP first, such as [go2rtc](https://github.com/AlexxIT/go2rtc) or [Neolink](https://github.com/QuantumEntangledAndy/neolink) for Reolink cameras that only expose their proprietary protocol.

## Bambu Lab printers

Up to two Bambu Lab printers report to the deck over the LAN (MQTT over TLS, port 8883). LAN mode is not needed: the IP address, serial number and LAN access code are enough. Printers are off by default: turn them on in the **Features** card under **General**. Turned off again, the deck drops the printer connections and hides printer pages and tiles, but keeps their setup. On the **Printers** page: add the printer with its IP address, serial number and LAN access code, then save with the save bar at the bottom of the page, which also stores the printer settings below the list (serial and code stay on the device and are never shown again). Until a printer has a page or a tile, its block shows the next setup step: the details, then the connection, then "Create printer page" once it is online. "Create printer page" adds a page with progress and time left on top, the nozzle, bed and chamber temperatures, the filament in use, the layer and the chamber light. An AMS page is stacked below it, with one tile per unit: 2x1 for a four-slot AMS, 1x1 for an AMS HT, 2x2 for the H3C's nine-slot AMS 3H. Both pages get landscape and portrait layouts and show only while the printer is on, that is while it reports to the deck; "Page shown" in the page settings changes that. A printer that nothing answers for at its address shows as off; the deck keeps trying and picks it up once it is switched on. A wrong access code still shows as an error.

A printer that is already in Home Assistant through the [Bambu Lab integration](https://github.com/greghesp/ha-bambulab) can be read from there instead: set its source to "Home Assistant" and pick it from the list. No IP, serial or access code is needed, and the deck opens no connection to the printer (less RAM in use). The deck finds the printer's entities by their registry ids, so renamed entities and non-English installations work. Use the integration v2.3.0 or newer: older versions do not report which filaments a job uses in slicer order (the deck falls back to the slots from the print weight) or which nozzle of a dual nozzle printer is active (the deck infers it from the temperatures).

A printer can have a plug: a Home Assistant switch that powers it. The printer then connects only while the plug is on; with the plug off the deck holds no connection or buffers for it, nor the pages shown only while it is on or printing. Without a plug the printer is always tried.

```json
"printers": [{ "id": "h2c", "name": "H2C", "ip": "192.168.0.54",
               "plug": "switch.printer_plug" },
             { "id": "p1s", "name": "P1S", "source": "ha", "serial": "01P00A000000000" }]
```

A page with `"printerPage": "h2c"` belongs to that printer: "Show the printer page while it prints" and new printer errors slide to it. When it shows is up to its `"when"`. Up to 1.7.0 the key was `"printer"`, which also hid the page while the printer was off; such a layout is still read that way. A printer tile is `{ "type": "printer", "printer": "h2c", "show": "hero" }`; `show` is `hero`, `nozzle` (with `"nozzle": "left"` on dual nozzle printers, or `"auto"` for the nozzle that is printing), `bed`, `chamber`, `filament`, `layer` or `light` (a tap switches the chamber light). In the portal the views read Progress (`hero`), Temperature (nozzle, bed and chamber, picked in a second list), Fan, Filament, Layer, Light, AMS unit (`ams`), AMS climate (`ams_climate`), All slots (`slots`), Summary and Progress ring (`ring`). The tiles sit on the page grid like any other tile. More views are available:

- `ams` with `"unit": 1` shows one AMS unit, its humidity, temperature and spools. The unit is its 1-based position in the printer's reported list (1..6), default 1. Use 2x1 for a four-slot AMS or 1x1 for an AMS HT. The AMS 3H (H3C, nine slots) reads humidity and temperature from the slots it is not drying, and shows its slots in two staggered rows like the printer's screen when the tile is tall enough (2x2 or 3x2), else in one thin row. While a unit dries, its humidity icon turns into an orange heat mark, and on the AMS 3H the slots being dried carry one too.
- `slots` shows every unit's slots in one colour strip, best at 4x1 or 2x1.
- `summary` shows compact status, progress and time left on a normal page, best at 2x1. A tap opens the printer's first page when it is available; the tile shows Off while its printer is not powered.
- `ring` (Progress ring) shows the percentage and the time left inside a ring round the tile's edge, made for small tiles (1x1, or half height). The ring is orange while paused, red on an error or a failed print, and stays full when the print is done; `"ringColor"` changes its normal green. A tap opens the printer's page.
- `fan` with `"fan": "part"` shows one fan's speed in percent, with a fan that turns at that speed (still while printer animations are off). `fan` is `part`, `aux`, `chamber`, `heatbreak`, `exhaust` or `aux_right`. Exhaust and the right aux fan come only from printers over LAN that have them (H2C, X2D, H3C); where the printer has two aux fans, `aux` is the left one. A fan the printer or Home Assistant does not report shows `--`.
- `ams_climate` with `"unit": 1` shows one AMS unit's humidity (`"view": "humidity"`, the default), temperature (`"temp"`) or drying (`"drying"`: time left, drying temperature and progress under rising heat waves, or "Not drying" with the humidity). While the unit dries, the humidity and temperature views show the drying instead; `"drying": false` (untick "Show drying while it dries" in the tile's settings) turns that off and keeps the reading, with a heat icon while it dries. `"unit": 0` (Auto in the portal) picks the unit itself: the one drying, taking turns every minute when several dry, else the most humid one. Best at 1x1.

The rest of the **Printers** page:

- **Printer page:** "Show the printer page while it prints" (off by default). A print start wakes the deck and slides it to that printer's page; so does a print already running when the deck starts. **After the print** picks when it leaves: once the bed has cooled (default: back to the page it showed before, a minute after the bed is down to the bed cooled temperature, or 30 minutes after the print at the latest), or to the home page after a set time of 1 to 240 minutes. A printer still printing is shown first, and a page set to show only while printing goes sooner when its own minutes run out. If you leave the printer page yourself, it stays where you are. **When several print, switch every** makes the pages of printers printing at the same time take turns while one of them is shown, every 5 to 600 seconds (0, the default, stays on the last started); a touch holds the page for one turn, at least 15 seconds.
- **Printer errors:** HMS codes and print errors with Bambu's own text, from both sources (LAN and Home Assistant). The hero tile shows an ERROR badge in the severity colour and the error on its job line; a tap lists every error with its module and code. Common errors are listed but raise the badge only with "Also common errors". "Wake the deck and show the printer on a new error" wakes the screen and slides to the printer's page; errors already standing when the deck connects never alert. A canceled print reads CANCELED, not FAILED, and an open door shows a DOOR OPEN badge next to the printer name.
- **Bed cooled:** after a print the deck wakes with a message once the bed is down to the set temperature, so the print comes off the plate easily.
- **Energy of a print:** give a printer an energy meter in the list above (a Home Assistant sensor counting kWh or Wh, such as a smart plug's total energy). After a print the hero shows what the print used, and its cost with a price per kWh and a currency. A deck restart during the print keeps the reading from the start.

With the speaker on, a finished print, a new error and a cooled bed also play a sound, see [Speaker](#speaker).

## PC stats and control: TouchDeck Companion

The companion runs on the PC, reads the sensors and pushes a JSON packet to UDP port `4210` of the device every second. It lives in [`TouchDeck-CompanionApp/`](TouchDeck-CompanionApp/); the Windows build is attached to each [release](https://github.com/Keralots/TouchDeck/releases) as `TouchDeckCompanion-<version>.exe`.

- **Windows:** reads [LibreHardwareMonitor](https://github.com/LibreHardwareMonitor/LibreHardwareMonitor), which must be running (as administrator for full coverage), with its remote web server enabled (port `8085`) or through WMI.
- **Linux:** reads the sensors directly.

The companion UI opens at `http://127.0.0.1:8750`; point it at the device IP. The PC and the device must share a subnet with UDP `4210` reachable. Add metric tiles in **Pages & tiles** with "+ Add tile > PC metric": values, units, history chart and an amber warning colour above a set share of the scale.

- **Several PCs:** each companion sends its own id and name (Connection page, "This PC's name"); the device keeps up to four PCs and a metric tile picks one.
- **Control:** on the companion's Device page, click "Pair for control", then tap Allow on the device. If the device ever loses the pairing (a full flash erase), the companion notices and the device asks Allow again by itself; Deny stops those prompts until the companion restarts. Tiles made with "+ Add tile > PC control" then send media keys, volume, lock, sleep, restart or shut down to that PC (Sleep, Restart and Shut down ask on the device first). Commands are signed with the key from pairing and arrive on UDP `4211` (allow it in the firewall).
- **Volume slider:** "+ Add tile > PC volume" adds a slider for the PC's master volume: drag sideways to set it, tap to mute. In deck.json: `{ "type": "slider", "control": "pc-volume" }` (optional `"pc"`). The companion receives it as `volume_set:N` (Windows through the audio endpoint, Linux through `pactl`).
- **Now playing:** "+ Add tile > Now playing" adds a 2x2 tile with cover art, title, artist, progress and previous/play/next controls. Smaller tiles show the track and tap to play or pause. Covers travel over TCP port `8751` on the PC (or an available port if busy), so allow the companion through the firewall. Covers always travel over the network: with the companion on USB the device still fetches them over WiFi from the PC's LAN address, so both must be on the same network. Playback controls also work over USB alone.
- **Hotkeys:** the command "Hotkey" sends a key combination such as `ctrl+shift+m` (up to five keys: ctrl, shift, alt, win, a-z, 0-9, f1-f24 and named keys like enter, esc or pageup) to the PC's focused window, handy for app shortcuts bound to F13-F24. In deck.json: `{ "action": "pc", "cmd": "hotkey", "keys": "ctrl+shift+m" }`. Windows does not let it reach a window running as administrator unless the companion runs as administrator too. On Linux it uses `xdotool`, so X11 only.
- **USB cable:** when the device is plugged into the PC, the companion finds it (Espressif USB serial, 303A:1001) and sends metrics and commands over the cable instead of WiFi. While it holds the port, USB flashing and the serial monitor cannot open it: use OTA, or set "USB cable" to Off (it is saved and frees the port as soon as you pick it).

## Speaker

The board has a built-in amplifier for a small speaker on its speaker connector. Turn it on under **Hardware > Speaker** (off by default) and set the volume; a very small speaker may need it at 100. The volume runs in 1 % steps of 0.5 dB each, so 50 % is 25 dB quieter than 100 % and 1 % is about 50 dB quieter. The quick panel's Volume slider sets it too, with a click at the new level. It plays a sound when a print finishes, on a new printer error and when the bed has cooled and at the end of a clock tile's timer (each one can be switched off), and optionally a short click on tile taps. "Quiet at night" keeps it silent during the screen's night schedule, except for the timer.

Each event uses a built-in sound or your own: add a 16-bit PCM WAV (mono or stereo, 8 to 48 kHz, up to 4 MB) under "Your sounds". Sounds are stored on the microSD card when it is in use, otherwise in the internal flash, which has little room. A missing or broken file falls back to the built-in sound. The Test buttons play the picked sound at the set volume before saving.

Home Assistant can play these sounds, or speak a line, with a [notification](#spoken-notifications).

## AI agent (Waveshare 7B)

The Waveshare 7B can talk to a voice assistant through its two microphones and its speaker. The **AI Agent** page shows up in the portal only on a board with microphones, and the agent is off until you turn it on there.

1. Turn on **Enable the AI agent** and pick a backend:
   - **Home Assistant (Assist):** uses the Home Assistant connection from the Pages & tiles page, no extra server or token. Set up speech-to-text and text-to-speech first in Home Assistant under **Settings > Voice assistants**. Leave the pipeline ID empty to use the assistant marked as preferred there. The assistant answers and controls the house the same way Assist does in the Home Assistant app, with the entities you exposed to it.
   - **Custom server (xiaozhi):** a server that speaks the xiaozhi WebSocket protocol: a `ws://` address and an optional access token, sent as `Authorization: Bearer`. Audio goes both ways as Opus. A ready-made one is [TouchDeck-TARS](https://github.com/Keralots/TouchDeck-TARS): a voice brain you host yourself (Docker) with the TARS persona, speech recognition, a language model, a local Piper voice, memory and Home Assistant control. Its address is `ws://<gateway-ip>:8000/xiaozhi/v1/`, the token its `TARS_AUTH_TOKEN`; its README has the setup.
2. On the Pages & tiles page add a tile with "+ Add tile > AI agent".
3. Tap the tile and speak. A chime tells you it listens; the tile shows listening, thinking and speaking. After each reply it listens again for a follow-up, and the conversation ends when nobody speaks for "End after silence" seconds or when you tap the tile again. It does not listen while it speaks, so wait for the reply to finish. The voice plays at the speaker volume (Hardware > Speaker); the quick panel's Volume slider changes it, also while a reply plays.

Microphones: press **Test microphones** and speak from where you usually stand. Your voice should read at least 15 dB above the room; raise the microphone gain first, then the digital boost. If the agent cuts you off mid-sentence, raise "End of sentence pause".

"Last conversation" shows what the assistant heard and its reply, an event log, and a 30 s recording (microphones on the left channel, the speaker on the right) for troubleshooting. Words heard wrong come from the speech-to-text engine in Home Assistant or on your server, not from the deck.

## Status LED

An optional plain single-colour LED driven through a transistor from a free GPIO (default 17 on the extended IO header). Pins used by the display, touch, USB, flash or PSRAM are refused by the portal. Set it up on the **Hardware** page.

The backlight and the LED have separate night schedules. The LED's day brightness can follow a Home Assistant input_boolean, input_number or light, and the quick panel's Light slider sets that entity.

### Wiring the LED

A GPIO gives only 3.3 V and a few mA, so the LED runs from 5V and a transistor switches its negative side. The 4-pin 1.25 mm UART connector (P1 on the board schematic) has everything needed: pin 1 = 5V (VIN), pin 3 = RX (GPIO 44), pin 4 = GND. GPIO 17 or 18 on the extended IO header work as well, with 5V and GND taken from P1.

![Status LED wiring: an AO3400 MOSFET or an NPN transistor switching the LED's negative side](docs/images/led-wiring.svg)

- **A. N-channel MOSFET:** AO3400 (SOT-23), small and needs some SMD soldering; a SOT-23 to DIP adapter board makes that easier. The 10 kΩ from gate to GND keeps the LED off while the deck boots.
- **B. NPN transistor:** BC337-40 or 2N2222A (TO-92), easy to solder. 470 Ω goes in the base; the 10 kΩ from base to GND is optional. The transistor drops about 0.2 V, so the LED is a little dimmer; 15 Ω instead of 18 Ω makes up for it.

The series resistor sets the current: R = (5 V - LED voltage) / LED current. The 5V pin sits a little under 5 V (USB through a Schottky diode on the board). With a 3 V, 120 mA filament LED, 18 Ω gives about 100 mA and turns about 0.2 W into heat, so use a 0.5 W resistor or larger.

Then turn on **Hardware > Status LED** and pick the GPIO you used (44 for the RX pin).

Parts used for variant A: [3 V filament LED](https://aliexpress.com/item/1005010248262866.html), [resistors](https://aliexpress.com/item/1005004744999110.html), [AO3400](https://aliexpress.com/item/1005010437466838.html).

## Vibration motor

An optional vibration motor gives a short pulse each time a tile is tapped or held on the screen. Use a motor module with its own driver transistor and IN, VCC and GND pins, such as [this one](https://aliexpress.com/item/1005005298184969.html); a bare motor on a GPIO pulls more current than the pin can give.

Connect IN to a free GPIO, VCC to 5V and GND to GND. The 4-pin 1.25 mm extended IO header (P3 or P4 on the board schematic) has pin 1 = GND, pin 2 = 3.3V, pin 3 = GPIO 17, pin 4 = GPIO 18; 5V comes from pin 1 (VIN) of the UART connector P1, see [Wiring the LED](#wiring-the-led).

Turn it on under **Hardware > Vibration motor**, pick the GPIO, set the strength (20 to 100 %) and the pulse length (10 to 200 ms), and press **Test**. The motor and the status LED cannot share a pin.

## Proximity wake

An optional VL53L0X time-of-flight distance sensor wakes the screen when a person approaches. Wire the breakout to any two free GPIOs, **3.3 V**, SDA and SCL (the sensor keeps its own I2C bus, separate from touch); it is off until enabled. On the Guition JC3248W535 the defaults are **GPIO 17** (SDA) and **GPIO 18** (SCL).

Turn it on under **Hardware > Proximity wake** and pick the SDA and SCL pins. When someone comes near, presence kicks in and the screen wakes. Presence holds while the sensor sees movement or the screen is touched; about 10 s without either counts as gone, and then the normal sleep timer applies.

## Temperature and humidity

An optional DHT22/DHT11 temperature and humidity sensor adds two readings without any other wiring. The sensor is off by default; when off, nothing on the GPIO is touched and no extra entities appear.

**Wiring.** A DHT22 (AM2302) or DHT11 breakout module, powered from **3.3 V**, GND to GND, and the module's data pin to any free GPIO. A 10k pull-up from data to 3.3 V is included on many modules and can be added externally. Pick a GPIO not used by anything else; the portal refuses pins in use. On the Guition JC3248W535 the data pin defaults to **GPIO 15**.

**Enable.** On the **Hardware > Temperature & humidity** page turn on **Read a temperature and humidity sensor**, pick the data GPIO and the sensor model (**DHT22 / AM2302** or **DHT11**).

**MQTT.** Configure the MQTT broker first on the **Home Assistant** page; the sensor rides on the existing connection. When enabled, the sensor is read every **30 s** and two values publish as Home Assistant auto-discovered sensors: **Temperature** (°C, one decimal) and **Humidity** (%, integer). The entities are unavailable until the first successful read, and again after four failed reads in a row (about two minutes), until a read succeeds. When the sensor is disabled no readings are published and the entities are removed.

## Rotary encoders (Waveshare 7B)

Up to two EC11 encoder modules (pins S1, S2, KEY, 5V, GND) on free header GPIOs. Power the module from **3V3, not 5V**: the ESP32 pins are not 5 V tolerant.

Under **Hardware > Rotary encoders**, enable an encoder, pick its A (S1), B (S2) and optional Key pins, then Save; the card shows the live count and key state. Counts per detent is 4 for most modules; try 2 if the level moves only every second click. Reverse direction flips the turn.

**Mode:**
- **Follow last touched tile:** controls the light, media, PC volume or thermostat tile you touched last.
- **Fixed entity:** always one `light`, `media_player` or `climate` entity.
- **PC volume:** the master volume of the first PC, no tile needed.
- **Tile picker:** selects and taps tiles on the current page.
- **Pages:** changes pages and jumps home.
- **Deck:** controls the screen and speaker.

**Controls:**

| Target | Turn | Click | Press and turn |
|---|---|---|---|
| Light | brightness | on / off | white colour temperature |
| Media player (HA or PC) | volume | play / pause | next / previous track |
| PC volume | volume | mute | - |
| Thermostat | setpoint | shows its state | HVAC mode |
| Tile picker | select a tile | tap the selected tile | change page |
| Pages | change page | go home | screen brightness |
| Deck | screen brightness | turn screen off | speaker volume |

Step per detent sets how far one click of the knob moves the level.
Turning or clicking the knob while the screen sleeps only wakes it.

**Popup.** Droplet, Bead, Side pill and Edge place the value near the knob. Dial ticks shows a glass dial with a needle, and Glass card shows a status dot and level bar.

Choose Style default for the motion that goes with each look, or pick Slide, Wobble, Fade, None, Spring (a slide with a bounce) or Pop (a quick scale up and settle).

Style, size, background opacity, hold time, animation, speed and accent colour apply to both encoders. Set the edge and position per encoder to line up with the knobs. **Preview** shows unsaved popup settings on the deck.

## Firmware versions

**Maintenance > Firmware update > Check for updates** lists the versions on GitHub for your board, with betas and older ones marked. Your browser reads the list; the deck downloads the file itself, compares its checksum with the one GitHub gives and restarts. The deck shows the progress and does nothing else meanwhile. Settings stay.

- **Go back** starts the version that was on the deck before the last update. It takes a few seconds and needs no download.
- A new version is kept after it has run for a minute. If it crashes before that, the deck goes back to the previous version by itself. Losing power in that minute does the same, and no other version can be installed until it is over.
- **Pages and tiles:** an older version may not accept a layout made with a newer one and then shows the built-in pages. The deck keeps a copy of the layout before each change of version; **Restore** on the same card puts it back.
- Versions before 1.9.0 have none of this. The way back from them is a firmware file from [Releases](https://github.com/Keralots/TouchDeck/releases).

## Flashing without the web flasher

[Releases](https://github.com/Keralots/TouchDeck/releases) ship two firmware files per board: `TouchDeck-<version>-full.bin` (full image, for a first flash over USB) and `TouchDeck-<version>-ota.bin` (app only, for **Maintenance > Firmware update** in the portal of a device that already runs TouchDeck). The Guition files have no board in their name, the others do:

| Board | File name | `--chip` |
|---|---|---|
| Guition JC3248W535 | `TouchDeck-<version>-full.bin` | `esp32s3` |
| Waveshare P4 7B | `TouchDeck-<version>-p4-7b-full.bin` | `esp32p4` |
| VIEWE 7", chip revision 1.x | `TouchDeck-<version>-viewe-p4-7-rev1-full.bin` | `esp32p4` |
| VIEWE 7", chip revision 3.1 or newer (not tested yet) | `TouchDeck-<version>-viewe-p4-7-full.bin` | `esp32p4` |
| VIEWE 4.3" | `TouchDeck-<version>-viewe-s31-43-full.bin` | `esp32s31` |

esptool prints the chip revision when it connects.

Flash the full image at `0x0`, with esptool or the [ESP Web Flasher](https://espressif.github.io/esptool-js/) in desktop Chrome or Edge. Close the TouchDeck Companion first: it holds the device's serial port.

```sh
esptool.py --chip esp32s3 --port COM3 --baud 460800 write_flash 0x0 TouchDeck-v1.2.1-full.bin
```

If the board keeps connecting and disconnecting, hold **BOOT** while plugging in USB, or hold **BOOT**, press **RESET**, then release both.

## Building from source

Built with [PlatformIO](https://platformio.org/). The default environment is the Guition (`jc3248w535`); pick another board with `-e <env>`:

```sh
pio run                       # build
pio run -t upload             # flash over USB
curl -F "firmware=@.pio/build/jc3248w535/firmware.bin" http://<device-ip>/ota/upload
python create_firmware.py     # full and OTA images in release/<version>/
```

The VIEWE 4.3" needs Arduino 4 and PlatformIO Core 6.2 or newer: `pio run -c platformio-s31.ini`, with a core directory of its own (`PLATFORMIO_CORE_DIR`), because the two platforms share package names. On Windows `tools\build.ps1 <env>` picks the right one for every board.

## Community boards

Ports written and tested by other users. I do not own these boards, so they are not tested before a release, not in the web flasher and have no release files: build them from source.

### Freenove FNK0104N

Freenove ESP32-S3 3.5" Display: ESP32-S3 N16R8, 320x480 ST77922 panel over QSPI with its touch on I2C, ES8311 speaker, microSD. Ported by Samartcev166 (#11).

The Guition release files do not run on it (black screen). Build and flash the full image once, then update over **Maintenance > Firmware update** with `firmware.bin`, which keeps the settings:

```sh
pio run -e freenove_fnk0104n
esptool.py --chip esp32s3 --port COM3 --baud 921600 write_flash 0x0 .pio/build/freenove_fnk0104n/firmware.factory.bin
```

- **Tested on the board:** boot, WiFi, taps, page and quick panel swipes, landscape rotation, speaker (test tone, timer bell).
- **Not tested yet:** the other three rotations, microSD (4-bit mode).
- **Not available:** AI agent (no ES7210 microphones), the on-board RGB LED, battery level.
- **No TE line:** frames follow a 60 Hz timer instead of the panel scan, so fast motion can tear.
- **Image corrupted:** lower `SPI_HZ` for the ST77922 in `src/deck_panel_qspi.cpp` from 80 to 40 MHz.
