#include <Arduino.h>
#include <WiFi.h>
#include <time.h>

#include <M5Unified.hpp>

#include "include/config.h"

enum class SyncStatus : uint8_t {
    Idle,
    Success,
    Failure,
};

static SyncStatus syncStatus = SyncStatus::Idle;
static uint32_t lastWifiAttemptMs = 0;
static uint32_t lastClockDrawMs = 0;
static int lastDisplayedSecond = -1;
static int lastSyncHour = -1;
static bool syncInProgress = false;
static bool initialSyncRequested = false;

static void connectWifi() {
    if (WiFi.status() == WL_CONNECTED) {
        return;
    }

    const uint32_t now = millis();
    if (now - lastWifiAttemptMs < 30000) {
        return;
    }
    lastWifiAttemptMs = now;

    if (strlen(WIFI_SSID) == 0) {
        return;
    }

    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
}

static bool synchronizeTime() {
    if (WiFi.status() != WL_CONNECTED) {
        syncStatus = SyncStatus::Failure;
        return false;
    }

    syncInProgress = true;
    struct tm timeInfo;
    time_t baselineTime = time(nullptr);

    configTzTime(TIMEZONE, NTP_SERVER);

    const uint32_t started = millis();
    while (millis() - started < 8000) {
        if (getLocalTime(&timeInfo, 100)) {
            time_t currentTime = time(nullptr);
            if (difftime(currentTime, baselineTime) != 0
                || (initialSyncRequested && currentTime > 1000000000)) {
                syncStatus = SyncStatus::Success;
                syncInProgress = false;
                initialSyncRequested = false;
                return true;
            }
        }
        M5.update();
        delay(50);
    }

    syncStatus = SyncStatus::Failure;
    syncInProgress = false;
    initialSyncRequested = false;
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
    lastDisplayedSecond = timeInfo.tm_sec;

    M5.Display.fillScreen(CLOCK_BACKGROUND_COLOR);
    M5.Display.setTextColor(CLOCK_TEXT_COLOR, CLOCK_BACKGROUND_COLOR);
    M5.Display.setTextDatum(middle_center);
    M5.Display.setFont(&fonts::Orbitron_Light_32);

    char clockText[9];
    snprintf(clockText, sizeof(clockText), "%02d:%02d:%02d",
             timeInfo.tm_hour, timeInfo.tm_min, timeInfo.tm_sec);
    M5.Display.drawString(clockText, M5.Display.width() / 2,
                          M5.Display.height() / 2);

    const int elapsedSeconds =
        ((timeInfo.tm_hour * 60 + timeInfo.tm_min) * 60
         + timeInfo.tm_sec - (NTP_SYNC_MINUTE * 60) + 3600) % 3600;
    const int elapsedDegrees = elapsedSeconds * 360 / 3600;
    const int cx = M5.Display.width() / 2;
    const int cy = M5.Display.height() / 2;

    M5.Display.drawArc(cx, cy, 221, 215, 270, 629,
                       CLOCK_BACKGROUND_COLOR);
    M5.Display.drawArc(cx, cy, 221, 215, 270,
                       270 + elapsedDegrees, ringColor());

    if (syncInProgress) {
        M5.Display.setFont(&fonts::Font8);
        M5.Display.setTextDatum(bottom_center);
        M5.Display.drawString("SYNC", cx, cy + 155);
    }
}

void setup() {
    auto cfg = M5.config();
    M5.begin(cfg);

    M5.Display.setRotation(0);
    M5.Display.setBrightness(160);
    M5.Display.fillScreen(CLOCK_BACKGROUND_COLOR);
    M5.Display.setTextColor(CLOCK_TEXT_COLOR, CLOCK_BACKGROUND_COLOR);
    M5.Display.setTextDatum(middle_center);
    M5.Display.setFont(&fonts::Orbitron_Light_32);
    M5.Display.drawString("SYNC", M5.Display.width() / 2,
                          M5.Display.height() / 2);

    setenv("TZ", TIMEZONE, 1);
    tzset();
    connectWifi();

    if (strlen(WIFI_SSID) != 0) {
        const uint32_t started = millis();
        while (WiFi.status() != WL_CONNECTED && millis() - started < 15000) {
            M5.update();
            delay(100);
        }
        initialSyncRequested = true;
        synchronizeTime();
    }
}

void loop() {
    M5.update();
    connectWifi();

    struct tm timeInfo;
    if (getLocalTime(&timeInfo, 20)) {
        if (timeInfo.tm_min == NTP_SYNC_MINUTE
            && timeInfo.tm_sec == 0
            && timeInfo.tm_hour != lastSyncHour
            && !syncInProgress) {
            lastSyncHour = timeInfo.tm_hour;
            synchronizeTime();
        }
    }

    const uint32_t now = millis();
    if (now - lastClockDrawMs >= 100) {
        lastClockDrawMs = now;
        drawClock();
    }

    delay(10);
}
