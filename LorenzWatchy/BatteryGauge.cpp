#include "BatteryGauge.h"
#include "BatteryEstimate.h"
#include <Arduino.h>
#include <Preferences.h>
#include <esp_attr.h>
#include <esp_rtc_time.h>

namespace {
RTC_DATA_ATTR BatteryEstimateState gauge{};
RTC_DATA_ATTR float fullVolts=DEFAULT_FULL_VOLTS;
RTC_DATA_ATTR uint32_t savedAt=0;
uint32_t hashState(const BatteryEstimateState &state) {
    uint32_t value=2166136261u;
    const uint8_t *bytes=reinterpret_cast<const uint8_t *>(&state);
    for (size_t i=0;i<sizeof(state);++i) value=(value^bytes[i])*16777619u;
    return value;
}
void save() {
    Preferences store;
    if (!store.begin("lorenz-battery",false)) return;
    store.putBytes("state3",&gauge,sizeof(gauge));
    store.putUInt("hash3",hashState(gauge));
    store.putFloat("full",fullVolts); store.end();
    savedAt=gauge.sampledAt;
}
}

void BatteryGauge::begin(bool reset) {
    if (!reset&&validBatteryEstimate(gauge)&&validFullVoltage(fullVolts)) return;
    gauge={}; fullVolts=DEFAULT_FULL_VOLTS; savedAt=0;
    Preferences store;
    if (!store.begin("lorenz-battery",true)) return;
    fullVolts=store.getFloat("full",DEFAULT_FULL_VOLTS);
    if (!validFullVoltage(fullVolts)) fullVolts=DEFAULT_FULL_VOLTS;
    BatteryEstimateState candidate{};
    if (store.getBytesLength("state3")==sizeof(candidate)&&
        store.getBytes("state3",&candidate,sizeof(candidate))==sizeof(candidate)&&
        store.getUInt("hash3")==hashState(candidate)&&validBatteryEstimate(candidate)) {
        gauge=candidate; savedAt=gauge.sampledAt;
    }
    store.end();
}

void BatteryGauge::update(BatteryReading &reading,bool usb,uint32_t now) {
    if (!reading.valid) { reading.estimateValid=false; return; }
    const bool hadState=validBatteryEstimate(gauge);
    const bool changed=hadState&&gauge.usb!=usb;
    const bool wasFull=hadState&&gauge.percent>=99.5f;
    const int displayedBefore=hadState?static_cast<int>(roundf(gauge.percent)):-1;
    now=static_cast<uint32_t>(esp_rtc_get_time_us()/1000000ULL);
    estimateBattery(gauge,reading.volts,usb,now,fullVolts);
    reading.estimatedPercent=static_cast<int>(roundf(gauge.percent));
    reading.estimateValid=validBatteryEstimate(gauge);
    // Persist each displayed percentage change. Otherwise a restart could
    // roll the meter back through ten minutes of unsaved charging progress.
    if (!hadState||changed||displayedBefore!=reading.estimatedPercent||!savedAt||now<savedAt||
        now-savedAt>=600||(!wasFull&&gauge.percent>=99.5f)) save();
}

bool BatteryGauge::calibrateFull(const BatteryReading &reading,bool usb,uint32_t now) {
    now=static_cast<uint32_t>(esp_rtc_get_time_us()/1000000ULL);
    if (usb||!reading.valid||!validFullVoltage(reading.volts)||!validBatteryEstimate(gauge)||
        gauge.usb||now<gauge.sourceSince||now-gauge.sourceSince<120) return false;
    fullVolts=gauge.filteredVolts;
    gauge.percent=100; gauge.volts=reading.volts; gauge.sampledAt=now;
    save(); return true;
}

float BatteryGauge::fullVoltage() { return fullVolts; }

void BatteryGauge::status() {
    Serial.printf("LORENZ_GAUGE valid=%d percent=%d usb=%d volts=%.3f full_volts=%.3f plug_percent=%.1f plug_volts=%.3f near_full_since=%lu model=3 clock=rtc filtered_volts=%.3f bias_volts=%.3f\n",
        validBatteryEstimate(gauge),static_cast<int>(roundf(gauge.percent)),gauge.usb,gauge.volts,fullVolts,gauge.plugPercent,gauge.plugVolts,
        static_cast<unsigned long>(gauge.nearFullSince),gauge.filteredVolts,gauge.chargeBias);
}
