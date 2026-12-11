#pragma once
#include "Model.h"
#include <Arduino.h>
// Arduino_JSON's compatibility macro clashes with ESP32 PROGMEM helpers.
#ifdef typeof
#undef typeof
#endif
#include "ArduinoJson.h"
#include <vector>

class DataService {
public:
    static void load(SavedData &data);
    static bool save(const SavedData &data);
    static const DisplayOptions &displayOptions();
    static void saveDisplayOptions(const DisplayOptions &options);
    static bool sync(SavedData &data, bool detectLocation, char *message, size_t size);
    static bool findCities(String query, String region, String country, std::vector<CityChoice> &choices, String &message);
    static bool chooseCity(SavedData &data, const Location &location);
    static const char *methodName(uint8_t method);
    static bool prayerCacheReady(const SavedData &data, uint32_t now);
    static const SyncStatus &lastSync();
private:
    static bool getJson(const String &url, JsonDocument &doc, JsonDocument &filter);
    static bool detect(Location &location);
    static bool weather(SavedData &data);
    static bool calendar(SavedData &data, int year, int month);
    static bool update(SavedData &data, const Location &location, char *message, size_t size);
};
