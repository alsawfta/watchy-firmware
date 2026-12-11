#pragma once
#include <stdint.h>
#include <initializer_list>

inline bool validCleanInterval(uint16_t seconds) {
    return seconds==0||seconds==60||seconds==120||seconds==180;
}

inline uint16_t nextCleanInterval(uint16_t seconds) {
    return seconds==0?60:seconds==60?120:seconds==120?180:0;
}

// Uses the retained RTC counter, which runs during both light and deep sleep.
// Calendar time and NTP adjustments cannot advance this deadline.
struct ScreenCleanTimer {
    uint64_t lastCleanUs=0;
    bool armed=false;

    void reset(uint64_t now) { lastCleanUs=now; armed=true; }
    uint64_t remaining(uint64_t now,uint16_t seconds) {
        if (!seconds||!validCleanInterval(seconds)) return UINT64_MAX;
        if (!armed||now<lastCleanUs) reset(now);
        const uint64_t interval=static_cast<uint64_t>(seconds)*1000000ULL;
        const uint64_t elapsed=now-lastCleanUs;
        return elapsed>=interval?0:interval-elapsed;
    }
    bool due(uint64_t now,uint16_t seconds) { return remaining(now,seconds)==0; }
};

inline bool screenCleanSelfTest() {
    ScreenCleanTimer timer{};
    const uint64_t base=5000000000ULL; // Also exercise counters beyond 32 bits.
    for (uint16_t seconds:{60,120,180}) {
        timer.reset(base);
        const uint64_t deadline=base+static_cast<uint64_t>(seconds)*1000000ULL;
        if (timer.due(deadline-1,seconds)||!timer.due(deadline,seconds)) return false;
        timer.reset(deadline+2000000); // A full refresh rearms after completion.
        if (timer.due(deadline+3000000,seconds)) return false;
    }
    timer.reset(base);
    if (timer.due(base+1000000000ULL,0)||timer.due(base+1000000000ULL,30)) return false;
    if (timer.due(1,60)||timer.remaining(1,60)!=60000000ULL) return false;
    return nextCleanInterval(0)==60&&nextCleanInterval(60)==120&&
        nextCleanInterval(120)==180&&nextCleanInterval(180)==0&&!validCleanInterval(30);
}
