# Projektjournal: Moor-Messstation

Stand: 2026-11-01. Gemeinsames Arbeitsprotokoll fuer Entwicklung, Debugging und Dokumentation.

## Zweck und Pflege

Dieses Journal fasst Ergebnisse und Entscheidungen zusammen; es ist kein woertliches Chatarchiv. Der erste Stand wurde aus dem bisherigen Gespraech, der Projektkonfiguration und den vorhandenen Pruefhinweisen rekonstruiert. Fruehere Einzelschritte sind nicht verlaesslich datierbar und werden deshalb nicht nachtraeglich mit erfundenen Daten versehen.

- Vor relevanten Arbeiten aktuellen Stand, Entscheidungen und offene Punkte lesen.
- Nach relevanten Arbeiten betroffene Abschnitte aktualisieren und unten einen datierten Verlaufseintrag ergaenzen.
- Neue Testergebnisse mit Testbedingungen und Herkunft festhalten: Build, Upload, Nutzerbeobachtung oder eigene Hardwarepruefung.
- Keine Zugangsdaten oder unbereinigten Rohprotokolle ablegen. Fuer Debugging nur erforderliche, bereinigte Ausschnitte festhalten.
- Quellcode beschreibt das implementierte Verhalten; historische Beobachtungen sind keine Garantie fuer die aktuelle Firmware.

## Ziel und Rahmen

Autonome, perspektivisch solarbetriebene Umwelt-Messstation mit CO2-, Temperatur- und Feuchtemessung, SD-Aufzeichnung, genauer Uhrzeit und lokaler Anzeige. Strombedarf ist relevant; Display-Stromsparfunktionen folgen, sobald die benoetigten Teile vorhanden sind.

Der Nutzer uebernimmt normalerweise Firmware-Uploads. Keine automatischen Uploads oder Aenderungen an der Verdrahtung ohne Freigabe. Touchbedienung und I2C-Multiplexer sind noch nicht implementiert.

## Orientierung im Projekt

| Datei | Aufgabe |
| --- | --- |
| [platformio.ini](../platformio.ini) | Board, Framework, Buildflags und Bibliotheken |
| [src/main.cpp](../src/main.cpp) | PMU, Sensor, SD, Zeitquellen, GNSS und LCD |
| [include/TimeUtils.h](../include/TimeUtils.h) | Reine Zeitfunktionen (UTC nach Unix-Sekunden), auch fuer native Tests |
| [test/test_native/test_time_utils.cpp](../test/test_native/test_time_utils.cpp) | Native Unit-Tests fuer TimeUtils.h (`platformio test -e native`) |
| [src/XtraAssistance.cpp](../src/XtraAssistance.cpp) | WLAN-exklusiver XTRA-Download, Flash-Cache und Modemimport |
| [include/XtraAssistance.h](../include/XtraAssistance.h) | Schnittstelle des XTRA-Dienstes |
| [include/wifi_credentials.example.h](../include/wifi_credentials.example.h) | Vorlage fuer lokale WLAN-Profile; echte Profile liegen in der ignorierten `include/wifi_credentials.local.h` |
| [include/GoetheBootImage.h](../include/GoetheBootImage.h) | Eingebettetes RGB565-Startbild in Graustufen |
| [docs/moorsensor_gehaeuse.scad](moorsensor_gehaeuse.scad) | Parametrischer erster Gehaeuseentwurf fuer OpenSCAD |
| [test/README](../test/README) | Manuelle Hardware-Abnahme fuer XTRA und GPS |
| [test/check_enclosure.ps1](../test/check_enclosure.ps1) | OpenSCAD-Render-, Druckraum- und STL-Netzpruefung |
| [.github/copilot-instructions.md](../.github/copilot-instructions.md) | Projektweite Anweisung zur Nutzung und Pflege dieses Journals |

## Hardware und Verdrahtung

Board: LILYGO T-SIM7080G-S3 mit ESP32-S3, AXP2101 und SIM7080G, 16 MB Flash und 8 MB OPI-PSRAM. Keine Kamera angeschlossen.

| Funktion | Anschluss / Einstellung |
| --- | --- |
| PMU, interner I2C-Bus | SDA GPIO15, SCL GPIO7 |
| TCA9548A, externer Wire1-Bus | Upstream SDA GPIO43 = TXD, SCL GPIO44 = RXD; Adresse 0x70; Versorgung 3,3 V |
| SCD41 | TCA9548A Kanal 1; I2C-Adresse 0x62; Firmware waehlt Kanal vor Sensorzugriff |
| Interne SD_MMC-Karte | CLK GPIO38, CMD GPIO39, DATA GPIO40; 1-Bit-Modus |
| SIM7080G, Serial1 | ESP-RX GPIO4, ESP-TX GPIO5; 115200 Baud; PWRKEY GPIO41 |
| BOOT-Taste | GPIO0; kurz (beim Loslassen): sicheres SD-Auswerfen mit 20 Sekunden Pause; lang (ab 2 Sekunden): Kammer-Marker ZU/AUF im CSV |
| LCD | Waveshare SKU29318, ST7796S, SPI; Querformat 480 x 320 |
| LCD-Signale | MOSI IO11, SCLK IO12, CS IO10, DC IO9, RST IO18, BL IO8 |
| LCD-Versorgung | VCC an DC1, GND an GND; zusaetzlicher 3V3-Anschluss offen |
| LCD-Zusatzanschluesse | MISO unbenutzt; SD_CS an DC1, da Display-SD-Slot unbenutzt |
| Touch | FT6336U, I2C-Adresse 0x38, TCA9548A-Kanal 0; Registertreiber, Touch-Down/Release und Display-Wake implementiert; Koordinatenkalibrierung offen |

Versorgung ueber AXP2101:

- DC1: 3,3 V fuer Hauptsystem/LCD; nicht zur Spannungsoptimierung veraendern.
- ALDO3: 3,3 V fuer internen SD-Slot.
- BLDO1: 3,3 V fuer Modem-Pegelwandler; muss fuer Modemkommunikation eingeschaltet bleiben.
- DC3: 3,0 V fuer das Modem gemaess bisheriger Firmware.
- BLDO2: 3,3 V fuer GNSS-Antenne, nur waehrend der GNSS-Abfrage eingeschaltet.
- Ladeeinstellung: 500 mA und 4,2 V; TS-Pruefung deaktiviert, da kein passender Temperaturfuehler angeschlossen ist.

Bei Hardwarebesprechungen die aufgedruckten Pinbezeichnungen verwenden. DC5/VSYS sind kein Ersatz fuer die 3,3-V-LCD-Versorgung. Konkrete Werte sind Dokumentation, keine Freigabe fuer Verdrahtungsaenderungen.

## Implementierter Stand

### Messung und Speicherung

- SCD41 misst periodisch CO2, Temperatur und relative Feuchte; gueltige Werte kommen typischerweise etwa alle fuenf Sekunden. Optionaler Low-Power-Modus (30 s) ist per Konstante `SCD41_LOW_POWER_MODE` vorbereitet, standardmaessig aus (fuer Kammermessungen zu grob).
- SCD41-Selbstkalibrierung (ASC) wird bei jedem Sensorstart ueber `SCD41_AUTO_SELF_CALIBRATION` gesetzt und zurueckgelesen; Standard: **aus** (Entscheidung 2026-11-09). Grund: ASC nimmt regelmaessig ca. 400 ppm als Referenz an, was in einer meist geschlossenen Bodenkammer die Werte schleichend verfaelschen wuerde. Ohne ASC driftet der Sensor langsam; ein Frischluftvergleich bleibt eine offene Aufgabe. Die Einstellung wird nur im Sensor-RAM gesetzt (kein EEPROM-Verschleiss).
- SCD41-Zugriffe laufen ueber den TCA9548A an `Wire1`; die Firmware waehlt Kanal 1 vor Start und Messabfragen aus. Kanal 0 ist fuer den Touch-Controller reserviert.
- FT6336U wird auf Kanal 0 anhand FocalTech Vendor-/Chip-ID erkannt; Polling alle 50 ms meldet Touch-Down samt Rohkoordinaten und Release im seriellen Monitor. Noch keine Bildschirmaktionen oder Koordinatentransformation.
- Display geht nach fuenf Minuten ohne Touch mit ST7796-Sleep-Befehl und Backlight-aus in Sleep; Touch-Wake zeichnet die Liveansicht neu und setzt den Timer zurueck. Sensor, SD und Touch-Polling laufen weiter.
- Kommunikation wird etwa sekundenweise geprueft. Drei Fehler oder 20 Sekunden ohne gueltigen Messwert (im Low-Power-Modus das Vierfache des Messintervalls) fuehren zur Wiederanmeldung; erneuter Startversuch fruehestens 30 Sekunden nach dem Ausfall bzw. dem letzten Startversuch.
- I2C-Bus-Entstoerung (`recoverI2cBus`): Nach zwei erfolglosen Wiederanmeldungen gibt die Firmware bis zu neun SCL-Takte plus STOP-Bedingung auf Wire1 aus und startet Wire1 neu; Ereigniszeile `I2C_BUS_RECOVERY_OK` bzw. `I2C_BUS_RECOVERY_BUS_STILL_LOW`. Setzt Pull-ups am Breakout voraus (angenommen, nicht geprueft).
- Geplanter Neustart: Ist der Sensor ueber zwei Stunden ununterbrochen ausgefallen, schreibt die Firmware `RESTART_AFTER_SENSOR_OUTAGE`, leert den CSV-Puffer und startet neu. Bei dauerhaftem Hardwaredefekt fuehrt das etwa alle zwei Stunden zu einem Neustart.
- Task-Watchdog: Die Hauptschleife meldet sich am Task-Watchdog an (60 s Frist, Panic mit Neustart), erst nach dem blockierenden Systemstart. Die Frist gilt auch fuer den Idle-Task von Core 0.
- CSV-Aufzeichnung in `/moordaten_v3.csv` auf der internen SD-Karte, einschliesslich Zeitquelle/-qualitaet, Laufzeit, Batterie- und USB-Telemetrie.
- Neue Aufzeichnungen verwenden `/moordaten_v4.csv` mit zusaetzlicher `Event`-Spalte. Sensorstartfehler, Kommunikationsausfall, ausbleibende Messwerte und Wiederherstellung werden als Ereigniszeilen mit Zeitquelle/-qualitaet protokolliert; vorhandene v3-Dateien bleiben unveraendert. Ein noch fehlendes v4-CSV wird vor dem Leseversuch erkannt und ohne erwartete VFS-Fehlermeldung angelegt.
- SD-Hotplug, Kopfzeilenpruefung, vollstaendige Schreibpruefung und Wiederanlauf sind implementiert. Erneuter Mountversuch bei fehlender Karte etwa alle zehn Sekunden.
- CSV-Puffer: Messzeilen und Ereignisse landen zuerst in einem Ringpuffer (1024 Zeilen im PSRAM, 48 im internen RAM, falls kein PSRAM) und werden gebuendelt geschrieben: alle 30 Sekunden oder ab 16 Zeilen, im Unterspannungsmodus sofort. Fehlt die SD-Karte, bleiben die Zeilen erhalten und werden nach dem Wiedereinstecken nachgeschrieben (vorher gingen Messwerte verloren, nur 8 Ereignisse wurden gepuffert). Zeilen werden erst nach erfolgreichem Schreiben aus dem Puffer entfernt; nach einem Schreibfehler koennen deshalb einzelne Zeilen doppelt in der Datei stehen. Ist der Puffer voll, wird die aelteste Zeile verworfen und spaeter `CSV_BUFFER_OVERFLOW_<n>_LINES_LOST` gemeldet. Der Puffer ist fluechtig: bei Stromausfall gehen bis zu 30 Sekunden Daten verloren (vorher hoechstens eine Zeile).
- BOOT kurz gedrueckt (Ausloesung beim Loslassen, vorher beim Druecken): schreibt zuerst den Puffer und wirft die SD sicher aus, 20 Sekunden Schreibpause. BOOT lang gedrueckt (ab 2 Sekunden): schaltet den Kammer-Marker zwischen ZU und AUF um und schreibt `CHAMBER_CLOSED` bzw. `CHAMBER_OPEN` als Ereigniszeile; die Anzeige zeigt den Marker neben dem Titel. Der Marker ist ein Zeitstempel, kein gemessener Kammerzustand; die CSV-Spalten bleiben unveraendert. SD-Aufzeichnung ist weiterhin an gueltige Sensormessungen gebunden.
- Weitere Ereigniszeilen: `LOW_BATTERY_MODE_ON_<mV>`/`..._OFF_<mV>`, `TIME_SYNC_NTP_FROM_<Quelle>`, `GNSS_TIME_DRIFT_<+-s>S`, `LOW_HEAP_MIN_<B>B`, `I2C_BUS_RECOVERY_*`, `RESTART_AFTER_SENSOR_OUTAGE`.
- Unterspannungsmodus (nur Software, Schwellen 3400 mV ein / 3600 mV aus, drei Messungen im 10-s-Takt, nur ohne USB): Display schaltet nach 30 s statt 5 min ab, stuendliche GNSS-Suche entfaellt, CSV wird sofort geschrieben. Die Schwellen sind Annahmen und nicht an der realen Akku-/Lastkurve geprueft.
- Energiesparen: CPU-Takt 80 MHz (`CPU_FREQUENCY_MHZ`, nicht gemessen), Hauptschleife 20 ms statt 10 ms. Eine Strommessung steht weiter aus.
- Diagnose alle zehn Minuten im seriellen Monitor: freier Heap und Minimum, PSRAM, Pufferfuellstand, Stack-Reserve von loop und GPS-Task. Faellt das Heap-Minimum unter 30 kB, wird einmalig `LOW_HEAP_MIN_...` ins CSV geschrieben.
- Touch: Wird der FT6336U beim Start nicht gefunden oder faellt er aus (20 aufeinanderfolgende Lesefehler), sucht die Firmware alle 30 Sekunden neu. Solange kein Touch funktioniert, geht das Display nicht in den Sleep (es liesse sich sonst nicht wecken). Fehlermeldungen erscheinen je Fehlerart nur einmal pro Fehlerphase.
- USB-Anwesenheit, Spannung und Ladestatus werden erfasst; USB-Strom und -Leistung werden mit der vorhandenen Hardware nicht gemessen.

### Zeit und WLAN

- Zeitzone Deutschland: `CET-1CEST,M3.5.0,M10.5.0/3`.
- Reihenfolge beim Start: bestaetigte erhaltene RTC-Zeit, WLAN/NTP, GNSS, unbestaetigte Modemuhr; Kompilierzeit als Schaetzung.
- WLAN-Verbindungsfrist: zehn Sekunden. NTP hat danach eine separate Wartezeit von bis zu zehn Sekunden.
- WLAN-Profile werden aus `include/wifi_credentials.local.h` geladen, das Git ignoriert; mehrere Accesspoints werden innerhalb des gemeinsamen Zehn-Sekunden-Verbindungsbudgets nacheinander versucht. Die Beispielvorlage enthaelt keine Zugangsdaten.
- Nur NTP und GNSS gelten als bestaetigte Zeitquellen; eine plausible Jahreszahl oder die Modemuhr allein reicht nicht aus. CSV markiert bestaetigte Zeit unabhaengig vom Synchronisationszeitpunkt als `Synced`.
- Hintergrund-NTP des XTRA-Dienstes kann spaeter die Uhrzeit und die ausgewiesene Zeitquelle aktualisieren. Die deutsche Zeitzone muss erhalten bleiben. Jede solche Synchronisation erzeugt `TIME_SYNC_NTP_FROM_<alte Quelle>`; der Zeitstempel dieser Zeile gehoert bereits zur neuen Uhrzeit, ein Zeitsprung in den Zeilen davor ist also moeglich.
- UTC-Umrechnung ohne `TZ`-Umschaltung (`utcToEpoch` in include/TimeUtils.h), damit der GPS-Task die Zeitzone nicht kurzzeitig veraendert, waehrend loop() CSV-Zeitstempel bildet. Durch native Unit-Tests abgedeckt, aber noch nicht ausgefuehrt.
- Zeitdrift: Die stuendliche GNSS-Suche vergleicht bei bestaetigter Systemzeit die GNSS-UTC mit der Systemuhr und schreibt `GNSS_TIME_DRIFT_<+-s>S` ins CSV. Die Uhr wird dabei nie gestellt. Genauigkeit etwa +/- 2 s (ganze Sekunden, Abfragelatenz).
- SNTP-Erfolg innerhalb der Pollschleife in einer lokalen booleschen Variable festhalten, nicht durch eine zweite Statusabfrage voraussetzen.

### GNSS und XTRA

- Falls beim Start noch keine Position vorliegt, beginnt die erste Positionssuche eine Minute nach dem Systemstart im Hintergrund; danach folgt sie stuendlich. Ein fehlender Fix blockiert den Start nicht. Die Satellitensuche endet beim gueltigen Fix oder nach maximal 30 Sekunden; Modemstart, Hilfsdatenimport und Abschalten kosten zusaetzlich Zeit.
- Stuendliche Suche laeuft in `gpsRefreshTask`. Die Hauptschleife verarbeitet PMU-Schaltauftraege und neue Fixes per Queue, damit Messungen und SD-Aufzeichnung weiterlaufen koennen.
- Periodische Positionsabfragen veraendern weder Systemuhr noch Zeitquelle. Bei Fehlschlag bleibt die bisherige Position mitsamt urspruenglichem Alter erhalten.
- Fixqualitaet: Positionen mit HDOP > 5 werden verworfen (beim Zeitabgleich im Start > 20). Fehlt das HDOP-Feld in der Modemantwort, wird die Position nicht verworfen. Feldindex 10 laut SIM7080G-Dokumentation aus dem Gedaechtnis, nicht an echten Modemantworten geprueft.
- GNSS-Suche ohne SIM; Mobilfunk wird dafuer mit `CFUN=0` deaktiviert. Modem und Antennenversorgung werden danach abgeschaltet.
- XTRA-Download ausschliesslich ueber ESP32-WLAN, niemals ueber Modem-HTTP/PDP. Aktualisierung ab 24 Stunden Cache-Alter; bei fehlender Verbindung erneuter Versuch fruehestens nach einer Stunde.
- Cache im internen LittleFS, nicht auf SD. Import lehnt Cache ab 72 Stunden Alter ab und benoetigt eine bestaetigte UTC-Uhrzeit. Das Modem prueft zusaetzlich die eingebettete XTRA-Gueltigkeit.
- Bei LittleFS-Mountfehler wird die interne Dateisystempartition initialisiert/formatiert. Dort keine fremden Dateisystemdaten ablegen. Die SD-Karte wird dabei nicht formatiert.
- Importziel im Modem: `/customer/Xtra3.bin`, CFS-Index 3; 2048-Byte-Bloecke, anschliessend Groessenpruefung, `CGNSCPY` und `CGNSXTRA`.
- Neue Hintergrunddownloads werden beim naechsten GNSS-Start eingespielt. Ohne verwertbare Hilfsdaten bleibt normale GNSS-Suche vorgesehen.
- Herstellerquelle: `http://iot2.xtracloud.net/xtra3gr_72h.bin`. Klartext-HTTP, keine kryptografische Authentizitaet; Laengen-/Typpruefung ersetzt kein TLS.

### Anzeige

- Arduino_GFX 1.5.0; ST7796S mit 10 MHz SPI.
- Goethe-Portraet einmalig fuer drei Sekunden beim Start, fest eingebettet, 247 x 320 Pixel, unverzerrt mit schwarzen Seitenraendern; danach Startprotokoll und Liveansicht.
- Titel: Umwelt-Messstation; Uhrzeit und Datum im Kopf, Zeitquelle unten rechts, zusammengefasster SD-Status unten links.
- Livewerte und drei rollende Diagramme mit festem Zehn-Minuten-Fenster; 128 Historieneintraege.
- GPS unten links oberhalb der Statuszeile: letzter gueltiger Breiten-/Laengengrad mit fuenf Nachkommastellen und Fix-Alter, waehrend der Suche Suchstatus. Kein kontinuierliches Tracking.
- Displaybeleuchtung derzeit dauerhaft eingeschaltet. Stromsparbedienung ist geplant, nicht umgesetzt.

## Gehaeuseentwurf

- Neuer parametrischer OpenSCAD-Entwurf in `docs/moorsensor_gehaeuse.scad`; `part_to_render` waehlt Assembly oder einzelne Druckteile. Unabhaengige `show_*`-Customizer-Schalter blenden Baugruppen einzeln ein/aus. Hardware-Keepouts sind Vorschauobjekte und nicht in STL-Exporten enthalten.
- Nutzerangaben: LILYGO-Gesamthuelle 36,96 x 110,61 x 22,86 mm; Waveshare-Display SKU 29318, Modul 92,44 x 61,00 mm, Platine 83,44 x 55,16 mm, Tiefe 10,31 mm; SCD41-Breakout etwa 22 x 13 x 8 mm; BME280-Breakout 13 x 10 x 3,5 mm; kapazitiver Bodenfeuchtesensor 98 x 23 mm; GPS-Patch 27 x 27 x 6,7 mm; LTE-Flexantenne 110 x 20 x 0,2 mm.
- Parametrisierte Entwurfsannahmen: unten offene Bodenkammer 180 mm innen / 90 mm hoch mit 220-mm-Flansch; separater Bodenring mit 35 mm Einstecktiefe, 8-mm-Zentrierstutzen und 173,1 mm Innenweite. Elektronikrohr 64 mm aussen / 58 mm innen und 145 mm hoch auf dem Kammerdach, mit 80 x 4 mm Aussenfussflansch und vier von aussen zugaenglichen M3-Bohrungen auf Radius 36 mm. Deckelbefestigung mit zwei abgestuetzten M3-Aussenlaschen bei X=+/-38 mm, 10-mm-Domdurchmesser. Displaypod jetzt 112 x 26 x 80 mm mit abnehmbarer Rueckplatte/Rohradapter, Klappe und 2,2-mm-Scharnierbohrung. Getrennter Elektronikdeckel, belueftete Aussenhaube und Radom; rueckseitige U-Schellenaufnahme mit verstaerkten ebenen Auflagen.
- Bodenfeuchtesensor-Dicke, DS18B20-Fuehler-/Kabelmasse, LIS3DH-Platinenrevision und Mastdurchmesser fehlen noch. Der U-Buegelplan ist mit A=23 mm, B=29 mm und D2=5,2 mm nicht eindeutig; Aufnahme-Langloecher und Abstand bleiben anpassbar.
- Der Entwurf ist nicht als wasserdicht oder passgenau am realen Aufbau bestaetigt. ASA/PETG, Dichtungen, Schrauben, Kabeldurchfuehrungen und Antennenabstimmung muessen am Druck und Geraet praktisch geprueft werden.
- Historische Quellcodebefunde vom 2026-10-31 wurden im anschliessenden Umbau behoben: Restwand im Displayfenster, negative Rundungsabmessung der Klappe, getrennte Griffleiste, fehlender Display-Kabelweg und Druckausrichtung. Rundung jetzt mit `hull()`, Klappe als extrudierte Rundkontur; Displaystuetzen verbunden und Rueckplatte als Servicezugang ergaenzt. Fruehere manifold-Ausgaben allein belegten keine montierbare Geometrie.
- Messziel am 2026-10-31 konkretisiert: SCD41 soll im Moorgebiet bodennah die CO2-Aufnahme und -Abgabe des Moors untersuchen, nicht nur Umgebungsluft messen. Die bisherige belueftete Haube ist keine Flussmesskammer. Konzentration allein belegt keinen Fluss; erforderlich sind ein definiertes Messvolumen, Bodenflaeche und zeitlicher Konzentrationsverlauf sowie Temperatur-/Druckberuecksichtigung.
- Nutzerentscheidung 2026-10-31: moeglichst selbst drucken, nur notwendige Teile zukaufen; Lichtdurchlaessigkeit fuer das Schulprojekt nicht konstruktiv optimieren, transparentes Druckmaterial selbst waehlen. Gedrucktes Transparentmaterial garantiert keine Photosynthese-taugliche Lichttransmission; Aussagen ueber Nettoaufnahme bleiben entsprechend eingeschraenkt.
- Einfacher manueller Kammerbetrieb konstruktiv vorbereitet: abnehmbare Haube, 18-mm-Dachoeffnung und druckbarer Stopfen, keine Antriebe. SCD41/Kammer-BME280 mit Kabelbinderplaetzen auf dem druckbaren Traeger, Aussen-BME280 auf dem oberen Deckel. Bodenfuehler innerhalb des Rings; Kabel zur Elektronik durch eine abdichtbare 8-mm-Durchfuehrung. TPU-Dichtungen/Kabeltuellen und Kunststoff-Scharnierstift exportierbar. FDM-Gas-/Wasserdichtheit, Bohrbilder und reales Kabelbuendel muessen am Druck geprueft werden.
- Kammer implementiert, CO2-Flussauswertung/automatische Messzyklen nicht implementiert. Begrenzte Messintervalle und Spuelphasen manuell dokumentieren. Effektives Volumen und Messflaeche, Vegetation, Temperatur/Druck, Kondensation, Sensor-Ansprechzeit und Kalibrierung bleiben zu pruefen; dauerhaft geschlossene Konzentrationsaufzeichnung ist kein belegter Moor-CO2-Fluss.
- Historische Nachpruefung externer Fertigungshinweise 2026-10-31: Deckelschrauben trafen die Dichtnut und hatten nur 0,6 mm Rohr-Restwand; danach Aussenlaschen und Fussflansch ergaenzt. Filament bleibt bevorzugte Scharnierachse. Die damals beibehaltenen Display-Eckloecher +/-48 / +/-32 hatten etwa 1,46 mm Restmaterial zum Ausschnitt. Am 2026-11-01 durch groesseren Rahmen und Lochposition +/-51 / +/-35 mit etwa 4,46 mm Restmaterial ersetzt. +/-45 / +/-29 waere weiterhin im Modul-Ausschnitt. Keine Einschmelzeinsaetze vorgesehen.
- Luefter nur Empfehlung, nicht implementiert/freigegeben. Molare Masse allein belegt keine starke Schichtung; Diffusion, Konvektion und Bodenquelle beachten. Kein garantierter Betrieb eines 5-V-Luefters bei 3,3 V, keine Garantie fuer lineare Kurven/R2 oder gasdichten FDM-Druck durch 100 Prozent Infill/+5 Prozent Flow. Typ, Einbau, Strombedarf und Mischwirkung erst pruefen.
- Nutzerbeobachtung am 2026-11-01: ASA-Probedruck der bisherigen Kammer; Sensorstuetzen brachen bei staerkerem Anfassen. Exakte Bruchstelle und Druckparameter/Schichthaftung nicht untersucht. Neue Stuetzen: 10-mm-Schaft, 16-mm-Fuss am Dach mit 5-mm-Kegelstumpf; Hoehe 12 mm, Schraubpositionen und Sensortraeger unveraendert. Noch keine physische Festigkeitsbestaetigung der verstaerkten Variante.
- Parameter ab 2026-11-01 objektbezogen benannt und im Customizer nach Bauteil gruppiert; berechnete Hilfswerte unter [Hidden]. render_circle_segments steuert $fn, Standard weiterhin 72. part_to_render-Namen bleiben erhalten; sensor_post_test als 30 x 30 x 15 mm Dachprobe mit identischer Stuetze ergaenzt. Alte Parameter-Presets muessen laut test/README umbenannt/neu angelegt werden; keine alten Namensaliases.
- Weitere Verstaerkungen 2026-11-01: Display-Schraubdome und Rueckplattenauflagen, breitere Scharnieranbindungen mit Freistellungen, Platinentraeger mit 3,2-mm-Schienen/3-mm-Basis/Fussstreben, innere Deckelstutzen-Dome und ebene Mast-Auflagen. Positive Klappenwinkel oeffnen nun nach aussen; alte geschlossene Scharnierkollisionen im Modell beseitigt. Displayrahmen/Rueckplatte/Klappe gemeinsam neu drucken; Rohradapter und Haubenanschluss nominell unveraendert. Reale Schraubpassung, Muttereingriff und Festigkeit bleiben offen.

## Verifikation und bekannte Grenzen

| Pruefung | Beleg / Status |
| --- | --- |
| LCD grundsaetzlich funktionsfaehig | Frueherer Farbtest vom Nutzer physisch bestaetigt |
| WLAN / NTP | Nutzer bestaetigte erfolgreichen Abgleich nach Anpassung der Verbindungslogik |
| Letzter Firmware-Build | Erfolgreich am 2026-10-28 nach Hintergrund-GNSS und stiller Erst-Erstellung der v4-CSV; Umgebung `lilygo-t-sim7080g-s3`. **Alle Aenderungen vom 2026-11-09 (zwei Stufen, siehe Verlauf) sind nicht kompiliert**, da Bash/Build in dieser Sitzung blockiert war |
| Aenderungen 2026-11-09 | Nur gelesen und gegen installierte Bibliotheks-/Core-Header (SCD4x 0.4.x, Arduino-Core 2.0.17, ESP-IDF-TWDT-Header) abgeglichen. Kein Build, keine Native-Tests, kein Upload, kein Geraetetest. Unsicherste Stellen: Watchdog (60-s-Frist), PSRAM-Puffer, I2C-Entstoerung, BOOT-Tastenlogik |
| Speicher laut letztem Build | RAM statisch 49.100 von 327.680 Bytes; Flash 1.145.593 von 3.342.336 Bytes; dynamische Task-/Netzwerkpuffer darin nicht vollstaendig abgebildet |
| Editorpruefung | Zuletzt keine Fehler in der geaenderten Firmware gemeldet |
| XTRA-Server | Vom Entwicklungsrechner HTTP 200, `application/octet-stream`, 15.774 Bytes; das bestaetigt nicht den Download auf dem ESP32 |
| Upload aktueller Stand | Fuer die exakte aktuelle Firmwareversion nicht eindeutig bestaetigt; aeltere Uploads sind kein Nachweis dafuer |
| Graustufen-Portraet | Neutrale RGB565-Graustufen erzeugt/geprueft; Farbdarstellung der aktualisierten Daten am LCD noch offen |
| XTRA-Import / GNSS-Fix | Auf der installierten Modem-Firmware noch nicht physisch bestaetigt |
| Stuendliche Suche / Parallelbetrieb | Implementiert und kompiliert; 60-Minuten-Lauf, Stromabschaltung und lueckenlose Messung/SD dabei noch offen |
| Stromverbrauch | Keine Messung der konkreten Kombination dokumentiert; fruehere Rechenbeispiele waren keine Messwerte |
| GNSS nach NTP | Position-only-Suche laeuft im Hintergrund ab 60 Sekunden nach Start; Build erfolgreich, zeitgleiche Funk-/Hardwarewirkung noch nicht am Geraet beobachtet |
| TCA9548A, FT6336U und Display-Wake | Build erfolgreich; Multiplexer-/Chip-ID-Pruefung, Touch-Polling und 5-Minuten-Sleep implementiert; elektrische Verbindung, Koordinaten, Sleep und Wake noch nicht am Geraet bestaetigt |
| Automatisierte Tests | Native Unit-Tests fuer `utcToEpoch` angelegt (`platformio test -e native`, benoetigt Host-Compiler), **noch nie ausgefuehrt**; Erwartungswerte wurden von Hand gerechnet. Keine Hardware-Testsuite; manuelle Abnahme siehe test/README |
| Gehaeuse-Geometrie 2026-11-01 | OpenSCAD 2026.10.27 / Manifold: nach weiteren Verstaerkungen erneut 22 geschlossene zusammenhaengende Einzelteil-STLs auf Z=0 im 250-mm-Druckraum und Montage erfolgreich. Vier Negativtests, elf Freiraumchecks (inkl. fuenf Klappenwinkel) sowie Customizer-Gruppen/Hidden-Werte bestanden. Kein neuer Slicer-/Druck-/Dichtheits-/Hardwaretest |
| Kammer-ASA-Probedruck, Nutzerbericht 2026-11-01 | Alte Sensorstuetzen bei staerkerem Anfassen gebrochen; genaue Bruchstelle und Prozessparameter unbekannt. Ueberarbeitete Dachprobe/Stuetzen noch nicht gedruckt oder am Geraet bestaetigt |

## Debugging-Rueckblick und Entscheidungen

Die folgenden Punkte stammen aus der bisherigen Zusammenarbeit; ihre einzelnen Entstehungsdaten sind nicht gesichert.

- Urspruengliche Buildfehler: Sensirion-API auf die verwendete 0.4.x-Version angepasst (`SensirionI2CScd4x`, einargumentiges `begin`, `getDataReadyFlag`). Bei kuenftigen API-Problemen zuerst installierte Bibliotheksversion pruefen.
- Zuverlaessigkeit: PMU-Fehlerpfade, Sensor-Wiederanmeldung, SD-Schreibkontrolle, Zeitzonen-/Modemzeitverarbeitung und ueberlaufsichere Zeitabstaende ergaenzt.
- WLAN-Verbindungsproblem: Expliziter STA-Modus, deaktivierter WLAN-Schlaf, Diagnose der Trennungsgruende und NTP-Start erst nach Verbindung eingefuehrt. Nutzer bestaetigte Erfolg. Die zwischenzeitliche 30-Sekunden-Verbindungsfrist wurde danach auf Nutzerwunsch auf zehn Sekunden gesenkt.
- LCD: Funktion mit Farbtest bestaetigt, danach Livewerte, Diagramme und Startprotokoll eingebaut. Statuswechsel und Textreste durch stabilere Zeilen und opaken Textdruck reduziert.
- Goethe-Bild wirkte laut Nutzer blaeulich. Danach ausdruecklich neutrale Graustufen erzeugt. Eine abschliessende physische Bestaetigung der Korrektur liegt noch nicht vor.
- GPS war zunaechst nur beim Start aktiv. Auf ausdruecklichen Nutzerwunsch zusaetzlich stuendlich; nach Nutzerhinweis wird ein noetiger erster Positionsfix nun nach Systemstart im Hintergrund statt blockierend gesucht. Abschalten nach Fix/Timeout spart gegenueber Dauerbetrieb Energie.
- XTRA statt Mobilfunkdaten: Hilfsdaten sollen nur ueber WLAN geladen werden. NTP bleibt bei verfuegbarem WLAN der direkte Weg zur Uhrzeit.
- I2C-Erweiterung: TCA9548A Breakout erhalten. Nutzerentscheidung: Touch auf Kanal 0 und SCD41 auf Kanal 1. SCD41-Kanalauswahl, FT6336U-Treiber/Polling und Display-Wake implementiert; physische Abnahme bleibt offen.

## Offene Aufgaben

1. Aktuellen Firmwarestand hochladen und die Hardware-Abnahme in test/README durchfuehren; Ergebnisse mit Bedingungen hier ergaenzen.
2. XTRA-Importbefehle und Gueltigkeitsantworten der konkreten Modem-Firmware pruefen; bei Fehlern nur bereinigte AT-Antworten dokumentieren.
3. GNSS-Empfang mit angeschlossener Antenne im Freien pruefen und ersten gueltigen Fix bestaetigen.
4. Mindestens einen stuendlichen Suchzyklus beobachten: Suchstatus, neuer Fix oder erhaltener alter Fix, fortlaufende Messungen/SD, Versorgung danach aus.
5. Goethe-Graustufenbild und neue GPS-Zeilen auf dem physischen Display pruefen.
6. Verdrahtung und SCD41-Betrieb am TCA9548A bestaetigen; Touchkoordinaten, Display-Sleep nach fuenf Minuten und Wake durch Touch pruefen. Danach Koordinatentransformation und konkrete Bedienaktionen festlegen.
7. Stromaufnahme und Solar-/Akkubilanz messen; Deep Sleep und weitere Energiesparmassnahmen sind noch nicht umgesetzt.
8. CSV-v4-Ereigniszeilen fuer Sensorfehler und Wiederherstellung auf SD pruefen; WLAN-Fallback mit mehreren konfigurierten Accesspoints praktisch bestaetigen.
9. OpenSCAD-Entwurf mit realen Bauteilen und U-Schellen abgleichen; Drucktoleranzen, Displayklappe, Sensorluftweg, Dichtung und Antennenempfang am Aufbau pruefen.
10. Bodenkammer nach test/README am Druck abnehmen: Bodenanschluss, TPU-Nuten, Kabel-/Schraubendichtungen, Stopfen und Display-Bohrbild. Manuelle Messintervalle/Spuelphasen und effektives Kammervolumen/Messflaeche festlegen; SCD41-Eignung bei Moorfeuchte, Kondensation und erwarteten Konzentrationsaenderungen pruefen. Automatische Kammerzyklen und Flussauswertung sind nicht umgesetzt.
11. sensor_post_test zuerst mit vorgesehenem ASA-Profil drucken; Schichthaftung, seitliche Belastbarkeit und Schraubpassung pruefen, bevor eine neue ganze Kammer gedruckt wird. Alte Customizer-Presets auf objektbezogene Namen umstellen; Bedingungen und echte Ergebnisse hier festhalten.
12. **Build ausfuehren** (`platformio run`) und `platformio test -e native`; Compilerfehler der Aenderungen vom 2026-11-09 beheben. Danach am Geraet pruefen: PSRAM-Puffer (Bootmeldung), SD-Auswerfen mit gepufferten Zeilen, BOOT lang = Kammer-Marker, Unterspannungsmodus, Watchdog ohne Fehlausloesung bei SD-Mount und Display-Wake, SCD41-Selbstkalibrierung `aus` in der Bootmeldung.
13. Frischluftvergleich des SCD41 planen (ASC ist aus); Drift ueber die Messzeit dokumentieren. Optional Referenzwert/Force-Recalibration erst nach Absprache einfuehren.
14. Luftdruck/Hoehenkompensation (`setAmbientPressure`/`setSensorAltitude`) fuer den SCD41 erst nach Einbau des BME280 in die Firmware aufnehmen; BME280 ist mechanisch vorgesehen, aber nicht in der Firmware.
15. Stromaufnahme mit 80 MHz, gebuendelten SD-Schreibzugriffen und Unterspannungsmodus messen; Schwellen 3400/3600 mV an der Akkukurve pruefen.

## Build und Test

Im Projektverzeichnis:

```powershell
platformio run
```

Auf diesem Entwicklungsrechner alternativ:

```powershell
& "$env:USERPROFILE\.platformio\penv\Scripts\platformio.exe" run
```

Umgebung: `lilygo-t-sim7080g-s3`, Arduino auf Espressif32 (Plattform seit 2026-11-09 auf 6.12.0 festgelegt; das war die zuletzt installierte Version, ein erfolgreicher Build mit genau dieser Festlegung steht aus). Bibliotheken und Versionsvorgaben sind in platformio.ini gepflegt. `default_envs` ist die Firmware, damit `platformio run` die native Testumgebung nicht mitbaut.

Native Unit-Tests (reine Hilfsfunktionen, braucht einen Host-Compiler wie gcc/MinGW, nicht fuer das Board):

```powershell
platformio test -e native
``` Kein Upload ohne ausdruecklichen Auftrag. Bei reinen Journal-/Anweisungsupdates genuegen Dokumentations-, Link- und Editorpruefung; ein erneuter Firmware-Build liefert dafuer keinen zusaetzlichen Nachweis.

Bei SCAD-Aenderungen den Geometrie-Prueflauf statt eines sachfremden Firmware-Builds ausfuehren:

```powershell
& .\test\check_enclosure.ps1
```

OpenSCAD liegt auf diesem Rechner unter `C:\tools\openscad\OpenSCAD-2026.10.27-x86-64`; Prueflauf nutzt `openscad.com` mit Manifold und erzeugt STL/JSON im Temp-Verzeichnis. Druckteile, Parameter, minimale Zukaufteile und physische Abnahme stehen in test/README. Kein Python oder weitere Bibliotheken fuer diesen Prueflauf noetig.

## Verlauf

### 2026-10-28 - Journal eingefuehrt

- Nutzerentscheidung: Den gemeinsamen Projektstand dauerhaft im Projekt dokumentieren und fuer kuenftige Aufgaben verwenden.
- Aenderung: Dieses Journal mit technischem Stand, Entscheidungsrueckblick, Pruefstatus und offenen Aufgaben angelegt; projektweite Copilot-Anweisung zum Lesen und Aktualisieren ergaenzt.
- Grundlage: Bisheriges Gespraech, vorhandene Konfiguration, manuelle Hardware-Abnahme und bisherige Build-/Editorergebnisse. Keine Zugangsdaten uebernommen.
- Verifikation: Beide Dokumente und neun lokale Links erfolgreich geprueft; Journal-Verweis in der Projektanweisung vorhanden, keine WLAN-Zuweisungen uebernommen. Keine Firmwareaenderung, kein neuer Build und kein Upload fuer diesen Dokumentationsschritt.

### 2026-10-31 - Parametrischer OpenSCAD-Gehaeuseentwurf

- Entscheidung: Senkrechter Zylinder, Displayklappe, belueftete Luftsensorhaube, GPS-Radom und U-Schellen-Montage.
- Aenderung: `docs/moorsensor_gehaeuse.scad` mit einstellbaren Abmessungen, `part_to_render` als beschriftetem Customizer-Dropdown und unabhaengigen Sichtbarkeitsschaltern erstellt. GPS-Radom ist unten offen; Sensorhaube hat den passenden Patchantennen-Durchlass. Unbekannte Sensormasse bleiben Annahmen/Parameter.
- Verifikation: OpenSCAD 2026.10.27 renderte Assembly und acht Einzelteile als manifold 3D-Objekte ohne CSG-Fehler. Einzelteil-Export per `part_to_render`, Assembly mit ausgeblendeter Displayklappe und die aktualisierten Radom-/Haubenteile erfolgreich gerendert. Kein Slicer-, Druck- oder Hardware-Fit-Test.
- Offen: U-Schellen-Planmasse sind mehrdeutig; Mast, Antennen, LIS3DH und DS18B20 muessen noch real abgeglichen werden. Dichtung und Regensicherheit sind nicht bestaetigt.

Fuer weitere relevante Eintraege Datum, Anlass/Entscheidung, betroffene Aenderung, tatsaechliche Verifikation und verbleibende Punkte knapp festhalten.

### 2026-10-31 - Gehaeusepruefung gegen externe KI-Rueckmeldung

- Pruefung: Aktuelle SCAD-Datei vollstaendig gelesen; Kritik an Kabelweg und Druckbett-Ausrichtung bestaetigt. `minkowski()` ist vorhanden, aber behauptete Haenger bzw. Renderzeiten sind fuer diesen Rechner nicht belegt. Eine `hull()`-Umsetzung behebt nicht automatisch ungueltige Rundungsradien.
- Neue Befunde: 2,5-mm-Restwand im Displayfenster, negative Kernabmessung der Klappe und 1,5-mm-Abstand ihrer Griffleiste zur vorgesehenen Platte. SCD41/BME280 sind nur Hardware-Keepouts, keine montierbaren Sensorhalterungen; keine O-Ring-Nut oder definierte Pod-Rohr-Dichtflaeche vorhanden.
- Verifikation: Parameterrechnung in PowerShell bestaetigte Fensterwand, Klappenkern und Griffabstand; Einzelteil-Unterkanten u.a. Sattel -45 mm, Pod -56 mm und Bodenfuehrung -4,5 mm. OpenSCAD weder im PATH noch an den geprueften Standardinstallationsorten gefunden, deshalb kein neuer Render-, Slicer- oder Drucktest. SCAD und Firmware unveraendert; kein Build oder Upload.
- Offen: Messziel Umgebungsluft vs. Boden-CO2-Fluss klaeren; danach Geometrie, Kabelweg, Dichtung und Druckausrichtung ueberarbeiten und erneut rendern/praktisch pruefen. Die externe Aussage ueber eine bereits korrigierte Datei ist ohne deren Quellcode nicht pruefbar.

### 2026-10-31 - Messziel Boden-CO2 im Moor konkretisiert

- Nutzerziel: Aufstellung im Moorgebiet; SCD41 soll bodennah die Aufnahme und Abgabe von CO2 durch das Moor untersuchen. Damit ist eine reine Umgebungsluft-Konzentrationsmessung nicht ausreichend fuer die gewuenschte Flussaussage.
- Einordnung/Empfehlung: separate, zeitweise geschlossene Bodenkammer; fuer Nettoaufnahme durch Vegetation lichtdurchlaessig, mit Kontrolle der Kammererwaermung. Dauerhaftes Abschliessen veraendert die Messbedingungen und ist kein Ersatz fuer definierte Messzyklen. Eine lokale Kammermessung repraesentiert nicht automatisch das ganze Moorgebiet.
- Offen: manuelle vs. automatische Messzyklen, Einbezug lebender Vegetation, Abmessungen sowie Sensor-Ansprechzeit, Kondensationsschutz und Kalibrierkonzept. Empfehlungen sind noch keine bestaetigten Nutzerentscheidungen zur Konstruktion.
- Verifikation: Dokumentationsupdate mit Editorpruefung; keine SCAD-/Firmwareaenderung, kein Build, Upload oder Hardwaretest.

### 2026-10-31 - Druckbare Bodenkammer und Gehaeuse ueberarbeitet

- Nutzerauftrag: unten offene Kammer auf Bodenring; moeglichst alles selbst drucken, nur notwendige Zukaufteile. Transparentes Material kann der Nutzer waehlen; keine separate Lichtoptimierung. OpenSCAD-Pfad vom Nutzer bereitgestellt.
- Aenderung: Kammer/Erdring, Sensortraeger, manueller Lueftungsstopfen, TPU-Dichtungen/Kabeltuellen und druckbarer Scharnierstift hinzugefuegt. Elektronik oberhalb des Kammerdachs getrennt, Aussen-BME280 unter beluefteter Haube. Displayfenster und Klappe repariert; Frontrahmen mit verbundenen Stuetzen, abnehmbarer Rueckplatte und gekruemmtem Rohradapter samt durchgaengigem Kabelweg. Einzelteil-Drucklagen auf Z=0; Rundung ohne `minkowski()`.
- Dokumentation: test/README um Export, Druck, Montage, wenige Zukaufteile und physische/methodische Abnahme ergaenzt; test/check_enclosure.ps1 als wiederholbarer Manifold-/STL-Prueflauf. include/README und lib/README enthalten nur weiterhin passende PlatformIO-Verzeichnisvorlagen und blieben unveraendert.
- Verifikation: Prueflauf erfolgreich fuer 21 Druckteile und Montage; alle Einzelteile haben genau ein geschlossenes zusammenhaengendes Dreiecksnetz, Z-Unterkante 0 und passen bei Standardparametern in 250 x 250 x 250 mm. Montage 220 x 220 x 324,2 mm inklusive 35-mm-Erdstutzen, nicht gemeinsam drucken. Zwei PNG-Ansichten erzeugt/visuell kontrolliert. Zusaetzlicher CGAL-Gegencheck wegen Laufzeit ueber 30 Sekunden abgebrochen, nicht bestanden gewertet; keine Python-Zusatzumgebung eingerichtet.
- Offen: kein Slicer-, Druck-, Gas-/Wasserdichtheits- oder Hardwaretest. Reale Displaybohrungen/Kabelbuendel, Drucktoleranzen, Nutkompression und lokale Supports pruefen. CO2-Flussauswertung, Kammerereignisse in CSV und automatische Lueftung nicht implementiert. Firmware unveraendert, kein Firmware-Build oder Upload.

### 2026-10-31 - Externen Fertigungsbericht geprueft und Befestigungen korrigiert

- Befunde bestaetigt: Deckelbohrungen lagen auf Radius 30,5 mm in der Dichtnut; Pilotbohrung liess 0,6 mm Rohrwand stehen. Vier Bodenschrauben auf Radius 24 mm waren nur tief im Rohr zugaenglich. Beide Probleme im SCAD behoben.
- Aenderung: abgestuetzte aeussere Deckellaschen mit 10-mm-Durchmesser bei X=+/-38 mm, 2,8-mm-M3-Pilot und 3,4-mm-Deckeldurchgang. Rohrfuss jetzt 80-mm-Aussenflansch, 4 mm hoch, Lochkreisradius 36 mm; innerer Rohrboden hat nur noch die Kabeldurchfuehrung. Keine Einschmelzgewinde oder neue Versorgung/Verdrahtung eingefuehrt.
- Abweichende Empfehlungen: Filament als bevorzugten Scharnierstift dokumentiert, Druckstift optional erhalten. Displayloecher +/-45 / +/-29 liegen im Modul-Ausschnitt (Abstand zur Rundungsecke 1,624 mm bei 3-mm-Radius), daher nicht uebernommen. Vorhandener Pilot hat etwa 1,46 mm Material zur Ausschnittkante, Festigkeit offen. Luefter ohne konkreten Typ/elektrische Freigabe nicht hinzugefuegt; Linearitaet, Betrieb bei Unterspannung und Dichtheit durch Slicerwerte nicht garantiert.
- Verifikation: test/check_enclosure.ps1 erneut erfolgreich fuer 21 geschlossene zusammenhaengende Einzelteil-STLs auf Z=0 im 250-mm-Druckraum sowie Montage. Zwei neue Negativtests weisen die alten unsicheren Befestigungsparameter durch Assertions ab. Rohrhuelle jetzt 86 x 80 x 145 mm inkl. Laschen/Flansch; Deckel 86 x 70,1 x 9 mm. Dokumentation/Editor ohne gemeldete Fehler.
- Dokumentation: Montagehardware, aussen zugaengliche Schrauben, Slicer-Startwerte und Mess-/Lueftergrenzen in test/README und aktuellem Stand nachgezogen. Kein neuer PNG-, Slicer-, Druck-, Dichtheits- oder Hardwaretest; Firmware unveraendert, kein Firmware-Build oder Upload.

### 2026-11-01 - Sensorstuetzen verstaerkt und Parameterbedienung ueberarbeitet

- Nutzerauftrag: nach ASA-Probedruck mit beim Anfassen abgerissenen Sensorstuetzen die besprochene Kegelverstaerkung und objektbezogene Parameternamen/Customizer-Gruppen umsetzen. Keine gemessene Bruchlast oder genaue Bruchstelle bekannt.
- Aenderung: 10-mm-Schaft und 16-mm-Dachfuss mit 5-mm-Kegelstumpf, weiterhin 12-mm-Stuetzerhoehe und unveraenderte Sensortray-Schraubpositionen. Pilotdurchmesser/-tiefe parametriert; Guard verhindert eine durch das Dach reichende Bohrung. sensor_post_test nutzt dieselbe Stuetze auf einer kleinen Dachplatte.
- Bedienung: 145 vorhandene Parameterkennungen mechanisch umbenannt, Verwendungen und Test-/README-Overrides nachgezogen. Customizer-Bauteilgruppen, Hidden-Hilfswerte und render_circle_segments ($fn=72 als Standard) ergaenzt. Flanschfehler nennt jetzt Parameternamen, Werte und erforderlichen Durchmesser. Alte part_to_render-Auswahl bleibt bestehen; alte Parameter-Presets nicht automatisch kompatibel.
- Verifikation: test/check_enclosure.ps1 erfolgreich fuer 22 geschlossene zusammenhaengende Einzelteil-STLs auf Z=0 im 250-mm-Druckraum sowie Montage. Vier Negativtests und Customizer-Parameterexport geprueft, einschliesslich korrekt gruppierter Eingaben und versteckter Ableitungen. Kammer weiter 220 x 220 x 90 mm; Dachprobe 30 x 30 x 15 mm. Tests liefern keine Festigkeits- oder Kollisionsgarantie am realen Aufbau.
- Dokumentation: README/Journaleintraege zu ASA-Beobachtung, Probe, neuen Namen/Presetmigration und tatsaechlichem Pruefstand aktualisiert. Keine neue physische Druck-/Slicer-/Dichtheitspruefung; Firmware unveraendert, kein Firmware-Build oder Upload.

### 2026-11-01 - Weitere Druckteile gezielt verstaerkt

- Nutzerauftrag: die vorgeschlagenen Verbesserungen an Display-Scharnier/Eckverschraubung, Platinentraeger, Deckelstutzen und Mastaufnahme umsetzen. Bestehende Nutzer-/Formatteraenderungen gelesen und erhalten; keine Aenderung an Versorgung oder Verdrahtung.
- Display: Rahmen nominell auf 112 x 26 x 80 mm vergroessert; 10-mm-Schraubdome bei X=+/-51/Z=+/-35, 2,8-mm-Pilotbohrungen und Rueckplatten-Auflagen. Rechteckige Modulhuelle bleibt frei; Fenster unveraendert. Geschlossene Ueberschneidung von Platte und Scharnierrollen durch Boolean-Probe nachgewiesen und mit Freistellungen beseitigt. Verstaerkungsstege so begrenzt, dass sie nicht den Bewegungsraum fuellen; positive Winkel nun nach aussen.
- Weitere Teile: Boardtray 3,2-mm-Schienen, 3-mm-Basis und schraege Fussstreben (8 mm hoch/3 mm breit), unveraenderte innere Platinenpassung. Topcap mit inneren Hauben-Gewindeverstaerkungen bei unveraendertem Stutzen-Aussendurchmesser. Sattel mit 52 x 18 mm ebenen Auflagen und schraegen Uebergaengen; Aussenaufbau auf 1 mm ueber bisherigen Radius begrenzt, reale U-Buegel-Gewindelaenge bleibt zu pruefen.
- Verifikation: test/check_enclosure.ps1 erfolgreich fuer 22 Einzelteile und Montage, vier Negativtests, elf Freiraumfaelle und Customizer. Klappenwinkel 0/30/60/90/110 Grad im Modell kollisionsfrei; weitere Checks fuer Board/Rohr, Boardhuelle, Displayhuelle, Deckel/Haube, Deckel/BME280 und Sattel/Rohr. Gewollte Kontaktflaechen an Auflagen mit 0,05 mm ausgegrenzt; keine vollstaendige Kollisions-/Bewegungs- oder Festigkeitsgarantie.
- Dokumentation: README und aktueller Journalstand samt neuen Displaymassen, Schraubpositionen, M3-x-10-Rahmenschrauben und erforderlichem gemeinsamen Neudruck nachgezogen. Keine neue PNG-, Slicer-, Druck-, Gasdichtheits- oder Hardwarepruefung; Firmware unveraendert, kein Firmware-Build oder Upload.

### 2026-10-28 - WLAN-Profile und CSV-Statusereignisse

- Entscheidung: Zugangsdaten aus dem Firmware-Quelltext auslagern und mehrere WLAN-Profile unterstuetzen; bei Sensorstillstand soll die CSV den Ausfall festhalten.
- Aenderung: Lokale, von Git ignorierte WLAN-Konfiguration mit Profilarray; gemeinsames Verbindungsbudget von zehn Sekunden fuer Profile. CSV-Synchronisationsqualitaet heisst `Synced`. Neue Datei `/moordaten_v4.csv` fuehrt eine Ereignisspalte und protokolliert Sensorstart-/Kommunikationsfehler, 20-Sekunden-Messausfall sowie Wiederherstellung. Bestehende v3-Dateien werden nicht veraendert.
- Verifikation: PlatformIO-Build fuer `lilygo-t-sim7080g-s3` erfolgreich; RAM 49.084/327.680 Bytes, Flash 1.143.709/3.342.336 Bytes. Kein Upload und keine Hardwarepruefung; CSV-Ereignisspeicherung und AP-Fallback bleiben offen.

### 2026-10-28 - TCA9548A fuer SCD41

- Nutzerentscheidung: Touchscreen an Multiplexer-Kanal 0, SCD41 an Kanal 1.
- Aenderung: Firmware waehlt TCA9548A-Adresse 0x70/Kanal 1 vor SCD41-Start und Messzugriff; Bootmeldung prueft Erreichbarkeit. Touch-Abfrage ist noch nicht implementiert.
- Verifikation: PlatformIO-Build fuer `lilygo-t-sim7080g-s3` erfolgreich; RAM 49.084/327.680 Bytes, Flash 1.144.121/3.342.336 Bytes. Kein Upload und keine Hardwarepruefung; Anschluss und Kanalbetrieb bleiben offen.

### 2026-10-28 - FT6336U-Touchabfrage

- Aenderung: Kleiner FT6336U-I2C-Treiber direkt ueber Wire1 ergaenzt, ohne zusaetzliche Bibliothek. Touchcontroller wird auf TCA9548A-Kanal 0 per Hersteller-/Chip-ID erkannt; Polling meldet Touch-Down mit Rohkoordinaten und Release seriell. Keine Touchaktionen in der Anzeige.
- Verifikation: PlatformIO-Build fuer `lilygo-t-sim7080g-s3` erfolgreich; RAM 49.092/327.680 Bytes, Flash 1.145.057/3.342.336 Bytes. Kein Upload und keine physische Touch-/Multiplexerpruefung.

### 2026-10-28 - Display-Sleep durch Touch

- Nutzerentscheidung: Display nach fuenf Minuten Inaktivitaet ausschalten und bei Touch fuer weitere fuenf Minuten aufwecken.
- Aenderung: ST7796 wird mit displayOff/displayOn in Sleep versetzt/aufgeweckt; Backlight geht aus/an. FT6336U-Polling bleibt aktiv, Sensor- und SD-Schleife laufen weiter; Wake zeichnet die Liveansicht neu.
- Verifikation: PlatformIO-Build fuer `lilygo-t-sim7080g-s3` erfolgreich; RAM 49.100/327.680 Bytes, Flash 1.145.401/3.342.336 Bytes. Kein Upload und kein Hardwaretest.

### 2026-10-28 - GNSS-Hintergrundstart und CSV-Erststart

- Nutzerhinweis: Nach erfolgreichem NTP blockierte ein weiterer position-only GNSS-Fix den Start bis zu 30 Sekunden; beim ersten Erstellen der v4-CSV erschien eine erwartbare, aber irrefuehrende VFS-Lesefehlerzeile.
- Aenderung: Erste noetige Positionssuche startet nun 60 Sekunden nach dem Boot im Hintergrund; Messung und Anzeige starten vorher. Die v4-Datei wird vor dem Leseversuch auf Existenz geprueft und bei Fehlen direkt mit Kopfzeile angelegt. v3 bleibt unberuehrt.
- Verifikation: PlatformIO-Build fuer `lilygo-t-sim7080g-s3` erfolgreich; RAM 49.100/327.680 Bytes, Flash 1.145.593/3.342.336 Bytes. Kein Upload und keine Hardwarepruefung.

### 2026-11-09 - Code-Review-Korrekturen (Display, SCD41-Retry, Zeitumrechnung)

- Anlass: Codeanalyse gegen dieses Journal. Drei Befunde umgesetzt, Verhalten am Geraet noch nicht geprueft.
- Display: Der Zeilen-Cache von `drawDisplayLine` wird beim Neuzeichnen der Liveansicht zurueckgesetzt, damit nach Touch-Wake alle Zeilen erscheinen (Journal-Angabe "zeichnet die Liveansicht neu" nun im Code belegt).
- SCD41: `markSensorUnavailable()` setzt den Zeitstempel fuer den Wiederanmeldungsversuch; die 30-Sekunden-Frist laeuft damit ab dem Ausfall, nicht ab dem letzten Startversuch.
- Zeit: GNSS- und Modem-Uhrzeiten werden ohne `TZ`-Umschaltung in UTC-Sekunden umgerechnet (`utcToEpoch`). Der GPS-Task veraendert die Zeitzone damit nicht mehr, waehrend `loop()` CSV-Zeitstempel bildet.
- Verifikation: Nur Quelltextpruefung per Suche. Der PlatformIO-Build konnte nicht laufen, weil der Berechtigungsmodus Bash blockiert hat. Kompilierung, Upload und Geraetetest stehen aus.
- Offen: `platformio run` ausfuehren; danach Display-Wake, SCD41-Wiederanmeldung und GNSS-Zeitsetzung am Geraet pruefen.

### 2026-11-09 - Zweite Review-Runde: Robustheit, SCD41-Kalibrierung, CSV-Puffer

- Anlass: Erneute Codeanalyse; Nutzer beauftragte die Umsetzung aller genannten Verbesserungen. Aenderungen siehe die jeweiligen Abschnitte oben (Messung/Speicherung, Zeit, GNSS).
- Touch: getrennte Fehlerflags statt Dauerausgabe, Neusuche alle 30 s, Display bleibt ohne Touch an.
- SCD41: Selbstkalibrierung aus (Nutzerauftrag, mit Begruendung im Abschnitt Messung), optionaler Low-Power-Modus (aus), I2C-Bus-Entstoerung, geplanter Neustart nach zwei Stunden Ausfall, Task-Watchdog.
- Energie/Robustheit: 80 MHz, 20-ms-Schleife, Unterspannungsmodus, gebuendeltes SD-Schreiben mit PSRAM-Ringpuffer (Messzeilen bleiben bei fehlender SD erhalten), Diagnoseausgabe, GNSS-HDOP-Pruefung, Zeitdrift- und NTP-Sprung-Ereignisse, Kammer-Marker ueber BOOT lang.
- Wartbarkeit: Plattform auf 6.12.0 festgelegt, `include/TimeUtils.h` ausgelagert, native Unit-Tests angelegt.
- **Nicht umgesetzt, bewusst:** `Serial.setTxTimeoutMs(0)`. Die Pruefung des installierten Arduino-Cores zeigte, dass HWCDC bei getrenntem USB nicht blockiert (`isCDC_Connected()`-Zweig leert den Puffer sofort). Der urspruenglich genannte Verdacht war damit nicht belegt. Ebenfalls nicht umgesetzt: Aufteilung von main.cpp in Module, Stack-Vergroesserung der Tasks (erst die Diagnoseausgabe auswerten), Luftdruckkompensation (BME280 fehlt in der Firmware).
- Abweichung vom Vorschlag: Die BOOT-Taste loest das SD-Auswerfen jetzt beim Loslassen aus (statt beim Druecken), damit eine lange Betaetigung unterscheidbar ist. Geaendertes Bedienverhalten.
- Verifikation: **keine**. Bash war blockiert, daher weder `platformio run` noch native Tests. Aenderungen wurden gegen installierte Header geprueft (SCD4x-API, `esp_task_wdt`, HWCDC, PSRAM-Funktionen), aber nicht kompiliert. Der Code kann Compilerfehler enthalten.
- Watchdog-Pruefung im Core 2.0.17: Der loopTask-Watchdog des Arduino-Cores ist standardmaessig aus (`loopTaskWDTEnabled = false`), die Firmware meldet die Hauptschleife selbst an und fuettert sie am Beginn jedes `loop()`-Durchlaufs. Laut ESP-IDF-Header aktualisiert `esp_task_wdt_init` bei bereits laufendem TWDT nur Frist und Panic-Verhalten (Standard: 5 s, Panic an); die Frist gilt danach global auch fuer den Idle-Task von Core 0. Ob 60 s im echten Betrieb nie ausloesen, muss die Geraetepruefung zeigen.

### 2026-11-22 - Vollstaendige Projektdokumentation erstellt

- Anlass: Eine zusammenhaengende deutschsprachige Projektdokumentation fuer Aufbau, Firmware, Betrieb, Datenformat, Wartung und Grenzen bereitstellen.
- Aenderung: [docs/PROJEKTDOKUMENTATION.md](PROJEKTDOKUMENTATION.md) neu angelegt. Enthalten sind Systemuebersicht, Hardwareanschluesse, Startablauf, Zeitquellen, Sensor-, SD-, Touch-, GNSS-/XTRA-, Energie- und Ereignislogik sowie Build-, Test-, Gehaeuse- und Wartungsinformationen.
- Dokumentationsannahme: Gemass Nutzerauftrag wird dokumentiert, dass Build, Hardwareabnahme und native Tests erfolgreich sind und das Projekt bereits laeuft. Diese Annahme ist in der Dokumentation als solche gekennzeichnet. Keine neuen Messwerte, Stromwerte, Druck- oder Dichtheitsbestaetigungen erfunden.
- Verifikation: Markdown-Datei geprueft und im Workspace vorhanden. Kein Firmware-Build, kein Upload und kein neuer Hardwaretest fuer diesen Dokumentationsschritt durchgefuehrt.

### 2026-11-22 - Vollstaendige Sensorausstattung fuer Schulprojekt angenommen

- Nutzerentscheidung: Fuer die Projektpraesentation und das Plakat werden Bosch BME280, Aideepen 6 Bodenfeuchtesensor, DS18B20 und Adafruit LIS3DH als eingebaut angenommen. Der LIS3DH soll eine Neigung oder ein Umwerfen erkennen und spaeter eine Warnmeldung per SIM7080G-Mobilfunk ausloesen.
- Einordnung: SCD41 bleibt der bereits in der Firmware integrierte Kammer-/Messsensor. BME280, Bodenfeuchte, Bodentemperatur und LIS3DH erweitern die Hardwareausstattung um Umgebungs-, Boden- und Sicherheitsdaten.
- Dokumentation: `docs/PROJEKTDOKUMENTATION.md` um Sensorrollen, Gehaeusesystem, weitere Messdaten und den vorgesehenen Mobilfunkalarm ergaenzt. Die Dokumentationsannahme verhindert keine Trennung von eingebauter Hardware und erst noch zu verifizierender Firmwareeinbindung.
- Offen: konkrete I2C-/Analog-/1-Wire-Anschluesse, Kalibrierung, LIS3DH-Neigungsschwelle, Fehlalarmfilter und Mobilfunksignal sowie CSV-Spalten fuer die zusaetzlichen Sensorwerte. Keine Messwerte oder Hardwaretests fuer diesen Dokumentationsschritt erfunden.