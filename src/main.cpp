
/* =====================================================================
   LILYGO T-SIM7080G-S3 - Moor-Messstation (PMU + SCD41 + SD-Hotplug + RTC)
   Datei: src/main.cpp (für VS Code / PlatformIO mit Sensirion v0.4.x)
   ===================================================================== */

#include <Arduino.h>
#include <Wire.h>
#include <SensirionI2CScd4x.h>
#include <XPowersLib.h>
#include <FS.h>
#include <SD_MMC.h>
#include <WiFi.h>
#include <Arduino_GFX_Library.h>
#include "GoetheBootImage.h"
#include "XtraAssistance.h"
#include "TimeUtils.h"
#if __has_include("wifi_credentials.local.h")
#include "wifi_credentials.local.h"
#else
#include "wifi_credentials.example.h"
#endif
#include <time.h>
#include "esp_log.h"
#include "esp_sntp.h"
#include "esp_timer.h"
#include "esp_task_wdt.h"
#include <atomic>
#include <freertos/queue.h>

SensirionI2CScd4x scd4x;
XPowersAXP2101 PMU;

constexpr uint32_t GNSS_SYNC_TIMEOUT_MS = 30000;
constexpr uint32_t WIFI_CONNECT_TIMEOUT_MS = 10000;
volatile uint8_t wifiDisconnectReason = 0;

// --- Betriebsparameter (Energie, SCD41, Robustheit) ---
// CPU-Takt: 80 MHz ist das Minimum fuer WLAN und spart gegenueber 240 MHz Strom (nicht gemessen).
constexpr uint32_t CPU_FREQUENCY_MHZ = 80;
// SCD41-Selbstkalibrierung (ASC): aus, weil sie davon ausgeht, dass der Sensor regelmaessig
// ca. 400 ppm sieht. In einer meist geschlossenen Bodenkammer mit hohem CO2 wuerde sie die Werte
// schleichend verfaelschen. Ohne ASC driftet der Sensor langsam; Frischluftvergleich einplanen.
constexpr bool SCD41_AUTO_SELF_CALIBRATION = false;
// Low-Power-Modus des SCD41: 30 s statt 5 s Messintervall. Spart Strom, ist fuer Kammermessungen
// mit schnellem Konzentrationsverlauf aber zu grob; daher standardmaessig aus.
constexpr bool SCD41_LOW_POWER_MODE = false;
constexpr uint32_t SCD41_MEASUREMENT_INTERVAL_MS = SCD41_LOW_POWER_MODE ? 30000UL : 5000UL;
constexpr uint32_t SENSOR_NO_MEASUREMENT_TIMEOUT_MS = 4 * SCD41_MEASUREMENT_INTERVAL_MS;
constexpr uint32_t CHART_LINE_GAP_MS = 3 * SCD41_MEASUREMENT_INTERVAL_MS;
// Der Ereignisname bleibt im Standardbetrieb "..._20S", damit er zu vorhandenen v4-Dateien passt.
constexpr const char* SENSOR_NO_MEASUREMENT_EVENT =
    SCD41_LOW_POWER_MODE ? "SENSOR_NO_MEASUREMENT_TIMEOUT" : "SENSOR_NO_MEASUREMENT_20S";
// Nach so vielen erfolglosen Wiederanmeldungen wird zuerst der I2C-Bus entstoert.
constexpr uint8_t SENSOR_BUS_RECOVERY_AFTER_FAILURES = 2;
// Ist der Sensor so lange ununterbrochen ausgefallen, startet die Firmware neu.
constexpr uint32_t SENSOR_RESTART_AFTER_MS = 2UL * 60UL * 60UL * 1000UL;
// CSV-Zeilen werden gesammelt und gebuendelt geschrieben (weniger SD-Zugriffe).
constexpr uint32_t CSV_BATCH_INTERVAL_MS = 30000;
constexpr uint16_t CSV_BATCH_MAX_LINES = 16;
// Unterspannungsmodus (Softwareschwellen, nicht gemessen; unter Last sinkt die Spannung).
constexpr uint16_t LOW_BATTERY_ENTER_MV = 3400;
constexpr uint16_t LOW_BATTERY_EXIT_MV = 3600;
constexpr uint8_t LOW_BATTERY_CONFIRM_READINGS = 3;
constexpr uint32_t POWER_CHECK_INTERVAL_MS = 10000;
constexpr uint32_t LOW_BATTERY_DISPLAY_TIMEOUT_MS = 30000;
// GNSS: Positionen mit schlechter HDOP werden verworfen (beim Zeitabgleich grosszuegiger).
constexpr double GPS_MAX_HDOP = 5.0;
constexpr double GPS_MAX_HDOP_CLOCK_SYNC = 20.0;
constexpr uint32_t DIAGNOSTICS_INTERVAL_MS = 10UL * 60UL * 1000UL;
// Haengt die Hauptschleife so lange, startet der Task-Watchdog das Geraet neu.
constexpr uint32_t WATCHDOG_TIMEOUT_S = 60;
// BOOT-Taste: kurz = SD sicher auswerfen, lang = Kammer-Marker umschalten.
constexpr uint32_t BOOT_LONG_PRESS_MS = 2000;

std::atomic<bool> lowBatteryMode{false};

bool hasConfiguredWifiProfiles() {
    for (size_t index = 0; index < WIFI_ACCESS_POINT_COUNT; ++index) {
        if (WIFI_ACCESS_POINTS[index].ssid && WIFI_ACCESS_POINTS[index].ssid[0]) return true;
    }
    return false;
}

// --- 1. INTERNER I2C-BUS (Fest auf der LILYGO-Platine verlötet!) ---
#define PMU_SDA_PIN 15
#define PMU_SCL_PIN 7

// --- 2. EXTERNER I2C-BUS FÜR DEN SCD41 SENSOR ---
#define SENSOR_SDA_PIN 43
#define SENSOR_SCL_PIN 44
constexpr uint8_t I2C_MUX_ADDRESS = 0x70;
constexpr uint8_t TOUCH_I2C_CHANNEL = 0;
constexpr uint8_t SCD41_I2C_CHANNEL = 1;

bool selectI2cChannel(uint8_t channel) {
    if (channel > 7) return false;
    Wire1.beginTransmission(I2C_MUX_ADDRESS);
    Wire1.write(static_cast<uint8_t>(1U << channel));
    return Wire1.endTransmission() == 0;
}

constexpr uint8_t TOUCH_I2C_ADDRESS = 0x38;
constexpr uint8_t TOUCH_REGISTER_COUNT = 0x02;
constexpr uint8_t TOUCH_REGISTER_POINTS = 0x03;
constexpr uint8_t TOUCH_REGISTER_CHIP_ID = 0xA3;
constexpr uint8_t TOUCH_REGISTER_VENDOR_ID = 0xA8;
constexpr uint8_t TOUCH_CHIP_ID_FT6336U = 0x64;
constexpr uint8_t TOUCH_VENDOR_ID_FOCALTECH = 0x11;

struct TouchPoint {
    uint16_t x;
    uint16_t y;
    uint8_t id;
};

bool touchControllerReady = false;
bool touchPressed = false;
uint16_t touchX = 0;
uint16_t touchY = 0;
constexpr uint32_t DISPLAY_IDLE_TIMEOUT_MS = 5UL * 60UL * 1000UL;
// Dauerhaft ausgefallener Touch: Display bleibt an, weil es sich sonst nicht mehr wecken liesse.
uint32_t lastDisplayActivityMillis = 0;
bool displaySleeping = false;

void wakeDisplay();

bool readTouchRegisters(uint8_t firstRegister, uint8_t* data, uint8_t length) {
    Wire1.beginTransmission(TOUCH_I2C_ADDRESS);
    Wire1.write(firstRegister);
    if (Wire1.endTransmission(false) != 0) return false;
    if (Wire1.requestFrom(TOUCH_I2C_ADDRESS, length) != length) return false;
    for (uint8_t index = 0; index < length; ++index) data[index] = Wire1.read();
    return true;
}

bool beginTouchController() {
    uint8_t vendorId = 0;
    uint8_t chipId = 0;
    return selectI2cChannel(TOUCH_I2C_CHANNEL) &&
           readTouchRegisters(TOUCH_REGISTER_VENDOR_ID, &vendorId, 1) &&
           readTouchRegisters(TOUCH_REGISTER_CHIP_ID, &chipId, 1) &&
           vendorId == TOUCH_VENDOR_ID_FOCALTECH && chipId == TOUCH_CHIP_ID_FT6336U;
}

bool readTouchPoint(TouchPoint& point, uint8_t& touchCount) {
    uint8_t registers[9] = {};
    if (!readTouchRegisters(TOUCH_REGISTER_COUNT, registers, sizeof(registers))) return false;
    touchCount = registers[0];
    if (touchCount == 0 || touchCount > 2) return touchCount == 0;
    point.x = (static_cast<uint16_t>(registers[1] & 0x0F) << 8) | registers[2];
    point.id = registers[3] >> 4;
    point.y = (static_cast<uint16_t>(registers[3] & 0x0F) << 8) | registers[4];
    return true;
}

constexpr uint32_t TOUCH_RETRY_INTERVAL_MS = 30000;
constexpr uint8_t TOUCH_READ_FAILURES_BEFORE_REINIT = 20;  // ca. 1 s bei 50-ms-Polling
uint32_t lastTouchInitAttemptMillis = 0;

void serviceTouchInput() {
    static uint32_t lastPollMillis = 0;
    static bool previousPressed = false;
    static bool muxErrorReported = false;
    static bool readErrorReported = false;
    static uint8_t consecutiveReadFailures = 0;
    uint32_t now = millis();

    // Touch nicht gefunden oder ausgefallen: regelmaessig neu suchen statt dauerhaft tot zu bleiben.
    if (!touchControllerReady) {
        if (now - lastTouchInitAttemptMillis < TOUCH_RETRY_INTERVAL_MS) return;
        lastTouchInitAttemptMillis = now;
        touchControllerReady = beginTouchController();
        if (touchControllerReady) {
            Serial.println("Touch: FT6336U an TCA-Kanal 0 gefunden.");
            muxErrorReported = false;
            readErrorReported = false;
            consecutiveReadFailures = 0;
        }
        return;
    }
    if (now - lastPollMillis < 50) return;
    lastPollMillis = now;

    bool channelOk = selectI2cChannel(TOUCH_I2C_CHANNEL);
    uint8_t touchCount = 0;
    TouchPoint point = {};
    bool readOk = channelOk && readTouchPoint(point, touchCount);
    if (!readOk) {
        touchPressed = false;
        previousPressed = false;
        // Jede Fehlerart wird nur einmal je Fehlerphase gemeldet (kein Dauerfeuer im Monitor).
        if (!channelOk && !muxErrorReported) {
            Serial.println("Touch: TCA9548A Kanal 0 nicht erreichbar.");
            muxErrorReported = true;
        } else if (channelOk && !readErrorReported) {
            Serial.println("Touch: FT6336U-Lesefehler auf Kanal 0.");
            readErrorReported = true;
        }
        if (++consecutiveReadFailures >= TOUCH_READ_FAILURES_BEFORE_REINIT) {
            touchControllerReady = false;
            lastTouchInitAttemptMillis = now;
            Serial.println("Touch: dauerhaft ausgefallen; neue Suche alle 30 s.");
            if (displaySleeping) wakeDisplay();  // sonst bliebe die Anzeige dunkel
        }
        return;
    }
    muxErrorReported = false;
    readErrorReported = false;
    consecutiveReadFailures = 0;
    touchPressed = touchCount > 0;
    if (touchPressed) {
        touchX = point.x;
        touchY = point.y;
        lastDisplayActivityMillis = now;
        if (displaySleeping) wakeDisplay();
        if (!previousPressed) {
            Serial.printf("Touch: down x=%u y=%u (%u Punkte)\n",
                          static_cast<unsigned>(touchX), static_cast<unsigned>(touchY),
                          static_cast<unsigned>(touchCount));
        }
    } else if (previousPressed) {
        Serial.println("Touch: release");
    }
    previousPressed = touchPressed;
}

// --- 3. INTERNER MICRO-SD-KARTEN-SLOT (LILYGO T-SIM7080G-S3) ---
#define SDMMC_CLK_PIN  38
#define SDMMC_CMD_PIN  39
#define SDMMC_DATA_PIN 40

// --- 4. INTERNES SIM7080G MODEM (für Netzwerk-Uhrzeit im Moor) ---
#define MODEM_RX_PIN     4
#define MODEM_TX_PIN     5
#define MODEM_PWRKEY_PIN 41
#define BOOT_BUTTON_PIN  0   // Taste "BOOT" zum sicheren SD-Auswerfen

constexpr int DISPLAY_MOSI_PIN = 11;
constexpr int DISPLAY_SCLK_PIN = 12;
constexpr int DISPLAY_CS_PIN = 10;
constexpr int DISPLAY_DC_PIN = 9;
constexpr int DISPLAY_RST_PIN = 18;
constexpr int DISPLAY_BL_PIN = 8;

Arduino_ESP32SPI displayBus(DISPLAY_DC_PIN, DISPLAY_CS_PIN,
                           DISPLAY_SCLK_PIN, DISPLAY_MOSI_PIN, GFX_NOT_DEFINED);
Arduino_ST7796 display(&displayBus, DISPLAY_RST_PIN, 1, true);

// --- STATUS-VARIABLEN ---
RTC_DATA_ATTR bool rtcTimeValid = false; // Überlebt Deep Sleep im Akku-Betrieb!
enum class TimeSource : uint8_t { CompileTime, ModemClock, Ntp, Gnss };
RTC_DATA_ATTR TimeSource timeSource = TimeSource::CompileTime;
const char* LOCAL_TIMEZONE = "CET-1CEST,M3.5.0,M10.5.0/3";
bool pmuReady = false;
bool sdReady = false;
uint32_t lastSdRetryMillis = 0;
uint32_t sdEjectStartMillis = 0;
bool sdEjectPaused = false;
const uint32_t SD_EJECT_PAUSE_MS = 20000;
const char* CSV_PATH = "/moordaten_v4.csv";
const char* CSV_HEADER = "Timestamp,TimeSource,TimeQuality,Uptime(s),CO2(ppm),Temperatur(C),Feuchtigkeit(%),Akku(mV),Akku(%),BatteryQuality,USB_Present,USB(mV),BatteryCharging,Event";
bool sensorReady = false;
uint8_t sensorErrorCount = 0;
uint32_t lastSensorRetryMillis = 0;
uint32_t lastMeasurementMillis = 0;
bool sensorFailureActive = false;
// Manueller Kammer-Marker (BOOT lang gedrueckt): reiner Zeitstempel-Marker im CSV, kein Sensorzustand.
enum class ChamberMarker : uint8_t { Unknown, Closed, Open };
ChamberMarker chamberMarker = ChamberMarker::Unknown;
bool displayReady = false;
bool displayHasMeasurement = false;
uint16_t displayCo2 = 0;
float displayTemperature = 0.0f;
float displayHumidity = 0.0f;
uint32_t displayMeasurementMillis = 0;
String displaySdStatus = "Noch kein Schreibversuch";
constexpr uint16_t HISTORY_CAPACITY = 128;
constexpr uint32_t HISTORY_WINDOW_MS = 600000;
struct HistorySample {
    uint32_t timestamp;
    float values[3];
};
HistorySample measurementHistory[HISTORY_CAPACITY];
uint16_t historyNext = 0;
uint16_t historyCount = 0;
bool historyDirty = true;
bool displayBootLogActive = false;
bool gpsPositionValid = false;
double gpsLatitude = 0.0;
double gpsLongitude = 0.0;
uint64_t gpsPositionMillis = 0;
constexpr uint32_t GPS_REFRESH_INTERVAL_MS = 60UL * 60UL * 1000UL;
enum class GpsPowerAction : uint8_t { ModemOn, ModemOff, AntennaOn, AntennaOff };
struct GpsFix {
    double latitude;
    double longitude;
    uint64_t timestampMillis;
};
QueueHandle_t gpsPowerQueue = nullptr;
QueueHandle_t gpsFixQueue = nullptr;
TaskHandle_t gpsWorkerTask = nullptr;
std::atomic<bool> gpsSearching{false};
std::atomic<bool> gpsTrustedClock{false};

void applyGpsPower(GpsPowerAction action) {
    switch (action) {
        case GpsPowerAction::ModemOn:
            PMU.setDC3Voltage(3000);
            PMU.enableDC3();
            break;
        case GpsPowerAction::ModemOff:
            PMU.disableDC3();
            break;
        case GpsPowerAction::AntennaOn:
            PMU.setBLDO2Voltage(3300);
            PMU.enableBLDO2();
            break;
        case GpsPowerAction::AntennaOff:
            PMU.disableBLDO2();
            break;
    }
}

void setGpsPower(GpsPowerAction action) {
    if (gpsWorkerTask && xTaskGetCurrentTaskHandle() == gpsWorkerTask) {
        xQueueSend(gpsPowerQueue, &action, portMAX_DELAY);
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    } else {
        applyGpsPower(action);
    }
}

void serviceGpsWorker() {
    gpsTrustedClock.store(timeSource == TimeSource::Ntp || timeSource == TimeSource::Gnss);
    GpsPowerAction action;
    if (gpsPowerQueue && xQueueReceive(gpsPowerQueue, &action, 0) == pdTRUE) {
        applyGpsPower(action);
        xTaskNotifyGive(gpsWorkerTask);
    }
    GpsFix fix;
    if (gpsFixQueue && xQueueReceive(gpsFixQueue, &fix, 0) == pdTRUE) {
        gpsLatitude = fix.latitude;
        gpsLongitude = fix.longitude;
        gpsPositionMillis = fix.timestampMillis;
        gpsPositionValid = true;
    }
}

// Liefert das Feld mit dem angegebenen Index (0-basiert) aus einer kommagetrennten Zeile.
String csvField(const String& line, uint8_t index) {
    int from = 0;
    for (uint8_t current = 0; current < index; ++current) {
        int comma = line.indexOf(',', from);
        if (comma < 0) return "";
        from = comma + 1;
    }
    int end = line.indexOf(',', from);
    return line.substring(from, end < 0 ? line.length() : end);
}

bool readGpsPosition(const String& response, double maxHdop) {
    int start = response.indexOf("+CGNSINF:");
    if (start < 0 || !response.endsWith("\r\nOK\r\n")) return false;
    String fields = response.substring(start + 9);
    fields.trim();
    if (!fields.startsWith("1,1,")) return false;
    // HDOP ist Feld 10 der SIM7080G-Antwort. Fehlt das Feld, wird die Position nicht verworfen.
    String hdopText = csvField(fields, 10);
    hdopText.trim();
    if (!hdopText.isEmpty()) {
        char* hdopTail = nullptr;
        double hdop = strtod(hdopText.c_str(), &hdopTail);
        if (!*hdopTail && isfinite(hdop) && hdop > maxHdop) return false;
    }
    int utcEnd = fields.indexOf(',', 4);
    int latitudeEnd = fields.indexOf(',', utcEnd + 1);
    int longitudeEnd = fields.indexOf(',', latitudeEnd + 1);
    if (utcEnd < 0 || latitudeEnd < 0 || longitudeEnd < 0) return false;
    String latitudeText = fields.substring(utcEnd + 1, latitudeEnd);
    String longitudeText = fields.substring(latitudeEnd + 1, longitudeEnd);
    char* latitudeTail = nullptr;
    char* longitudeTail = nullptr;
    double latitude = strtod(latitudeText.c_str(), &latitudeTail);
    double longitude = strtod(longitudeText.c_str(), &longitudeTail);
    if (latitudeText.isEmpty() || longitudeText.isEmpty() || *latitudeTail || *longitudeTail ||
        !isfinite(latitude) || !isfinite(longitude) ||
        latitude < -90.0 || latitude > 90.0 || longitude < -180.0 || longitude > 180.0) return false;
    GpsFix fix = {latitude, longitude, esp_timer_get_time() / 1000ULL};
    if (gpsFixQueue) {
        xQueueOverwrite(gpsFixQueue, &fix);
    } else {
        gpsLatitude = fix.latitude;
        gpsLongitude = fix.longitude;
        gpsPositionMillis = fix.timestampMillis;
        gpsPositionValid = true;
    }
    return true;
}

void logDisplayBoot(const String& message, uint16_t color = WHITE) {
    static uint8_t lineCount = 0;
    static String lines[20];
    static uint16_t colors[20];
    if (!displayReady || !displayBootLogActive) return;
    if (lineCount == 20) {
        for (uint8_t row = 1; row < 20; ++row) {
            lines[row - 1] = lines[row];
            colors[row - 1] = colors[row];
        }
        --lineCount;
    }
    lines[lineCount] = message.substring(0, 76);
    colors[lineCount] = color;
    ++lineCount;
    display.fillRect(12, 52, 456, 240, BLACK);
    display.setTextSize(1);
    for (uint8_t row = 0; row < lineCount; ++row) {
        display.setCursor(12, 52 + row * 12);
        display.setTextColor(colors[row]);
        display.print(lines[row]);
    }
}

void recordHistory(uint32_t timestamp, uint16_t co2, float temperature, float humidity) {
    if (!isfinite(temperature) || !isfinite(humidity)) return;
    measurementHistory[historyNext] = {timestamp, {static_cast<float>(co2), temperature, humidity}};
    historyNext = (historyNext + 1) % HISTORY_CAPACITY;
    if (historyCount < HISTORY_CAPACITY) ++historyCount;
    historyDirty = true;
}

// -----------------------------------------------------------------
// HILFSFUNKTION: Setzt die ESP32-Uhr auf die PC-Kompilierzeit (__DATE__, __TIME__)
// -----------------------------------------------------------------
void setRtcFromCompileTime() {
    const char* months = "JanFebMarAprMayJunJulAugSepOctNovDec";
    char monthStr[4];
    int year, day, hour, min, sec;

    sscanf(__DATE__, "%3s %d %d", monthStr, &day, &year);
    sscanf(__TIME__, "%d:%d:%d", &hour, &min, &sec);
    int month = (strstr(months, monthStr) - months) / 3;

    struct tm t = {0};
    t.tm_year = year - 1900;
    t.tm_mon  = month;
    t.tm_mday = day;
    t.tm_hour = hour;
    t.tm_min  = min;
    t.tm_sec  = sec;
    t.tm_isdst = -1;

    time_t epoch = mktime(&t);
    struct timeval tv = { .tv_sec = epoch, .tv_usec = 0 };
    settimeofday(&tv, NULL);
}

// -----------------------------------------------------------------
// HILFSFUNKTION: Holt Datum & Uhrzeit über das SIM7080G Mobilfunkmodem (NITZ)
// -----------------------------------------------------------------
String queryModem(const char* command, uint32_t timeoutMs = 1000) {
    while (Serial1.available()) Serial1.read();
    Serial1.println(command);
    String response;
    uint32_t started = millis();
    while (millis() - started < timeoutMs) {
        while (Serial1.available()) {
            char received = static_cast<char>(Serial1.read());
            if (response.length() >= 2048) return "";
            response += received;
            if (response.endsWith("\r\nOK\r\n") || response.endsWith("\r\nERROR\r\n") ||
                (received == '\n' && response.indexOf("+CME ERROR:") >= 0)) return response;
        }
        delay(10);
    }
    return response;
}

bool modemCommandOk(const char* command, uint32_t timeoutMs = 1000) {
    return queryModem(command, timeoutMs).endsWith("\r\nOK\r\n");
}

// Liest die UTC-Zeit aus einer gueltigen +CGNSINF-Antwort (utcToEpoch liegt in TimeUtils.h).
bool parseGnssUtc(const String& response, time_t& epoch) {
    int start = response.indexOf("+CGNSINF:");
    if (start < 0 || !response.endsWith("\r\nOK\r\n")) return false;
    String fields = response.substring(start + 9);
    fields.trim();
    if (!fields.startsWith("1,1,")) return false;
    int timeEnd = fields.indexOf(',', 4);
    if (timeEnd < 0) return false;
    String utc = fields.substring(4, timeEnd);
    if (utc.length() < 14) return false;
    for (unsigned int position = 0; position < utc.length(); ++position) {
        if (position == 14 && utc[position] == '.' && utc.length() > 15) continue;
        if (position == 14 || utc[position] < '0' || utc[position] > '9') return false;
    }
    int year, month, day, hour, minute, second;
    if (sscanf(utc.c_str(), "%4d%2d%2d%2d%2d%2d", &year, &month, &day,
               &hour, &minute, &second) != 6 || year < 2025 || year >= 2070 ||
        month < 1 || month > 12 || day < 1 || day > 31 ||
        hour > 23 || minute > 59 || second > 59) return false;
    return utcToEpoch(year, month, day, hour, minute, second, epoch);
}

bool setTimeFromGnssResponse(const String& response) {
    time_t epoch = 0;
    if (!parseGnssUtc(response, epoch)) return false;
    struct timeval clockValue = { .tv_sec = epoch, .tv_usec = 0 };
    return settimeofday(&clockValue, nullptr) == 0;
}

// Zeitdrift der Systemuhr gegenueber GNSS: wird im GPS-Task gemessen, aber nur in loop() ins CSV geschrieben.
// Die Uhr wird dabei nie veraendert. Genauigkeit etwa +/- 2 s (Abfragelatenz, ganze Sekunden).
std::atomic<bool> gnssDriftPending{false};
std::atomic<long> gnssDriftSeconds{0};

bool syncGnssOnRunningModem(bool& gnssStopped, bool updateClock = true) {
    gnssStopped = false;
    Serial.printf("GNSS: Mobilfunk aus; Satellitensuche ohne SIM (max. %lu s).\n",
                  static_cast<unsigned long>(GNSS_SYNC_TIMEOUT_MS / 1000));
    logDisplayBoot("GNSS: Mobilfunk aus; Satellitensuche ohne SIM...");
    if (!modemCommandOk("AT+CFUN=0", 10000)) {
        logDisplayBoot("GNSS: Mobilfunk konnte nicht deaktiviert werden", YELLOW);
        Serial.println("GNSS: CFUN=0 fehlgeschlagen.");
        return false;
    }
    bool trustedClock = gpsWorkerTask && xTaskGetCurrentTaskHandle() == gpsWorkerTask ?
                        gpsTrustedClock.load() :
                        timeSource == TimeSource::Ntp || timeSource == TimeSource::Gnss;
    bool xtraImported = importXtraToModem(Serial1, queryModem, trustedClock);
    logDisplayBoot(xtraImported ? "XTRA: Hilfsdaten geprueft und aktiviert" :
                                 "XTRA: nicht verfuegbar; normale GNSS-Suche", xtraImported ? GREEN : YELLOW);
    setGpsPower(GpsPowerAction::AntennaOn);
    bool synced = false;
    if (modemCommandOk("AT+CGNSPWR=1")) {
        if (xtraImported) {
            Serial.println(modemCommandOk("AT+CGNSCOLD", 2000) ?
                           "XTRA: GNSS-Start mit Hilfsdaten angefordert." :
                           "XTRA: Start nicht bestaetigt; pruefe normalen GNSS-Fix.");
        }
        uint32_t started = millis();
        uint32_t lastProgress = started;
        while (millis() - started < GNSS_SYNC_TIMEOUT_MS) {
            uint32_t remaining = GNSS_SYNC_TIMEOUT_MS - (millis() - started);
            String response = queryModem("AT+CGNSINF", min(remaining, uint32_t(1000)));
            bool positionValid = readGpsPosition(response, updateClock ? GPS_MAX_HDOP_CLOCK_SYNC : GPS_MAX_HDOP);
            if (positionValid && !updateClock && trustedClock) {
                time_t gnssEpoch = 0;
                if (parseGnssUtc(response, gnssEpoch)) {
                    gnssDriftSeconds.store(static_cast<long>(time(nullptr) - gnssEpoch));
                    gnssDriftPending.store(true);
                }
            }
            if (positionValid && (!updateClock || setTimeFromGnssResponse(response))) {
                synced = true;
                break;
            }
            if (millis() - lastProgress >= 10000) {
                lastProgress = millis();
                String progress = String("GNSS: warte auf Fix, ") +
                                  String((millis() - started) / 1000) + " s / " +
                                  String(GNSS_SYNC_TIMEOUT_MS / 1000) + " s";
                Serial.println(progress);
                logDisplayBoot(progress);
            }
            uint32_t elapsed = millis() - started;
            if (elapsed < GNSS_SYNC_TIMEOUT_MS) {
                delay(min(uint32_t(1000), GNSS_SYNC_TIMEOUT_MS - elapsed));
            }
        }
    } else {
        Serial.println("GNSS: Einschalten fehlgeschlagen.");
        logDisplayBoot("GNSS: Einschalten fehlgeschlagen", YELLOW);
    }
    gnssStopped = modemCommandOk("AT+CGNSPWR=0");
    setGpsPower(GpsPowerAction::AntennaOff);
    if (!gnssStopped) {
        Serial.println("GNSS: Abschaltbefehl nicht bestaetigt; Modem wird abgeschaltet.");
        logDisplayBoot("GNSS: Abschaltung nicht bestaetigt", YELLOW);
    }
    String result = synced ? (updateClock ? "GNSS: Fix und UTC uebernommen" :
                                            "GNSS: Position erfasst; Uhrzeit bleibt unveraendert") :
                             "GNSS: kein gueltiger Fix innerhalb von 30 s";
    Serial.println(result);
    logDisplayBoot(result, synced ? GREEN : YELLOW);
    return synced;
}

bool syncTimeFromModem(bool positionOnly = false) {
    if (!pmuReady) {
        Serial.println("   Modem-Zeitabfrage ohne PMU nicht moeglich.");
        return false;
    }
    Serial.println("   Pruefe GNSS-Zeit ueber SIM7080G...");
    logDisplayBoot("Modem: Versorgung einschalten und starten...");

    // 1. Stromschiene DC3 (3.0V) für das Modem auf dem AXP2101 einschalten
    setGpsPower(GpsPowerAction::ModemOn);
    delay(300);

    // 2. Modem per PWRKEY-Impuls (1.2 Sekunden) aufwecken
    pinMode(MODEM_PWRKEY_PIN, OUTPUT);
    digitalWrite(MODEM_PWRKEY_PIN, LOW);
    delay(100);
    digitalWrite(MODEM_PWRKEY_PIN, HIGH);
    delay(1200);
    digitalWrite(MODEM_PWRKEY_PIN, LOW);

    Serial1.begin(115200, SERIAL_8N1, MODEM_RX_PIN, MODEM_TX_PIN);
    Serial1.setTimeout(300);

    // 3. Warten, bis Modem auf "AT" antwortet (max. 6 Sekunden)
    bool modemAwake = false;
    uint32_t startWait = millis();
    while (millis() - startWait < 6000) {
        Serial1.println("AT");
        delay(300);
        if (Serial1.find("OK")) {
            modemAwake = true;
            break;
        }
    }

    if (!modemAwake) {
        logDisplayBoot("Modem: antwortet nicht; Zeitabfrage uebersprungen", YELLOW);
        Serial.println("Modem nicht bereit (Übersprungen).");
        Serial1.end();
        setGpsPower(GpsPowerAction::AntennaOff);
        setGpsPower(GpsPowerAction::ModemOff);
        return false;
    }

    modemCommandOk("ATE0");
    bool gnssStopped = false;
    bool gnssSynced = syncGnssOnRunningModem(gnssStopped, !positionOnly);
    bool synced = gnssSynced;
    bool cellularReady = false;
    if (gnssSynced && !positionOnly) {
        timeSource = TimeSource::Gnss;
    } else if (!gnssSynced && !positionOnly) {
        logDisplayBoot("Rueckfall: unbestaetigte Modemuhr abfragen...");
        cellularReady = gnssStopped && modemCommandOk("AT+CFUN=1", 10000);
        if (cellularReady) modemCommandOk("AT+CLTS=1");
    }

    // Frage bis zu 5 Mal nach gültiger Netzzeit (AT+CCLK?)
    for (int i = 0; !synced && cellularReady && i < 5; i++) {
        Serial1.println("AT+CCLK?");
        delay(600);
        String resp = Serial1.readString();
        int idx = resp.indexOf("+CCLK: \"");
        if (idx >= 0) {
            // Format vom Modem: +CCLK: "25/05/14,18:30:15+08"
            int yy, mm, dd, hh, mn, ss, tz;
            char offsetSign;
            String sub = resp.substring(idx + 8);
            if (sscanf(sub.c_str(), "%2d/%2d/%2d,%2d:%2d:%2d%c%2d",
                       &yy, &mm, &dd, &hh, &mn, &ss, &offsetSign, &tz) == 8 &&
                (offsetSign == '+' || offsetSign == '-') && tz >= 0 &&
                tz <= (offsetSign == '-' ? 48 : 56) &&
                mm >= 1 && mm <= 12 && dd >= 1 && dd <= 31 &&
                hh >= 0 && hh <= 23 && mn >= 0 && mn <= 59 && ss >= 0 && ss <= 59) {
                // Prüfen, ob Jahr plausibel ist (>= 2025 und nicht 80 für 1980)
                if (yy >= 25 && yy < 70) {
                    time_t epoch = 0;
                    if (!utcToEpoch(2000 + yy, mm, dd, hh, mn, ss, epoch)) {
                        continue;
                    }
                    epoch -= (offsetSign == '-' ? -tz : tz) * 15 * 60;
                    struct timeval tv = { .tv_sec = epoch, .tv_usec = 0 };
                    synced = settimeofday(&tv, NULL) == 0;
                    if (synced) timeSource = TimeSource::ModemClock;
                    break;
                }
            }
        }
        delay(1000);
    }

    // Modem nach Zeitabfrage wieder sauber ausschalten, um Akku zu sparen
    logDisplayBoot("Modem: Zeitabfrage beendet; ausschalten...");
    Serial1.println("AT+CPOWD=1");
    Serial1.setTimeout(3000);
    Serial1.find("NORMAL POWER DOWN");
    Serial1.end();
    setGpsPower(GpsPowerAction::AntennaOff);
    setGpsPower(GpsPowerAction::ModemOff);

    if (positionOnly) {
        Serial.println("Positionsabfrage beendet; Modem und Antennenversorgung ausgeschaltet.");
    } else if (gnssSynced) {
        logDisplayBoot("GNSS und Modem aus; Antennenversorgung aus", GREEN);
        Serial.println("GNSS-Zeit gesetzt; Modem und Antennenversorgung ausgeschaltet.");
    } else if (synced) {
        logDisplayBoot("Modemuhr uebernommen; Netzabgleich nicht bestaetigt", YELLOW);
        Serial.println("OK (Modemuhr uebernommen; Netzabgleich nicht bestaetigt).");
    } else {
        logDisplayBoot("Modemzeit ungueltig; Kompilierzeit bleibt aktiv", YELLOW);
        Serial.println("Keine SIM/Netzzeit verfügbar (Nutze PC-Kompilierzeit).");
    }
    return synced;
}

void runGpsPositionSearch(bool initialSearch) {
    if (lowBatteryMode.load()) {
        Serial.println("GPS: Positionssuche im Unterspannungsmodus uebersprungen.");
        return;
    }
    gpsSearching.store(true);
    Serial.println(initialSearch ? "GPS: erste Positionssuche im Hintergrund gestartet." :
                                   "GPS: stuendliche Positionssuche gestartet.");
    bool fixed = syncTimeFromModem(true);
    Serial.println(fixed ? "GPS: Positionsfix erfolgreich." :
                           "GPS: kein neuer Fix; bisherige Position bleibt erhalten.");
    gpsSearching.store(false);
}

void gpsRefreshTask(void*) {
    if (!gpsPositionValid) {
        vTaskDelay(pdMS_TO_TICKS(60000));
        runGpsPositionSearch(true);
    }
    TickType_t lastWake = xTaskGetTickCount();
    for (;;) {
        vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(GPS_REFRESH_INTERVAL_MS));
        runGpsPositionSearch(false);
    }
}

void startGpsWorker() {
    if (!pmuReady) return;
    gpsTrustedClock.store(timeSource == TimeSource::Ntp || timeSource == TimeSource::Gnss);
    gpsPowerQueue = xQueueCreate(1, sizeof(GpsPowerAction));
    gpsFixQueue = xQueueCreate(1, sizeof(GpsFix));
    if (!gpsPowerQueue || !gpsFixQueue ||
        xTaskCreate(gpsRefreshTask, "gps-hourly", 8192, nullptr, 1, &gpsWorkerTask) != pdPASS) {
        if (gpsPowerQueue) vQueueDelete(gpsPowerQueue);
        if (gpsFixQueue) vQueueDelete(gpsFixQueue);
        gpsPowerQueue = nullptr;
        gpsFixQueue = nullptr;
        gpsWorkerTask = nullptr;
        Serial.println("GPS: Hintergrundtask konnte nicht gestartet werden.");
        return;
    }
    Serial.println("GPS: Positionssuche alle 60 Minuten eingerichtet.");
}

// -----------------------------------------------------------------
// HILFSFUNKTION: Gibt aktuellen Timestamp als "YYYY-MM-DD HH:MM:SS" zurück
// -----------------------------------------------------------------
String getTimestamp() {
    struct tm timeinfo;
    if (!getLocalTime(&timeinfo, 10)) {
        return String("Uptime_") + String(millis() / 1000) + "s";
    }
    char buf[32];
    strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%S%z", &timeinfo);
    return String(buf);
}

const char* getTimeSourceName() {
    switch (timeSource) {
        case TimeSource::Ntp: return "NTP";
        case TimeSource::Gnss: return "GNSS";
        case TimeSource::ModemClock: return "ModemClock";
        default: return "CompileTime";
    }
}

const char* getTimeQuality() {
    if (timeSource == TimeSource::Ntp || timeSource == TimeSource::Gnss) return "Synced";
    if (timeSource == TimeSource::ModemClock) return "Unverified";
    return "Estimated";
}

// -----------------------------------------------------------------
// HILFSFUNKTION: SD-Karte sauber mounten / nach Ziehen neu initialisieren
// -----------------------------------------------------------------
bool mountSDCard(bool doPowerCycle) {
    sdReady = false;
    if (!pmuReady) return false;
    // Falls die Karte zuvor abgestürzt war, zuerst Treiber schließen
    SD_MMC.end();

    // Optional: Kurzer Hardware-Reset der SD-Karte über den AXP2101 (ALDO3)
    if (doPowerCycle) {
        PMU.disableALDO3();
        delay(250);
        PMU.setALDO3Voltage(3300);
        PMU.enableALDO3();
        delay(250);
    }

    SD_MMC.setPins(SDMMC_CLK_PIN, SDMMC_CMD_PIN, SDMMC_DATA_PIN);

    // Mount-Versuch im 1-Bit-Modus
    if (!SD_MMC.begin("/sdcard", true, false, SDMMC_FREQ_DEFAULT)) {
        sdReady = false;
        return false;
    }

    if (SD_MMC.cardType() == CARD_NONE) {
        SD_MMC.end();
        sdReady = false;
        return false;
    }

    File datenDatei;
    bool needsHeader = !SD_MMC.exists(CSV_PATH);
    bool headerMatches = false;
    if (!needsHeader) {
        datenDatei = SD_MMC.open(CSV_PATH, FILE_READ);
        if (!datenDatei) {
            Serial.println("SD: Vorhandene CSV-Datei kann nicht gelesen werden.");
            SD_MMC.end();
            return false;
        }
        needsHeader = datenDatei.size() == 0;
    }
    if (!needsHeader) {
        String header = datenDatei.readStringUntil('\n');
        header.trim();
        headerMatches = header == CSV_HEADER;
    }
    if (datenDatei) datenDatei.close();
    if (needsHeader) {
        datenDatei = SD_MMC.open(CSV_PATH, FILE_WRITE);
        if (datenDatei) {
            size_t written = datenDatei.println(CSV_HEADER);
            datenDatei.flush();
            headerMatches = written == strlen(CSV_HEADER) + 2 && !datenDatei.getWriteError();
            datenDatei.close();
        }
    }
    if (!headerMatches) {
        Serial.println("SD: CSV-Kopfzeile ungueltig oder nicht schreibbar.");
        SD_MMC.end();
        return false;
    }

    sdReady = true;
    return true;
}

// -----------------------------------------------------------------
// CSV-WARTESCHLANGE: Messzeilen und Ereignisse werden gesammelt (bevorzugt im PSRAM)
// und gebuendelt auf die SD geschrieben. Fehlt die Karte oder wird sie ausgeworfen,
// bleiben die Zeilen erhalten und werden nach dem Wiedereinstecken nachgeschrieben.
// Bei vollem Puffer wird die aelteste Zeile verworfen und spaeter als Ereignis gemeldet.
// -----------------------------------------------------------------
constexpr size_t CSV_LINE_BYTES = 224;
constexpr uint16_t CSV_QUEUE_CAPACITY_PSRAM = 1024;
constexpr uint16_t CSV_QUEUE_CAPACITY_HEAP = 48;
constexpr uint16_t CSV_MAX_LINES_PER_FLUSH = 64;
char* csvQueueStorage = nullptr;
uint16_t csvQueueCapacity = 0;
uint16_t csvQueueHead = 0;
uint16_t csvQueueCount = 0;
uint32_t csvQueueDropped = 0;
uint32_t lastCsvFlushMillis = 0;

void initCsvQueue() {
    if (psramFound()) {
        csvQueueStorage = static_cast<char*>(ps_malloc(CSV_LINE_BYTES * CSV_QUEUE_CAPACITY_PSRAM));
        if (csvQueueStorage) csvQueueCapacity = CSV_QUEUE_CAPACITY_PSRAM;
    }
    if (!csvQueueStorage) {
        csvQueueStorage = static_cast<char*>(malloc(CSV_LINE_BYTES * CSV_QUEUE_CAPACITY_HEAP));
        if (csvQueueStorage) csvQueueCapacity = CSV_QUEUE_CAPACITY_HEAP;
    }
    Serial.printf("CSV: Puffer fuer %u Zeilen %s.\n", static_cast<unsigned>(csvQueueCapacity),
                  csvQueueCapacity == CSV_QUEUE_CAPACITY_PSRAM ? "im PSRAM angelegt" :
                  csvQueueCapacity ? "im internen RAM angelegt (kein PSRAM)" : "NICHT verfuegbar");
}

char* csvQueueSlot(uint16_t offset) {
    return csvQueueStorage + static_cast<size_t>((csvQueueHead + offset) % csvQueueCapacity) * CSV_LINE_BYTES;
}

bool pushCsvLine(const String& line) {
    if (!csvQueueCapacity || line.length() >= CSV_LINE_BYTES) {
        Serial.println("CSV: Zeile konnte nicht gepuffert werden; verworfen.");
        return false;
    }
    if (csvQueueCount == csvQueueCapacity) {
        csvQueueHead = (csvQueueHead + 1) % csvQueueCapacity;
        --csvQueueCount;
        ++csvQueueDropped;
    }
    memcpy(csvQueueSlot(csvQueueCount), line.c_str(), line.length() + 1);
    ++csvQueueCount;
    return true;
}

// -----------------------------------------------------------------
// HILFSFUNKTION: Schreibt wartende Zeilen auf SD und faengt gezogene Karte sofort ab.
// Gibt einen Statustext zurueck (leer, wenn nichts wartet). Zeilen werden erst nach
// erfolgreichem flush() aus dem Puffer entfernt; nach einem Schreibfehler koennen
// einzelne Zeilen deshalb doppelt in der Datei stehen, aber keine gehen verloren.
// -----------------------------------------------------------------
String writePendingToSD(uint16_t maxLines) {
    if (!csvQueueCount) return "";
    if (!pmuReady) return "SD gesperrt (PMU nicht bereit)";
    // 1. Wurde die BOOT-Taste zum sicheren Auswerfen gedrückt?
    if (sdEjectPaused) {
        uint32_t elapsed = millis() - sdEjectStartMillis;
        if (elapsed < SD_EJECT_PAUSE_MS) {
            uint32_t remainSec = (SD_EJECT_PAUSE_MS - elapsed + 999) / 1000;
            return String("SD PAUSIERT (Sicher entfernen: noch ") + String(remainSec) + "s)";
        }
        sdEjectPaused = false;
    }

    // 2. Falls SD aktuell nicht verbunden ist: Alle 10 Sekunden Reconnect probieren!
    bool justReconnected = false;
    if (!sdReady) {
        if (millis() - lastSdRetryMillis >= 10000) {
            lastSdRetryMillis = millis();
            if (mountSDCard(true)) { // Mit ALDO3 Power-Cycle neu einbinden
                justReconnected = true;
            } else {
                return "SD fehlt (Warte auf Karte...)";
            }
        } else {
            return "SD fehlt";
        }
    }

    // 3. Schreibversuch auf die Karte
    File datenDatei = SD_MMC.open(CSV_PATH, FILE_APPEND);
    if (!datenDatei) {
        // Karte wurde im Betrieb gezogen! Sofort Treiber schließen:
        SD_MMC.end();
        sdReady = false;
        lastSdRetryMillis = millis();
        return "SD ENTFERNT (Warte auf Wiedereinstecken...)";
    }

    uint16_t linesWritten = 0;
    bool lineFailed = false;
    while (linesWritten < csvQueueCount && linesWritten < maxLines) {
        const char* line = csvQueueSlot(linesWritten);
        size_t length = strlen(line);
        size_t written = datenDatei.println(line);
        if (written != length + 2) {
            lineFailed = true;
            break;
        }
        ++linesWritten;
    }
    datenDatei.flush();
    // Schlug nur das abschliessende flush() fehl, ist unklar, was auf der Karte ankam:
    // dann bleibt alles im Puffer. Nach einem Zeilenfehler gelten die zuvor geprueften Zeilen als geschrieben.
    bool flushFailed = !lineFailed && datenDatei.getWriteError();
    if (flushFailed) linesWritten = 0;
    bool writeFailed = lineFailed || flushFailed;
    datenDatei.close();

    csvQueueHead = (csvQueueHead + linesWritten) % csvQueueCapacity;
    csvQueueCount -= linesWritten;

    if (writeFailed) {
        SD_MMC.end();
        sdReady = false;
        lastSdRetryMillis = millis();
        return "SD Schreibfehler -> Ausgeworfen";
    }

    return justReconnected ? "SD WIEDERVERBUNDEN & OK!" : "SD OK";
}

// Schreibt den Puffer, wenn die Sammelzeit abgelaufen ist, der Puffer gross genug ist oder
// force gesetzt ist. Im Unterspannungsmodus wird sofort geschrieben (Datensicherheit).
void serviceCsvWriter(bool force = false) {
    if (!csvQueueCount) return;
    uint32_t now = millis();
    uint32_t interval = lowBatteryMode.load() ? 0 : CSV_BATCH_INTERVAL_MS;
    bool due = force || csvQueueCount >= CSV_BATCH_MAX_LINES || now - lastCsvFlushMillis >= interval;
    if (!due) return;
    String status = writePendingToSD(CSV_MAX_LINES_PER_FLUSH);
    displaySdStatus = status;
    if (status == "SD OK" || status == "SD WIEDERVERBUNDEN & OK!") {
        lastCsvFlushMillis = millis();
    }
}

void queueCsvEvent(const char* event) {
    String csvLine = getTimestamp() + "," + getTimeSourceName() + "," + getTimeQuality() + "," +
                     String(millis() / 1000);
    for (uint8_t separator = 0; separator < 10; ++separator) csvLine += ",";
    csvLine += event;
    pushCsvLine(csvLine);
}

// Meldet verworfene Zeilen, sobald wieder geschrieben werden kann.
void reportCsvOverflow() {
    if (!csvQueueDropped || csvQueueCount == csvQueueCapacity) return;
    char event[56];
    snprintf(event, sizeof(event), "CSV_BUFFER_OVERFLOW_%lu_LINES_LOST",
             static_cast<unsigned long>(csvQueueDropped));
    csvQueueDropped = 0;
    queueCsvEvent(event);
}

uint32_t sensorFailureStartMillis = 0;

void markSensorUnavailable(const char* event) {
    sensorReady = false;
    lastSensorRetryMillis = millis();
    if (sensorFailureActive) return;
    sensorFailureActive = true;
    sensorFailureStartMillis = millis();
    queueCsvEvent(event);
}

// I2C-Bus-Entstoerung fuer Wire1: Haelt ein Teilnehmer SDA dauerhaft auf Low (z. B. nach einem
// abgebrochenen Transfer), werden bis zu neun SCL-Takte ausgegeben und danach ein STOP erzeugt.
// Anschliessend wird Wire1 neu gestartet. Liefert true, wenn beide Leitungen danach High sind.
// Hinweis: Das setzt Pull-ups auf dem Bus voraus (am Breakout-Board vorhanden angenommen).
bool recoverI2cBus() {
    Wire1.end();
    pinMode(SENSOR_SDA_PIN, INPUT_PULLUP);
    pinMode(SENSOR_SCL_PIN, OUTPUT_OPEN_DRAIN);
    digitalWrite(SENSOR_SCL_PIN, HIGH);
    delayMicroseconds(10);
    for (uint8_t pulse = 0; pulse < 9 && digitalRead(SENSOR_SDA_PIN) == LOW; ++pulse) {
        digitalWrite(SENSOR_SCL_PIN, LOW);
        delayMicroseconds(10);
        digitalWrite(SENSOR_SCL_PIN, HIGH);
        delayMicroseconds(10);
    }
    // STOP-Bedingung: SDA von Low nach High, waehrend SCL High ist.
    pinMode(SENSOR_SDA_PIN, OUTPUT_OPEN_DRAIN);
    digitalWrite(SENSOR_SDA_PIN, LOW);
    delayMicroseconds(10);
    digitalWrite(SENSOR_SCL_PIN, HIGH);
    delayMicroseconds(10);
    digitalWrite(SENSOR_SDA_PIN, HIGH);
    delayMicroseconds(10);
    bool released = digitalRead(SENSOR_SDA_PIN) == HIGH && digitalRead(SENSOR_SCL_PIN) == HIGH;
    Wire1.begin(SENSOR_SDA_PIN, SENSOR_SCL_PIN, 100000);
    return released;
}

uint8_t sensorRetriesSinceMeasurement = 0;

bool startSensor() {
    lastSensorRetryMillis = millis();
    if (!selectI2cChannel(SCD41_I2C_CHANNEL)) {
        sensorReady = false;
        sensorErrorCount = 0;
        lastMeasurementMillis = millis();
        markSensorUnavailable("I2C_MUX_SELECT_FAILED");
        Serial.println("I2C: TCA9548A Kanal 1 fuer SCD41 nicht erreichbar.");
        return false;
    }
    scd4x.stopPeriodicMeasurement();
    delay(500);
    // Selbstkalibrierung bei jedem Start setzen (nur im RAM des Sensors, kein EEPROM-Verschleiss);
    // der Sensor laedt beim Einschalten sonst den Werkszustand "an".
    uint16_t ascError = scd4x.setAutomaticSelfCalibration(SCD41_AUTO_SELF_CALIBRATION ? 1 : 0);
    uint16_t ascState = 0xFFFF;
    if (ascError == 0 && scd4x.getAutomaticSelfCalibration(ascState) == 0) {
        Serial.printf("SCD41: Selbstkalibrierung %s.\n", ascState ? "an" : "aus");
    } else {
        Serial.printf("SCD41: Selbstkalibrierung nicht bestaetigt (Fehler %u).\n", ascError);
    }
    uint16_t error = SCD41_LOW_POWER_MODE ? scd4x.startLowPowerPeriodicMeasurement()
                                          : scd4x.startPeriodicMeasurement();
    sensorReady = error == 0;
    sensorErrorCount = 0;
    lastMeasurementMillis = millis();
    if (!sensorReady) {
        markSensorUnavailable("SENSOR_START_FAILED");
        Serial.printf("SCD41 Startfehler: %u; neuer Versuch in 30s.\n", error);
    } else {
        if (sensorFailureActive) {
            sensorFailureActive = false;
            queueCsvEvent("SENSOR_RECOVERED");
        }
        Serial.printf("SCD41 bereit (%s); warte auf Messwerte.\n",
                      SCD41_LOW_POWER_MODE ? "Low-Power, 30 s" : "5 s");
    }
    return sensorReady;
}

void reportSensorError(uint16_t error) {
    ++sensorErrorCount;
    if (sensorErrorCount == 1) {
        Serial.printf("SCD41 Kommunikationsfehler: %u\n", error);
    }
    if (sensorErrorCount >= 3) {
        markSensorUnavailable("SENSOR_COMMUNICATION_FAILURE");
        Serial.println("SCD41: drei Fehler; automatische Wiederanmeldung folgt.");
    }
}

constexpr uint8_t DISPLAY_LINE_COUNT = 13;
String displayLinePreviousText[DISPLAY_LINE_COUNT];
uint16_t displayLinePreviousColor[DISPLAY_LINE_COUNT] = {};
bool displayLineCached[DISPLAY_LINE_COUNT] = {};

// Vergisst den Zeilen-Cache, damit nach einem Neuzeichnen des ganzen Bildschirms alle Zeilen wieder erscheinen.
void resetDisplayLineCache() {
    for (uint8_t row = 0; row < DISPLAY_LINE_COUNT; ++row) displayLineCached[row] = false;
}

void drawDisplayLine(uint8_t row, const String& text, uint16_t color) {
    // Zeile 12 (Kammer-Marker) steht rechts neben dem Titel.
    const int16_t positions[] = {8, 306, 58, 88, 130, 172, 224, 246, 306, 30, 266, 282, 14};
    const int16_t leftEdges[] = {408, 270, 12, 100, 100, 100, 12, 12, 12, 408, 12, 12, 252};
    const int16_t widths[] = {60, 198, 228, 140, 140, 140, 228, 228, 252, 60, 228, 228, 150};
    const uint8_t sizes[] = {2, 1, 1, 2, 2, 2, 1, 1, 1, 1, 1, 1, 1};
    if (row >= DISPLAY_LINE_COUNT || (displayLineCached[row] && displayLinePreviousText[row] == text &&
                      displayLinePreviousColor[row] == color)) return;
    uint16_t characters = widths[row] / (6 * sizes[row]);
    String visibleText = text.substring(0, characters);
    while (visibleText.length() < characters) {
        if (row == 1) visibleText = String(' ') + visibleText;
        else visibleText += ' ';
    }
    display.setTextSize(sizes[row]);
    display.setTextColor(color, BLACK);
    display.setCursor(leftEdges[row], positions[row]);
    display.print(visibleText);
    displayLinePreviousText[row] = text;
    displayLinePreviousColor[row] = color;
    displayLineCached[row] = true;
}

void drawHistoryCharts(uint32_t now) {
    static uint32_t lastDrawMillis = 0;
    if (!historyDirty && now - lastDrawMillis < 5000) return;
    lastDrawMillis = now;
    historyDirty = false;
    const char* titles[] = {"CO2 (ppm)", "Temperatur (C)", "Feuchte (%)"};
    const uint16_t colors[] = {CYAN, YELLOW, GREEN};
    const float minimumSpans[] = {100.0f, 2.0f, 10.0f};
    constexpr int16_t plotLeft = 296;
    constexpr int16_t plotWidth = 172;
    constexpr int16_t plotHeight = 42;
    for (uint8_t metric = 0; metric < 3; ++metric) {
        int16_t top = 58 + metric * 76;
        int16_t plotTop = top + 16;
        display.fillRect(252, top, 216, 74, BLACK);
        display.setTextSize(1);
        display.setTextColor(colors[metric]);
        display.setCursor(252, top);
        display.print(titles[metric]);
        bool hasValues = false;
        float minimum = 0.0f;
        float maximum = 0.0f;
        for (uint16_t offset = 0; offset < historyCount; ++offset) {
            uint16_t index = (historyNext + HISTORY_CAPACITY - historyCount + offset) % HISTORY_CAPACITY;
            const HistorySample& sample = measurementHistory[index];
            if (now - sample.timestamp > HISTORY_WINDOW_MS) continue;
            float value = sample.values[metric];
            if (!hasValues) minimum = maximum = value;
            minimum = min(minimum, value);
            maximum = max(maximum, value);
            hasValues = true;
        }
        uint16_t gridColor = display.color565(60, 60, 60);
        display.drawRect(plotLeft, plotTop, plotWidth, plotHeight, gridColor);
        display.drawFastHLine(plotLeft, plotTop + plotHeight / 2, plotWidth, gridColor);
        if (!hasValues) {
            display.setCursor(plotLeft + 8, plotTop + 18);
            display.print("Warte auf Messwerte");
            continue;
        }
        float span = max(maximum - minimum, minimumSpans[metric]);
        float center = (minimum + maximum) / 2.0f;
        minimum = center - span * 0.6f;
        maximum = center + span * 0.6f;
        display.setTextColor(WHITE);
        display.setCursor(252, plotTop);
        display.print(String(maximum, metric == 0 ? 0 : 1));
        display.setCursor(252, plotTop + plotHeight - 8);
        display.print(String(minimum, metric == 0 ? 0 : 1));
        bool hasPrevious = false;
        int16_t previousX = 0;
        int16_t previousY = 0;
        uint32_t previousTimestamp = 0;
        for (uint16_t offset = 0; offset < historyCount; ++offset) {
            uint16_t index = (historyNext + HISTORY_CAPACITY - historyCount + offset) % HISTORY_CAPACITY;
            const HistorySample& sample = measurementHistory[index];
            uint32_t age = now - sample.timestamp;
            if (age > HISTORY_WINDOW_MS) continue;
            int16_t pointX = plotLeft + 1 + static_cast<uint32_t>(
                (HISTORY_WINDOW_MS - age) * (plotWidth - 3ULL) / HISTORY_WINDOW_MS);
            int16_t pointY = plotTop + plotHeight - 2 - static_cast<int16_t>(
                (sample.values[metric] - minimum) / (maximum - minimum) * (plotHeight - 3));
            if (hasPrevious && sample.timestamp - previousTimestamp <= CHART_LINE_GAP_MS) {
                display.drawLine(previousX, previousY, pointX, pointY, colors[metric]);
            } else {
                display.drawPixel(pointX, pointY, colors[metric]);
            }
            previousX = pointX;
            previousY = pointY;
            previousTimestamp = sample.timestamp;
            hasPrevious = true;
        }
    }
}

void updateDisplay(bool force = false) {
    static uint32_t lastRefreshMillis = 0;
    uint32_t now = millis();
    if (!displayReady || displaySleeping || displayBootLogActive ||
        (!force && now - lastRefreshMillis < 1000)) return;
    lastRefreshMillis = now;

    struct tm timeinfo;
    char timestamp[24];
    if (getLocalTime(&timeinfo, 10)) {
        strftime(timestamp, sizeof(timestamp), "%H:%M", &timeinfo);
        drawDisplayLine(0, timestamp, WHITE);
        strftime(timestamp, sizeof(timestamp), "%d.%m.%Y", &timeinfo);
        drawDisplayLine(9, timestamp, display.color565(160, 160, 160));
    } else {
        drawDisplayLine(0, "--:--", YELLOW);
        drawDisplayLine(9, "--.--.----", YELLOW);
    }
    String clockStatus = timeSource == TimeSource::Ntp ? "Zeit: WLAN / NTP" :
                         timeSource == TimeSource::Gnss ? "Zeit: GNSS" :
                         timeSource == TimeSource::ModemClock ? "Zeit: Modemuhr (unbestaetigt)" :
                         "Zeit: Kompilierzeit (geschaetzt)";
    drawDisplayLine(1, clockStatus, display.color565(160, 160, 160));

    bool fresh = displayHasMeasurement && sensorReady && sensorErrorCount == 0 &&
                 now - displayMeasurementMillis < SENSOR_NO_MEASUREMENT_TIMEOUT_MS;
    String sensorStatus = !sensorReady ? "Sensor: Wiederanmeldung" :
                          sensorErrorCount > 0 ? "Sensor: Kommunikationsfehler" :
                          !displayHasMeasurement ? "Sensor: Warte auf Messwerte" :
                          !fresh ? "Sensor: Messwerte veraltet" :
                          "Sensor: Bereit";
    drawDisplayLine(2, sensorStatus, fresh ? GREEN : YELLOW);
    drawDisplayLine(3, fresh ? String(displayCo2) + " ppm" : "-- ppm", CYAN);
    drawDisplayLine(4, fresh ? String(displayTemperature, 1) + " C" : "-- C", YELLOW);
    drawDisplayLine(5, fresh ? String(displayHumidity, 1) + " %" : "-- %", GREEN);

    if (pmuReady) {
        if (PMU.isBatteryConnect()) {
            uint16_t millivolts = PMU.getBattVoltage();
            int percent = PMU.getBatteryPercent();
            bool estimated = millivolts > 2500 && (percent <= 0 || percent > 100);
            if (estimated) percent = constrain(map(millivolts, 3300, 4150, 0, 100), 0, 100);
            String battery = millivolts > 2500 ?
                String("Akku: ") + String(millivolts / 1000.0f, 2) + " V  " +
                (estimated ? "~" : "") + String(percent) + "%" : "Akku: Spannung ungueltig";
            if (PMU.isCharging()) battery += "  laedt";
            if (lowBatteryMode.load()) battery += "  SPARMODUS";
            drawDisplayLine(6, battery, WHITE);
        } else {
            drawDisplayLine(6, "Akku: nicht erkannt", YELLOW);
        }
        bool usbPresent = PMU.isVbusIn();
        drawDisplayLine(7, usbPresent ? String("USB: ") + String(PMU.getVbusVoltage() / 1000.0f, 2) + " V" : "USB: nicht vorhanden", WHITE);
    } else {
        drawDisplayLine(6, "Akku: PMU nicht bereit", YELLOW);
        drawDisplayLine(7, "USB: unbekannt", YELLOW);
    }

    uint32_t ejectElapsed = now - sdEjectStartMillis;
    bool ejectActive = sdEjectPaused && ejectElapsed < SD_EJECT_PAUSE_MS;
    String sdSummary = !pmuReady ? "SD: PMU nicht bereit" :
                       ejectActive ? String("SD: Sicher entfernen, ") +
                           String((SD_EJECT_PAUSE_MS - ejectElapsed + 999) / 1000) + " s" :
                       sdEjectPaused ? "SD: Warte auf naechsten Schreibversuch" :
                       sdReady ? (displaySdStatus == "Noch kein Schreibversuch" ?
                           "SD: Bereit; warte auf erste Messung" : "SD: Aufzeichnung aktiv") :
                       displaySdStatus.startsWith("SD Schreibfehler") ?
                           "SD: Schreibfehler; erneuter Versuch folgt" :
                       csvQueueCount ? String("SD: Nicht bereit; ") + String(csvQueueCount) + " Zeilen im Puffer" :
                           "SD: Nicht bereit; Karte/Datei pruefen";
    drawDisplayLine(8, sdSummary, sdReady && !ejectActive ? GREEN : YELLOW);
    drawDisplayLine(12, chamberMarker == ChamberMarker::Closed ? "Marker: Kammer ZU" :
                        chamberMarker == ChamberMarker::Open ? "Marker: Kammer AUF" :
                        "Marker: Kammer unbekannt",
                    chamberMarker == ChamberMarker::Closed ? CYAN : display.color565(160, 160, 160));
    drawDisplayLine(10, gpsPositionValid ? String("GPS: ") + String(gpsLatitude, 5) +
                    ", " + String(gpsLongitude, 5) : "GPS: kein gueltiger Fix",
                    gpsPositionValid ? WHITE : YELLOW);
    drawDisplayLine(11, gpsSearching.load() ? String("GPS: Positionssuche laeuft...") :
                    gpsPositionValid ? String("Letzter Fix: vor ") +
                  String(static_cast<uint32_t>((esp_timer_get_time() / 1000ULL -
                      gpsPositionMillis) / 60000ULL)) + " min" :
                    "Position: noch nicht verfuegbar", display.color565(160, 160, 160));
    drawHistoryCharts(now);
}

void startDisplay() {
    pinMode(DISPLAY_BL_PIN, OUTPUT);
    digitalWrite(DISPLAY_BL_PIN, LOW);
    if (!pmuReady) {
        Serial.println("Displaystart ohne PMU uebersprungen.");
        return;
    }
    if (!display.begin(10000000)) {
        Serial.println("Displaytreiber konnte nicht gestartet werden.");
        return;
    }

    display.fillScreen(BLACK);
    display.draw16bitRGBBitmap((display.width() - GOETHE_BOOT_WIDTH) / 2,
                              (display.height() - GOETHE_BOOT_HEIGHT) / 2,
                              GOETHE_BOOT_IMAGE, GOETHE_BOOT_WIDTH, GOETHE_BOOT_HEIGHT);
    digitalWrite(DISPLAY_BL_PIN, HIGH);
    delay(3000);

    display.fillScreen(BLACK);
    display.setTextWrap(false);
    display.setTextColor(WHITE);
    display.setTextSize(3);
    display.setCursor(16, 16);
    display.print("Systemstart");
    display.drawFastHLine(12, 38, 456, CYAN);
    displayReady = true;
    displayBootLogActive = true;
    digitalWrite(DISPLAY_BL_PIN, HIGH);
    Serial.println("Startprotokoll auf Display aktiv.");
}

void showLiveDisplay(bool waking = false) {
    if (!displayReady) return;
    displaySleeping = false;
    lastDisplayActivityMillis = millis();
    displayBootLogActive = false;
    display.fillScreen(BLACK);
    display.setTextColor(WHITE);
    display.setTextSize(2);
    display.setCursor(12, 10);
    display.print("Umwelt-Messstation");
    uint16_t dividerColor = display.color565(60, 60, 60);
    display.drawFastHLine(12, 48, 456, dividerColor);
    display.drawFastVLine(245, 58, 236, dividerColor);
    display.drawFastHLine(12, 208, 228, dividerColor);
    display.drawFastHLine(12, 300, 456, dividerColor);
    display.setTextSize(1);
    display.setTextColor(display.color565(160, 160, 160));
    display.setCursor(12, 92);
    display.print("CO2");
    display.setCursor(12, 134);
    display.print("Temperatur");
    display.setCursor(12, 176);
    display.print("Feuchte");
    display.setCursor(296, 286);
    display.print("-10 min");
    display.setCursor(438, 286);
    display.print("jetzt");
    historyDirty = true;
    resetDisplayLineCache();
    updateDisplay(true);
    Serial.println(waking ? "Display durch Touch aufgeweckt." : "Live-Anzeige gestartet.");
}

void wakeDisplay() {
    if (!displayReady || !displaySleeping) return;
    display.displayOn();
    digitalWrite(DISPLAY_BL_PIN, HIGH);
    showLiveDisplay(true);
}

void sleepDisplayIfIdle(uint32_t now) {
    // Ohne funktionierenden Touch laesst sich ein schlafendes Display nicht wecken: dann wach lassen.
    uint32_t timeout = lowBatteryMode.load() ? LOW_BATTERY_DISPLAY_TIMEOUT_MS : DISPLAY_IDLE_TIMEOUT_MS;
    if (!displayReady || displayBootLogActive || displaySleeping || !touchControllerReady ||
        now - lastDisplayActivityMillis < timeout) return;
    display.displayOff();
    digitalWrite(DISPLAY_BL_PIN, LOW);
    displaySleeping = true;
    Serial.printf("Display nach %lu s ohne Touch in Sleep versetzt.\n",
                  static_cast<unsigned long>(timeout / 1000));
}

void setup() {
    setCpuFrequencyMhz(CPU_FREQUENCY_MHZ);
    Serial.begin(115200);
    // Hinweis: Der Arduino-Core (HWCDC) blockiert bei getrenntem USB nicht (er leert den Puffer sofort),
    // ein setTxTimeoutMs(0) ist daher nicht noetig und wuerde bei verbundenem Rechner Zeilen kuerzen.
    initCsvQueue();

    // WICHTIG: Unterdrückt die endlosen roten 0x107-Treiberfehler im Monitor,
    // wenn die SD-Karte im Betrieb gezogen wird!
    esp_log_level_set("sdmmc_req", ESP_LOG_NONE);
    esp_log_level_set("sdmmc_cmd", ESP_LOG_NONE);
    esp_log_level_set("diskio_sdmmc", ESP_LOG_NONE);
    esp_log_level_set("vfs_fat_sdmmc", ESP_LOG_NONE);
    esp_log_level_set("vfs_api", ESP_LOG_NONE);

    pinMode(BOOT_BUTTON_PIN, INPUT_PULLUP);

    uint32_t serialTimer = millis();
    while (!Serial && (millis() - serialTimer < 3000)) {
        delay(50);
    }
    delay(500);

    Serial.println("\n========================================================");
    Serial.println("   Moor-Sensor System Start (Hotplug-SD & Auto-RTC)     ");
    Serial.println("========================================================");

    // -----------------------------------------------------------------
    // SCHRITT 1: STROM-CHIP (AXP2101) AUF INTERNEM BUS (GPIO 15/7) STARTEN
    // -----------------------------------------------------------------
    Serial.print("1. PMU (AXP2101) auf GPIO 15/7 starten... ");
    Wire.begin(PMU_SDA_PIN, PMU_SCL_PIN, 400000);

    pmuReady = PMU.begin(Wire, AXP2101_SLAVE_ADDRESS, PMU_SDA_PIN, PMU_SCL_PIN);
    if (!pmuReady) {
        Serial.println("FEHLER! PMU antwortet nicht.");
    } else {
        Serial.println("Erfolgreich! PMU ist BEREIT.");

        PMU.setDC1Voltage(3300);
        PMU.enableDC1();

        // ALDO3 (3.3V) versorgt den MicroSD-Slot
        PMU.setALDO3Voltage(3300);
        PMU.enableALDO3();

        // BLDO1 (3.3V) für externe Sensoren
        PMU.setBLDO1Voltage(3300);
        PMU.enableBLDO1();

        // TS-Pin abschalten, damit der 2-polige 18650-Halter sauber gemessen wird
        PMU.disableTSPinMeasure();
        PMU.enableBattDetection();
        PMU.enableBattVoltageMeasure();
        PMU.enableVbusVoltageMeasure();
        PMU.enableSystemVoltageMeasure();

        PMU.setChargerConstantCurr(XPOWERS_AXP2101_CHG_CUR_500MA);
        PMU.setChargeTargetVoltage(XPOWERS_AXP2101_CHG_VOL_4V2);
    }

    delay(400);

    startDisplay();
    logDisplayBoot("Umwelt-Messstation: Systemstart");
    logDisplayBoot(pmuReady ? "1. PMU AXP2101 auf GPIO 15/7: BEREIT" :
                             "1. PMU: FEHLER", pmuReady ? GREEN : YELLOW);
    logDisplayBoot("   Versorgung: DC1, SD-Karte, BLDO1 eingerichtet");
    initXtraCache();

    // -----------------------------------------------------------------
    // SCHRITT 2: ZEITSYNCHRONISATION (Deep-Sleep-RTC -> WLAN -> Modem -> PC)
    // -----------------------------------------------------------------
    Serial.println("2. Prüfe Systemuhrzeit (RTC)...");
    logDisplayBoot("2. Systemuhr pruefen...");
    configTzTime(LOCAL_TIMEZONE, "pool.ntp.org", "time.nist.gov");

    struct tm timeinfo;
    bool hasValidRtc = getLocalTime(&timeinfo, 50) && (timeinfo.tm_year >= (2025 - 1900));

    if (hasValidRtc && rtcTimeValid &&
        (timeSource == TimeSource::Ntp || timeSource == TimeSource::Gnss)) {
        logDisplayBoot("RTC: vorhandene Uhrzeit wird weiterverwendet", GREEN);
        Serial.println("   -> Uhrzeit lief im RTC-Speicher weiter (Warmstart/DeepSleep)!");
    } else {
        // Basis: PC-Kompilierzeit setzen, damit wir nie im Jahr 1970 landen
        setRtcFromCompileTime();
        logDisplayBoot("RTC: Kompilierzeit als vorlaeufige Basis gesetzt");
        timeSource = TimeSource::CompileTime;
        bool syncedExternal = false;

        // Versuch A: Über WLAN (falls eingetragen)
        if (hasConfiguredWifiProfiles()) {
            logDisplayBoot("WLAN: verbinden fuer NTP-Zeitabgleich...");
            Serial.printf("   Verbinde mit WLAN (%u Profile) fuer NTP... ",
                          static_cast<unsigned>(WIFI_ACCESS_POINT_COUNT));
            sntp_stop();
            wifiDisconnectReason = 0;
            auto wifiEventId = WiFi.onEvent([](WiFiEvent_t event, WiFiEventInfo_t info) {
                wifiDisconnectReason = info.wifi_sta_disconnected.reason;
            }, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
            uint32_t t0 = millis();
            uint32_t lastProgress = t0;
            bool wifiConnected = false;
            while (!wifiConnected && millis() - t0 < WIFI_CONNECT_TIMEOUT_MS) {
                wifiConnected = connectWifiProfiles(WIFI_ACCESS_POINTS, WIFI_ACCESS_POINT_COUNT,
                                                    WIFI_CONNECT_TIMEOUT_MS - (millis() - t0));
                if (wifiConnected) break;
                delay(250);
                Serial.print(".");
                if (millis() - lastProgress >= 5000) {
                    lastProgress = millis();
                    logDisplayBoot(String("WLAN: warte auf Verbindung, ") +
                                   String((millis() - t0) / 1000) + " s / " +
                                   String(WIFI_CONNECT_TIMEOUT_MS / 1000) + " s");
                }
            }
            if (WiFi.status() == WL_CONNECTED) {
                Serial.print(" verbunden, IP: ");
                Serial.println(WiFi.localIP());
                logDisplayBoot("WLAN: verbunden; warte auf NTP-Antwort...");
                sntp_set_sync_status(SNTP_SYNC_STATUS_RESET);
                configTzTime(LOCAL_TIMEZONE, "pool.ntp.org", "time.nist.gov");
                uint32_t syncStart = millis();
                while (millis() - syncStart < 10000) {
                    if (sntp_get_sync_status() == SNTP_SYNC_STATUS_COMPLETED) {
                        syncedExternal = true;
                        break;
                    }
                    delay(100);
                }
            }
            if (syncedExternal) {
                logDisplayBoot("NTP: Uhrzeit erfolgreich synchronisiert", GREEN);
                Serial.println(" OK (WLAN-NTP synchronisiert!)");
                timeSource = TimeSource::Ntp;
                logDisplayBoot("XTRA: Hilfsdaten ueber WLAN aktualisieren...");
                bool xtraReady = refreshXtraCache();
                logDisplayBoot(xtraReady ? "XTRA: Flash-Cache aktuell" :
                                          "XTRA: Download nicht verfuegbar; GNSS bleibt nutzbar",
                                          xtraReady ? GREEN : YELLOW);
            } else {
                if (WiFi.status() == WL_CONNECTED) {
                    logDisplayBoot("NTP: keine Zeitantwort trotz WLAN-Verbindung", YELLOW);
                    Serial.println("NTP: keine Zeitantwort; Internet/DNS/UDP-Port 123 pruefen.");
                } else {
                    uint8_t reason = wifiDisconnectReason;
                    String failure = String("WLAN fehlgeschlagen: Status ") +
                                     String(static_cast<int>(WiFi.status())) + ", Grund " + String(reason);
                    logDisplayBoot(failure, YELLOW);
                    Serial.println(failure);
                    if (reason == 201) {
                        logDisplayBoot("Accesspoint nicht gefunden: 2,4 GHz und Empfang pruefen", YELLOW);
                        Serial.println("WLAN: Accesspoint nicht gefunden; 2,4 GHz, Reichweite und SSID pruefen.");
                    } else if (reason == 202 || reason == 15 || reason == 204) {
                        logDisplayBoot("Anmeldung/Handshake fehlgeschlagen; WPA-Einstellungen pruefen", YELLOW);
                        Serial.println("WLAN: Anmeldung/Handshake fehlgeschlagen; AP-Sicherheit und Zugangsdaten pruefen.");
                    }
                }
            }
            WiFi.removeEvent(wifiEventId);
            WiFi.disconnect(true);
            WiFi.mode(WIFI_OFF);
        } else {
            logDisplayBoot("WLAN: nicht konfiguriert; versuche GNSS");
        }

        // Versuch B: Über SIM7080G Mobilfunkmast (falls kein WLAN genutzt wurde)
        if (!syncedExternal) {
            syncTimeFromModem();
        }

        rtcTimeValid = timeSource == TimeSource::Ntp || timeSource == TimeSource::Gnss;
    }
    sntp_stop();
    Serial.print("   Aktuelle Systemzeit: ");
    Serial.println(getTimestamp());
    Serial.printf("   Zeitquelle: %s (%s)\n", getTimeSourceName(), getTimeQuality());
    logDisplayBoot(String("Zeit: ") + getTimestamp());
    logDisplayBoot(String("Quelle: ") + getTimeSourceName() + " / " + getTimeQuality());

    // -----------------------------------------------------------------
    // SCHRITT 3: INTERNE MICRO-SD-KARTE INITIALISIEREN
    // -----------------------------------------------------------------
    Serial.print("3. MicroSD-Karte prüfen (Pins 38/39/40)... ");
    logDisplayBoot("3. MicroSD und CSV-Datei pruefen...");
    if (mountSDCard(false)) {
        logDisplayBoot("SD: BEREIT; CSV-Kopfzeile geprueft", GREEN);
        Serial.println("BEREIT (Hot-Plug aktiv: BOOT-Taste = Sicher auswerfen).");
    } else {
        logDisplayBoot("SD: fehlt oder nicht bereit; erneuter Versuch im Betrieb", YELLOW);
        Serial.println("KEINE KARTE (Sobald Sie eine Karte einschieben, verbindet sie automatisch!).");
    }

    // -----------------------------------------------------------------
    // SCHRITT 4: EXTERNEN I2C-BUS (Wire1) & SCD41 CO2-SENSOR STARTEN
    // -----------------------------------------------------------------
    Serial.printf("4. Starte Sensor-I2C-Bus auf SDA=%d, SCL=%d...\n", SENSOR_SDA_PIN, SENSOR_SCL_PIN);
    logDisplayBoot("4. Sensorbus starten: SDA=TXD, SCL=RXD");
    Wire1.begin(SENSOR_SDA_PIN, SENSOR_SCL_PIN, 100000);

    touchControllerReady = beginTouchController();
    lastTouchInitAttemptMillis = millis();
    Serial.println(touchControllerReady ? "FT6336U Touchcontroller an TCA-Kanal 0 bereit." :
                                          "FT6336U an TCA-Kanal 0 nicht gefunden; neue Suche alle 30 s, Display bleibt solange an.");
    if (selectI2cChannel(TOUCH_I2C_CHANNEL)) {
        Serial.println("TCA9548A bereit; Touch an Kanal 0, SCD41 an Kanal 1.");
    } else {
        Serial.println("TCA9548A auf Wire1 nicht erreichbar; Sensorstart wird erneut versucht.");
    }
    scd4x.begin(Wire1);
    if (startSensor()) {
        logDisplayBoot("SCD41: BEREIT; erste Messung folgt", GREEN);
    } else {
        logDisplayBoot("SCD41: Startfehler; Wiederanmeldung in 30 s", YELLOW);
    }
    logDisplayBoot("Systemstart abgeschlossen", GREEN);
    Serial.println("Systemstart abgeschlossen.");
    delay(1000);
    showLiveDisplay();
    startXtraUpdater(WIFI_ACCESS_POINTS, WIFI_ACCESS_POINT_COUNT,
                     LOCAL_TIMEZONE, WIFI_CONNECT_TIMEOUT_MS);
    startGpsWorker();

    // Task-Watchdog erst nach dem langen, blockierenden Start einschalten. 60 s Frist, weil
    // SD-Mount und Display-Neuaufbau in loop() mehrere Sekunden dauern koennen.
    esp_task_wdt_init(WATCHDOG_TIMEOUT_S, true);
    esp_task_wdt_add(nullptr);
}

// Schreibt den CSV-Puffer vollstaendig (mit begrenzten Versuchen), z. B. vor Auswerfen oder Neustart.
void flushCsvBlocking() {
    for (uint8_t attempt = 0; attempt < 16 && csvQueueCount && sdReady; ++attempt) {
        writePendingToSD(CSV_MAX_LINES_PER_FLUSH);
    }
}

// Unterspannungsmodus: schaltet bei laenger niedriger Akkuspannung (ohne USB) Display-Dauer,
// GPS-Suche und CSV-Sammelzeit auf Sparbetrieb. Mit Hysterese, damit er nicht flattert.
void servicePowerState(uint32_t now) {
    static uint32_t lastCheckMillis = 0;
    static uint8_t lowReadings = 0;
    if (!pmuReady || now - lastCheckMillis < POWER_CHECK_INTERVAL_MS) return;
    lastCheckMillis = now;
    if (!PMU.isBatteryConnect()) return;
    uint16_t millivolts = PMU.getBattVoltage();
    bool usbPresent = PMU.isVbusIn();
    if (millivolts <= 2500) return;  // ungueltiger Messwert
    if (!lowBatteryMode.load()) {
        lowReadings = (!usbPresent && millivolts < LOW_BATTERY_ENTER_MV) ? lowReadings + 1 : 0;
        if (lowReadings >= LOW_BATTERY_CONFIRM_READINGS) {
            lowBatteryMode.store(true);
            lowReadings = 0;
            char event[48];
            snprintf(event, sizeof(event), "LOW_BATTERY_MODE_ON_%umV", static_cast<unsigned>(millivolts));
            queueCsvEvent(event);
            Serial.printf("Energie: Unterspannungsmodus an (%u mV).\n", static_cast<unsigned>(millivolts));
        }
    } else if (usbPresent || millivolts >= LOW_BATTERY_EXIT_MV) {
        lowBatteryMode.store(false);
        char event[48];
        snprintf(event, sizeof(event), "LOW_BATTERY_MODE_OFF_%umV", static_cast<unsigned>(millivolts));
        queueCsvEvent(event);
        Serial.printf("Energie: Unterspannungsmodus aus (%u mV).\n", static_cast<unsigned>(millivolts));
    }
}

// Seltene Diagnoseausgabe (nur seriell): Heap, PSRAM, Puffer und Stack-Reserven der Tasks.
void serviceDiagnostics(uint32_t now) {
    static uint32_t lastDiagnosticsMillis = 0;
    static bool lowHeapReported = false;
    if (now - lastDiagnosticsMillis < DIAGNOSTICS_INTERVAL_MS) return;
    lastDiagnosticsMillis = now;
    uint32_t minFreeHeap = ESP.getMinFreeHeap();
    Serial.printf("Diagnose: Heap frei %u B (Minimum %u B), PSRAM frei %u B, CSV-Puffer %u Zeilen, "
                  "Stack-Reserve loop %u B, gps-Task %u B\n",
                  static_cast<unsigned>(ESP.getFreeHeap()), static_cast<unsigned>(minFreeHeap),
                  static_cast<unsigned>(ESP.getFreePsram()), static_cast<unsigned>(csvQueueCount),
                  static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)),
                  gpsWorkerTask ? static_cast<unsigned>(uxTaskGetStackHighWaterMark(gpsWorkerTask)) : 0U);
    if (minFreeHeap < 30000 && !lowHeapReported) {
        lowHeapReported = true;
        char event[40];
        snprintf(event, sizeof(event), "LOW_HEAP_MIN_%uB", static_cast<unsigned>(minFreeHeap));
        queueCsvEvent(event);
    }
}

// BOOT-Taste: kurz (< 2 s) = SD sicher auswerfen (beim Loslassen), lang (>= 2 s) = Kammer-Marker umschalten.
void serviceBootButton(uint32_t now) {
    static bool lastReading = HIGH;
    static bool stableState = HIGH;
    static uint32_t changeMillis = 0;
    static uint32_t pressStartMillis = 0;
    static bool longPressHandled = false;
    bool reading = digitalRead(BOOT_BUTTON_PIN);
    if (reading != lastReading) {
        changeMillis = now;
        lastReading = reading;
    }
    if (now - changeMillis >= 50 && reading != stableState) {
        stableState = reading;
        if (stableState == LOW) {
            pressStartMillis = now;
            longPressHandled = false;
        } else if (!longPressHandled) {
            // Gepufferte Zeilen zuerst schreiben, damit beim Entnehmen nichts im RAM zurueckbleibt.
            flushCsvBlocking();
            SD_MMC.end();
            sdReady = false;
            sdEjectStartMillis = now;
            sdEjectPaused = true;
            Serial.printf("SD ausgeworfen (%u Zeilen noch gepuffert). 20s Zeit zum Entfernen/Wechseln.\n",
                          static_cast<unsigned>(csvQueueCount));
        }
    }
    if (stableState == LOW && !longPressHandled && now - pressStartMillis >= BOOT_LONG_PRESS_MS) {
        longPressHandled = true;
        chamberMarker = chamberMarker == ChamberMarker::Closed ? ChamberMarker::Open : ChamberMarker::Closed;
        queueCsvEvent(chamberMarker == ChamberMarker::Closed ? "CHAMBER_CLOSED" : "CHAMBER_OPEN");
        Serial.println(chamberMarker == ChamberMarker::Closed ? "Marker: Kammer ZU im CSV vermerkt." :
                                                                 "Marker: Kammer AUF im CSV vermerkt.");
        lastDisplayActivityMillis = now;
    }
}

void loop() {
    esp_task_wdt_reset();
    if (consumeXtraNtpSync()) {
        char event[48];
        snprintf(event, sizeof(event), "TIME_SYNC_NTP_FROM_%s", getTimeSourceName());
        timeSource = TimeSource::Ntp;
        rtcTimeValid = true;
        queueCsvEvent(event);  // Zeitstempel dieser Zeile gehoert schon zur neuen Uhrzeit
        Serial.println("Hintergrund: Uhrzeit ueber WLAN/NTP synchronisiert.");
    }
    serviceGpsWorker();
    if (gnssDriftPending.exchange(false)) {
        char event[48];
        snprintf(event, sizeof(event), "GNSS_TIME_DRIFT_%+ldS", gnssDriftSeconds.load());
        queueCsvEvent(event);
        Serial.printf("Zeit: Abweichung der Systemuhr gegenueber GNSS %+ld s (Uhr unveraendert).\n",
                      gnssDriftSeconds.load());
    }
    static uint32_t lastSensorPollMillis = 0;
    uint32_t now = millis();
    serviceBootButton(now);
    updateDisplay();
    serviceTouchInput();
    sleepDisplayIfIdle(millis());
    servicePowerState(now);
    serviceDiagnostics(now);
    reportCsvOverflow();
    delay(20);
    serviceCsvWriter();

    // Dauerhafter Sensorausfall: nach SENSOR_RESTART_AFTER_MS einmal sauber neu starten (geplanter Neustart).
    if (sensorFailureActive && now - sensorFailureStartMillis >= SENSOR_RESTART_AFTER_MS) {
        queueCsvEvent("RESTART_AFTER_SENSOR_OUTAGE");
        flushCsvBlocking();
        Serial.println("SCD41: Ausfall seit ueber 2 Stunden; Neustart.");
        delay(200);
        ESP.restart();
    }
    if (!sensorReady) {
        if (now - lastSensorRetryMillis >= 30000) {
            if (sensorRetriesSinceMeasurement >= SENSOR_BUS_RECOVERY_AFTER_FAILURES) {
                bool released = recoverI2cBus();
                queueCsvEvent(released ? "I2C_BUS_RECOVERY_OK" : "I2C_BUS_RECOVERY_BUS_STILL_LOW");
                Serial.println(released ? "I2C: Bus entstoert, SDA/SCL High." :
                                          "I2C: Bus entstoert, aber SDA/SCL bleiben Low (Hardware pruefen).");
                sensorRetriesSinceMeasurement = 0;
            }
            ++sensorRetriesSinceMeasurement;
            startSensor();
        }
        return;
    }
    if (now - lastMeasurementMillis >= SENSOR_NO_MEASUREMENT_TIMEOUT_MS) {
        Serial.printf("SCD41: seit %lu s kein gueltiger Messwert; Wiederanmeldung folgt.\n",
                      static_cast<unsigned long>(SENSOR_NO_MEASUREMENT_TIMEOUT_MS / 1000));
        markSensorUnavailable(SENSOR_NO_MEASUREMENT_EVENT);
        return;
    }
    if (now - lastSensorPollMillis < 1000) return;
    lastSensorPollMillis = now;

    if (!selectI2cChannel(SCD41_I2C_CHANNEL)) {
        markSensorUnavailable("I2C_MUX_SELECT_FAILED");
        Serial.println("I2C: TCA9548A Kanal 1 fuer SCD41 nicht erreichbar.");
        return;
    }
    bool isDataReady = false;
    uint16_t error = scd4x.getDataReadyFlag(isDataReady);
    if (error != 0) {
        reportSensorError(error);
        return;
    }

    if (error == 0 && isDataReady) {
        uint16_t co2 = 0;
        float temperature = 0.0f;
        float humidity = 0.0f;

        error = scd4x.readMeasurement(co2, temperature, humidity);
        if (error != 0) {
            reportSensorError(error);
            return;
        }

        if (error == 0 && co2 != 0) {
            sensorErrorCount = 0;
            sensorRetriesSinceMeasurement = 0;
            lastMeasurementMillis = millis();
            displayCo2 = co2;
            displayTemperature = temperature;
            displayHumidity = humidity;
            displayMeasurementMillis = lastMeasurementMillis;
            displayHasMeasurement = true;
            recordHistory(lastMeasurementMillis, co2, temperature, humidity);
            String nowStr = getTimestamp();

            // Akkuspannung über den AXP2101 abfragen
            bool batteryConnected = pmuReady && PMU.isBatteryConnect();
            uint16_t battVolts = batteryConnected ? PMU.getBattVoltage() : 0;
            int battPercent = batteryConnected ? PMU.getBatteryPercent() : -1;
            int usbPresent = pmuReady ? (PMU.isVbusIn() ? 1 : 0) : -1;
            int usbMillivolts = pmuReady ? PMU.getVbusVoltage() : -1;
            int batteryCharging = pmuReady ? (PMU.isCharging() ? 1 : 0) : -1;
            const char* batteryQuality = !pmuReady ? "PmuUnavailable" :
                                         batteryConnected ? "PMU" : "Absent";

            if (battVolts > 2500 && (battPercent <= 0 || battPercent > 100)) {
                battPercent = constrain(map(battVolts, 3300, 4150, 0, 100), 0, 100);
                batteryQuality = "VoltageEstimate";
            }

            // 1. Ausgabe im Seriellen Monitor
            Serial.print("["); Serial.print(nowStr); Serial.print("] ");
            Serial.print("CO2: "); Serial.print(co2); Serial.print(" ppm\t");
            Serial.print("Temp: "); Serial.print(temperature, 1); Serial.print(" °C\t");
            Serial.print("Feuchte: "); Serial.print(humidity, 1); Serial.print(" %\t");

            if (battVolts > 2500) {
                Serial.print("Akku: "); Serial.print(battVolts); Serial.print(" mV (");
                Serial.print(battPercent); Serial.print("%)");
                if (strcmp(batteryQuality, "VoltageEstimate") == 0) Serial.print(" [geschaetzt]");
                if (batteryCharging == 1) {
                    Serial.print(" [Lädt]");
                }
            } else {
                Serial.print(pmuReady ? "Akku: nicht erkannt/Spannung ungueltig" : "Akku: PMU nicht bereit");
            }

            if (!pmuReady) {
                Serial.print("\tUSB/Ladestatus: unbekannt (PMU nicht bereit)");
            } else {
                Serial.printf("\tUSB: %s, %d mV\tAkku laedt: %s",
                              usbPresent == 1 ? "vorhanden" : "nicht erkannt",
                              usbMillivolts, batteryCharging == 1 ? "ja" : "nein");
            }

            // 2. CSV-Zeile zusammenbauen und mit Hot-Plug-Schutz auf SD speichern
            String csvLine = nowStr + "," +
                             getTimeSourceName() + "," + getTimeQuality() + "," +
                             String(millis() / 1000) + "," +
                             String(co2) + "," +
                             String(temperature, 2) + "," +
                             String(humidity, 2) + "," +
                             String(battVolts) + "," +
                             String(battPercent) + "," + batteryQuality + "," +
                             String(usbPresent) + "," +
                             String(usbMillivolts) + "," +
                             String(batteryCharging) + ",Measurement";

            pushCsvLine(csvLine);
            serviceCsvWriter();
            Serial.print("\t-> ");
            Serial.println(String(csvQueueCount) + " Zeile(n) im SD-Puffer; " + displaySdStatus);
        }
    }
}