#pragma once
#include <Adafruit_GFX.h>
#include "Model.h"

enum FacePage : uint8_t { TIME_PAGE, WEATHER_PAGE, BATTERY_PAGE, PRAYER_PAGE, MOON_PAGE, CONNECTIVITY_PAGE, PAGE_COUNT };

class Scene {
public:
    static void face(Adafruit_GFX &g, const LorenzTrace &trace, const SavedData &data, FacePage page, uint32_t now, const BatteryReading &battery, bool usb, const ConnectivityStatus &connections);
    static void center(Adafruit_GFX &g, const String &text, int baseline, const GFXfont *font=nullptr, int middle=100);
    static const char *condition(int code, bool day);
    static void weatherIcon(Adafruit_GFX &g,int x,int y,int code,bool day);
    static void message(Adafruit_GFX &g,const char *heading,const char *detail);
private:
    static void pattern(Adafruit_GFX &g,const LorenzTrace &trace,int height,bool twinkle);
    static void moon(Adafruit_GFX &g,int cx,int cy,int radius,const MoonPhase &phase,double latitude);
};
