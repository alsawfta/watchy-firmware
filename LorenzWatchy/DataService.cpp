#include "DataService.h"
#include "Calculations.h"
#include "CitySetup.h"
#include "Animation.h"
#include "ScreenClean.h"
#include "FaceKinds.h"
#include "WifiHistory.h"
#include <Preferences.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <WiFi.h>
#include <NTPClient.h>
#include <WiFiUdp.h>
#include <esp_attr.h>

const char *const SALAH_NAMES[5] = {"Fajr","Dhuhr","Asr","Maghrib","Isha"};

namespace {
RTC_DATA_ATTR SyncStatus syncStatus{};
RTC_DATA_ATTR DisplayOptions appearance{true,true};
char requestError[72]{};
bool failRequest(const char *detail) {
    snprintf(requestError,sizeof(requestError),"%s",detail);
    return false;
}
uint32_t digest(const void *bytes, size_t size) {
    const auto *p = static_cast<const uint8_t *>(bytes);
    uint32_t hash=2166136261u;
    for (size_t i=0;i<size;++i) hash=(hash^p[i])*16777619u;
    return hash;
}

void copyText(char *output, size_t size, const char *input) {
    snprintf(output,size,"%s",input?input:"");
}
String encode(const String &text) {
    String result;
    for (size_t i=0;i<text.length();++i) {
        const uint8_t c=text[i];
        if ((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_'||c=='.') result+=char(c);
        else { char code[4]; snprintf(code,sizeof(code),"%%%02X",c); result+=code; }
    }
    return result;
}
bool ntpSync() {
    WiFiUDP udp;
    NTPClient ntp(udp,"pool.ntp.org",0);
    ntp.begin();
    const bool success=ntp.forceUpdate();
    if (success) {
        timeval now{static_cast<time_t>(ntp.getEpochTime()),0};
        settimeofday(&now,nullptr);
    }
    ntp.end();
    return success;
}
bool validOptions(const UserOptions &o) {
    const bool flow=validFlow(o.flowSeconds);
    const bool method=o.method==1||o.method==2||o.method==3||o.method==4||o.method==5||o.method==15;
    return flow&&method&&o.school<=1;
}
struct SavedRecord {
    SavedData data;
    uint32_t checksum;
};
bool validSavedData(const SavedData &data, uint32_t checksum) {
    const Location &loc = data.location;
    return data.version == DATA_VERSION && data.dayCount <= MAX_PRAYER_DAYS &&
           checksum == digest(&data, sizeof(data)) && validOptions(data.options) &&
           isfinite(loc.latitude) && isfinite(loc.longitude) &&
           abs(loc.latitude) <= 90 && abs(loc.longitude) <= 180 &&
           memchr(loc.city, 0, sizeof(loc.city)) && memchr(loc.region, 0, sizeof(loc.region)) &&
           memchr(loc.country, 0, sizeof(loc.country)) && memchr(loc.rule, 0, sizeof(loc.rule)) &&
           memchr(loc.timezone, 0, sizeof(loc.timezone)) && loc.rule[0] && loc.timezone[0];
}
uint32_t localDate() {
    time_t now=time(nullptr); tm local{}; localtime_r(&now,&local);
    return (local.tm_year+1900)*10000+(local.tm_mon+1)*100+local.tm_mday;
}
}

const SyncStatus &DataService::lastSync() { return syncStatus; }

void DataService::load(SavedData &data) {
    bool loaded=false;
    Preferences store;
    if (store.begin("lorenz",true)) {
        appearance.seconds=store.getBool("seconds",true);
        appearance.twinkle=store.getBool("twinkle",true);
        appearance.autoCleanSeconds=store.getUShort("cleanSeconds",0);
        if (!validCleanInterval(appearance.autoCleanSeconds)) appearance.autoCleanSeconds=0;
        appearance.face=store.getUChar("face",0);
        if (!validWatchFace(appearance.face)) appearance.face=0;
        appearance.wakeHour=store.getUChar("wakeHour",7); appearance.sleepHour=store.getUChar("sleepHour",23);
        if (appearance.wakeHour>23||appearance.sleepHour>23||appearance.wakeHour==appearance.sleepHour) { appearance.wakeHour=7; appearance.sleepHour=23; }
        if (store.getBytesLength("state") == sizeof(SavedRecord)) {
            SavedRecord record{};
            loaded = store.getBytes("state", &record, sizeof(record)) == sizeof(record) &&
                     validSavedData(record.data, record.checksum);
            if (loaded) data = record.data;
        } else if (store.getBytesLength("data") == sizeof(data)) {
            // Earlier firmware stored the data and its checksum under separate keys.
            loaded = store.getBytes("data", &data, sizeof(data)) == sizeof(data) &&
                     validSavedData(data, store.getUInt("hash", 0));
        }
        store.end();
    }
    if (!loaded) initializeWithoutCity(data);
}

const DisplayOptions &DataService::displayOptions() { return appearance; }
void DataService::saveDisplayOptions(const DisplayOptions &options) {
    appearance=options;
    if (!validCleanInterval(appearance.autoCleanSeconds)) appearance.autoCleanSeconds=0;
    if (!validWatchFace(appearance.face)) appearance.face=0;
    Preferences store;
    if (store.begin("lorenz",false)) {
        store.putBool("seconds",options.seconds); store.putBool("twinkle",options.twinkle);
        store.putUShort("cleanSeconds",appearance.autoCleanSeconds);
        store.putUChar("face",appearance.face); store.putUChar("wakeHour",appearance.wakeHour); store.putUChar("sleepHour",appearance.sleepHour);
        store.end();
    }
}

bool DataService::save(const SavedData &data) {
    // A single NVS write keeps a city and its checksum together across power loss.
    SavedRecord record{};
    memcpy(&record.data, &data, sizeof(data));
    record.checksum = digest(&record.data, sizeof(record.data));
    Preferences store;
    if (!store.begin("lorenz", false)) return false;
    const bool written = store.putBytes("state", &record, sizeof(record)) == sizeof(record);
    store.end();
    return written;
}

bool DataService::chooseCity(SavedData &data, const Location &location) {
    SavedData chosen = data;
    selectManualCity(chosen, location);
    if (!save(chosen)) return false;
    data = chosen;
    setenv("TZ", data.location.rule, 1);
    tzset();
    return true;
}

const char *DataService::methodName(uint8_t method) {
    switch(method) {
        case 1:return "Karachi"; case 2:return "ISNA"; case 3:return "MWL";
        case 4:return "Umm al-Qura"; case 5:return "Egyptian"; case 15:return "Moonsighting";
        default:return "Unknown";
    }
}

bool DataService::getJson(const String &url, JsonDocument &doc, JsonDocument &filter) {
    // Finish TLS/JSON promptly, then return to the efficient UI clock.
    struct NetworkSpeed {
        uint32_t previous=getCpuFrequencyMhz();
        NetworkSpeed() { if (previous<240) setCpuFrequencyMhz(240); }
        ~NetworkSpeed() { if (previous<240) setCpuFrequencyMhz(previous); }
    } speed;
    requestError[0]=0;
    const int path=url.indexOf('/',8);
    const String host=url.substring(8,path<0?url.length():path);
    WiFiClientSecure secure;
    secure.useBuiltinCACertBundle();
    secure.setHandshakeTimeout(8);
    HTTPClient http;
    http.useHTTP10(true);
    http.setConnectTimeout(5000);
    http.setTimeout(8000);
    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    if (!http.begin(secure,url)) return failRequest("HTTPS setup failed");
    http.addHeader("Accept-Encoding","identity");
    const int status=http.GET();
    bool success=false;
    if (status==HTTP_CODE_OK) {
        // Let HTTPClient decode transfer framing before parsing JSON. Raw
        // getStream() bypasses chunked-response handling on some API servers.
        if (http.getSize()>131072) {
            failRequest("API response too large");
        } else {
            String payload=http.getString();
            if (payload.length()==0) failRequest("Empty API response");
            else if (payload.length()>131072) failRequest("API response too large");
            else {
                const auto error=deserializeJson(doc,payload,DeserializationOption::Filter(filter),DeserializationOption::NestingLimit(10));
                success=!error;
                if (error) snprintf(requestError,sizeof(requestError),"JSON: %s",error.c_str());
            }
        }
    } else {
        char tls[80]{};
        const int tlsCode=secure.lastError(tls,sizeof(tls));
        snprintf(requestError,sizeof(requestError),"HTTP %d%s%d",status,status<0?" / TLS ":" / code ",status<0?tlsCode:status);
    }
    Serial.printf("LORENZ_HTTP host=%s status=%d parsed=%d error=%s\n",host.c_str(),status,success,requestError);
    Serial.flush();
    http.end();
    return success;
}

bool DataService::detect(Location &location) {
    // Called by Find city by IP or when automatic location is enabled.
    JsonDocument filter,doc;
    for (const char *key:{"success","city","region","country_code","latitude","longitude"}) filter[key]=true;
    filter["timezone"]["id"]=true;
    if (!getJson("https://ipwho.is/",doc,filter)) return false;
    if (!doc["success"].as<bool>()||!doc["latitude"].is<double>()||!doc["longitude"].is<double>()) return failRequest("Invalid location response");
    Location candidate{};
    candidate.latitude=doc["latitude"].as<double>();
    candidate.longitude=doc["longitude"].as<double>();
    if (!isfinite(candidate.latitude)||!isfinite(candidate.longitude)||abs(candidate.latitude)>90||abs(candidate.longitude)>180||
        !installTimezone(candidate,doc["timezone"]["id"].as<const char *>())) return failRequest("Location timezone unavailable");
    copyText(candidate.city,sizeof(candidate.city),doc["city"].as<const char *>());
    copyText(candidate.region,sizeof(candidate.region),doc["region"].as<const char *>());
    copyText(candidate.country,sizeof(candidate.country),doc["country_code"].as<const char *>());
    if (!candidate.city[0]) return failRequest("Location city unavailable");
    candidate.fromIp=true;
    location=candidate;
    return true;
}

bool DataService::weather(SavedData &data) {
    const String url="https://api.open-meteo.com/v1/forecast?latitude="+String(data.location.latitude,6)+
                     "&longitude="+String(data.location.longitude,6)+
                     "&current=temperature_2m,weather_code,is_day&temperature_unit=fahrenheit&timezone=UTC&timeformat=unixtime";
    JsonDocument filter,doc;
    for (const char *key:{"temperature_2m","weather_code","is_day","time"}) filter["current"][key]=true;
    if (!getJson(url,doc,filter)) return false;
    if (!doc["current"]["temperature_2m"].is<double>()||!doc["current"]["weather_code"].is<int>()) return failRequest("Invalid weather response");
    const float temperature=doc["current"]["temperature_2m"].as<float>();
    if (!isfinite(temperature)||temperature<-150||temperature>160) return false;
    data.temperatureF=temperature;
    data.weatherCode=doc["current"]["weather_code"].as<int>();
    data.isDay=doc["current"]["is_day"].as<int>()==1;
    data.weatherAt=time(nullptr);
    data.weatherValid=true;
    return true;
}

bool DataService::calendar(SavedData &data, int year, int month) {
    const String url="https://api.aladhan.com/v1/calendar/"+String(year)+"/"+String(month)+
        "?latitude="+String(data.location.latitude,6)+"&longitude="+String(data.location.longitude,6)+
        "&method="+String(data.options.method)+"&school="+String(data.options.school)+
        "&iso8601=true&timezonestring="+encode(data.location.timezone);
    JsonDocument filter,doc;
    filter["code"]=true;
    for (const char *name:SALAH_NAMES) filter["data"][0]["timings"][name]=true;
    filter["data"][0]["timings"]["Sunrise"]=true;
    filter["data"][0]["date"]["gregorian"]["day"]=true;
    filter["data"][0]["meta"]["timezone"]=true;
    filter["data"][0]["meta"]["method"]["id"]=true;
    filter["data"][0]["meta"]["school"]=true;
    if (!getJson(url,doc,filter)) return false;
    if (doc["code"].as<int>()!=200) return failRequest("Prayer API rejected request");
    JsonArrayConst items=doc["data"].as<JsonArrayConst>();
    if (items.size()<28||items.size()>31||data.dayCount+items.size()>MAX_PRAYER_DAYS) return failRequest("Prayer calendar incomplete");
    int expectedDay=1;
    for (JsonObjectConst item:items) {
        const char *zone=item["meta"]["timezone"].as<const char *>();
        const char *school=item["meta"]["school"].as<const char *>();
        if (!zone||strcmp(zone,data.location.timezone)||item["meta"]["method"]["id"].as<int>()!=data.options.method||
            !school||strcmp(school,data.options.school?"HANAFI":"STANDARD")) return failRequest("Prayer settings mismatch");
        const int day=atoi(item["date"]["gregorian"]["day"]|"");
        if (day!=expectedDay++) return false;
        PrayerDay parsed{};
        parsed.date=year*10000+month*100+day;
        for (int p=0;p<5;++p) {
            if (!parsePrayerIso(item["timings"][SALAH_NAMES[p]].as<const char *>(),parsed.salah[p])||
                (p>0&&parsed.salah[p]<=parsed.salah[p-1])) return false;
        }
        if (!parsePrayerIso(item["timings"]["Sunrise"].as<const char *>(),parsed.sunrise)||
            parsed.sunrise<=parsed.salah[0]||parsed.sunrise>=parsed.salah[1]) return false;
        data.days[data.dayCount++]=parsed;
    }
    return true;
}

bool DataService::prayerCacheReady(const SavedData &data, uint32_t now) {
    if (data.prayerMethod!=data.options.method||data.prayerSchool!=data.options.school) return false;
    const uint32_t today=localDate();
    bool hasToday=false;
    for (size_t i=0;i<data.dayCount;++i) if (data.days[i].date==today) hasToday=true;
    return hasToday&&nextSalah(data,now).valid;
}

bool DataService::update(SavedData &data, const Location &location, char *message, size_t size) {
    SavedData candidate=data;
    candidate.location=location;
    setenv("TZ",candidate.location.rule,1); tzset();
    time_t now=time(nullptr); tm local{}; localtime_r(&now,&local);
    const bool moved=!data.location.configured()||abs(candidate.location.latitude-data.location.latitude)>0.0001||
                     abs(candidate.location.longitude-data.location.longitude)>0.0001||
                     strcmp(candidate.location.timezone,data.location.timezone);
    bool prayersOk=true;
    char prayerError[72]{};
    const int nextMonthKey=(local.tm_year+1900+(local.tm_mon==11))*100+(local.tm_mon==11?1:local.tm_mon+2);
    if (moved||!candidate.locationAt||!prayerCacheReady(candidate,now)||candidate.days[candidate.dayCount-1].date/100!=static_cast<uint32_t>(nextMonthKey)) {
        candidate.dayCount=0;
        const int year=local.tm_year+1900, month=local.tm_mon+1;
        prayersOk=calendar(candidate,year,month)&&calendar(candidate,year+(month==12),month==12?1:month+1);
        if (!prayersOk) snprintf(prayerError,sizeof(prayerError),"%s",requestError[0]?requestError:"Invalid prayer timings");
        if (prayersOk) { candidate.prayerMethod=candidate.options.method; candidate.prayerSchool=candidate.options.school; }
    }
    const bool weatherOk=weather(candidate);
    char weatherError[72]{};
    if (!weatherOk) snprintf(weatherError,sizeof(weatherError),"%s",requestError[0]?requestError:"Invalid weather data");
    setenv("TZ",data.location.rule,1); tzset();
    // A location change commits weather, timezone and prayer calendar together.
    if (moved&&(!weatherOk||!prayersOk)) {
        snprintf(message,size,"%s: %s",!prayersOk?"Prayers":"Weather",!prayersOk?prayerError:weatherError);
        return false;
    }
    if (!prayersOk) { candidate.dayCount=data.dayCount; memcpy(candidate.days,data.days,sizeof(candidate.days)); candidate.prayerMethod=data.prayerMethod; candidate.prayerSchool=data.prayerSchool; }
    candidate.lastAttempt=time(nullptr);
    candidate.locationAt=time(nullptr);
    candidate.wifiFingerprint=digest(WiFi.SSID().c_str(),WiFi.SSID().length());
    if (!save(candidate)) { snprintf(message,size,"Could not save update to watch"); return false; }
    data=candidate;
    setenv("TZ",data.location.rule,1); tzset();
    if (weatherOk&&prayersOk) snprintf(message,size,"Updated %s",data.location.city);
    else snprintf(message,size,"%s: %s",!prayersOk?"Prayers":"Weather",!prayersOk?prayerError:weatherError);
    return weatherOk&&prayersOk;
}

bool DataService::sync(SavedData &data, bool detectLocation, char *message, size_t size) {
    syncStatus={}; syncStatus.attempted=true; syncStatus.checkedAt=time(nullptr);
    data.lastAttempt=time(nullptr);
    if (!data.location.configured() && !detectLocation && !data.options.autoLocation) {
        snprintf(message, size, "Open Settings > Choose city");
        copyText(syncStatus.detail, sizeof(syncStatus.detail), message);
        return false;
    }
    if (!WifiHistory::connect()) {
        WiFi.mode(WIFI_OFF); snprintf(message,size,"Wi-Fi link failed; saved data kept");
        snprintf(syncStatus.detail,sizeof(syncStatus.detail),"Wi-Fi connection failed"); return false;
    }
    syncStatus.wifiConnected=true; syncStatus.rssi=WiFi.RSSI();
    const bool clockOk=ntpSync();
    if (!clockOk&&time(nullptr)<1577836800) { WiFi.mode(WIFI_OFF); snprintf(message,size,"Time sync needed"); snprintf(syncStatus.detail,sizeof(syncStatus.detail),"NTP time sync failed"); return false; }
    Location location=data.location;
    bool locationFailed=false;
    char locationError[72]{};
    const uint32_t network=digest(WiFi.SSID().c_str(),WiFi.SSID().length());
    if (detectLocation || (data.options.autoLocation &&
        (!location.configured() || !data.wifiFingerprint || network != data.wifiFingerprint))) {
        if (!detect(location)) {
            locationFailed=true;
            snprintf(locationError,sizeof(locationError),"%s",requestError[0]?requestError:"Location lookup failed");
            location=data.location;
        }
    }
    bool success=false;
    if (location.configured()) success=update(data,location,message,size);
    else snprintf(message,size,"City lookup failed. Choose a city in Settings.");
    if (locationFailed&&success) snprintf(message,size,"Synced %s; location kept (%s)",data.location.city,locationError);
    syncStatus.checkedAt=time(nullptr); syncStatus.succeeded=success;
    snprintf(syncStatus.detail,sizeof(syncStatus.detail),"%s",message);
    WiFi.mode(WIFI_OFF); btStop();
    return success;
}

bool DataService::findCities(String query, String region, String country,
                             std::vector<CityChoice> &choices, String &message) {
    choices.clear();
    query.trim(); region.trim(); country.trim(); country.toUpperCase();
    if (query.length() < 2 || query.length() > 80 || region.length() > 80 ||
        country.length() != 2 || country[0] < 'A' || country[0] > 'Z' || country[1] < 'A' || country[1] > 'Z') {
        message = "Enter a city or postal code and a two-letter country code.";
        return false;
    }
    if (time(nullptr) < 1577836800 && !ntpSync()) {
        message = "Could not set the clock for a secure lookup. Check Wi-Fi and retry.";
        return false;
    }
    const String url = "https://geocoding-api.open-meteo.com/v1/search?count=25&language=en&format=json&name=" +
                       encode(query) + "&countryCode=" + country;
    JsonDocument doc, filter;
    for (const char *key : {"id", "name", "admin1", "admin2", "country_code", "latitude", "longitude", "timezone"})
        filter["results"][0][key] = true;
    if (!getJson(url, doc, filter)) {
        message = "City search is unavailable. Check Wi-Fi and retry.";
        return false;
    }
    for (JsonObjectConst item : doc["results"].as<JsonArrayConst>()) {
        const String itemRegion = item["admin1"] | "";
        if (region.length() && !region.equalsIgnoreCase(itemRegion)) continue;
        CityChoice choice{};
        if (readCityChoice(item, country.c_str(), choice)) choices.push_back(choice);
    }
    message = choices.empty() ? "No matches. Try a postal code or leave the region blank." : "Select your city.";
    return !choices.empty();
}
