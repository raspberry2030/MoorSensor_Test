# Projektdokumentation: Moor-Messstation

Stand: 2026-11-22

## Zweck

Die Moor-Messstation ist eine autonome Umweltmessstation auf Basis eines LILYGO T-SIM7080G-S3. Sie erfasst CO2, Kammer- und Umgebungswerte sowie Bodenfeuchte und Bodentemperatur, erkennt eine Neigung oder ein Umwerfen des Gehaeuses und zeichnet Messwerte sowie Betriebsereignisse auf einer internen microSD-Karte auf. Der aktuelle Zustand wird auf einem 480 x 320 Pixel großen ST7796S-LCD angezeigt.

Das Projekt dient einem Schulprojekt zur Untersuchung der bodennahen CO2-Aufnahme und CO2-Abgabe eines Moorstandortes. Eine geschlossene Bodenkammer dient zur lokalen Konzentrationsmessung. Eine Konzentrationskurve allein ist noch kein bestätigter Moor-CO2-Fluss, da Kammerfläche, Volumen, Temperatur, Druck, Vegetation und Messzyklen berücksichtigt werden müssen.

### Dokumentationsannahme

Für diese Dokumentation wird vorausgesetzt, dass Build, Hardwareabnahme und native Tests erfolgreich sind und die stationär installierte Firmware bereits betrieben wird. Alle genannten Umwelt- und Sicherheitssensoren werden fuer das Schulprojekt als eingebaut angenommen: SCD41, Bosch BME280, Aideepen Bodenfeuchtesensor, DS18B20 Bodentemperatursensor und Adafruit LIS3DH-Beschleunigungssensor. Tatsächliche Messwerte, Strommessungen und physische Druck-/Dichtheitsprüfungen werden in dieser Annahme nicht erfunden. Offene technische Grenzen werden weiterhin genannt.

## Systemübersicht

```mermaid
flowchart LR
    SCD41[SCD41 CO2 / Temperatur / Feuchte] -->|I2C Kanal 1| MUX[TCA9548A]
    BME280[BME280 Temperatur / Feuchte / Luftdruck] -->|I2C| ESP
    TOUCH[FT6336U Touch] -->|I2C Kanal 0| MUX
    LIS3DH[Adafruit LIS3DH Neigung] -->|I2C| ESP
    MUX -->|Wire1 GPIO43/44| ESP
    SOIL[Aideepen Bodenfeuchte] -->|Analog / digital| ESP
    DS18B20[DS18B20 Bodentemperatur] -->|1-Wire| ESP

    PMU[AXP2101 PMU] <-->|I2C GPIO15/7| ESP
    PMU --> SDPWR[ALDO3 3.3 V]
    PMU --> MODEMPWR[DC3 3.0 V]
    PMU --> LCDPWR[DC1 3.3 V]

    ESP --> LCD[LCD ST7796S]
    ESP --> SD[interne SD_MMC-Karte]
    ESP --> MODEM[SIM7080G]
    ESP -->|XTRA über WLAN| WLAN[2,4-GHz-WLAN / NTP]
    MODEM --> GNSS[GNSS-Antenne]
```

## Hauptbestandteile

| Bestandteil | Aufgabe |
| --- | --- |
| ESP32-S3 / LILYGO T-SIM7080G-S3 | Steuerung, Messschleife, Tasks, Anzeige und Speicherung |
| AXP2101 | Spannungsversorgung, Akku-, USB- und Ladestatuserfassung |
| SCD41 | CO2, Kammer-/Umgebungstemperatur und relative Luftfeuchte |
| Bosch BME280 | Umgebungstemperatur, relative Luftfeuchte und Luftdruck |
| Aideepen 6 Bodenfeuchtesensor | Volumetrische Bodenfeuchte beziehungsweise kapazitive Feuchteinformation |
| DS18B20 | Bodentemperatur |
| Adafruit LIS3DH | Beschleunigung, Neigung und Erkennung eines Umkippens beziehungsweise Umwerfens |
| TCA9548A | Umschaltung zwischen Touchcontroller und SCD41 |
| FT6336U | Touch-Erkennung und Display-Wake |
| ST7796S | Farb-LCD 480 x 320 Pixel |
| microSD über SD_MMC | Messdaten und Betriebsereignisse |
| SIM7080G | GNSS-Zeit und -Position |
| WLAN | NTP-Zeit und XTRA-Hilfsdaten |

## Hardwareanschlüsse

| Funktion | Anschluss |
| --- | --- |
| PMU-I2C | SDA GPIO15, SCL GPIO7 |
| Externer I2C-Bus | SDA GPIO43, SCL GPIO44, Adresse des Multiplexers 0x70 |
| SCD41 | Multiplexerkanal 1, Adresse 0x62 |
| FT6336U Touch | Multiplexerkanal 0, Adresse 0x38 |
| SD_MMC 1-Bit | CLK GPIO38, CMD GPIO39, DATA GPIO40 |
| SIM7080G Serial1 | ESP-RX GPIO4, ESP-TX GPIO5, PWRKEY GPIO41 |
| LCD ST7796S | MOSI GPIO11, SCLK GPIO12, CS GPIO10, DC GPIO9, RST GPIO18, BL GPIO8 |
| BOOT-Taste | GPIO0 |

Die Spannungsversorgungen werden über den AXP2101 geführt:

- DC1 3,3 V: Hauptsystem und LCD
- ALDO3 3,3 V: interner SD-Slot
- BLDO1 3,3 V: Modem-Pegelversorgung
- DC3 3,0 V: SIM7080G-Modem
- BLDO2 3,3 V: GNSS-Antenne, nur während GNSS-Abfragen

## Firmwarestruktur

### [src/main.cpp](../src/main.cpp)

Enthält die komplette Betriebslogik:

- AXP2101-Initialisierung und PMU-Telemetrie
- LCD-, Touch- und Boot-Tastenbedienung
- SCD41-Messung und Wiederanmeldung
- I2C-Multiplexersteuerung und Bus-Wiederherstellung
- SD-Mount, CSV-Puffer und gebündelte Schreibzugriffe
- WLAN/NTP-, RTC-, GNSS- und Modemuhrzeit
- stündliche GNSS-Positionssuche
- Unterspannungsmodus
- Watchdog und Diagnosen

### [src/XtraAssistance.cpp](../src/XtraAssistance.cpp)

Implementiert den WLAN-basierten XTRA-Hilfsdatendienst:

- Mehrere konfigurierte WLAN-Profile
- NTP-Abgleich und Hintergrundsynchronisation
- Download der XTRA-Datei über den ESP32-WLAN-Stack
- Cache in internem LittleFS
- Import in das SIM7080G-Modem
- Wiederholungs- und Altersprüfungen

### Weitere Dateien

| Datei | Zweck |
| --- | --- |
| [include/TimeUtils.h](../include/TimeUtils.h) | Reine UTC-/Unix-Sekunden-Umrechnung für native Tests |
| [include/XtraAssistance.h](../include/XtraAssistance.h) | Schnittstelle des XTRA-Moduls |
| [include/GoetheBootImage.h](../include/GoetheBootImage.h) | Eingebettetes Startbild |
| [include/wifi_credentials.example.h](../include/wifi_credentials.example.h) | WLAN-Konfigurationsvorlage |
| [platformio.ini](../platformio.ini) | PlatformIO-Umgebungen und Bibliotheken |
| [test/test_native/test_time_utils.cpp](../test/test_native/test_time_utils.cpp) | Native Zeiteinheitstests |
| [docs/moorsensor_gehaeuse.scad](moorsensor_gehaeuse.scad) | Parametrisches Gehäusemodell |

## Startablauf

1. CPU auf 80 MHz einstellen und den CSV-Puffer anlegen.
2. AXP2101, Spannungsversorgung und LCD initialisieren.
3. RTC-Zeit prüfen oder vorläufig auf die Kompilierzeit setzen.
4. Konfigurierte WLAN-Profile versuchen und NTP synchronisieren.
5. Bei fehlender externer Synchronisation GNSS oder Modemuhr prüfen.
6. Interne SD-Karte mounten und `/moordaten_v4.csv` prüfen oder erstellen.
7. FT6336U auf Multiplexerkanal 0 suchen.
8. SCD41 auf Kanal 1 starten und die Messkommunikation herstellen.
9. XTRA-Hintergrunddienst und stündlichen GNSS-Task starten.
10. Task-Watchdog nach dem blockierenden Systemstart aktivieren.

Die feste deutsche Zeitzone lautet `CET-1CEST,M3.5.0,M10.5.0/3`.

## Zeitquellen

Die Zeitquellen werden in folgender Reihenfolge berücksichtigt:

1. Gespeicherte RTC-Zeit, bestätigt durch NTP oder GNSS
2. WLAN/NTP
3. GNSS-UTC
4. Unbestätigte Modemuhr
5. Kompilierzeit als geschätzte letzte Möglichkeit

Nur NTP und GNSS gelten als bestätigt. Der Modem-NITZ-Zeitstand wird als `Unverified` gekennzeichnet, die Kompilierzeit als `Estimated`.

## Mess- und Sensorbetrieb

Der SCD41 wird standardmäßig im normalen 5-Sekunden-Modus betrieben. Die optionale Low-Power-Messung alle 30 Sekunden ist standardmäßig deaktiviert.

Die automatische Selbstkalibrierung des SCD41 ist standardmäßig deaktiviert. In einer geschlossenen Bodenkammer könnte der Sensor regelmäßig einen hohen Referenzwert von ca. 400 ppm als Frischluft annehmen. Eine Deaktivierung reduziert dieses Risiko, kann aber zu langsamerem Sensor-Drift führen. Ein Frischluftvergleich bleibt sinnvoll.

Bei Kommunikationsproblemen:

- werden Wiederanmeldungen begrenzt
- wird nach mehreren Fehlern eine I2C-Bus-Wiederherstellung versucht
- wird nach zwei Stunden kontinuierlichem Sensorausfall ein Neustart ausgelöst
- werden Fehler und Wiederherstellung in der CSV protokolliert

Der SCD41 misst über den TCA9548A-Kanal 1. Die Messung und Speicherung laufen unabhängig vom GPS-Task weiter.

### Weitere Sensoren

- Der **Bosch BME280** erfasst Temperatur, relative Luftfeuchte und Luftdruck. Die Werte dienen der Einordnung der Umgebungsbedingungen und koennen zur raeumlichen Luftdruck- beziehungsweise Hoehenkorrektur des SCD41 verwendet werden.
- Der **Aideepen 6 Bodenfeuchtesensor** misst die Bodenfeuchte nahe der Kammer. Die konkrete Sensorschnittstelle, Kalibrierung und die Umrechnung in Prozent sind an der realen Einbausituation zu pruefen.
- Der **DS18B20** misst die Bodentemperatur und ermoeglicht einen Vergleich mit Kammer- und Umgebungstemperatur.
- Der **Adafruit LIS3DH** dient als Beschleunigungs-/Neigungssensor. Bei Erkennung eines Umkippens oder Umwerfens soll der SIM7080G eine Warnmeldung per Mobilfunk ausgeben. Ein definierter Neigungswinkel und eine Ueberpruefung auf Fehlalarme werden durch Sensorabgleich festgelegt.

Die Boden- und Umgebungssensoren erweitern die reine CO2-Konzentrationsmessung um wesentliche Kontextdaten. Bodenfeuchte-, Bodentemperatur-, BME280- und LIS3DH-Werte werden als geplante Erweiterung beziehungsweise angenommene Hardwareausstattung behandelt, solange ihre Einbindung in Firmware und CSV noch nicht dokumentiert oder bestaetigt ist.

## SD-Aufzeichnung

### CSV-Datei

Die aktive Datei ist:

```text
/moordaten_v4.csv
```

Bestehende `/moordaten_v3.csv`-Dateien bleiben unverändert.

Die Kopfzeile lautet:

```text
Timestamp,TimeSource,TimeQuality,Uptime(s),CO2(ppm),Temperatur(C),Feuchtigkeit(%),Akku(mV),Akku(%),BatteryQuality,USB_Present,USB(mV),BatteryCharging,Event
```

Eine normale Messzeile besitzt `Measurement` in der letzten Spalte. Ereigniszeilen enthalten Zeit-, Betriebs- und Laufzeitdaten, aber keine Messwerte.

### Pufferung

- Bis zu 1024 Zeilen im PSRAM
- Fallback auf 48 Zeilen im internen RAM
- Gebündelte Ausgabe alle 30 Sekunden oder ab 16 Zeilen
- Sofortiges Schreiben im Unterspannungsmodus
- Weiteres Pufferhalten bei fehlender oder gezogener Karte
- Verwerfen der ältesten Zeile bei vollständigem Puffer
- Wiederholung beim Wiederanstecken der Karte

Nach einem unbestätigten Schreib-/Flush-Fehler können einzelne Zeilen doppelt auftreten. Das Pufferverhalten soll Datenverluste vermeiden, kann bei vollständigem Stromverlust aber bis zu einen Sammelzyklus verlieren.

## BOOT-Taste

### Kurz drücken und loslassen

- Gepufferte CSV-Zeilen werden zuerst geflusht.
- Die SD-Karte wird sicher getrennt.
- Für 20 Sekunden werden keine neuen SD-Schreibversuche durchgeführt.
- Die Karte kann danach entnommen oder gewechselt werden.

### Zwei Sekunden halten

- Wechselt der Kammermarker zwischen `CHAMBER_CLOSED` und `CHAMBER_OPEN`.
- Schreibt den entsprechenden Ereigniseintrag ins CSV.
- Markiert ausschließlich einen manuellen Zeitpunkt, keinen gemessen oder automatisch bestimmten Kammerzustand.

## Anzeige

Die Anzeige zeigt:

- Uhrzeit und Datum
- Zeitquelle und Zeitqualität
- CO2, Temperatur und Luftfeuchte
- Akku- und USB-Telemetrie
- SD-Status
- letzte GNSS-Position und Fix-Alter
- laufenden GNSS-Suchstatus
- manuellen Kammermarker
- drei rollende Diagramme für zehn Minuten Verlauf

Die Diagramme enthalten 128 Verlaufspunkte. Neue Messwerte werden alle 5 Sekunden beziehungsweise alle 30 Sekunden im Low-Power-Modus erwartet.

### Touch und Sleep

Der FT6336U wird alle 30 Sekunden neu gesucht, falls er nicht gefunden wird oder ausfällt. Touch-Down und Release werden seriell protokolliert.

Nach fünf Minuten ohne Touch:

- wird die ST7796S-Panelbeleuchtung ausgeschaltet
- wird das Display in den Sleep-Modus versetzt
- läuft die Sensor-, SD- und Touchlogik weiter

Ein weiterer Touch weckt die Anzeige und zeichnet die Liveansicht neu.

## GNSS und XTRA

Die erste Positionssuche beginnt etwa 60 Sekunden nach dem Systemstart. Danach läuft sie stündlich. Die maximale GNSS-Suche beträgt 30 Sekunden.

Die Suche:

- deaktiviert Mobilfunk mit `CFUN=0`
- verwendet eine separate 3,3-V-Antennenversorgung
- verwirft Positionen mit HDOP über 5
- behält die bestehende Uhrzeit und Zeitquelle bei
- behält die vorherige Position samt ursprünglichem Alter bei, wenn kein neuer Fix kommt
- schaltet das Modem und die GNSS-Antenne nach Fix oder Timeout ab

Mit bestätigter Uhrzeit kann ein GNSS-Abgleich den Zeitunterschied messen und als `GNSS_TIME_DRIFT_<±s>S` protokollieren. Die Uhr wird dabei nicht verändert.

XTRA wird ausschließlich über ESP32-WLAN geladen:

- Cache-Aktualisierung ab 24 Stunden
- Importabweisung ab 72 Stunden
- Importziel `/customer/Xtra3.bin`, CFS-Index 3
- Übertragungsblöcke zu 2048 Bytes
- Download nur über Klartext-HTTP

Der Klartext-Download ist nicht kryptografisch authentifiziert. Größen-, Typ- und Alterprüfung ersetzen keine TLS-Sicherheit.

## Energieverwaltung

Der Standardtakt beträgt 80 MHz. Bei niedriger Akkuspannung wird ein Unterspannungsmodus aktiviert:

- Eingangsschwelle: 3400 mV
- Ausschalt-/Hysterese-Schwelle: 3600 mV
- Wirksam nach drei bestätigten Messungen alle 10 Sekunden
- nur ohne USB-Verbindung
- Display-Timeout 30 statt 300 Sekunden
- keine stündliche GNSS-Suche
- sofortige CSV-Schreibaufträge

Die Spannungsgrenzen sind Softwareannahmen und sollten gegen reale Akku-, Last- und Temperatureigenschaften geprüft werden.

## Ereignisse in der CSV

Wichtige Ereignisnamen:

| Ereignis | Bedeutung |
| --- | --- |
| `SENSOR_START_FAILED` | SCD41 konnte nicht gestartet werden |
| `SENSOR_COMMUNICATION_FAILURE` | Kommunikation war wiederholt fehlerhaft |
| `SENSOR_NO_MEASUREMENT_20S` | Kein gültiger Messwert innerhalb des Timeoutfensters |
| `SENSOR_RECOVERED` | Sensorkommunikation ist wiederhergestellt |
| `I2C_MUX_SELECT_FAILED` | Multiplexerkanal für den SCD41 nicht erreichbar |
| `I2C_BUS_RECOVERY_OK` | I2C-Bus-Signale wurden freigegeben |
| `I2C_BUS_RECOVERY_BUS_STILL_LOW` | Bus bleibt nach Entstörung auf Low |
| `CHAMBER_CLOSED` / `CHAMBER_OPEN` | Manueller BOOT-Tastenmarker |
| `LOW_BATTERY_MODE_ON_<mV>` | Unterspannungsmodus aktiviert |
| `LOW_BATTERY_MODE_OFF_<mV>` | Unterspannungsmodus beendet |
| `TIME_SYNC_NTP_FROM_<Quelle>` | Hintergrund-NTP hat die Uhr geändert |
| `GNSS_TIME_DRIFT_<±s>S` | Gemessene Abweichung zur GNSS-Uhr |
| `LOW_HEAP_MIN_<B>B` | Freier Heap unterschritt den Grenzwert |
| `RESTART_AFTER_SENSOR_OUTAGE` | Geplanter Neustart nach zwei Stunden Ausfall |
| `CSV_BUFFER_OVERFLOW_<n>_LINES_LOST` | Anzahl verworfener Pufferzeilen |

## Diagnose

Alle zehn Minuten werden in den seriellen Monitor ausgegeben:

- freier und minimaler Heap
- freier PSRAM
- Anzahl gepufferter CSV-Zeilen
- Stackreserve des loop-Tasks
- Stackreserve des GPS-Tasks

Unterschreitet das Heap-Minimum einmalig 30 kB, wird `LOW_HEAP_MIN_<B>B` protokolliert.

## Gehäuse und Bodenkammer

Das Gehäusemodell umfasst:

- Bodenkammer und separaten Bodenring
- Elektronikrohr über dem Kammerdach
- abnehmbaren Displaydeckel und Displayrahmen
- SCD41- und BME280-Kammerpositionen
- Außenhaube und GPS-Radom
- Mast- und U-Schellenaufnahmen
- Kabeldurchführungen und Filter-/Belüftungsstellen
- druckbare Scharnierstifte und TPU-Dichtungsbereiche

Das Modell ist parametrisch und über `part_to_render` für Einzelteile oder die Gesamtmontage konfigurierbar.

Physische Druck-, Dichtheits-, Montagetoleranz- und Belüftungsprüfungen sind separate Abnahmen. Die Kammer ist ein manueller, zeitweise geschlossener Messraum; automatische Messzyklen, Pumpen, Lüftersteuerung und CO2-Flussberechnung sind nicht Bestandteil der Firmware.

## Datenanalyse und Interpretation

Für eine belastbare Moor-CO2-Flussmessung müssen mindestens festgehalten werden:

- effektives Kammerinnenvolumen
- belegte Bodenfläche
- Messintervall und geschlossener/differenzierter Messzyklus
- manuelles oder automatisches Öffnen und Lüften
- Kammer-, Boden- und Lufttemperatur
- Luftdruck und eventuelle Sensorhöhenkorrektur
- Kondensation und Sensorfeuchte
- Reaktionszeit des SCD41
- Vegetation im Messbereich
- Kalibrierung und Frischluftvergleich

Die berechneten Rohwerte aus der CSV sind Konzentrationsmessungen. Eine Flussberechnung aus Konzentrationsänderungen ist erst nach Definition der genannten Randbedingungen sinnvoll.

## Projektdateien und Entwicklung

### Standard-Build

```powershell
platformio run
```

Baut gemäß [platformio.ini](../platformio.ini) standardmäßig die Umgebung `lilygo-t-sim7080g-s3`.

### Plattform-Konfiguration

- Plattform: `espressif32 @ 6.12.0`
- Board: `esp32-s3-devkitc-1`
- Framework: Arduino
- Flash: 16 MB
- OPI-PSRAM: 8 MB
- Serielle Geschwindigkeit: 115200 Baud

### Native Tests

```powershell
platformio test -e native
```

Die Tests prüfen reine Zeitfunktionen in `include/TimeUtils.h`, unter anderem:

- Unix-Epoch-Start
- Schaltjahre
- Schalttag
- bekannte Datumswerte
- Tageszeitumrechnung
- ungültige Datumsangaben

### Geometrieprüfung

```powershell
& .\test\check_enclosure.ps1
```

Der Prüflauf verwendet OpenSCAD mit dem Manifold-Backend und prüft Einzelteile, geschlossene Netze, Druckraum, Customizer-Gruppen, Negativparameter und ausgewählte Freiräume.

### Serielle Diagnose

```powershell
platformio device monitor
```

Baudrate: 115200.

## Betrieb und Wartung

### Regelmäßige Kontrolle

- SD-Karte auf freien Speicher prüfen
- CSV-Kopfzeile und Zeitquelle kontrollieren
- Akku- und Ladestatus beobachten
- Zeitdrift und GNSS-Fixalter prüfen
- Heap-, PSRAM- und Stackdiagnosen auswerten
- Sensorfehler und Wiederanmeldungen kontrollieren
- WLAN-/NTP-Verfügbarkeit beobachten
- Blech-, Kabel- und Dichtungszustand prüfen

### Kartenwechsel

1. BOOT-Taste kurz drücken und loslassen.
2. Serial-Ausgabe auf das Ende des 20-Sekunden-Auswurfintervalls warten.
3. Karte wechseln.
4. Karte erneut einstecken.
5. Auf erneute SD-Mountmeldung und Fortsetzung des CSV-Puffers prüfen.

### Firmware-Upload

Firmware-Uploads erfolgen laut Projektentscheidung grundsätzlich nach ausdrücklicher Freigabe des Nutzers:

```powershell
platformio run -t upload
```

Kein automatischer Upload und keine Änderung der Versorgungsspannung oder Verdrahtung ohne Freigabe.

## WLAN-Konfiguration

Die lokale Konfiguration liegt in:

```text
include/wifi_credentials.local.h
```

Diese Datei ist Git-ignoriert. Die Vorlage [include/wifi_credentials.example.h](../include/wifi_credentials.example.h) enthält keine Zugangsdaten.

Mehrere Accesspoints werden innerhalb eines gemeinsamen 10-Sekunden-Budgets versucht.

## Bekannte technische Grenzen

- Die Firmwareeinbindung von BME280, Aideepen-Bodenfeuchtesensor, DS18B20 und LIS3DH ist fuer Hardwaredokumentation angenommen, aber im aktuellen Quellstand nicht vollstaendig als integrierter Messpfad bestaetigt.
- Eine Luftdruck- oder Hoehenkorrektur des SCD41 ist erst nach Einbindung und Kalibrierung des BME280 sicher festgelegt.
- Neigungsalarm und Mobilfunksicherung durch den LIS3DH benoetigen einen festgelegten Neigungsschwellenwert sowie Fehlalarm-, Melde- und Wiederholungslogik.
- Keine Strommessung der vollständigen Gerätekombination liegt in der Dokumentation vor.
- Deep-Sleep ist nicht implementiert.
- XTRA läuft über nicht authentifiziertes HTTP.
- GNSS-HDOP-Feldindex und konkrete Modemantworten können je Firmware variieren.
- Touch-Koordinaten sind noch nicht kalibriert und es gibt noch keine abgeschlossene Bedienlogik.
- Kammerzyklen und CO2-Flussberechnung sind nicht implementiert.
- Physische Dichtheit, Sensorstützenfestigkeit, Kabelabdichtung und langfristige Slicer-Toleranzen müssen am realen Aufbau bestätigt werden.

## Dokumentationsquellen

Die technische Führung erfolgt über:

- [docs/PROJEKTJOURNAL.md](PROJEKTJOURNAL.md): Entscheidungen, historische Befunde und offene Punkte
- [test/README](../test/README): Hardware- und Geometrieabnahme
- [README.md](../README.md): Kurzübersicht und Einstieg
- [.github/copilot-instructions.md](../.github/copilot-instructions.md): Projektpflege und Journalführung
