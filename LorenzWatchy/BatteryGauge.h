#pragma once
#include "Model.h"

namespace BatteryGauge {
void begin(bool reset);
void update(BatteryReading &reading,bool usb,uint32_t now);
bool calibrateFull(const BatteryReading &reading,bool usb,uint32_t now);
float fullVoltage();
void status();
}
