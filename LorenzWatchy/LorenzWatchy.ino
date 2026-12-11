// SPDX-License-Identifier: GPL-3.0-only
#include "LorenzWatchy.h"
#include "settings.h"
#include "DataService.h"
#include "WifiHistory.h"

// Rendering, calendar validation and TLS share this task. Give nested HTTPS
// calls room beyond the core's default 8 KB stack.
SET_LOOP_TASK_STACK_SIZE(16384);

LorenzWatchy watchy(settings);

void setup() {
    Serial.begin(115200); Serial.setTimeout(100);
    pinMode(USB_DET_PIN,INPUT);
    bool demo=false;
    bool locateTest=false;
    bool featuresTest=false;
    if (esp_sleep_get_wakeup_cause()==ESP_SLEEP_WAKEUP_UNDEFINED&&digitalRead(USB_DET_PIN)==HIGH) {
        const uint32_t start=millis(); uint32_t announced=0;
        while (millis()-start<15000) {
            if (millis()-announced>500) { Serial.println("LORENZ_CONFIG_READY"); announced=millis(); }
            if (Serial.available()) {
                String command=Serial.readStringUntil('\n'); command.trim();
                if (command.startsWith("WIFI ")) {
                    JsonDocument profile;
                    const bool parsed=!deserializeJson(profile,command.substring(5));
                    const bool recovered=parsed&&WifiHistory::recover(profile["ssid"].as<const char *>(),profile["password"].as<const char *>());
                    Serial.printf("LORENZ_WIFI_RECOVERED success=%d count=%u\n",recovered,WifiHistory::count()); Serial.flush();
                    // Do not echo or retain credentials in USB diagnostics.
                    continue;
                }
                if (command.startsWith("TIME ")) {
                    const time_t utc=strtoll(command.c_str()+5,nullptr,10);
                    if (utc>=1577836800LL&&utc<4102444800LL) {
                        timeval now{utc,0}; settimeofday(&now,nullptr);
                        demo=command.indexOf("DEMO")>=0;
                        locateTest=command.indexOf("LOCATE")>=0;
                        featuresTest=demo&&command.indexOf("FEATURES")>=0;
                        Serial.printf("TIME_OK %lld\n",static_cast<long long>(utc)); break;
                    }
                }
            }
            delay(10);
        }
        Serial.printf("LORENZ_SELF_TEST_%s\n",LorenzWatchy::selfTest()?"PASS":"FAIL"); Serial.flush();
    }
    watchy.begin(demo,locateTest,featuresTest);
}

void loop() {}
