# 1.10 – Tagesprojekt integrieren
Referenz: 1.10 · Tagesprojekt integrieren.pdf, Folien 2–8.
ESP32-C5-DevKitC-1, ESP-IDF 5.5/6.x, C.
Die PDF spezifiziert keine konkreten Sensormodelle bzw. Displaycontroller.
Dieses Beispiel verwendet SHT3x (0x45) und SSD1306 (128x64, 4-wire SPI).
Alle Anschlüsse sind in main/board.h konfigurierbar.

| Funktion | GPIO |
|---|---:|
| BOOT (aktiv-low) | 28 |
| Integrierte RGB-LED (WS2812-kompatibel) | 27 |
| I2C SDA | 4 |
| I2C SCL | 5 |
| SPI MOSI | 6 |
| SPI SCLK | 8 |
| SPI CS | 10 |
| SPI DC | 24 |
| SPI RESET | 23 |

Pinverfügbarkeit anhand der Boardrevision prüfen. Gemeinsame Masse,
3,3-V-kompatible Module, I2C-Pull-ups (z.B. 4,7 kOhm gegen 3,3 V)
verwenden, sofern nicht vorhanden. SHT3x ADDR passend für 0x45 beschalten
oder SENSOR_ADDR auf 0x44 ändern. BOOT nicht während Reset gedrückt halten.
Die integrierte RGB-LED wird über RMT und led_strip angesteuert.
Die PWM entsteht innerhalb der LED; am GPIO 27 liegt kein 1-kHz-PWM-Signal an.

## Ausführen
Der ESP-IDF Component Manager lädt espressif/led_strip automatisch (Internet erforderlich).

```sh
idf.py set-target esp32c5
idf.py build
idf.py flash monitor
```

Für einen Test ohne Sensor/Display SIMULATION in board.h auf 1 setzen.
Der Sensor liefert simulierte Feuchtewerte und periodische Timeout-Fehler,
die Anzeige erfolgt dann ausschließlich per Log. Die integrierte RGB-LED bleibt aktiv.

## Ablauf
GPTimer: 1 MHz / 1 s, ISR benachrichtigt Sensor-Task.
Sensor: Single-shot, CRC beider Datenwörter, begrenzte I2C-Timeouts.
Status: 100 ms, alleiniger Eigentümer des Zustands; SPI-Display bei Änderungen.
Taster: 5 ms Polling, 30 ms Entprellung, kumulierter Ereigniszähler.
RGB: 8 Bit Rotkanal, 64/128/191 (ca. 25/50/75 %), RMT ohne Fade-Service.
WAITING -> VALID -> SENSOR_ERROR -> VALID. Alte gültige Daten bleiben im
Zustand, werden bei Fehler aber nicht angezeigt. Sensorfehler beeinträchtigen
die Tasterbedienung nicht. Initialisierungsfehler werden dagegen mit ESP_ERROR_CHECK
behandelt. SPI-Übertragung erfolgt mit DMA und wartet synchron bis zum Abschluss.

## Test
1. Start: WAITING, RGB 25 %.
2. Gültige Messung: RH erscheint auf Display.
3. Taster drücken: 50 %, 75 %, 25 %.
4. Sensoradresse falsch einstellen oder Simulation aktivieren: SENSOR ERROR,
   Taster bleibt bedienbar. Bei Simulation erholt sich die Messung automatisch.
5. Mit korrektem Sensor im laufenden Betrieb einen Kommunikationsfehler
   provozieren und beheben; nächste erfolgreiche Probe stellt VALID wieder her.
6. RGB-Datensignal auf GPIO 27 beobachten: kurze serielle Datenframes bei Stufenwechsel, keine kontinuierliche PWM.

Tag-2-Erweiterungen (Preisphase, Leckage, Authentifizierung, Energiemanagement)
sind bewusst nicht Bestandteil dieses Beispiels.
Kein Kompilierungs- oder Hardwaretest durchgeführt.
