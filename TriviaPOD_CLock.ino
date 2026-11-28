#include <Arduino.h>
#include <WiFi.h>
#include <WiFiUdp.h>
#include <time.h>
#include <esp_sntp.h>
#include <esp_sleep.h>
#include <esp_timer.h>
#include <sys/time.h>

#include <M5Unified.hpp>

#include "include/config.h"
#include "hourly_sync.h"
#include "ntp_compensation.h"

#ifndef NTP_COMPENSATE_ROUNDTRIP
#define NTP_COMPENSATE_ROUNDTRIP 1
#endif

#if NTP_COMPENSATE_ROUNDTRIP != 0 && NTP_COMPENSATE_ROUNDTRIP != 1
#error "NTP_COMPENSATE_ROUNDTRIP must be 0 or 1"
#endif

enum class SyncStatus : uint8_t {
    Idle,
    Success,
    Failure,
};

enum class AppScreen : uint8_t {
    Starting,
    WifiConnecting,
    WifiConnected,
    WifiFailure,
    NtpFailure,
    Clock,
};

static SyncStatus syncStatus = SyncStatus::Idle;
static AppScreen appScreen = AppScreen::Starting;
static uint32_t lastWifiAttemptMs = 0;
static uint32_t lastButtonCheckMs = 0;
static uint32_t screenStartedMs = 0;
static uint32_t lastNtpAttemptMs = 0;
static bool wifiAttempted = false;
static int lastDisplayedSecond = -1;
static int lastRingDegrees = -1;
static int lastBatteryLevel = -2;
static SyncStatus lastDrawnSyncStatus = SyncStatus::Idle;
static bool lastDrawnSyncInProgress = false;
static bool syncInProgress = false;
static bool initialSyncRequested = false;
static bool recordInitialClockSync = true;
static bool clockTimeError = false;
static bool statusLedOff = false;
static uint8_t displayBrightness = CLOCK_BRIGHTNESS;

static hourly_sync::Schedule syncSchedule(NTP_SYNC_MINUTE);
static LGFX_Sprite screenSprite(&M5.Display);

static void pushScreen() {
    screenSprite.pushSprite(0, 0);
}

// The AMOLED panel requires an even x position and width.
static void pushScreenRegion(int32_t x, int32_t y, int32_t w, int32_t h) {
    const int32_t left = x & ~1;
    const int32_t top = y & ~1;
    const int32_t right = (x + w + 1) & ~1;
    const int32_t bottom = (y + h + 1) & ~1;
    M5.Display.setClipRect(left, top, right - left, bottom - top);
    screenSprite.pushSprite(0, 0);
    M5.Display.clearClipRect();
}

static void drawStatusScreen(const char* message) {
    screenSprite.fillScreen(CLOCK_BACKGROUND_COLOR);
    screenSprite.setTextDatum(middle_center);
    screenSprite.setFont(&fonts::DejaVu24);
    screenSprite.setTextColor(CLOCK_TEXT_COLOR, CLOCK_BACKGROUND_COLOR);
    screenSprite.drawString(message, 233, 233);
    pushScreen();
}

static void drawFailureScreen(const char* title, const char* detail) {
    screenSprite.fillScreen(CLOCK_FAILURE_COLOR);
    screenSprite.setTextColor(0xFFFF, CLOCK_FAILURE_COLOR);
    screenSprite.setTextDatum(middle_center);
    screenSprite.setFont(&fonts::DejaVu24);
    screenSprite.drawString(title, 233, 205);
    screenSprite.setFont(&fonts::DejaVu12);
    screenSprite.drawString(detail, 233, 265);
    pushScreen();
}

static bool wifiConnected() {
    // Wi-Fi status can briefly be stale after the radio is restarted.
    return WiFi.getMode() != WIFI_OFF
           && WiFi.status() == WL_CONNECTED
           && !(WiFi.localIP() == IPAddress(0, 0, 0, 0));
}

static void stopWifi() {
    if (!WiFi.mode(WIFI_OFF)) {
        Serial.println("Wi-Fi: could not turn off");
        return;
    }
    wifiAttempted = false;
}

static void connectWifi() {
    if (wifiConnected()) {
        return;
    }

    const uint32_t now = millis();
    if (wifiAttempted && now - lastWifiAttemptMs < 30000) {
        return;
    }

    if (strlen(WIFI_SSID) == 0) {
        return;
    }

    lastWifiAttemptMs = now;
    wifiAttempted = true;
    if (!WiFi.mode(WIFI_STA)) {
        Serial.println("Wi-Fi: could not enable station mode");
        return;
    }
    if (WiFi.begin(WIFI_SSID, WIFI_PASSWORD) == WL_CONNECT_FAILED) {
        Serial.println("Wi-Fi: could not start connection");
    }
}

#if NTP_COMPENSATE_ROUNDTRIP
static bool synchronizeWithCompensation() {
    IPAddress server;
    if (WiFi.hostByName(NTP_SERVER, server) != 1) {
        Serial.println("NTP: DNS lookup failed");
        return false;
    }

    WiFiUDP udp;
    if (!udp.begin(0)) {
        Serial.println("NTP: UDP socket creation failed");
        return false;
    }
    if (!udp.beginPacket(server, 123)) {
        Serial.println("NTP: could not begin request");
        return false;
    }

    timeval localTime;
    if (gettimeofday(&localTime, nullptr) != 0) {
        Serial.println("NTP: could not read local time");
        return false;
    }
    uint8_t request[ntp::packetSize];
    ntp::makeRequest(request, localTime.tv_sec, localTime.tv_usec);
    if (udp.write(request, sizeof(request)) != sizeof(request)) {
        Serial.println("NTP: could not write request");
        return false;
    }
    const int64_t sentAt = esp_timer_get_time();
    if (!udp.endPacket()) {
        Serial.println("NTP: could not send request");
        return false;
    }

    while (esp_timer_get_time() - sentAt < 8000000LL
           && WiFi.status() == WL_CONNECTED) {
        const int length = udp.parsePacket();
        const int64_t receivedAt = esp_timer_get_time();
        if (length > 0) {
            uint8_t response[ntp::packetSize];
            const bool fromServer = udp.remoteIP() == server
                                    && udp.remotePort() == 123;
            const int bytesRead = udp.read(response, sizeof(response));
            udp.flush();
            int64_t correctedMicros;
            if (fromServer && bytesRead == int(sizeof(response))
                && ntp::correctedTime(response, size_t(bytesRead), request,
                                      receivedAt - sentAt, &correctedMicros)) {
                correctedMicros += esp_timer_get_time() - receivedAt;
                timeval corrected;
                corrected.tv_sec = correctedMicros / 1000000LL;
                corrected.tv_usec = correctedMicros % 1000000LL;
                if (settimeofday(&corrected, nullptr) != 0) {
                    Serial.println("NTP: could not set system time");
                    return false;
                }
                return true;
            }
            Serial.println("NTP: ignored invalid response");
        }
        M5.update();
        delay(1);
    }
    Serial.println("NTP: request timed out or Wi-Fi disconnected");
    return false;
}
#else
static bool synchronizeWithSntp() {
    sntp_set_sync_status(SNTP_SYNC_STATUS_RESET);
    configTzTime(TIMEZONE, NTP_SERVER);

    const uint32_t started = millis();
    bool success = false;
    while (millis() - started < 8000 && WiFi.status() == WL_CONNECTED) {
        if (sntp_get_sync_status() == SNTP_SYNC_STATUS_COMPLETED) {
            success = true;
            break;
        }
        M5.update();
        delay(50);
    }
    esp_sntp_stop();
    if (!success) {
        Serial.println("SNTP: request timed out or Wi-Fi disconnected");
    }
    return success;
}
#endif

static bool synchronizeTime() {
    const bool isInitialSync = initialSyncRequested;
    if (!wifiConnected()) {
        syncStatus = SyncStatus::Failure;
        if (isInitialSync) {
            appScreen = AppScreen::WifiFailure;
            drawFailureScreen("Wi-Fi Failed", "Check SSID and password");
        }
        return false;
    }

    lastNtpAttemptMs = millis();
    if (isInitialSync) {
        drawStatusScreen("NTP Connecting...");
    }
    syncInProgress = true;

    #if NTP_COMPENSATE_ROUNDTRIP
    const bool success = synchronizeWithCompensation();
    #else
    const bool success = synchronizeWithSntp();
    #endif

    syncStatus = success ? SyncStatus::Success : SyncStatus::Failure;
    syncInProgress = false;
    initialSyncRequested = false;
    if (success) {
        if (isInitialSync) {
            stopWifi();
        }
        appScreen = AppScreen::Clock;
        lastDisplayedSecond = -1;
        return true;
    }
    if (isInitialSync) {
        if (WiFi.status() != WL_CONNECTED) {
            appScreen = AppScreen::WifiFailure;
            drawFailureScreen("Wi-Fi Failed", "Check Wi-Fi connection");
        } else {
            appScreen = AppScreen::NtpFailure;
            drawFailureScreen("NTP Failed", "Check network and NTP server");
        }
    }
    return false;
}

static uint16_t ringColor() {
    switch (syncStatus) {
    case SyncStatus::Success:
        return CLOCK_RING_SUCCESS_COLOR;
    case SyncStatus::Failure:
        return CLOCK_RING_FAILURE_COLOR;
    case SyncStatus::Idle:
    default:
        return CLOCK_RING_IDLE_COLOR;
    }
}

static void drawClock() {
    struct tm timeInfo;
    if (!getLocalTime(&timeInfo, 20)) {
        return;
    }

    if (timeInfo.tm_sec == lastDisplayedSecond) {
        return;
    }
    bool fullPush = lastDisplayedSecond < 0;
    lastDisplayedSecond = timeInfo.tm_sec;

    screenSprite.fillScreen(CLOCK_BACKGROUND_COLOR);
    screenSprite.setTextColor(CLOCK_TEXT_COLOR, CLOCK_BACKGROUND_COLOR);
    screenSprite.setTextDatum(middle_center);
    screenSprite.setFont(&fonts::DejaVu72);

    char clockText[9];
    snprintf(clockText, sizeof(clockText), "%02d:%02d:%02d",
             timeInfo.tm_hour, timeInfo.tm_min, timeInfo.tm_sec);
    screenSprite.drawString(clockText, 233, 233);
    const int clockTextWidth = screenSprite.textWidth(clockText) + 8;
    const int clockTextHeight = screenSprite.fontHeight() + 4;

    const int elapsedSeconds =
        ((timeInfo.tm_hour * 60 + timeInfo.tm_min) * 60
         + timeInfo.tm_sec - (NTP_SYNC_MINUTE * 60) + 3600) % 3600;
    const int elapsedDegrees = elapsedSeconds * 360 / 3600;
    const int cx = 233;
    const int cy = 233;

    const bool ringVisible =
        syncStatus != SyncStatus::Success || CLOCK_SHOW_SUCCESS_RING;
    const int ringDegrees = ringVisible ? elapsedDegrees : -1;
    if (ringVisible) {
        const int ringWidth = syncStatus == SyncStatus::Failure
                                  ? CLOCK_RING_FAILURE_WIDTH
                                  : syncStatus == SyncStatus::Success
                                  ? CLOCK_RING_SUCCESS_WIDTH
                                  : CLOCK_RING_IDLE_WIDTH;
        screenSprite.fillArc(cx, cy, 221, 221 - ringWidth, 270,
                             270 + elapsedDegrees, ringColor());
    }

    const int batteryLevel = M5.Power.getBatteryLevel();
    screenSprite.setFont(&fonts::Font6);
    screenSprite.setTextDatum(top_left);
    screenSprite.setTextColor(CLOCK_TEXT_COLOR, CLOCK_BACKGROUND_COLOR);
    const int batteryIconWidth = 40;
    const int batteryIconHeight = 20;
    const int batteryIconX = cx - batteryIconWidth / 2;
    const int batteryIconY = 40;
    screenSprite.drawRect(batteryIconX, batteryIconY,
                          batteryIconWidth, batteryIconHeight,
                          CLOCK_TEXT_COLOR);
    screenSprite.fillRect(batteryIconX + batteryIconWidth,
                          batteryIconY + 5, 5, 10,
                          CLOCK_TEXT_COLOR);
    if (batteryLevel >= 0) {
        const int fillWidth =
            batteryLevel > 100 ? batteryIconWidth - 4
                               : (batteryIconWidth - 4) * batteryLevel / 100;
        screenSprite.fillRect(batteryIconX + 2, batteryIconY + 2,
                              fillWidth, batteryIconHeight - 4,
                              batteryLevel <= 20
                                  ? CLOCK_FAILURE_COLOR
                                  : CLOCK_RING_SUCCESS_COLOR);
    } else {
        screenSprite.fillRect(batteryIconX + 2, batteryIconY + 2,
                              batteryIconWidth - 4, batteryIconHeight - 4,
                              0x7BEF);
    }

    if (syncInProgress) {
        screenSprite.setFont(&fonts::Font8);
        screenSprite.setTextDatum(bottom_center);
        screenSprite.drawString("SYNC", cx, cy + 155);
    }

    if (ringDegrees != lastRingDegrees || batteryLevel != lastBatteryLevel
        || syncStatus != lastDrawnSyncStatus
        || syncInProgress != lastDrawnSyncInProgress) {
        fullPush = true;
    }
    lastRingDegrees = ringDegrees;
    lastBatteryLevel = batteryLevel;
    lastDrawnSyncStatus = syncStatus;
    lastDrawnSyncInProgress = syncInProgress;

    if (fullPush) {
        pushScreen();
    } else {
        pushScreenRegion(cx - clockTextWidth / 2, cy - clockTextHeight / 2,
                         clockTextWidth, clockTextHeight);
    }
    if (!statusLedOff) {
        statusLedOff = M5.Power.M5pm1.setLedEnLevel(false);
        if (!statusLedOff) {
            Serial.println("PM1: could not turn off status LED");
        }
    }
}

// Light sleep keeps RAM, the display contents and the RTC clock.
// Wi-Fi must be off because it cannot stay associated during manual sleep.
static void idleWait(uint32_t ms) {
#if CLOCK_LIGHT_SLEEP
    if (appScreen == AppScreen::Clock && WiFi.getMode() == WIFI_OFF) {
        esp_sleep_enable_timer_wakeup(uint64_t(ms) * 1000ULL);
        if (esp_light_sleep_start() == ESP_OK) {
            return;
        }
    }
#endif
    delay(ms);
}

static void handleButtons() {
    M5.update();

    if (M5.BtnA.wasPressed()) {
        displayBrightness = displayBrightness > CLOCK_BRIGHTNESS_STEP
                                ? displayBrightness - CLOCK_BRIGHTNESS_STEP
                                : CLOCK_BRIGHTNESS_STEP;
        M5.Display.setBrightness(displayBrightness);
    }
    if (M5.BtnB.wasPressed()) {
        displayBrightness = displayBrightness < (255 - CLOCK_BRIGHTNESS_STEP)
                                ? displayBrightness + CLOCK_BRIGHTNESS_STEP
                                : 255;
        M5.Display.setBrightness(displayBrightness);
    }
}

void setup() {
    setCpuFrequencyMhz(CLOCK_CPU_FREQUENCY_MHZ);
    auto cfg = M5.config();
    cfg.internal_imu = false;
    delay(500); // Give some time for the display to initialize 
    M5.begin(cfg);
    delay(500); // Give some time for the display to initialize
    Serial.begin(115200);
    
    M5.Display.setRotation(0);
    screenSprite.setPsram(true);
    screenSprite.createSprite(466, 466);
    M5.Display.setBrightness(displayBrightness);
    M5.Display.wakeup();
    appScreen = AppScreen::Starting;
    drawStatusScreen("Starting...");
    screenStartedMs = millis();
    setenv("TZ", TIMEZONE, 1);
    tzset();
}

void loop() {
    if (millis() - lastButtonCheckMs >= CLOCK_BUTTON_CHECK_INTERVAL_MS) {
        lastButtonCheckMs = millis();
        handleButtons();
    }

    const uint32_t now = millis();
    switch (appScreen) {
    case AppScreen::Starting:
        if (now - screenStartedMs >= 100) {
            if (strlen(WIFI_SSID) == 0) {
                appScreen = AppScreen::WifiFailure;
                drawFailureScreen("Wi-Fi Failed", "Set Wi-Fi SSID");
            } else {
                appScreen = AppScreen::WifiConnecting;
                drawStatusScreen("WiFi Connecting...");
                connectWifi();
            }
        }
        break;

    case AppScreen::WifiConnecting:
        if (WiFi.status() == WL_CONNECTED) {
            appScreen = AppScreen::WifiConnected;
            drawStatusScreen("WiFi Connected");
            screenStartedMs = millis();
        } else if (now - lastWifiAttemptMs >= 15000) {
            appScreen = AppScreen::WifiFailure;
            drawFailureScreen("Wi-Fi Failed", "Check SSID and password");
        }
        break;

    case AppScreen::WifiFailure:
        if (WiFi.status() == WL_CONNECTED) {
            appScreen = AppScreen::WifiConnected;
            drawStatusScreen("WiFi Connected");
            screenStartedMs = millis();
        } else if (strlen(WIFI_SSID) != 0
                   && now - lastWifiAttemptMs >= 30000) {
            appScreen = AppScreen::WifiConnecting;
            drawStatusScreen("WiFi Connecting...");
            connectWifi();
        }
        break;

    case AppScreen::WifiConnected:
        if (WiFi.status() != WL_CONNECTED) {
            appScreen = AppScreen::WifiFailure;
            drawFailureScreen("Wi-Fi Failed", "Check Wi-Fi connection");
        } else if (now - screenStartedMs >= 700) {
            initialSyncRequested = true;
            synchronizeTime();
        }
        break;

    case AppScreen::NtpFailure:
        if (WiFi.status() != WL_CONNECTED) {
            appScreen = AppScreen::WifiFailure;
            drawFailureScreen("Wi-Fi Failed", "Check Wi-Fi connection");
        } else if (now - lastNtpAttemptMs >= 30000) {
            initialSyncRequested = true;
            synchronizeTime();
        }
        break;

    case AppScreen::Clock: {
        const time_t timestamp = time(nullptr);
        struct tm timeInfo;
        if (timestamp == time_t(-1)
            || localtime_r(&timestamp, &timeInfo) == nullptr
            || timeInfo.tm_year <= (2016 - 1900)) {
            if (!clockTimeError) {
                Serial.println("Clock: could not read valid system time");
                syncSchedule.cancel();
                stopWifi();
                clockTimeError = true;
            }
        } else {
            clockTimeError = false;
            if (recordInitialClockSync) {
                syncSchedule.recordInitialSync(timestamp, timeInfo);
                recordInitialClockSync = false;
            }
            const hourly_sync::Action action =
                syncSchedule.update(timestamp, timeInfo, wifiConnected());
            if (action == hourly_sync::Action::Connect) {
                connectWifi();
            } else if (action == hourly_sync::Action::Synchronize) {
                synchronizeTime();
                stopWifi();
            } else if (action == hourly_sync::Action::ConnectionFailed) {
                Serial.println("Wi-Fi: timed out before scheduled NTP sync");
                syncStatus = SyncStatus::Failure;
                stopWifi();
            }
        }
        drawClock();
        break;
    }
    }
    idleWait(10);
}
