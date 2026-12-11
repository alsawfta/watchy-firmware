#pragma once
#include <Arduino.h>
#include "WifiProfiles.h"

class WifiHistory {
public:
    static void load();
    static uint8_t count();
    static String name(uint8_t index);
    static bool preferred(uint8_t index);
    static bool connect(uint32_t timeout=15000);
    static bool select(uint8_t index,uint32_t timeout=15000);
    static bool rememberCurrent();
    static bool recover(const char *ssid,const char *password);
    static bool persistenceVerified();
private:
    static bool save();
    static bool tryProfile(const WifiProfile &profile,uint32_t timeout);
};
