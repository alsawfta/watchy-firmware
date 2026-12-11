#pragma once
#include <stdint.h>
#include <stddef.h>

constexpr uint32_t DATA_VERSION = 0x4c5a0001;
constexpr size_t MAX_PRAYER_DAYS = 64;
constexpr size_t TRACE_POINTS = 1200;

struct Location {
    char city[48];
    char region[48];
    char country[3];
    char timezone[64];
    char rule[96];
    double latitude;
    double longitude;
    bool fromIp;
    bool configured() const { return city[0] != '\0'; }
};

struct CityChoice {
    uint32_t id;
    Location location;
    char district[64];
};

struct PrayerDay {
    uint32_t date;
    uint32_t salah[5];
    uint32_t sunrise;
};

struct UserOptions {
    uint8_t flowSeconds;
    uint8_t method;
    uint8_t school;
    bool autoLocation;
};

// Stored separately so the existing location, prayer and battery data survive
// this update without changing the SavedData layout.
struct DisplayOptions {
    bool seconds; bool twinkle; uint16_t autoCleanSeconds=0;
    uint8_t face=0,wakeHour=7,sleepHour=23;
};

struct SavedData {
    uint32_t version;
    Location location;
    UserOptions options;
    bool weatherValid;
    bool isDay;
    float temperatureF;
    int16_t weatherCode;
    uint32_t weatherAt;
    uint32_t lastAttempt;
    uint32_t locationAt;
    uint32_t wifiFingerprint;
    uint8_t prayerMethod;
    uint8_t prayerSchool;
    uint8_t dayCount;
    PrayerDay days[MAX_PRAYER_DAYS];
};

struct TracePoint { uint8_t x, y; };
struct BatteryReading {
    bool valid;
    bool reconstructed;
    float volts;
    uint16_t raw;
    uint8_t samples;
    float timeConstantMs;
    float errorVolts;
    int16_t estimatedPercent;
    bool estimateValid;
};
struct LorenzTrace {
    uint32_t magic;
    float x, y, z;
    uint16_t head;
    uint32_t frame;
    TracePoint points[TRACE_POINTS];
};

struct NextSalah {
    bool valid;
    uint8_t index;
    uint32_t at;
    uint32_t previous;
    float elapsed;
};

struct MoonPhase { double fraction, phase, angle; };

struct SyncStatus {
    bool attempted;
    bool wifiConnected;
    bool succeeded;
    uint32_t checkedAt;
    int16_t rssi;
    char detail[72];
};

struct ConnectivityStatus {
    bool wifiEnabled;
    bool wifiConnected;
    bool bluetoothEnabled;
    bool bluetoothConnected;
    SyncStatus lastSync;
};

extern const char *const SALAH_NAMES[5];
