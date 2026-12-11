#pragma once
#include "Calculations.h"

// A voltage estimate with continuous state. Times are elapsed RTC seconds,
// never NTP/calendar timestamps. Version 3 does not reuse the drifting v2 state.
constexpr uint32_t BATTERY_ESTIMATE_MAGIC=0x4c424733;
constexpr float DEFAULT_FULL_VOLTS=4.15f;
constexpr uint32_t BATTERY_SOURCE_SETTLE_SECONDS=120;
struct BatteryEstimateState {
    uint32_t magic;
    uint32_t sampledAt,sourceSince,nearFullSince,nearFullSamples;
    float percent,volts,plugVolts,plugPercent;
    bool usb,fullAtPlug;
    float filteredVolts,chargeBias,history[5];
    uint8_t historyAt;
};
inline bool validFullVoltage(float volts) { return isfinite(volts)&&volts>=4.00f&&volts<=4.25f; }
inline int batteryLevel(float volts,float fullVolts=DEFAULT_FULL_VOLTS) {
    if (!validFullVoltage(fullVolts)) fullVolts=DEFAULT_FULL_VOLTS;
    const float knee=fminf(4.04f,fullVolts-0.12f);
    if (volts>=fullVolts-0.005f) return 100;
    if (volts<=knee) return batteryPercent(volts);
    const int low=batteryPercent(knee);
    return static_cast<int>(roundf(bounded(low+(100-low)*(volts-knee)/(fullVolts-knee),0,100)));
}
inline bool validBatteryEstimate(const BatteryEstimateState &s) {
    if (s.magic!=BATTERY_ESTIMATE_MAGIC||!isfinite(s.percent)||s.percent<0||s.percent>100||
        !isfinite(s.volts)||s.volts<2.9f||s.volts>4.35f||!isfinite(s.plugVolts)||
        s.plugVolts<2.9f||s.plugVolts>4.35f||!isfinite(s.plugPercent)||s.plugPercent<0||s.plugPercent>100||
        !isfinite(s.filteredVolts)||s.filteredVolts<2.9f||s.filteredVolts>4.35f||
        !isfinite(s.chargeBias)||s.chargeBias<0||s.chargeBias>0.45f||s.historyAt>=5) return false;
    for (float volts:s.history) if (!isfinite(volts)||volts<2.9f||volts>4.35f) return false;
    return true;
}
inline float batteryMedian(const float *values,unsigned count) {
    float sorted[5];
    for (unsigned i=0;i<count;++i) {
        sorted[i]=values[i];
        for (unsigned j=i;j>0&&sorted[j]<sorted[j-1];--j) {
            const float swap=sorted[j]; sorted[j]=sorted[j-1]; sorted[j-1]=swap;
        }
    }
    return sorted[count/2];
}
inline void resetBatteryFilter(BatteryEstimateState &s,float volts) {
    s.filteredVolts=volts; s.historyAt=0;
    for (float &sample:s.history) sample=volts;
}
inline void estimateBattery(BatteryEstimateState &s,float volts,bool usb,uint32_t now,float fullVolts=DEFAULT_FULL_VOLTS) {
    if (!isfinite(volts)||volts<2.9f||volts>4.35f) return;
    if (!validFullVoltage(fullVolts)) fullVolts=DEFAULT_FULL_VOLTS;
    if (!validBatteryEstimate(s)) {
        s={}; s.magic=BATTERY_ESTIMATE_MAGIC;
        s.percent=usb?fminf(batteryLevel(volts,fullVolts),99):batteryLevel(volts,fullVolts);
        s.volts=s.plugVolts=volts; s.plugPercent=s.percent;
        s.usb=usb; s.sampledAt=s.sourceSince=now;
        resetBatteryFilter(s,volts); return;
    }
    if (now<s.sampledAt) {
        s.sampledAt=s.sourceSince=now; s.nearFullSince=s.nearFullSamples=0;
    }
    const uint32_t elapsed=now-s.sampledAt;
    if (s.usb!=usb) {
        const float previous=s.filteredVolts;
        s.usb=usb; s.sourceSince=now; s.nearFullSince=s.nearFullSamples=0;
        s.fullAtPlug=usb&&s.percent>=99.5f;
        s.chargeBias=usb?bounded(volts-previous,0,0.45f):0;
        s.plugVolts=volts; s.plugPercent=s.percent;
        resetBatteryFilter(s,volts);
        // Neither inserting nor removing USB changes accumulated charge.
        s.volts=volts; s.sampledAt=now; return;
    }
    if (!elapsed) return;
    s.history[s.historyAt]=volts; s.historyAt=(s.historyAt+1)%5;
    const float median=batteryMedian(s.history,5);
    const float seconds=fminf(elapsed,120u);
    s.filteredVolts+=(median-s.filteredVolts)*(seconds/(120.0f+seconds));
    const bool settled=now>=s.sourceSince&&now-s.sourceSince>=BATTERY_SOURCE_SETTLE_SECONDS;
    if (usb) {
        if (settled&&s.filteredVolts>=fullVolts-0.02f) {
            if (!s.nearFullSince) s.nearFullSince=now;
            ++s.nearFullSamples;
        } else { s.nearFullSince=s.nearFullSamples=0; }
        const bool nearFull=s.nearFullSince&&now-s.nearFullSince>=3600&&s.nearFullSamples>=10;
        const bool fullAllowed=s.fullAtPlug||nearFull;
        // Track voltage progress relative to the charge recorded at plug-in.
        // The starting loaded-voltage level may differ from that tracked
        // percentage; using an absolute target could freeze a healthy charge.
        const float voltageProgress=batteryLevel(s.filteredVolts-s.chargeBias,fullVolts)-
            batteryLevel(s.plugVolts-s.chargeBias,fullVolts);
        float target=bounded(s.plugPercent+voltageProgress,0,100);
        if (nearFull) target=100;
        if (!fullAllowed) target=fminf(target,99);
        if (settled&&target>s.percent) s.percent=fminf(target,s.percent+seconds/60.0f);
    } else if (settled) {
        const float target=batteryLevel(s.filteredVolts,fullVolts);
        // Voltage rebound cannot recharge a cell. Sustained discharge can
        // lower the estimate; one noisy sample cannot make it jump.
        if (target<s.percent) s.percent=fmaxf(target,s.percent-seconds/60.0f);
    }
    s.volts=volts; s.sampledAt=now; s.percent=bounded(s.percent,0,100);
}
inline bool batteryEstimateSelfTest() {
    BatteryEstimateState s{};
    estimateBattery(s,3.98f,false,1000); const float before=s.percent;
    estimateBattery(s,4.15f,true,1030);
    if (s.percent!=before) return false;
    estimateBattery(s,3.98f,false,1060);
    if (s.percent!=before) return false;
    for (uint32_t at=1090;at<1690;at+=30) {
        const float previous=s.percent;
        estimateBattery(s,((at-1090)%90==60)?3.80f:3.98f,false,at);
        if (s.percent>previous||previous-s.percent>0.501f) return false;
    }
    if (s.percent!=before) return false;
    estimateBattery(s,4.12f,false,1720);
    if (s.percent!=before) return false;
    // A recovered terminal voltage can exceed the previously tracked charge.
    // An inactivity gap must not discard that tracking and raise the meter.
    s.percent=before-5;
    const float continuous=s.percent;
    estimateBattery(s,3.98f,false,4000);
    if (s.percent!=continuous) return false;
    estimateBattery(s,3.98f,false,20);
    if (s.percent!=continuous) return false;
    estimateBattery(s,NAN,false,50);
    if (s.percent!=continuous) return false;
    BatteryEstimateState low{}; estimateBattery(low,3.90f,true,1000);
    for (uint32_t at=1030;at<=10000;at+=30) estimateBattery(low,3.90f,true,at);
    if (low.percent>=99.5f) return false;
    BatteryEstimateState full{}; estimateBattery(full,4.15f,true,1000);
    for (uint32_t at=1030;at<=5100;at+=30) estimateBattery(full,4.15f,true,at);
    if (full.percent<99.5f) return false;
    const float charged=full.percent; estimateBattery(full,4.04f,false,5130);
    if (full.percent!=charged) return false;
    for (uint32_t at=5160;at<=6000;at+=30) {
        const float previous=full.percent;
        estimateBattery(full,4.04f,false,at);
        if (full.percent>previous||previous-full.percent>0.501f) return false;
    }
    if (full.percent>=charged) return false;
    BatteryEstimateState anchored{}; estimateBattery(anchored,3.98f,false,1000);
    anchored.percent=80; // A valid tracked charge above its loaded-voltage level.
    estimateBattery(anchored,4.10f,true,1030);
    for (uint32_t at=1060;at<=1800;at+=30) estimateBattery(anchored,4.12f,true,at);
    if (anchored.percent<=80||anchored.percent>85) return false;
    BatteryEstimateState noisy{}; estimateBattery(noisy,4.10f,true,1000);
    const float normal=noisy.percent;
    for (uint32_t at=1030;at<=2200;at+=30) estimateBattery(noisy,((at-1030)%90==60)?4.27f:4.10f,true,at);
    return noisy.percent==normal&&batteryLevel(4.15f)==100&&batteryLevel(4.10f)<100&&
        batteryLevel(4.10f,4.10f)==100&&!validFullVoltage(3.9f)&&!validFullVoltage(NAN);
}
