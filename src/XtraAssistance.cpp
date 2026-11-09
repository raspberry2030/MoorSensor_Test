#include "XtraAssistance.h"

#include <HTTPClient.h>
#include <LittleFS.h>
#include <WiFi.h>
#include <atomic>
#include <time.h>
#include "esp_sntp.h"

namespace {
constexpr char CACHE_PATH[] = "/gnss-xtra.bin";
constexpr char TEMP_PATH[] = "/gnss-xtra.tmp";
constexpr char XTRA_URL[] = "http://iot2.xtracloud.net/xtra3gr_72h.bin";
constexpr uint32_t CACHE_MAGIC = 0x58545231;
constexpr uint32_t REFRESH_SECONDS = 24 * 60 * 60;
constexpr uint32_t MAX_AGE_SECONDS = 72 * 60 * 60;
constexpr uint32_t RETRY_MS = 60 * 60 * 1000;
constexpr uint32_t MAX_FILE_SIZE = 64 * 1024;
struct CacheHeader {
    uint32_t magic;
    uint32_t size;
    int64_t downloaded;
};
bool cacheReady = false;
std::atomic<bool> ntpSynced{false};
const WifiAccessPoint* wifiProfiles = nullptr;
size_t wifiProfileCount = 0;
const char* localTimezone = nullptr;
uint32_t wifiTimeoutMs = 10000;

bool readCacheHeader(File& file, CacheHeader& header, uint32_t maxAge) {
    time_t now = time(nullptr);
    return file && file.read(reinterpret_cast<uint8_t*>(&header), sizeof(header)) == sizeof(header) &&
           header.magic == CACHE_MAGIC && header.size >= 1024 && header.size <= MAX_FILE_SIZE &&
           file.size() == sizeof(header) + header.size && header.downloaded >= 1735689600 &&
           now >= header.downloaded && now - header.downloaded < maxAge;
}

bool cacheFresh(uint32_t maxAge) {
    if (!cacheReady) return false;
    File file = LittleFS.open(CACHE_PATH, FILE_READ);
    CacheHeader header = {};
    return readCacheHeader(file, header, maxAge);
}

String waitForModem(HardwareSerial& modem, const char* ending, uint32_t timeoutMs) {
    String response;
    uint32_t started = millis();
    while (millis() - started < timeoutMs) {
        while (modem.available()) {
            response += static_cast<char>(modem.read());
            if (response.endsWith(ending) || response.endsWith("\r\nERROR\r\n") ||
                response.indexOf("+CME ERROR:") >= 0) return response;
            if (response.length() > 512) return "";
        }
        delay(10);
    }
    return response;
}

void updaterTask(void*) {
    for (;;) {
        if (!cacheFresh(REFRESH_SECONDS)) {
            if (connectWifiProfiles(wifiProfiles, wifiProfileCount, wifiTimeoutMs)) {
                uint32_t started;
                sntp_set_sync_status(SNTP_SYNC_STATUS_RESET);
                configTzTime(localTimezone, "pool.ntp.org", "time.nist.gov");
                started = millis();
                bool synchronized = false;
                while (millis() - started < 10000) {
                    if (sntp_get_sync_status() == SNTP_SYNC_STATUS_COMPLETED) {
                        synchronized = true;
                        break;
                    }
                    delay(100);
                }
                if (synchronized) {
                    ntpSynced.store(true);
                    refreshXtraCache();
                } else {
                    Serial.println("XTRA: kein bestaetigtes NTP; Download vertagt.");
                }
                sntp_stop();
            } else {
                Serial.println("XTRA: kein WLAN; erneuter Versuch fruehestens in einer Stunde.");
            }
            WiFi.disconnect(true);
            WiFi.mode(WIFI_OFF);
        }
        vTaskDelay(pdMS_TO_TICKS(RETRY_MS));
    }
}
}

bool connectWifiProfiles(const WifiAccessPoint* profiles, size_t profileCount, uint32_t timeoutMs) {
    if (!profiles || !profileCount || !timeoutMs) return false;
    size_t configuredCount = 0;
    for (size_t index = 0; index < profileCount; ++index) {
        if (profiles[index].ssid && profiles[index].ssid[0]) ++configuredCount;
    }
    if (!configuredCount) return false;

    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);
    uint32_t started = millis();
    size_t remainingProfiles = configuredCount;
    for (size_t index = 0; index < profileCount; ++index) {
        if (!profiles[index].ssid || !profiles[index].ssid[0]) continue;
        uint32_t elapsed = millis() - started;
        if (elapsed >= timeoutMs) break;
        uint32_t remainingMs = timeoutMs - elapsed;
        uint32_t attemptMs = max(uint32_t(1000), remainingMs / remainingProfiles);
        attemptMs = min(attemptMs, remainingMs);
        WiFi.begin(profiles[index].ssid, profiles[index].password ? profiles[index].password : "");
        uint32_t attemptStarted = millis();
        while (WiFi.status() != WL_CONNECTED && millis() - attemptStarted < attemptMs) delay(100);
        if (WiFi.status() == WL_CONNECTED) return true;
        --remainingProfiles;
        WiFi.disconnect(false, false);
    }
    return WiFi.status() == WL_CONNECTED;
}

void initXtraCache() {
    cacheReady = LittleFS.begin(true);
    Serial.println(cacheReady ? "XTRA: interner Flash-Cache bereit." :
                               "XTRA: Flash-Cache nicht verfuegbar; GNSS ohne Hilfsdaten.");
}

bool refreshXtraCache() {
    if (!cacheReady || WiFi.status() != WL_CONNECTED) return false;
    if (cacheFresh(REFRESH_SECONDS)) return true;
    Serial.println("XTRA: lade Hilfsdaten ausschliesslich ueber WLAN...");
    WiFiClient client;
    HTTPClient http;
    http.setConnectTimeout(5000);
    http.setTimeout(5000);
    if (!http.begin(client, XTRA_URL)) return false;
    const char* headerNames[] = {"Content-Type"};
    http.collectHeaders(headerNames, 1);
    int status = http.GET();
    int expected = http.getSize();
    String contentType = http.header("Content-Type");
    if (status != HTTP_CODE_OK || expected < 1024 || expected > static_cast<int>(MAX_FILE_SIZE) ||
        contentType.startsWith("text/") || contentType.indexOf("html") >= 0) {
        Serial.printf("XTRA: Download abgelehnt (HTTP %d, %d Bytes).\n", status, expected);
        http.end();
        return false;
    }
    File file = LittleFS.open(TEMP_PATH, FILE_WRITE);
    CacheHeader header = {CACHE_MAGIC, static_cast<uint32_t>(expected), static_cast<int64_t>(time(nullptr))};
    bool complete = file && file.write(reinterpret_cast<const uint8_t*>(&header), sizeof(header)) == sizeof(header);
    uint8_t buffer[1024];
    size_t received = 0;
    uint32_t started = millis();
    WiFiClient* stream = http.getStreamPtr();
    while (complete && received < static_cast<size_t>(expected) && millis() - started < 20000 &&
           WiFi.status() == WL_CONNECTED) {
        size_t available = stream->available();
        if (!available) {
            if (!http.connected()) break;
            delay(10);
            continue;
        }
        size_t length = min(sizeof(buffer), min(available, static_cast<size_t>(expected) - received));
        int count = stream->read(buffer, length);
        if (count <= 0) break;
        complete = file.write(buffer, count) == static_cast<size_t>(count);
        received += count;
        delay(1);
    }
    file.flush();
    complete = complete && received == static_cast<size_t>(expected) &&
               file.size() == sizeof(header) + received && !file.getWriteError();
    file.close();
    http.end();
    if (!complete || !LittleFS.rename(TEMP_PATH, CACHE_PATH)) {
        LittleFS.remove(TEMP_PATH);
        Serial.println("XTRA: Download unvollstaendig; bisheriger Cache bleibt erhalten.");
        return false;
    }
    Serial.printf("XTRA: %u Bytes im internen Flash gespeichert.\n", static_cast<unsigned>(received));
    return true;
}

bool importXtraToModem(HardwareSerial& modem, XtraModemQuery query, bool trustedClock) {
    if (!cacheReady || !trustedClock) {
        Serial.println("XTRA: kein Cache oder keine bestaetigte UTC; normale GNSS-Suche.");
        return false;
    }
    File file = LittleFS.open(CACHE_PATH, FILE_READ);
    CacheHeader header = {};
    if (!readCacheHeader(file, header, MAX_AGE_SECONDS)) {
        Serial.println("XTRA: Cache fehlt/abgelaufen; normale GNSS-Suche.");
        return false;
    }
    time_t now = time(nullptr);
    struct tm utc = {};
    gmtime_r(&now, &utc);
    char clockCommand[48];
    strftime(clockCommand, sizeof(clockCommand), "AT+CCLK=\"%y/%m/%d,%H:%M:%S+00\"", &utc);
    if (!query(clockCommand, 1000).endsWith("\r\nOK\r\n") ||
        !query("AT+CGNSXTRA=?", 1000).endsWith("\r\nOK\r\n") ||
        !query("AT+CFSINIT", 1000).endsWith("\r\nOK\r\n")) {
        Serial.println("XTRA: Modem unterstuetzt Vorbereitung nicht; normale GNSS-Suche.");
        return false;
    }
    query("AT+CFSDFILE=3,\"Xtra3.bin\"", 1000);
    uint8_t buffer[2048];
    uint32_t sent = 0;
    bool complete = true;
    while (complete && sent < header.size) {
        size_t length = min(sizeof(buffer), static_cast<size_t>(header.size - sent));
        if (file.read(buffer, length) != length) {
            complete = false;
            break;
        }
        String command = String("AT+CFSWFILE=3,\"Xtra3.bin\",") +
                         (sent == 0 ? "0," : "1,") + String(length) + ",10000";
        while (modem.available()) modem.read();
        uint32_t transferStarted = millis();
        modem.println(command);
        if (!waitForModem(modem, "DOWNLOAD", 2000).endsWith("DOWNLOAD")) {
            uint32_t elapsed = millis() - transferStarted;
            if (elapsed < 10000) delay(10000 - elapsed);
            complete = false;
            break;
        }
        complete = modem.write(buffer, length) == length &&
                   waitForModem(modem, "\r\nOK\r\n", 11000).endsWith("\r\nOK\r\n");
        uint32_t elapsed = millis() - transferStarted;
        if (!complete && elapsed < 10000) delay(10000 - elapsed);
        sent += length;
    }
    String sizeResponse = complete ? query("AT+CFSGFIS=3,\"Xtra3.bin\"", 2000) : "";
    unsigned long modemSize = 0;
    int sizeStart = sizeResponse.indexOf("+CFSGFIS:");
    complete = complete && sizeResponse.endsWith("\r\nOK\r\n") && sizeStart >= 0 &&
               sscanf(sizeResponse.c_str() + sizeStart, "+CFSGFIS: %lu", &modemSize) == 1 &&
               modemSize == header.size;
    bool released = query("AT+CFSTERM", 1000).endsWith("\r\nOK\r\n");
    if (!complete || !released) {
        Serial.println("XTRA: Dateiuebertragung fehlgeschlagen; normale GNSS-Suche.");
        return false;
    }
    String copied = query("AT+CGNSCPY", 5000);
    int copyStart = copied.indexOf("+CGNSCPY:");
    int copyResult = -1;
    if (!copied.endsWith("\r\nOK\r\n") || copyStart < 0 ||
        sscanf(copied.c_str() + copyStart, "+CGNSCPY: %d", &copyResult) != 1 || copyResult != 0) {
        Serial.println("XTRA: Modem konnte Hilfsdatei nicht importieren.");
        return false;
    }
    String validity = query("AT+CGNSXTRA", 5000);
    int validityStart = validity.indexOf("+CGNSXTRA:");
    int ageHours = -1;
    int validHours = 0;
    bool valid = validity.endsWith("\r\nOK\r\n") && validityStart >= 0 &&
                 sscanf(validity.c_str() + validityStart, "+CGNSXTRA: %d,%d", &ageHours, &validHours) == 2 &&
                 ageHours >= 0 && validHours > ageHours &&
                 query("AT+CGNSXTRA=1", 1000).endsWith("\r\nOK\r\n");
    Serial.println(valid ? "XTRA: Datei importiert, Gueltigkeit bestaetigt, Hilfe aktiviert." :
                           "XTRA: Hilfsdaten vom Modem nicht als gueltig bestaetigt.");
    if (!valid) query("AT+CGNSXTRA=0", 1000);
    return valid;
}

void startXtraUpdater(const WifiAccessPoint* profiles, size_t profileCount,
                      const char* timezone, uint32_t connectTimeoutMs) {
    if (!cacheReady || !profiles || !profileCount) return;
    wifiProfiles = profiles;
    wifiProfileCount = profileCount;
    localTimezone = timezone;
    wifiTimeoutMs = connectTimeoutMs;
    if (xTaskCreate(updaterTask, "xtra-wifi", 8192, nullptr, 1, nullptr) != pdPASS) {
        Serial.println("XTRA: Hintergrunddienst konnte nicht gestartet werden.");
    }
}

bool consumeXtraNtpSync() {
    return ntpSynced.exchange(false);
}