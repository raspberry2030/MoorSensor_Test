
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
#if __has_include("wifi_credentials.local.h")
#include "wifi_credentials.local.h"
#else
#include "wifi_credentials.example.h"
#endif
#include <time.h>
#include "esp_log.h"
#include "esp_sntp.h"
#include "esp_timer.h"
#include <atomic>
#include <freertos/queue.h>

SensirionI2CScd4x scd4x;
XPowersAXP2101 PMU;

constexpr uint32_t GNSS_SYNC_TIMEOUT_MS = 30000;
constexpr uint32_t WIFI_CONNECT_TIMEOUT_MS = 10000;
volatile uint8_t wifiDisconnectReason = 0;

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

void serviceTouchInput() {
    static uint32_t lastPollMillis = 0;
    static bool previousPressed = false;
    static bool muxErrorReported = false;
    uint32_t now = millis();
    if (!touchControllerReady || now - lastPollMillis < 50) return;
    lastPollMillis = now;

    if (!selectI2cChannel(TOUCH_I2C_CHANNEL)) {
        touchPressed = false;
        if (!muxErrorReported) Serial.println("Touch: TCA9548A Kanal 0 nicht erreichbar.");
        muxErrorReported = true;
        previousPressed = false;
        return;
    }
    muxErrorReported = false;

    uint8_t touchCount = 0;
    TouchPoint point = {};
    if (!readTouchPoint(point, touchCount)) {
        touchPressed = false;
        if (!muxErrorReported) Serial.println("Touch: FT6336U-Lesefehler auf Kanal 0.");
        muxErrorReported = true;
        previousPressed = false;
        return;
    }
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
constexpr uint8_t SENSOR_EVENT_QUEUE_CAPACITY = 8;
String sensorEventQueue[SENSOR_EVENT_QUEUE_CAPACITY];
uint8_t sensorEventQueueHead = 0;
uint8_t sensorEventQueueCount = 0;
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

bool readGpsPosition(const String& response) {
    int start = response.indexOf("+CGNSINF:");
    if (start < 0 || !response.endsWith("\r\nOK\r\n")) return false;
    String fields = response.substring(start + 9);
    fields.trim();
    if (!fields.startsWith("1,1,")) return false;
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

// Rechnet eine UTC-Uhrzeit ohne mktime()/TZ-Umschaltung in Unix-Sekunden um.
// Vermeidet, dass andere Tasks (Display, CSV-Zeitstempel) kurzzeitig UTC statt CET sehen.
// Gregorianischer Algorithmus (days_from_civil); gueltig fuer Jahre >= 1970.
bool isLeapYear(int year) {
    return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
}

int daysInMonth(int year, int month) {
    static const int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return (month == 2 && isLeapYear(year)) ? 29 : days[month - 1];
}

bool utcToEpoch(int year, int month, int day, int hour, int minute, int second, time_t& epoch) {
    if (year < 1970 || month < 1 || month > 12 || day < 1 || day > daysInMonth(year, month) ||
        hour < 0 || hour > 23 || minute < 0 || minute > 59 || second < 0 || second > 60) return false;
    int y = month <= 2 ? year - 1 : year;
    int era = (y >= 0 ? y : y - 399) / 400;
    int yoe = y - era * 400;
    int mp = (month + 9) % 12;
    int doy = (153 * mp + 2) / 5 + day - 1;
    int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    long long days = static_cast<long long>(era) * 146097 + doe - 719468;
    epoch = static_cast<time_t>(days * 86400LL + hour * 3600LL + minute * 60LL + second);
    return true;
}

bool setTimeFromGnssResponse(const String& response) {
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
    time_t epoch = 0;
    if (!utcToEpoch(year, month, day, hour, minute, second, epoch)) return false;
    struct timeval clockValue = { .tv_sec = epoch, .tv_usec = 0 };
    return settimeofday(&clockValue, nullptr) == 0;
}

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
            bool positionValid = readGpsPosition(response);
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
// HILFSFUNKTION: Schreibt eine Zeile auf SD und fängt gezogene Karte sofort ab
// -----------------------------------------------------------------
String writeLineToSD(const String& csvLine) {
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

    size_t written = datenDatei.println(csvLine);
    datenDatei.flush();
    bool writeFailed = written != csvLine.length() + 2 || datenDatei.getWriteError();
    datenDatei.close();

    if (writeFailed) {
        SD_MMC.end();
        sdReady = false;
        lastSdRetryMillis = millis();
        return "SD Schreibfehler -> Ausgeworfen";
    }

    return justReconnected ? "SD WIEDERVERBUNDEN & OK!" : "SD OK";
}

void queueSensorEvent(const char* event) {
    if (sensorEventQueueCount == SENSOR_EVENT_QUEUE_CAPACITY) {
        Serial.println("CSV: Ereigniswarteschlange voll; Sensorereignis verworfen.");
        return;
    }
    String csvLine = getTimestamp() + "," + getTimeSourceName() + "," + getTimeQuality() + "," +
                     String(millis() / 1000);
    for (uint8_t separator = 0; separator < 10; ++separator) csvLine += ",";
    csvLine += event;
    uint8_t index = (sensorEventQueueHead + sensorEventQueueCount) % SENSOR_EVENT_QUEUE_CAPACITY;
    sensorEventQueue[index] = csvLine;
    ++sensorEventQueueCount;
}

void markSensorUnavailable(const char* event) {
    sensorReady = false;
    lastSensorRetryMillis = millis();
    if (sensorFailureActive) return;
    sensorFailureActive = true;
    queueSensorEvent(event);
}

void serviceSensorEventQueue() {
    if (!sensorEventQueueCount) return;
    String status = writeLineToSD(sensorEventQueue[sensorEventQueueHead]);
    displaySdStatus = status;
    if (status == "SD OK" || status == "SD WIEDERVERBUNDEN & OK!") {
        sensorEventQueueHead = (sensorEventQueueHead + 1) % SENSOR_EVENT_QUEUE_CAPACITY;
        --sensorEventQueueCount;
    }
}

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
    uint16_t error = scd4x.startPeriodicMeasurement();
    sensorReady = error == 0;
    sensorErrorCount = 0;
    lastMeasurementMillis = millis();
    if (!sensorReady) {
        markSensorUnavailable("SENSOR_START_FAILED");
        Serial.printf("SCD41 Startfehler: %u; neuer Versuch in 30s.\n", error);
    } else {
        if (sensorFailureActive) {
            sensorFailureActive = false;
            queueSensorEvent("SENSOR_RECOVERED");
        }
        Serial.println("SCD41 bereit; warte auf Messwerte.");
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

String displayLinePreviousText[12];
uint16_t displayLinePreviousColor[12] = {};
bool displayLineCached[12] = {};

// Vergisst den Zeilen-Cache, damit nach einem Neuzeichnen des ganzen Bildschirms alle Zeilen wieder erscheinen.
void resetDisplayLineCache() {
    for (uint8_t row = 0; row < 12; ++row) displayLineCached[row] = false;
}

void drawDisplayLine(uint8_t row, const String& text, uint16_t color) {
    const int16_t positions[] = {8, 306, 58, 88, 130, 172, 224, 246, 306, 30, 266, 282};
    const int16_t leftEdges[] = {408, 270, 12, 100, 100, 100, 12, 12, 12, 408, 12, 12};
    const int16_t widths[] = {60, 198, 228, 140, 140, 140, 228, 228, 252, 60, 228, 228};
    const uint8_t sizes[] = {2, 1, 1, 2, 2, 2, 1, 1, 1, 1, 1, 1};
    if (row >= 12 || (displayLineCached[row] && displayLinePreviousText[row] == text &&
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
            if (hasPrevious && sample.timestamp - previousTimestamp <= 15000) {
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
                 now - displayMeasurementMillis < 20000;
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
                           "SD: Nicht bereit; Karte/Datei pruefen";
    drawDisplayLine(8, sdSummary, sdReady && !ejectActive ? GREEN : YELLOW);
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
    if (!displayReady || displayBootLogActive || displaySleeping ||
        now - lastDisplayActivityMillis < DISPLAY_IDLE_TIMEOUT_MS) return;
    display.displayOff();
    digitalWrite(DISPLAY_BL_PIN, LOW);
    displaySleeping = true;
    Serial.println("Display nach 5 Minuten ohne Touch in Sleep versetzt.");
}

void setup() {
    Serial.begin(115200);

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
    Serial.println(touchControllerReady ? "FT6336U Touchcontroller an TCA-Kanal 0 bereit." :
                                          "FT6336U an TCA-Kanal 0 nicht gefunden.");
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
}

void loop() {
    if (consumeXtraNtpSync()) {
        timeSource = TimeSource::Ntp;
        rtcTimeValid = true;
        Serial.println("Hintergrund: Uhrzeit ueber WLAN/NTP synchronisiert.");
    }
    serviceGpsWorker();
    static bool lastButtonReading = HIGH;
    static bool stableButtonState = HIGH;
    static uint32_t buttonChangeMillis = 0;
    static uint32_t lastSensorPollMillis = 0;
    bool buttonReading = digitalRead(BOOT_BUTTON_PIN);
    uint32_t now = millis();
    if (buttonReading != lastButtonReading) {
        buttonChangeMillis = now;
        lastButtonReading = buttonReading;
    }
    if (now - buttonChangeMillis >= 50 && buttonReading != stableButtonState) {
        stableButtonState = buttonReading;
        if (stableButtonState == LOW) {
            SD_MMC.end();
            sdReady = false;
            sdEjectStartMillis = now;
            sdEjectPaused = true;
            Serial.println("SD ausgeworfen. 20s Zeit zum Entfernen/Wechseln.");
        }
    }
    updateDisplay();
    serviceTouchInput();
    sleepDisplayIfIdle(millis());
    delay(10);
    serviceSensorEventQueue();
    if (!sensorReady) {
        if (now - lastSensorRetryMillis >= 30000) startSensor();
        return;
    }
    if (now - lastMeasurementMillis >= 20000) {
        Serial.println("SCD41: seit 20s kein gueltiger Messwert; Wiederanmeldung folgt.");
        markSensorUnavailable("SENSOR_NO_MEASUREMENT_20S");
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

            String sdStatus = writeLineToSD(csvLine);
            displaySdStatus = sdStatus;
            Serial.print("\t-> ");
            Serial.println(sdStatus);
        }
    }
}