# Moor-Messstation (MoorSensor_Test)

Autonome Umwelt-Messstation auf Basis des **LILYGO T-SIM7080G-S3** (ESP32-S3, AXP2101, SIM7080G). Sie misst CO₂, Temperatur und relative Feuchte mit einem SCD41, schreibt die Werte auf eine microSD-Karte und zeigt sie auf einem LCD (ST7796S, 480 × 320) an. Zusätzlich holt sie die Uhrzeit per WLAN/NTP oder GNSS und fragt in Intervallen die GNSS-Position ab.

Das Projekt ist ein Schulprojekt. Ziel ist eine Messung im Moorgebiet, bei der ein bodennaher SCD41 in einer zeitweise geschlossenen Bodenkammer die CO₂-Aufnahme und -Abgabe des Moors untersuchen soll.

> **Hinweis zum Stand:** Der letzte dokumentierte erfolgreiche Build stammt vom 2026-10-28. Alle Änderungen vom 2026-11-09 (u. a. CSV-Puffer, SCD41-Selbstkalibrierung, Bus-Entstörung, Watchdog, Unterspannungsmodus) sind **noch nicht kompiliert** und können Compilerfehler enthalten. Zuerst `platformio run` ausführen. Die Firmware ist nicht vollständig am Gerät geprüft. Welche Funktionen bestätigt sind und welche offen bleiben, steht im [Projektjournal](docs/PROJEKTJOURNAL.md#verifikation-und-bekannte-grenzen).

## Funktionen

- **CO₂-, Temperatur- und Feuchtemessung** mit SCD41 über einen TCA9548A-Multiplexer (Kanal 1)
- **SCD41-Selbstkalibrierung aus** (ASC): In einer meist geschlossenen Bodenkammer würde sie die Werte schleichend verfälschen. Dafür driftet der Sensor langsam, ein Frischluftvergleich ist nötig.
- **CSV-Aufzeichnung** auf der internen SD_MMC-Karte in `/moordaten_v4.csv`, mit Zeitquelle, Zeitqualität, Laufzeit, Akku- und USB-Telemetrie sowie einer `Event`-Spalte für Sensorstörungen und weitere Ereignisse
- **CSV-Puffer**: Zeilen werden im PSRAM gesammelt (1024 Zeilen) und alle 30 s gebündelt geschrieben. Fehlt die SD-Karte, bleiben die Zeilen erhalten und werden nach dem Wiedereinstecken nachgeschrieben.
- **Hotplug-SD**: Erneuter Mountversuch etwa alle zehn Sekunden, Kopfzeilenprüfung, Schreibkontrolle und sicheres Auswerfen über die BOOT-Taste (kurz drücken, 20 s Schreibpause)
- **Kammer-Marker**: BOOT-Taste lang drücken (ab 2 s) schreibt `CHAMBER_CLOSED` bzw. `CHAMBER_OPEN` ins CSV. Das ist ein Zeitstempel-Marker, kein gemessener Zustand.
- **Robustheit**: I²C-Bus-Entstörung nach zwei erfolglosen Sensor-Wiederanmeldungen, Task-Watchdog, geplanter Neustart nach zwei Stunden Sensorausfall, Touch-Neusuche alle 30 s
- **Energie**: CPU 80 MHz, gebündeltes SD-Schreiben, Unterspannungsmodus (Display nach 30 s aus, keine stündliche GNSS-Suche) bei Akkuspannung unter 3,4 V ohne USB. Es gibt noch keine Strommessung.
- **Zeitquellen** in fester Reihenfolge: gespeicherte RTC-Zeit, WLAN/NTP, GNSS, unbestätigte Modemuhr, Kompilierzeit als Notlösung. Nur NTP und GNSS gelten als bestätigt (`Synced`).
- **GNSS-Positionssuche** ohne SIM: erste Suche 60 s nach dem Start, danach stündlich, jeweils maximal 30 s. Die Suche verändert weder Systemuhr noch Zeitquelle. Fixes mit HDOP über 5 werden verworfen; bei bestätigter Uhr schreibt die Suche die Abweichung der Systemuhr als `GNSS_TIME_DRIFT_...`-Ereignis ins CSV.
- **XTRA-Hilfsdaten**: Download nur über WLAN in den internen LittleFS-Flash, Import ins Modem nur mit bestätigter UTC-Zeit
- **Display (ST7796S, 480 × 320)**: Startbild, Startprotokoll, Livewerte, drei Diagramme über zehn Minuten, Zeitquelle, SD-Status, GPS-Position und Fix-Alter
- **Touch (FT6336U)** auf TCA9548A-Kanal 0: Erkennung, Polling und Ausgabe von Rohkoordinaten im seriellen Monitor. Es gibt noch keine Bildschirmaktionen.
- **Display-Sleep**: nach fünf Minuten ohne Touch Backlight aus und Panel in Sleep, Touch weckt es auf

## Hardware

| Funktion | Anschluss |
| --- | --- |
| PMU (AXP2101), interner I²C | SDA GPIO15, SCL GPIO7 |
| TCA9548A, externer Bus (Wire1) | SDA GPIO43, SCL GPIO44, Adresse 0x70 |
| SCD41 | Multiplexer-Kanal 1, Adresse 0x62 |
| FT6336U Touch | Multiplexer-Kanal 0, Adresse 0x38 |
| microSD (SD_MMC, 1-Bit) | CLK GPIO38, CMD GPIO39, DATA GPIO40 |
| SIM7080G (Serial1) | RX GPIO4, TX GPIO5, PWRKEY GPIO41, 115200 Baud |
| LCD ST7796S (SPI) | MOSI 11, SCLK 12, CS 10, DC 9, RST 18, BL 8 |
| BOOT-Taste | GPIO0 (kurz: SD sicher auswerfen, lang: Kammer-Marker) |

Versorgung über den AXP2101: DC1 3,3 V für Hauptsystem und LCD, ALDO3 3,3 V für den SD-Slot, BLDO1 3,3 V für den Modem-Pegelwandler, DC3 3,0 V für das Modem, BLDO2 3,3 V für die GNSS-Antenne (nur während der Abfrage). Die Verdrahtung ist im Projektjournal dokumentiert und darf nicht ohne Freigabe geändert werden.

## Software-Aufbau

| Pfad | Inhalt |
| --- | --- |
| [src/main.cpp](src/main.cpp) | Hauptprogramm: PMU, Sensor, SD, Zeit, GNSS, Touch, Display |
| [src/XtraAssistance.cpp](src/XtraAssistance.cpp) | WLAN-Verbindung, XTRA-Download, Flash-Cache, Modemimport |
| [include/XtraAssistance.h](include/XtraAssistance.h) | Schnittstelle des XTRA-Dienstes |
| [include/TimeUtils.h](include/TimeUtils.h) | Reine Zeitfunktionen (UTC nach Unix-Sekunden) |
| [include/GoetheBootImage.h](include/GoetheBootImage.h) | Eingebettetes Graustufen-Startbild (RGB565) |
| [include/wifi_credentials.example.h](include/wifi_credentials.example.h) | Vorlage für WLAN-Profile |
| [docs/PROJEKTJOURNAL.md](docs/PROJEKTJOURNAL.md) | Projektstand, Entscheidungen, Prüfstatus, offene Aufgaben |
| [docs/moorsensor_gehaeuse.scad](docs/moorsensor_gehaeuse.scad) | Parametrisches OpenSCAD-Gehäuse |
| [test/README](test/README) | Manuelle Hardware-Abnahme und Gehäusehinweise |
| [test/test_native/](test/test_native/test_time_utils.cpp) | Native Unit-Tests für `TimeUtils.h` |
| [test/check_enclosure.ps1](test/check_enclosure.ps1) | Geometrie-Prüflauf für das Gehäuse (OpenSCAD) |

## Bauen und Hochladen

Voraussetzung ist [PlatformIO](https://platformio.org/). Die Bibliotheken werden beim ersten Build automatisch geladen (siehe [platformio.ini](platformio.ini)).

```powershell
platformio run                    # Build für lilygo-t-sim7080g-s3
platformio run -t upload          # Upload (nur mit ausdrücklicher Freigabe)
platformio device monitor         # Serieller Monitor, 115200 Baud
platformio test -e native         # Unit-Tests der Hilfsfunktionen (Host-Compiler nötig, z. B. gcc/MinGW)
```

Die Plattform ist auf `espressif32 @ 6.12.0` festgelegt, damit ein Update den Build nicht unbemerkt ändert.

### WLAN-Zugangsdaten

Zugangsdaten gehören nicht ins Repository:

1. `include/wifi_credentials.example.h` nach `include/wifi_credentials.local.h` kopieren.
2. Je Accesspoint einen Eintrag `{"SSID", "Passwort"}` in `WIFI_ACCESS_POINTS` eintragen.

Die Datei `wifi_credentials.local.h` steht in der `.gitignore`. Die Firmware probiert alle Profile innerhalb eines gemeinsamen Zeitbudgets von zehn Sekunden.

### Geometrie-Prüfung des Gehäuses

Ohne Firmware-Build, im Projektordner:

```powershell
& .\test\check_enclosure.ps1
```

Das Skript benötigt OpenSCAD 2026.10.27 mit Manifold-Backend. Der Pfad lässt sich mit `-OpenScad` angeben.

## CSV-Format

Datei `/moordaten_v4.csv` auf der SD-Karte. Die Spalten sind:

```
Timestamp, TimeSource, TimeQuality, Uptime(s), CO2(ppm), Temperatur(C), Feuchtigkeit(%),
Akku(mV), Akku(%), BatteryQuality, USB_Present, USB(mV), BatteryCharging, Event
```

Messzeilen tragen `Measurement` in der Spalte `Event`. Ereigniszeilen haben leere Messspalten und melden:

| Ereignis | Bedeutung |
| --- | --- |
| `SENSOR_START_FAILED`, `SENSOR_COMMUNICATION_FAILURE`, `SENSOR_NO_MEASUREMENT_20S`, `I2C_MUX_SELECT_FAILED` | Sensorstörung |
| `SENSOR_RECOVERED` | Sensor läuft wieder |
| `I2C_BUS_RECOVERY_OK` / `..._BUS_STILL_LOW` | Bus-Entstörung versucht |
| `RESTART_AFTER_SENSOR_OUTAGE` | geplanter Neustart nach zwei Stunden Ausfall |
| `CHAMBER_CLOSED` / `CHAMBER_OPEN` | manueller Marker (BOOT lang) |
| `LOW_BATTERY_MODE_ON_<mV>` / `..._OFF_<mV>` | Unterspannungsmodus |
| `TIME_SYNC_NTP_FROM_<Quelle>` | Uhr wurde im Hintergrund auf NTP gestellt; davor Zeitsprung möglich |
| `GNSS_TIME_DRIFT_<±s>S` | Abweichung der Systemuhr gegenüber GNSS (Uhr unverändert) |
| `LOW_HEAP_MIN_<B>B` | Heap-Minimum unter 30 kB |
| `CSV_BUFFER_OVERFLOW_<n>_LINES_LOST` | Puffer war voll, n Zeilen verworfen |

Die ältere Datei `/moordaten_v3.csv` wird nicht verändert. Bei einem SD-Schreibfehler können einzelne Zeilen doppelt in der Datei stehen, aber keine gehen verloren. Bei Stromausfall gehen bis zu 30 s gepufferte Daten verloren.

## Bekannte Grenzen

- **Kaum automatisierte Tests.** Nur `TimeUtils.h` hat native Unit-Tests, und die sind noch nie gelaufen. Die Prüfung der Firmware erfolgt manuell nach [test/README](test/README).
- **Nicht kompiliert.** Die Änderungen vom 2026-11-09 sind nur gelesen und gegen die installierten Header geprüft, nicht gebaut.
- **Ohne Luftdruck-/Höhenkompensation.** Der BME280 ist mechanisch vorgesehen, aber nicht in der Firmware. Der SCD41 läuft ohne Druckkompensation.
- **Kein CO₂-Fluss.** Die Firmware berechnet keine Flüsse und kennt keine automatischen Kammerzyklen. Eine geschlossene Kammer verändert die Messbedingungen. Konzentrationsverläufe sind daher kein belegter Moor-CO₂-Fluss.
- **XTRA läuft über Klartext-HTTP.** Die Quelle `http://iot2.xtracloud.net/xtra3gr_72h.bin` ist nicht authentifiziert. Längen- und Typprüfung ersetzen kein TLS.
- **XTRA-Import und GNSS-Fix** auf der installierten Modem-Firmware sind noch nicht am Gerät bestätigt.
- **Gehäuse** ist ein Entwurf. Die Passung, Dichtheit, Festigkeit der Sensorstützen und die Bohrbilder sind am gedruckten Teil noch nicht geprüft.
- **Energie**: Eine Strommessung der Gesamtkonfiguration liegt nicht vor. Deep Sleep ist nicht umgesetzt.

## Mitarbeit

Vor Änderungen das [Projektjournal](docs/PROJEKTJOURNAL.md) lesen und danach datierte Einträge ergänzen. Die Richtlinien für das Projekt stehen in [.github/copilot-instructions.md](.github/copilot-instructions.md).
