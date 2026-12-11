#pragma once
#include <stdint.h>
#include <string.h>
#include <stdio.h>

constexpr uint32_t WIFI_HISTORY_VERSION=0x57494631;
constexpr uint8_t MAX_SAVED_WIFI=3;
struct WifiProfile { char ssid[33]; char password[65]; };
struct WifiProfileList {
    uint32_t version;
    uint8_t count;
    WifiProfile profiles[MAX_SAVED_WIFI];
    char preferred[33];
};

inline bool validWifiHistory(const WifiProfileList &list) {
    if (list.version!=WIFI_HISTORY_VERSION||list.count>MAX_SAVED_WIFI||
        !memchr(list.preferred,0,sizeof(list.preferred))) return false;
    for (unsigned i=0;i<list.count;++i) {
        if (!list.profiles[i].ssid[0]||!memchr(list.profiles[i].ssid,0,sizeof(list.profiles[i].ssid))||
            !memchr(list.profiles[i].password,0,sizeof(list.profiles[i].password))) return false;
        for (unsigned j=0;j<i;++j) if (!strcmp(list.profiles[i].ssid,list.profiles[j].ssid)) return false;
    }
    if (list.preferred[0]) {
        bool found=false;
        for (unsigned i=0;i<list.count;++i) found|=!strcmp(list.preferred,list.profiles[i].ssid);
        if (!found) return false;
    }
    return true;
}

inline bool rememberWifi(WifiProfileList &list,const char *ssid,const char *password) {
    if (!ssid||!password||!ssid[0]||strlen(ssid)>32||strlen(password)>64) return false;
    const WifiProfileList before=list;
    WifiProfile profile{};
    snprintf(profile.ssid,sizeof(profile.ssid),"%s",ssid);
    snprintf(profile.password,sizeof(profile.password),"%s",password);
    unsigned at=list.count;
    for (unsigned i=0;i<list.count;++i) if (!strcmp(list.profiles[i].ssid,ssid)) { at=i; break; }
    if (at==list.count&&list.count<MAX_SAVED_WIFI) ++list.count;
    for (unsigned i=(at<MAX_SAVED_WIFI?at:MAX_SAVED_WIFI-1);i>0;--i) list.profiles[i]=list.profiles[i-1];
    list.profiles[0]=profile;
    if (list.preferred[0]) {
        bool found=false;
        for (unsigned i=0;i<list.count;++i) found|=!strcmp(list.preferred,list.profiles[i].ssid);
        if (!found) list.preferred[0]=0;
    }
    return memcmp(&before,&list,sizeof(list))!=0;
}

inline bool recoverWifi(WifiProfileList &list,const char *ssid,const char *password) {
    if (!ssid||!password||!ssid[0]||strlen(ssid)>32||strlen(password)>64) return false;
    // Older backups must neither replace newer passwords nor evict a more
    // recently connected network. Add them at the end of the list.
    for (unsigned i=0;i<list.count;++i) if (!strcmp(list.profiles[i].ssid,ssid)) return true;
    if (list.count>=MAX_SAVED_WIFI) return false;
    WifiProfile profile{};
    snprintf(profile.ssid,sizeof(profile.ssid),"%s",ssid);
    snprintf(profile.password,sizeof(profile.password),"%s",password);
    list.profiles[list.count++]=profile;
    return true;
}

inline bool wifiHistorySelfTest() {
    WifiProfileList list{}; list.version=WIFI_HISTORY_VERSION;
    rememberWifi(list,"one","password1"); rememberWifi(list,"two","password2");
    rememberWifi(list,"three","password3");
    snprintf(list.preferred,sizeof(list.preferred),"%s","one");
    rememberWifi(list,"two","new-password");
    bool pass=list.count==3&&!strcmp(list.profiles[0].ssid,"two")&&
        !strcmp(list.profiles[0].password,"new-password")&&!strcmp(list.profiles[1].ssid,"three")&&validWifiHistory(list);
    rememberWifi(list,"four","password4");
    pass=pass&&list.count==3&&!strcmp(list.profiles[2].ssid,"three")&&!list.preferred[0]&&validWifiHistory(list);
    char longest[33]; memset(longest,'x',32); longest[32]=0;
    rememberWifi(list,longest,"");
    pass=pass&&strlen(list.profiles[0].ssid)==32&&validWifiHistory(list)&&!rememberWifi(list,longest,"");
    list.count=4;
    pass=pass&&!validWifiHistory(list);
    list={}; list.version=WIFI_HISTORY_VERSION;
    rememberWifi(list,"newest","new-password");
    pass=pass&&recoverWifi(list,"older","older-password")&&recoverWifi(list,"oldest","")&&
        !recoverWifi(list,"too-old","password")&&recoverWifi(list,"newest","stale-password")&&
        !strcmp(list.profiles[0].password,"new-password")&&!strcmp(list.profiles[2].ssid,"oldest")&&validWifiHistory(list);
    return pass;
}
