// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "Model.h"
#include "ArduinoJson.h"
#include <math.h>
#include <string.h>
#include "Timezones.h"

template <size_t N>
inline void copyCityText(char (&target)[N], const char *source) {
    // Keep fixed-size NVS fields valid UTF-8 when a place name is long.
    size_t count = strlen(source);
    if (count >= N) {
        count = N - 1;
        while (count && (static_cast<unsigned char>(source[count]) & 0xc0) == 0x80) --count;
    }
    memcpy(target, source, count);
    target[count] = 0;
}

inline bool installTimezone(Location &location, const char *name) {
    if (!name || strlen(name) >= sizeof(location.timezone)) return false;
    const char *rule = timezoneRule(name);
    if (!rule || strlen(rule) >= sizeof(location.rule)) return false;
    copyCityText(location.timezone, name);
    copyCityText(location.rule, rule);
    return true;
}

inline bool readCityChoice(JsonObjectConst item, const char *country, CityChoice &choice) {
    CityChoice candidate{};
    candidate.id = item["id"] | 0u;
    const char *name = item["name"] | "";
    if (!candidate.id || !name[0] || strcmp(item["country_code"] | "", country) ||
        !item["latitude"].is<double>() || !item["longitude"].is<double>()) return false;
    Location &loc = candidate.location;
    loc.latitude = item["latitude"].as<double>();
    loc.longitude = item["longitude"].as<double>();
    if (!isfinite(loc.latitude) || !isfinite(loc.longitude) ||
        fabs(loc.latitude) > 90 || fabs(loc.longitude) > 180 ||
        !installTimezone(loc, item["timezone"].as<const char *>())) return false;
    copyCityText(loc.city, name);
    copyCityText(loc.region, item["admin1"] | "");
    copyCityText(loc.country, country);
    copyCityText(candidate.district, item["admin2"] | "");
    choice = candidate;
    return true;
}

// Keep the existing on-device layout so upgrades retain their saved settings.
inline void initializeWithoutCity(SavedData &data) {
    data = {};
    data.version = DATA_VERSION;
    copyCityText(data.location.timezone, "UTC");
    copyCityText(data.location.rule, "UTC0");
    data.options = {2, 2, 0, false};
    data.prayerMethod = data.options.method;
    data.prayerSchool = data.options.school;
}

inline void selectManualCity(SavedData &data, const Location &location) {
    const bool changed = !data.location.configured() ||
        data.location.latitude != location.latitude || data.location.longitude != location.longitude ||
        strcmp(data.location.timezone, location.timezone) != 0;
    if (changed) {
        data.weatherValid = false;
        data.weatherAt = 0;
        data.dayCount = 0;
        memset(data.days, 0, sizeof(data.days));
        data.locationAt = 0;
        data.wifiFingerprint = 0;
    }
    data.location = location;
    data.location.fromIp = false;
    data.options.autoLocation = false;
    data.lastAttempt = 0;
}
