#include "WifiHistory.h"
#include <WiFi.h>
#include <Preferences.h>
#include <esp_wifi.h>
#include <esp_attr.h>

namespace {
RTC_DATA_ATTR WifiProfileList history{};
uint32_t checksum(const WifiProfileList &value) {
    const auto *bytes=reinterpret_cast<const uint8_t *>(&value);
    uint32_t result=2166136261u;
    for (size_t i=0;i<sizeof(value);++i) result=(result^bytes[i])*16777619u;
    return result;
}
bool readHistory(WifiProfileList &value) {
    Preferences store;
    if (!store.begin("lorenz-wifi",true)) return false;
    const bool loaded=store.getBytesLength("list")==sizeof(value)&&
        store.getBytes("list",&value,sizeof(value))==sizeof(value)&&
        validWifiHistory(value)&&store.getUInt("hash")==checksum(value);
    store.end();
    return loaded;
}
bool nativeProfile(WifiProfile &profile) {
    wifi_config_t config{};
    if (esp_wifi_get_config(WIFI_IF_STA,&config)!=ESP_OK) return false;
    profile={};
    memcpy(profile.ssid,config.sta.ssid,sizeof(config.sta.ssid));
    memcpy(profile.password,config.sta.password,sizeof(config.sta.password));
    return profile.ssid[0]!=0;
}
}

void WifiHistory::load() {
    if (esp_sleep_get_wakeup_cause()!=ESP_SLEEP_WAKEUP_UNDEFINED&&validWifiHistory(history)) return;
    if (!readHistory(history)) { history={}; history.version=WIFI_HISTORY_VERSION; }
    if (!history.count) {
        // Migrate the previously configured network even while its hotspot is
        // unavailable. Subsequent entries are added after successful links.
        WiFi.mode(WIFI_STA);
        WifiProfile previous{};
        if (nativeProfile(previous)&&rememberWifi(history,previous.ssid,previous.password)) save();
        WiFi.mode(WIFI_OFF);
    }
}
uint8_t WifiHistory::count() { return history.count; }
String WifiHistory::name(uint8_t index) { return index<history.count?String(history.profiles[index].ssid):String(); }
bool WifiHistory::preferred(uint8_t index) { return index<history.count&&!strcmp(history.preferred,history.profiles[index].ssid); }
bool WifiHistory::save() {
    Preferences store;
    if (!store.begin("lorenz-wifi",false)) return false;
    const bool success=store.putBytes("list",&history,sizeof(history))==sizeof(history)&&
        store.putUInt("hash",checksum(history))==sizeof(uint32_t);
    store.end();
    return success;
}
bool WifiHistory::persistenceVerified() {
    WifiProfileList saved{};
    return readHistory(saved)&&!memcmp(&saved,&history,sizeof(history));
}

bool WifiHistory::recover(const char *ssid,const char *password) {
    load();
    if (!recoverWifi(history,ssid,password)) return false;
    return save()&&persistenceVerified();
}

bool WifiHistory::rememberCurrent() {
    if (WiFi.status()!=WL_CONNECTED) return false;
    // Credentials stay on the watch. Never print them to USB diagnostics.
    WifiProfile profile{};
    if (!nativeProfile(profile)) return false;
    if (WiFi.SSID()!=profile.ssid||!profile.ssid[0]) return false;
    const bool changed=rememberWifi(history,profile.ssid,profile.password);
    return changed?save():persistenceVerified();
}

bool WifiHistory::tryProfile(const WifiProfile &profile,uint32_t timeout) {
    WiFi.mode(WIFI_STA);
    if (WiFi.status()==WL_CONNECTED&&WiFi.SSID()==profile.ssid) return true;
    WiFi.disconnect(false,false);
    WiFi.begin(profile.ssid,profile.password);
    return WiFi.waitForConnectResult(timeout)==WL_CONNECTED;
}

bool WifiHistory::connect(uint32_t timeout) {
    if (WiFi.status()==WL_CONNECTED) { rememberCurrent(); return true; }
    WiFi.mode(WIFI_STA);
    if (!history.count) {
        // Import the previously configured network only after it connects.
        WiFi.begin();
        if (WiFi.waitForConnectResult(timeout)!=WL_CONNECTED) return false;
        rememberCurrent(); return true;
    }
    const WifiProfileList candidates=history;
    uint8_t first=0;
    for (uint8_t i=0;i<candidates.count;++i) if (!strcmp(candidates.preferred,candidates.profiles[i].ssid)) first=i;
    const uint32_t started=millis();
    for (uint8_t attempt=0;attempt<candidates.count;++attempt) {
        const uint8_t index=attempt==0?first:attempt<=first?attempt-1:attempt;
        const uint32_t elapsed=millis()-started;
        if (elapsed>=timeout) break;
        const uint32_t budget=(timeout-elapsed)/(candidates.count-attempt);
        if (tryProfile(candidates.profiles[index],budget)) { rememberCurrent(); return true; }
    }
    return false;
}

bool WifiHistory::select(uint8_t index,uint32_t timeout) {
    if (index>=history.count) return false;
    const WifiProfile profile=history.profiles[index];
    if (!tryProfile(profile,timeout)) return false;
    rememberCurrent();
    snprintf(history.preferred,sizeof(history.preferred),"%s",profile.ssid);
    return save();
}
