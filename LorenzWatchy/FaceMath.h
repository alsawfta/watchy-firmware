#pragma once
#include "Calculations.h"
#include <time.h>

namespace FaceMath {
constexpr double kPi=3.14159265358979323846;
constexpr double kRad=kPi/180.0;
inline uint32_t hash(uint32_t value) {
    value^=value>>16; value*=0x7feb352d; value^=value>>15; value*=0x846ca68b; return value^(value>>16);
}
inline uint32_t random(uint32_t &state) {
    if (!state) state=0x9e3779b9;
    state^=state<<13; state^=state>>17; state^=state<<5; return state;
}
inline float uniform(uint32_t &state) { return (random(state)>>8)*(1.0f/16777216.0f); }
inline uint32_t dateKey(const tm &local) { return (local.tm_year+1900)*10000+(local.tm_mon+1)*100+local.tm_mday; }
inline tm localTime(uint32_t epoch) { const time_t at=epoch; tm local{}; localtime_r(&at,&local); return local; }
inline time_t civilTime(tm local,int hour,int minute=0,int second=0) {
    local.tm_hour=hour; local.tm_min=minute; local.tm_sec=second; local.tm_isdst=-1;
    return mktime(&local);
}
struct DayWindow {
    time_t begin,end;
    double elapsed,remaining;
    uint32_t secondsLeft;
    bool active,before;
};
inline DayWindow dayWindow(uint32_t now,uint8_t wake=7,uint8_t sleep=23) {
    tm local=localTime(now),startDay=local,endDay=local;
    if (wake>23||sleep>23||wake==sleep) { wake=7; sleep=23; }
    if (sleep<wake) {
        if (local.tm_hour<sleep) --startDay.tm_mday;
        else ++endDay.tm_mday;
    }
    const time_t begin=civilTime(startDay,wake),end=civilTime(endDay,sleep);
    const double elapsed=bounded((double(now)-begin)/double(end-begin),0,1);
    const time_t remaining=end-(now<begin?begin:static_cast<time_t>(now));
    return {begin,end,elapsed,1-elapsed,static_cast<uint32_t>(remaining>0?remaining:0),now>=begin&&now<end,now<begin};
}
struct Horizons { double day,hour,week; uint32_t dayLeft,hourLeft,weekLeft; };
inline Horizons horizons(uint32_t now,uint8_t wake,uint8_t sleep) {
    const tm local=localTime(now);
    tm monday=local; monday.tm_mday-=(local.tm_wday+6)%7;
    const time_t start=civilTime(monday,0); monday.tm_mday+=7;
    const time_t end=civilTime(monday,0);
    const uint32_t hourLeft=3600-local.tm_min*60-local.tm_sec;
    const DayWindow day=dayWindow(now,wake,sleep);
    return {day.remaining,hourLeft/3600.0,bounded(double(end-now)/(end-start),0,1),day.secondsLeft,hourLeft,static_cast<uint32_t>(end-now)};
}

// Solar geometry and rise/set adapted from SunCalc 1.9.0 (BSD-2-Clause).
// Coordinates use sea-level horizon altitude -0.833 degrees. Existing license applies.
inline double solarLongitude(double days) {
    const double mean=kRad*(357.5291+0.98560028*days);
    return mean+kRad*(1.9148*sin(mean)+0.02*sin(2*mean)+0.0003*sin(3*mean))+kRad*102.9372+kPi;
}
inline double solarTransit(double ds,double mean,double longitude) {
    return 2451545+ds+0.0053*sin(mean)-0.0069*sin(2*longitude);
}
struct SunTimes { bool valid,alwaysUp; uint32_t rise,set; double longitude,altitude; };
inline SunTimes sunTimes(uint32_t now,double latitude,double longitude) {
    const tm local=localTime(now);
    const time_t noon=civilTime(local,12);
    const double d=noon/86400.0+2440587.5-2451545;
    const double lw=-longitude*kRad,phi=latitude*kRad;
    const double cycle=round(d-0.0009-lw/(2*kPi));
    const double ds=0.0009+lw/(2*kPi)+cycle;
    const double mean=kRad*(357.5291+0.98560028*ds),lon=solarLongitude(ds);
    const double dec=asin(sin(lon)*sin(23.4397*kRad));
    const double cosine=(sin(-0.833*kRad)-sin(phi)*sin(dec))/(cos(phi)*cos(dec));
    SunTimes result{}; result.alwaysUp=cosine<-1;
    if (cosine>=-1&&cosine<=1) {
        const double center=solarTransit(ds,mean,lon);
        const double sunset=solarTransit(0.0009+(acos(cosine)+lw)/(2*kPi)+cycle,mean,lon);
        result.valid=true;
        result.rise=static_cast<uint32_t>(llround((2*center-sunset-2440587.5)*86400));
        result.set=static_cast<uint32_t>(llround((sunset-2440587.5)*86400));
    }
    const double current=now/86400.0+2440587.5-2451545;
    result.longitude=solarLongitude(current);
    const double currentDec=asin(sin(result.longitude)*sin(23.4397*kRad));
    const double ra=atan2(sin(result.longitude)*cos(23.4397*kRad),cos(result.longitude));
    const double h=kRad*(280.16+360.9856235*current)-lw-ra;
    result.altitude=asin(sin(phi)*sin(currentDec)+cos(phi)*cos(currentDec)*cos(h));
    return result;
}
inline double moonLongitude(uint32_t now) {
    const double days=now/86400.0+2440587.5-2451545;
    return kRad*(218.316+13.176396*days+6.289*sin(kRad*(134.963+13.064993*days)));
}
struct Hijri { int year,month,day; };
inline int64_t hijriYearStart(int year) { return 1948440LL+354LL*(year-1)+(3+11LL*year)/30; }
inline Hijri civilHijri(const tm &local) {
    const int64_t day=civilDays(local.tm_year+1900,local.tm_mon+1,local.tm_mday)+2440588;
    int year=static_cast<int>((30*(day-1948440)+10646)/10631);
    while (day<hijriYearStart(year)) --year;
    while (day>=hijriYearStart(year+1)) ++year;
    int remaining=static_cast<int>(day-hijriYearStart(year)),month=1;
    for (;month<12;++month) { const int length=month%2?30:29; if (remaining<length) break; remaining-=length; }
    return {year,month,remaining+1};
}

constexpr unsigned WALK_POINTS=640;
struct WalkState {
    uint32_t date=0,rng=0,step=0; uint16_t head=0,count=0; int16_t x=96,y=58;
    TracePoint points[WALK_POINTS]{};
};
inline void walkStep(WalkState &walk) {
    static const int8_t dx[]={1,1,0,-1,-1,-1,0,1},dy[]={0,1,1,1,0,-1,-1,-1};
    const unsigned direction=random(walk.rng)&7;
    walk.x+=dx[direction]*2; walk.y+=dy[direction]*2;
    if (walk.x<4) walk.x=8-walk.x; if (walk.x>187) walk.x=374-walk.x;
    if (walk.y<3) walk.y=6-walk.y; if (walk.y>106) walk.y=212-walk.y;
    walk.points[walk.head]={static_cast<uint8_t>(walk.x),static_cast<uint8_t>(walk.y)};
    walk.head=(walk.head+1)%WALK_POINTS; if (walk.count<WALK_POINTS) ++walk.count;
    ++walk.step;
}
inline void advanceWalk(WalkState &walk,uint32_t now) {
    const tm local=localTime(now); const uint32_t date=dateKey(local);
    const uint32_t target=640+static_cast<uint32_t>(now-civilTime(local,0))*3;
    if (walk.date!=date||walk.step>target) { walk={}; walk.date=date; walk.rng=hash(date^0x798ec15d); }
    while (walk.step<target) walkStep(walk);
}
constexpr unsigned AGENTS=32;
struct Agent { float x,y,vx,vy; };
struct FlockState { uint32_t date=0,rng=0,at=0; Agent agents[AGENTS]{}; };
inline void flockStep(FlockState &flock) {
    Agent next[AGENTS];
    for (unsigned i=0;i<AGENTS;++i) {
        const Agent &a=flock.agents[i]; float cx=0,cy=0,ax=0,ay=0,sx=0,sy=0; unsigned neighbors=0;
        for (unsigned j=0;j<AGENTS;++j) if (i!=j) {
            float dx=flock.agents[j].x-a.x,dy=flock.agents[j].y-a.y;
            if (dx>92) dx-=184; if (dx<-92) dx+=184; if (dy>55) dy-=110; if (dy<-55) dy+=110;
            const float d2=dx*dx+dy*dy;
            if (d2<30*30) { cx+=dx; cy+=dy; ax+=flock.agents[j].vx; ay+=flock.agents[j].vy; ++neighbors; }
            if (d2>0.01f&&d2<11*11) { sx-=dx/d2; sy-=dy/d2; }
        }
        float vx=a.vx+sx*0.9f,vy=a.vy+sy*0.9f;
        if (neighbors) { vx+=0.006f*cx/neighbors+0.065f*(ax/neighbors-a.vx); vy+=0.006f*cy/neighbors+0.065f*(ay/neighbors-a.vy); }
        vx+=(uniform(flock.rng)-0.5f)*0.12f; vy+=(uniform(flock.rng)-0.5f)*0.12f;
        float speed=sqrtf(vx*vx+vy*vy); if (speed<0.001f) { vx=1; speed=1; }
        const float target=speed<0.8f?0.8f:speed>1.8f?1.8f:speed;
        vx*=target/speed; vy*=target/speed;
        float x=a.x+vx,y=a.y+vy;
        if (x<0) x+=184; if (x>=184) x-=184; if (y<0) y+=110; if (y>=110) y-=110;
        next[i]={x,y,vx,vy};
    }
    memcpy(flock.agents,next,sizeof(next));
}
inline void advanceFlock(FlockState &flock,uint32_t now) {
    const uint32_t date=dateKey(localTime(now));
    if (flock.date!=date||now<flock.at) {
        flock={}; flock.date=date; flock.rng=hash(date^0x8ac094f1);
        for (Agent &a:flock.agents) { const float angle=uniform(flock.rng)*2*kPi; a={uniform(flock.rng)*184,uniform(flock.rng)*110,cosf(angle),sinf(angle)}; }
        for (unsigned step=0;step<40;++step) flockStep(flock);
        flock.at=now;
    }
    const unsigned seconds=now-flock.at>8?8:now-flock.at;
    for (unsigned i=0;i<seconds*3;++i) flockStep(flock);
    flock.at=now;
}

inline bool selfTest() {
    tm fixture{}; fixture.tm_year=130; fixture.tm_mon=0; fixture.tm_mday=15;
    const uint32_t start=civilTime(fixture,7);
    const DayWindow morning=dayWindow(start,7,23);
    if (morning.secondsLeft!=57600||morning.elapsed!=0) return false;
    const DayWindow evening=dayWindow(civilTime(fixture,23),7,23);
    if (evening.secondsLeft!=0||evening.elapsed!=1) return false;
    const tm date=localTime(start); const Hijri hijri=civilHijri(date);
    if (hijri.month<1||hijri.month>12||hijri.day<1||hijri.day>30) return false;
    // Equatorial daylight, including refraction, is a little over twelve hours.
    const SunTimes sun=sunTimes(start,0.0,0.0);
    if (!sun.valid||sun.set<=sun.rise||sun.set-sun.rise<43200||sun.set-sun.rise>43800) return false;
    WalkState walk{}; walk.date=1; walk.rng=1;
    for (unsigned i=0;i<4000;++i) { walkStep(walk); if (walk.x<4||walk.x>187||walk.y<3||walk.y>106) return false; }
    return walk.count==WALK_POINTS&&walk.head==4000%WALK_POINTS;
}
}
