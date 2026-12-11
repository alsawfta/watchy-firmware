#pragma once
#include <stdint.h>

inline bool validFlow(uint8_t seconds) {
    return seconds==0||seconds==1||seconds==2||seconds==5||seconds==10||seconds==15||seconds==30;
}

inline bool flowDue(uint32_t now,uint32_t previous,uint8_t seconds) {
    return seconds&&(!previous||now<previous||now-previous>=seconds);
}

inline unsigned facePeriod(uint8_t flow,bool clockSeconds,bool timePage) {
    return clockSeconds&&timePage?1:flow?flow:60;
}

inline uint8_t starLevel(unsigned index,uint32_t frame,bool twinkle) {
    if (!twinkle) return 1;
    // Stars stay in place, but each has its own dim / point / bright cycle.
    const unsigned phase=(frame+index*7+(index*index)%13)%16;
    return phase<3?0:phase<13?1:2;
}

inline uint32_t starFingerprint(uint32_t frame,bool twinkle) {
    uint32_t hash=2166136261u;
    for (unsigned i=0;i<46;++i) hash=(hash^starLevel(i,frame,twinkle))*16777619u;
    return hash;
}

inline bool animationSelfTest() {
    return validFlow(1)&&!validFlow(3)&&!flowDue(102,100,5)&&flowDue(105,100,5)&&
        !flowDue(105,100,0)&&facePeriod(5,true,true)==1&&facePeriod(5,true,false)==5&&
        facePeriod(0,false,true)==60&&starFingerprint(1,true)!=starFingerprint(2,true)&&
        starFingerprint(1,false)==starFingerprint(2,false);
}
