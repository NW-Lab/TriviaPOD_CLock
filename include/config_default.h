#pragma once

// Wi-Fi settings
#ifndef WIFI_SSID
#define WIFI_SSID ""
#endif
#ifndef WIFI_PASSWORD
#define WIFI_PASSWORD ""
#endif

// Time synchronization
#ifndef NTP_SERVER
#define NTP_SERVER "ntp.nict.jp"
#endif
#ifndef NTP_SYNC_MINUTE
#define NTP_SYNC_MINUTE 50
#endif
#ifndef NTP_COMPENSATE_ROUNDTRIP
#define NTP_COMPENSATE_ROUNDTRIP 1
#endif
#ifndef TIMEZONE
#define TIMEZONE "JST-9"
#endif

#ifndef CLOCK_BRIGHTNESS
#define CLOCK_BRIGHTNESS 128
#endif
#ifndef CLOCK_BRIGHTNESS_STEP
#define CLOCK_BRIGHTNESS_STEP 32
#endif

// Theme: THEME_DARK or THEME_LIGHT
#ifndef THEME
#define THEME THEME_DARK
#endif

#define THEME_DARK  1
#define THEME_LIGHT 2

#if THEME == THEME_LIGHT
#define CLOCK_BACKGROUND_COLOR 0xFFFF
#define CLOCK_TEXT_COLOR       0x0000
#else
#define CLOCK_BACKGROUND_COLOR 0x0000
#define CLOCK_TEXT_COLOR       0xFFFF
#endif

#define CLOCK_RING_IDLE_COLOR  0x7BEF
#define CLOCK_RING_SUCCESS_COLOR 0x001F
#define CLOCK_RING_FAILURE_COLOR 0xF800
