#pragma once
#include <Watchy.h>
#include "Model.h"
#include "Scene.h"

class LorenzWatchy : public Watchy {
public:
    using Watchy::Watchy;
    void begin(bool demo, bool locateTest=false, bool featuresTest=false);
    void drawWatchFace() override;
    void showWatchFace(bool partial) override;
    void handleButtonPress() override;
    void deepSleep() override;
    static bool selfTest();
private:
    void menu(bool partial=false);
    void executeMenu();
    void applyLocationSettings();
    void synchronize(bool locate);
    void manualPortal();
    bool wifiPortal();
    void chooseWifi();
    void applyButtons(uint64_t key);
    unsigned refreshPeriod() const;
    void checkFeatures();
    void checkPanelResume();
    void checkNavigation();
    void checkAutoClean();
    void setAutoClean(uint16_t seconds);
    void chooseFace();
    void drawFacePicker(uint8_t choice);
    bool pickerKey(uint8_t &choice,uint64_t key);
    void setWatchFace(uint8_t face);
    void snapshot();
    void calibrateBattery();
    void usbCommand();
    void status();
};
