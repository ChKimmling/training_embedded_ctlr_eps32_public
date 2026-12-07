# 1.06 – GPIO und PWM: Onboard-RGB-Variante
ESP32-C5-DevKitC-1, C / ESP-IDF. Keine externe Beschaltung notwendig.
- BOOT-Taster: GPIO 28, aktiv-low, 30 ms Entprellung.
- Adressierbare RGB-LED: GPIO 27, WS2812-kompatibel, RMT.
- Rotkanal: 64, 128, 191 (ca. 25 %, 50 %, 75 %).
- Start bei 25 %, jeder Tastendruck wechselt eine Stufe.
- BOOT während Reset nicht gedrückt halten (Download-Modus).

## Build
```sh
idf.py set-target esp32c5
idf.py build
idf.py flash monitor
```
Der Komponentenmanager lädt espressif/led_strip automatisch (Internet erforderlich).

## Unterschied zur ursprünglichen Übung
Die RGB-LED empfängt serielle Farbdaten über RMT; die PWM entsteht intern
in der LED. Es gibt keinen kontinuierlichen 1-kHz-PWM-Ausgang am GPIO 27.
Die Intensität wird mit 8 Bit pro Farbkanal gesetzt. Für die ursprüngliche
LEDC-Messaufgabe (1 kHz, 10 Bit) bleibt eine externe LED am GPIO erforderlich.
Die RGB-Variante benötigt weder LEDC noch Fade-Service.

Referenzen:
- https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32c5/esp32-c5-devkitc-1/user_guide.html
- https://components.espressif.com/components/espressif/led_strip

Kein Kompilierungs- oder Hardwaretest durchgeführt.
