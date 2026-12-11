#pragma once
#include "Model.h"
#include "BatteryCurve.h"
#include <Arduino.h>
#include <driver/rtc_io.h>
#include <driver/gpio.h>
#include <esp_timer.h>

namespace BatterySampler {
struct CalculationSpeed {
    uint32_t previous=getCpuFrequencyMhz();
    CalculationSpeed() { if (previous<240) setCpuFrequencyMhz(240); }
    ~CalculationSpeed() { if (previous<240) setCpuFrequencyMhz(previous); }
};
inline BatteryReading readOne(bool diagnostics=false) {
    constexpr gpio_num_t pin=GPIO_NUM_9;
    constexpr float divider=460.0f/360.0f;
    BatteryReading reading{};
    analogReadResolution(12);
    // Explicitly configure/calibrate the battery channel at maximum range.
    (void)analogReadMilliVolts(pin);
    analogSetPinAttenuation(pin,ADC_11db);
    rtc_gpio_pullup_dis(pin); rtc_gpio_pulldown_dis(pin);
    delay(25); // C11 recovers after the preceding sample or wake-up.
    uint32_t raw=0,mv=0;
    for (int i=0;i<8;++i) { raw+=analogRead(pin); mv+=analogReadMilliVolts(pin); }
    reading.raw=raw/8;
    reading.volts=mv/8000.0f*divider;
    if (reading.raw<4000) {
        reading.valid=reading.volts>=2.9f&&reading.volts<=4.35f;
        return reading;
    }
    // Load only the high-impedance measurement node with the MCU's weak
    // pull-down. GPIO9 remains an input; the charger/battery is never driven.
    // ADC mode disconnects the digital pad pulls on ESP32-S3. Temporarily
    // select digital INPUT mode through IDF (not Arduino pinMode, which
    // destroys the ADC/calibration handle). Reconfiguring the ADC channel
    // then releases the weak load while retaining the warmed-up calibration.
    gpio_config_t load{};
    load.pin_bit_mask=1ULL<<pin; load.mode=GPIO_MODE_INPUT;
    load.pull_up_en=GPIO_PULLUP_DISABLE; load.pull_down_en=GPIO_PULLDOWN_ENABLE;
    load.intr_type=GPIO_INTR_DISABLE;
    if (gpio_config(&load)!=ESP_OK) return reading;
    delay(25);
    const int64_t start=esp_timer_get_time();
    analogSetPinAttenuation(pin,ADC_11db);
    const uint32_t offsets[]={500,1000,2000,3000,4000,5000,6000,8000,10000,12000,14000,16000,18000,20000,24000,28000,32000};
    BatteryCurvePoint points[17], captured[17]; size_t count=0, capturedCount=0;
    for (uint32_t offset:offsets) {
        while (esp_timer_get_time()-start<offset) delayMicroseconds(20);
        const int64_t before=esp_timer_get_time();
        const float volts=analogReadMilliVolts(pin)/1000.0f;
        const int64_t after=esp_timer_get_time();
        const float elapsed=((before+after)/2-start)/1000.0;
        captured[capturedCount++]={elapsed,volts};
        if (volts>=0.1f&&volts<=3.05f) points[count++]={elapsed,volts};
    }
    rtc_gpio_pulldown_dis(pin); rtc_gpio_pullup_dis(pin);
    // Logging must not introduce USB/UART back-pressure into the waveform.
    if (diagnostics) for (size_t i=0;i<capturedCount;++i) Serial.printf("LORENZ_BATTERY_POINT time_ms=%.3f volts=%.3f\n",captured[i].milliseconds,captured[i].volts);
    const auto fit=[&]() { CalculationSpeed speed; return fitBatteryCurve(points,count); }();
    reading.reconstructed=true; reading.samples=count;
    reading.timeConstantMs=fit.timeConstantMs; reading.errorVolts=fit.errorVolts;
    const float recovered=fit.steadyVolts*divider;
    reading.valid=fit.valid&&recovered>=reading.volts-0.025f&&recovered>=2.9f&&recovered<=4.35f;
    if (reading.valid) reading.volts=recovered;
    return reading;
}

inline BatteryReading read(bool diagnostics=false) {
    BatteryReading readings[5]{}; unsigned count=0;
    // Three independent agreeing recoveries reject a lone bad extrapolation.
    for (unsigned attempt=0;attempt<5;++attempt) {
        BatteryReading sample=readOne(diagnostics);
        if (sample.valid) {
            unsigned at=count;
            while (at&&readings[at-1].volts>sample.volts) { readings[at]=readings[at-1]; --at; }
            readings[at]=sample; ++count;
        }
        if (count>=3) {
            for (unsigned first=0;first+2<count;++first) {
                if (readings[first+2].volts-readings[first].volts<=0.035f) {
                    BatteryReading chosen=readings[first+1];
                    if (diagnostics) Serial.printf("LORENZ_BATTERY_CLUSTER accepted=1 readings=%u attempts=%u spread_mv=%.1f volts=%.3f\n",
                        count,attempt+1,(readings[first+2].volts-readings[first].volts)*1000,chosen.volts);
                    return chosen;
                }
            }
        }
    }
    if (diagnostics) Serial.printf("LORENZ_BATTERY_CLUSTER accepted=0 readings=%u attempts=5\n",count);
    return {};
}
}
