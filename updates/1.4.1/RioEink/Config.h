#pragma once
// Edit locally. Do not share a copy containing your actual Wi-Fi password.
static const char WIFI_SSID[] = "SUA_REDE_2_4_GHZ";
static const char WIFI_PASSWORD[] = "SUA_SENHA";
static constexpr double LATITUDE=-22.9068;
static constexpr double LONGITUDE=-43.1729; // reference Centro
// Public neighborhood reference points (Alerta Rio, table 1, 2025 report).
static constexpr double TIJUCA_LAT=-22.93278, TIJUCA_LON=-43.24333;
static constexpr double VILA_LAT=-22.91609, VILA_LON=-43.25083;
static constexpr double URCA_LAT=-22.95583, URCA_LON=-43.16667;
// Additional wake conditions at 12:00, for the local afternoon/evening.
static constexpr int AFTERNOON_RAIN_PERCENT=30;
static constexpr int AFTERNOON_RAIN_MM10=30; // 3.0 mm
static constexpr int AREA_DIFFERENCE_MM10=30; // label a different area only if >=3.0 mm more rain
static constexpr bool ENABLE_ADAPTIVE=true;
static constexpr float ADC_CALIBRATION=0.968f;
static constexpr bool ENABLE_GAME=true;
// Set true for a static sample screen (no network); set false for actual operation.
static constexpr bool DEMO=false;
// If the screen is mounted upside down, set true.
static constexpr bool ROTATE_180=false;
