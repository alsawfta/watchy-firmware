#pragma once
#include "Model.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

inline double bounded(double value, double low, double high) {
    return value < low ? low : value > high ? high : value;
}

inline int64_t civilDays(int y, unsigned m, unsigned d) {
    y -= m <= 2;
    const int era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned doy = (153 * (m > 2 ? m - 3 : m + 9) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097LL + doe - 719468;
}

inline bool parsePrayerIso(const char *value, uint32_t &epoch) {
    if (!value || strlen(value) != 25) return false;
    int y, mo, d, h, mi, s, oh, om;
    char sign;
    if (sscanf(value, "%d-%d-%dT%d:%d:%d%c%d:%d", &y, &mo, &d, &h, &mi, &s, &sign, &oh, &om) != 9) return false;
    if (y < 2020 || y > 2099 || mo < 1 || mo > 12 || d < 1 || d > 31 || h < 0 || h > 23 || mi < 0 || mi > 59 || s < 0 || s > 59 || oh < 0 || oh > 14 || om < 0 || om > 59 || (sign != '+' && sign != '-')) return false;
    static const uint8_t lengths[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    const bool leap = y % 4 == 0 && (y % 100 != 0 || y % 400 == 0);
    if (d > lengths[mo - 1] + (mo == 2 && leap)) return false;
    const int offset = (oh * 3600 + om * 60) * (sign == '+' ? 1 : -1);
    const int64_t utc = civilDays(y, mo, d) * 86400 + h * 3600 + mi * 60 + s - offset;
    if (utc <= 0 || utc > UINT32_MAX) return false;
    epoch = static_cast<uint32_t>(utc);
    return true;
}

inline NextSalah nextSalah(const SavedData &data, uint32_t now) {
    NextSalah answer{};
    if (data.prayerMethod != data.options.method || data.prayerSchool != data.options.school) return answer;
    uint32_t previous = 0;
    uint32_t next = UINT32_MAX;
    for (size_t d = 0; d < data.dayCount; ++d) {
        for (uint8_t p = 0; p < 5; ++p) {
            const uint32_t at = data.days[d].salah[p];
            if (at <= now && at > previous) previous = at;
            if (at > now && at < next) { next = at; answer.index = p; }
        }
    }
    // Do not present a distant cached date as tomorrow's prayer if days are missing.
    if (next == UINT32_MAX || next - now > 86400) return answer;
    answer.valid = true;
    answer.at = next;
    answer.previous = previous;
    answer.elapsed = previous && next > previous ? bounded(double(now - previous) / (next - previous), 0, 1) : 0;
    return answer;
}

inline void lorenzStep(LorenzTrace &t) {
    constexpr float dt = 0.0065f;
    const auto velocity = [](float x, float y, float z, float &a, float &b, float &c) {
        a = 10 * (y - x); b = x * (28 - z) - y; c = x * y - (8.0f / 3.0f) * z;
    };
    float ax,ay,az,bx,by,bz,cx,cy,cz,dx,dy,dz;
    velocity(t.x,t.y,t.z,ax,ay,az);
    velocity(t.x+ax*dt/2,t.y+ay*dt/2,t.z+az*dt/2,bx,by,bz);
    velocity(t.x+bx*dt/2,t.y+by*dt/2,t.z+bz*dt/2,cx,cy,cz);
    velocity(t.x+cx*dt,t.y+cy*dt,t.z+cz*dt,dx,dy,dz);
    t.x += dt*(ax+2*bx+2*cx+dx)/6;
    t.y += dt*(ay+2*by+2*cy+dy)/6;
    t.z += dt*(az+2*bz+2*cz+dz)/6;
}

inline void appendTrace(LorenzTrace &t) {
    for (int j = 0; j < 3; ++j) lorenzStep(t);
    const double x = 100 + 3.9 * (t.x + 0.12 * t.y);
    const double y = 3.8 * (48 - t.z - 0.10 * t.y);
    t.points[t.head] = {static_cast<uint8_t>(bounded(round(x), 4, 195)), static_cast<uint8_t>(bounded(round(y), 0, 159))};
    t.head = (t.head + 1) % TRACE_POINTS;
}

inline void initializeTrace(LorenzTrace &t) {
    memset(&t, 0, sizeof(t));
    t.x = 0.1f;
    t.z = 20;
    for (int j = 0; j < 1500; ++j) lorenzStep(t);
    for (size_t j = 0; j < TRACE_POINTS; ++j) appendTrace(t);
    t.magic = 0x4c4f5245;
}

// Moon illumination adapted from SunCalc 1.9.0 (BSD-2-Clause).
// Its astronomy is approximate; SunCalc-LICENSE.txt accompanies this source.
inline MoonPhase moonPhase(int64_t epoch) {
    constexpr double pi = 3.14159265358979323846;
    constexpr double rad = pi / 180;
    constexpr double obliquity = 23.4397 * rad;
    const double days = epoch / 86400.0 + 2440587.5 - 2451545;
    const auto ra = [](double l, double b) { return atan2(sin(l)*cos(obliquity)-tan(b)*sin(obliquity),cos(l)); };
    const auto dec = [](double l, double b) { return asin(sin(b)*cos(obliquity)+cos(b)*sin(obliquity)*sin(l)); };
    const double sm = rad * (357.5291 + 0.98560028 * days);
    const double sl = sm + rad*(1.9148*sin(sm)+0.02*sin(2*sm)+0.0003*sin(3*sm)) + rad*102.9372 + pi;
    const double sr = ra(sl,0), sd = dec(sl,0);
    const double ml = rad*(218.316+13.176396*days);
    const double mm = rad*(134.963+13.064993*days);
    const double mf = rad*(93.272+13.229350*days);
    const double l = ml+rad*6.289*sin(mm), b = rad*5.128*sin(mf);
    const double mr = ra(l,b), md = dec(l,b), distance = 385001-20905*cos(mm);
    const double phi = acos(bounded(sin(sd)*sin(md)+cos(sd)*cos(md)*cos(sr-mr),-1,1));
    const double inc = atan2(149598000*sin(phi),distance-149598000*cos(phi));
    const double angle = atan2(cos(sd)*sin(sr-mr),sin(sd)*cos(md)-cos(sd)*sin(md)*cos(sr-mr));
    return {(1+cos(inc))/2,0.5+0.5*inc*(angle<0?-1:1)/pi,angle};
}

inline const char *moonDescription(double phase) {
    static const char *names[] = {"New moon","Waxing crescent","First quarter","Waxing gibbous","Full moon","Waning gibbous","Last quarter","Waning crescent"};
    return names[static_cast<unsigned>(floor(phase*8+0.5)) % 8];
}

inline int batteryPercent(float volts) {
    static const float voltage[] = {3.20f,3.50f,3.69f,3.75f,3.79f,3.83f,3.87f,3.92f,3.98f,4.04f,4.12f,4.20f};
    static const int percentage[] = {0,5,10,20,30,40,50,60,70,80,90,100};
    if (volts <= voltage[0]) return 0;
    for (size_t i=1;i<sizeof(voltage)/sizeof(voltage[0]);++i) {
        if (volts <= voltage[i]) return round(percentage[i-1]+(percentage[i]-percentage[i-1])*(volts-voltage[i-1])/(voltage[i]-voltage[i-1]));
    }
    return 100;
}
