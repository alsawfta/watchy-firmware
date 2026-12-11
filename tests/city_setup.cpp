// SPDX-License-Identifier: GPL-3.0-only
#include "../LorenzWatchy/CitySetup.h"
#include <cassert>
#include <cstdio>

int main() {
    SavedData data{};
    initializeWithoutCity(data);
    assert(!data.location.configured() && !data.options.autoLocation);
    assert(!strcmp(data.location.rule, "UTC0") && !data.dayCount && !data.weatherValid);

    JsonDocument response;
    const char *fixture = R"([
        {"id":1,"name":"Example","admin1":"West","country_code":"GB",
         "latitude":0,"longitude":0,"timezone":"Europe/London"},
        {"id":2,"name":"Example","admin1":"East","admin2":"Coast","country_code":"GB",
         "latitude":51,"longitude":1,"timezone":"Europe/London"}
    ])";
    assert(!deserializeJson(response, fixture));
    CityChoice first{}, second{};
    assert(readCityChoice(response[0], "GB", first));
    assert(readCityChoice(response[1], "GB", second));
    assert(first.id != second.id && !strcmp(first.location.city, second.location.city));
    assert(!strcmp(second.district, "Coast"));
    assert(!readCityChoice(response[0], "DE", second) && second.id == 2);
    JsonObject item = response[0].as<JsonObject>();
    item.remove("longitude");
    assert(!readCityChoice(item, "GB", second));
    item["longitude"] = 181;
    assert(!readCityChoice(item, "GB", second));
    item["longitude"] = 0;
    item["timezone"] = "Unknown/Zone";
    assert(!readCityChoice(item, "GB", second));

    // Coordinates (0,0) are valid when a person explicitly chooses a result.
    selectManualCity(data, first.location);
    assert(data.location.configured() && !strcmp(data.location.region, "West"));
    data.dayCount = 1; data.days[0].date = 20300101; data.weatherValid = true;
    data.options.school = 1; data.options.autoLocation = true;
    selectManualCity(data, first.location);
    assert(data.dayCount == 1 && data.weatherValid && !data.options.autoLocation);
    selectManualCity(data, second.location);
    assert(!strcmp(data.location.region, "East") && data.options.school == 1);
    assert(!data.dayCount && !data.days[0].date && !data.weatherValid && !data.lastAttempt);
    char name[4]{};
    copyCityText(name, "ab\xc3\xa9");
    assert(!strcmp(name, "ab"));
    std::puts("City setup checks passed");
}
