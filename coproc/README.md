# WiFi chip firmware

`esp32c6-v2.12.3.bin.zz` is the ESP-Hosted co-processor firmware for the ESP32-C6
that does WiFi on the ESP32-P4 boards. It is built into the firmware of those
boards, so an outdated chip can be updated before there is any network.

- Made by Espressif, unmodified, license Apache-2.0:
  https://github.com/espressif/esp-hosted-mcu
- Source: https://espressif.github.io/arduino-esp32/hosted/esp32c6-v2.12.3.bin
- SHA-256 of the unpacked file:
  `12ea6b5e774863cd6c577b57879fff60a1580916db756f29e0d365d71f0cfa0b`

The version has to match the ESP-Hosted host inside the Arduino core; the build
stops when it does not. A chip with newer firmware is left alone. To replace the
file, download the matching one and pack it:

    python -c "import sys,zlib; open(sys.argv[2],'wb').write(zlib.compress(open(sys.argv[1],'rb').read(),9))" in.bin out.bin.zz
