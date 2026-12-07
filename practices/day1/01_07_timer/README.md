# 1.07 – Timer und zeitliche Abläufe

ESP-IDF/C für ESP32-C5-DevKitC-1. Referenz: „1.07 · Timer und zeitliche Abläufe.pdf“, insbesondere Folien 2–11.

## Hardware
- ESP32-C5-DevKitC-1, USB-Datenkabel.
- Optional: Taster zwischen GPIO 2 und GND, interner Pull-up, aktiv-low.
- GPIO 2 ist ein Beispielwert; Pinbelegung der Boardrevision prüfen.
- Kein Sensor erforderlich: Messwert 24 °C wird simuliert.
- Die serielle Konsole dient als vereinfachte Statusanzeige.

## Build
Im ESP-IDF-Terminal mit ESP32-C5-Unterstützung:
```sh
idf.py set-target esp32c5
idf.py build
idf.py flash monitor
```
Bei Bedarf den Port mit -p COM5 bzw. -p /dev/ttyACM0 angeben.

## Ablauf
| Ablauf | Mechanismus | Priorität |
|---|---|---:|
| Status | xTaskDelayUntil, 100 ms | 4 |
| Sensor | GPTimer, 1 s; Task-Notification | 3 |
| Taster | Ereignis nach 30 ms Entprellung, 5 ms Polling | 5 |
| Logger | Queue, Ausgabe alle 20 Statusintervalle | 2 |

Der GPTimer zählt mit 1 MHz aufwärts, Alarm bei 1.000.000, Auto-Reload auf 0.
Das Sensor-Task-Handle existiert vor Registrierung und Start des Timers.
Der ISR-Callback signalisiert ausschließlich die Sensor-Task.
Eine simulierte Messung dauert 250 ms. Die Status-Task liest nichtblockierend
den letzten vollständigen Messwert aus einer Ein-Element-Queue.
Die Taster-Task zählt entprellte Tastendrücke unabhängig von der Messung.
Die Status-Task benutzt die zuletzt verfügbaren Werte; die Logger-Task gibt
eine Zusammenfassung aus und repräsentiert die Anzeige auf der Konsole.

## Messung
Die FreeRTOS-Tickrate beträgt 1000 Hz (sdkconfig.defaults).
Pro 20 gemessene Statusintervalle werden ausgegeben:
- start: Zeitstempel des Status-Task-Starts in µs.
- interval: Abstand zum vorigen Start.
- jitter: interval minus 100.000 µs (Intervallabweichung, nicht Phasenfehler).
- max_abs: größte absolute Intervallabweichung im Messfenster.
- outside_5ms: Anzahl der Intervalle außerhalb ±5 ms.
- missed: bereits überfällige geplante Freigaben im Messfenster.
- presses: Gesamtzahl entprellter Tastendrücke.
- sensor: Sequenz, Messwert, Task-Start, Veröffentlichungszeit und Dauer.
- pending_on_take: Benachrichtigungszähler vor Dekrement; >1 zeigt Rückstau.

Beispiel-Sollwerte: Statusintervall ca. 100.000 µs, Sensorstart etwa jede Sekunde,
Messdauer etwa 250.000 µs. Die Zeitstempel sind keine ISR-Alarmzeitstempel.
Die Beobachtung gilt nur für die jeweilige Stichprobe.

## Experimente
1. Grundlast: LOAD_ENABLED=0, mehrere Messfenster aufzeichnen.
2. CPU-Last: LOAD_ENABLED=1, neu bauen und die Jitterwerte vergleichen.
3. SENSOR_WORK_MS auf 1500 erhöhen: Rückstau anhand pending_on_take beobachten.
   Jede Benachrichtigung wird einzeln verarbeitet; die Mailbox bewahrt nur den
   aktuellsten veröffentlichten Messwert, nicht die Historie.
4. In status_task xTaskDelayUntil durch vTaskDelay(period) ersetzen
   (einschließlich Entfernen der Rückgabewertprüfung); relative Verzögerung
   mit festem Zeitraster vergleichen. Optional 20 ms zusätzliche Arbeit
   pro Statusdurchlauf simulieren.

Die Queue für Ausgabedaten kann ältere Berichte überschreiben, falls der Logger
langsamer als die Erzeugung ist. Für lückenlose Messreihen wäre ein ausreichend
dimensionierter Puffer mit expliziter Verlustzählung nötig.

## Prüfung
- Status läuft unabhängig von der Sensorverarbeitung.
- Ein Tastendruck erhöht den Zähler einmal, auch während einer Messung.
- GPTimer signalisiert periodisch; Messung findet außerhalb der ISR statt.
- Jitter unter Grundlast und zusätzlicher CPU-Last vergleichen.

Archiv geprüft; kein Build oder Hardwaretest in dieser Umgebung.
