#pragma once
#include <math.h>
#include <stddef.h>
#include <initializer_list>

struct BatteryCurvePoint { float milliseconds, volts; };
struct BatteryCurveResult {
    bool valid;
    float steadyVolts, timeConstantMs, errorVolts;
};

// C11 on Watchy v3's battery divider forms a first-order RC circuit. After
// releasing a weak pull-down, fit V(t)=A+B*exp(-t/tau) using only readings
// within the ADC's calibrated range. A is the divider's settled voltage.
inline BatteryCurveResult fitBatteryCurve(const BatteryCurvePoint *points, size_t count) {
    BatteryCurveResult result{};
    if (count<8 || points[count-1].milliseconds-points[0].milliseconds<10) return result;
    if (points[count-1].volts-points[0].volts<0.35f) return result;
    for (size_t i=0;i<count;++i) {
        if (!isfinite(points[i].volts)||!isfinite(points[i].milliseconds)||points[i].volts<0.1f||points[i].volts>3.05f||
            (i&&points[i].milliseconds<=points[i-1].milliseconds)) return result;
    }
    float bestError=1e9f, bestA=0, bestB=0, bestTau=0;
    const auto evaluate=[&](float tau) {
        float sx=0,sxx=0,sy=0,sxy=0;
        for (size_t i=0;i<count;++i) {
            const float x=expf(-points[i].milliseconds/tau);
            sx+=x; sxx+=x*x; sy+=points[i].volts; sxy+=x*points[i].volts;
        }
        const float denominator=count*sxx-sx*sx;
        if (denominator<0.0001f) return;
        const float b=(count*sxy-sx*sy)/denominator;
        const float a=(sy-b*sx)/count;
        if (b>=-0.35f||a<2.25f||a>3.45f) return;
        float error=0;
        for (size_t i=0;i<count;++i) {
            const float delta=points[i].volts-a-b*expf(-points[i].milliseconds/tau);
            error+=delta*delta;
        }
        if (error<bestError) { bestError=error; bestA=a; bestB=b; bestTau=tau; }
    };
    for (int i=0;i<=100;++i) evaluate(4.0f+i*0.1f);
    const float coarseTau=bestTau;
    if (!coarseTau) return result;
    for (int i=-20;i<=20;++i) evaluate(coarseTau+i*0.005f);
    result.errorVolts=sqrtf(bestError/count);
    result.timeConstantMs=bestTau;
    result.steadyVolts=bestA;
    // Reject flat/bad/timing-distorted curves rather than fabricate a percent.
    result.valid=bestTau>4.05f&&bestTau<13.95f&&result.errorVolts<0.015f&&
                 points[count-1].milliseconds>=bestTau*1.2f&&bestA+bestB>=0;
    return result;
}

inline bool batteryCurveSelfTest() {
    const float times[]={0.5f,1,2,3,4,5,6,8,10,12,14,16,18,20};
    BatteryCurvePoint points[14];
    for (float tau:{6.3f,7.826f,9.4f}) {
        size_t count=0;
        const float target=4.20f*360.0f/460.0f;
        for (float t:times) {
            const float v=target+(1.15f-target)*expf(-t/tau);
            if (v<=3.05f) { points[count]={t,v+((count%2)?0.001f:-0.001f)}; ++count; }
        }
        const auto result=fitBatteryCurve(points,count);
        if (!result.valid||fabsf(result.steadyVolts*460.0f/360.0f-4.20f)>0.025f) return false;
    }
    for (size_t i=0;i<14;++i) points[i]={times[i],3.0f};
    return !fitBatteryCurve(points,14).valid&&!fitBatteryCurve(points,2).valid;
}
