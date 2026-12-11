#pragma once
#include <Watchy.h>

watchySettings settings{
    .cityID="", .lat="", .lon="", .weatherAPIKey="",
    .weatherURL="", .weatherUnit="imperial", .weatherLang="en",
    .weatherUpdateInterval=30, .ntpServer="pool.ntp.org", .gmtOffset=0,
    .vibrateOClock=false, .timezone="UTC0",
};
