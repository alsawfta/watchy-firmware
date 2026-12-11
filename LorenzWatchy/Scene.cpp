#include "Scene.h"
#include "Calculations.h"
#include "DataService.h"
#include "Animation.h"
#include "FaceGallery.h"
#include <Fonts/FreeSerif18pt7b.h>
#include <Fonts/FreeSerif24pt7b.h>
#include <Fonts/FreeSans9pt7b.h>
#include <time.h>

namespace {
constexpr uint16_t BLACK=0,WHITE=0xffff;
String clockText(uint32_t at,bool seconds=false) {
    const time_t epoch=at; tm local{}; char text[12];
    localtime_r(&epoch,&local); strftime(text,sizeof(text),seconds?"%H:%M:%S":"%H:%M",&local);
    return text;
}
uint32_t dateKey(uint32_t at) {
    const time_t epoch=at; tm local{}; localtime_r(&epoch,&local);
    return (local.tm_year+1900)*10000+(local.tm_mon+1)*100+local.tm_mday;
}
String duration(uint32_t seconds) {
    const unsigned minutes=(seconds+59)/60;
    if (minutes<60) return String(minutes)+"m";
    return String(minutes/60)+"h "+String(minutes%60)+"m";
}
void smallText(Adafruit_GFX &g,const String &text,int x,int y) {
    g.setFont(nullptr); g.setTextSize(1); g.setCursor(x,y); g.print(text);
}
}

void Scene::center(Adafruit_GFX &g,const String &text,int baseline,const GFXfont *font,int middle) {
    g.setFont(font); g.setTextSize(1); g.setTextWrap(false);
    int16_t x,y; uint16_t w,h;
    g.getTextBounds(text,0,baseline,&x,&y,&w,&h);
    if (w>190&&font) { g.setFont(nullptr); g.getTextBounds(text,0,baseline,&x,&y,&w,&h); }
    String fitted=text;
    while (w>190&&fitted.length()>2) {
        fitted.remove(fitted.length()-2); fitted+="~";
        g.getTextBounds(fitted,0,baseline,&x,&y,&w,&h);
    }
    g.setCursor(middle-static_cast<int>(w)/2-x,baseline); g.print(fitted);
}

void Scene::pattern(Adafruit_GFX &g,const LorenzTrace &trace,int height,bool twinkle) {
    uint32_t star=0x5f37a812;
    for (int i=0;i<46;++i) {
        star=star*1664525+1013904223;
        const int x=5+star%190;
        star=star*1664525+1013904223;
        const int y=8+star%(height-8);
        const uint8_t level=starLevel(i,trace.frame,twinkle);
        if (level) g.drawPixel(x,y,WHITE);
        if (level==2) { g.drawFastHLine(x-1,y,3,WHITE); g.drawFastVLine(x,y-1,3,WHITE); }
    }
    for (size_t i=0;i<TRACE_POINTS;++i) {
        if (i<800&&i%2) continue;
        const size_t index=(trace.head+i)%TRACE_POINTS;
        const TracePoint p=trace.points[index];
        const int y=7+(int(p.y)*(height-8))/159;
        g.drawPixel(p.x,y,WHITE);
        if (i>=TRACE_POINTS-75&&i>0) {
            const TracePoint previous=trace.points[(index+TRACE_POINTS-1)%TRACE_POINTS];
            g.drawLine(previous.x,7+(int(previous.y)*(height-8))/159,p.x,y,WHITE);
        }
    }
}

const char *Scene::condition(int code,bool day) {
    if (code==0) return day?"Clear sky":"Clear night";
    if (code==1||code==2) return "Partly cloudy";
    if (code==3) return "Overcast";
    if (code==45||code==48) return "Fog";
    if (code>=51&&code<=57) return "Drizzle";
    if ((code>=61&&code<=67)||(code>=80&&code<=82)) return "Rain";
    if ((code>=71&&code<=77)||code==85||code==86) return "Snow";
    if (code>=95) return "Thunderstorm";
    return "Conditions unknown";
}

void Scene::weatherIcon(Adafruit_GFX &g,int x,int y,int code,bool day) {
    const bool sunny=code==0;
    if (sunny&&day) {
        g.drawCircle(x,y,10,WHITE); g.drawCircle(x,y,9,WHITE);
        for (int i=0;i<8;++i) {
            const double a=i*3.141592653589793/4;
            g.drawLine(x+round(14*cos(a)),y+round(14*sin(a)),x+round(20*cos(a)),y+round(20*sin(a)),WHITE);
        }
        return;
    }
    if (sunny) { g.fillCircle(x,y,15,WHITE); g.fillCircle(x+7,y-5,14,BLACK); return; }
    if (code==1||code==2) { g.drawCircle(x-9,y-11,9,WHITE); }
    g.fillCircle(x-11,y,10,WHITE); g.fillCircle(x+1,y-5,13,WHITE); g.fillCircle(x+14,y+1,9,WHITE);
    g.fillRect(x-17,y,35,11,WHITE);
    if (code==45||code==48) {
        for (int r=0;r<3;++r) g.drawFastHLine(x-18,y+16+r*4,36,WHITE);
    } else if (code>=95) {
        g.fillTriangle(x+1,y+13,x-6,y+26,x+1,y+26,WHITE);
        g.fillTriangle(x+1,y+22,x+7,y+22,x-1,y+35,WHITE);
    } else if ((code>=71&&code<=77)||code==85||code==86) {
        for (int r=-1;r<=1;++r) { g.drawLine(x+r*12-2,y+20,x+r*12+2,y+24,WHITE); g.drawLine(x+r*12+2,y+20,x+r*12-2,y+24,WHITE); }
    } else if (code>=51) {
        for (int r=-1;r<=1;++r) g.drawLine(x+r*12,y+16,x+r*12-3,y+24,WHITE);
    }
}

void Scene::moon(Adafruit_GFX &g,int cx,int cy,int radius,const MoonPhase &phase,double latitude) {
    const double z=2*phase.fraction-1;
    const double x=sqrt(bounded(1-z*z,0,1))*(phase.phase<0.5?1:-1)*(latitude<0?-1:1);
    for (int py=-radius;py<=radius;++py) {
        for (int px=-radius;px<=radius;++px) {
            const double nx=double(px)/radius,ny=double(py)/radius;
            const double square=nx*nx+ny*ny;
            if (square>1) continue;
            if (nx*x+sqrt(1-square)*z>0) g.drawPixel(cx+px,cy+py,WHITE);
        }
    }
    g.drawCircle(cx,cy,radius,WHITE);
}

void Scene::message(Adafruit_GFX &g,const char *heading,const char *detail) {
    g.fillScreen(BLACK); g.setTextColor(WHITE);
    center(g,heading,63,&FreeSans9pt7b);
    g.setFont(nullptr); g.setTextWrap(true); g.setCursor(12,92); g.print(detail); g.setTextWrap(false);
}

void Scene::face(Adafruit_GFX &g,const LorenzTrace &trace,const SavedData &data,FacePage page,uint32_t now,const BatteryReading &battery,bool usb,const ConnectivityStatus &connections) {
    if (page==TIME_PAGE&&DataService::displayOptions().face!=LORENZ_FACE) {
        FaceGallery::render(g,DataService::displayOptions().face,data,now,DataService::displayOptions()); return;
    }
    g.fillScreen(BLACK); g.setTextColor(WHITE); g.setTextWrap(false); g.setTextSize(1);
    pattern(g,trace,page==TIME_PAGE?143:page==PRAYER_PAGE?42:54,DataService::displayOptions().twinkle);
    for (int p=0;p<PAGE_COUNT;++p) {
        if (p==page) g.fillCircle(80+8*p,3,1,WHITE); else g.drawPixel(80+8*p,3,WHITE);
    }
    const NextSalah next=nextSalah(data,now);
    if (page==TIME_PAGE) {
        center(g,clockText(now,DataService::displayOptions().seconds),178,&FreeSerif18pt7b);
        const time_t epoch=now; tm local{}; char date[24]; localtime_r(&epoch,&local);
        strftime(date,sizeof(date),"%a %d %b",&local);
        for (char *p=date;*p;++p) if (*p>='a'&&*p<='z') *p-=32;
        center(g,data.location.configured()?date:"UTC  |  Menu > Choose city",190);
    } else if (!data.location.configured() && (page==WEATHER_PAGE || page==PRAYER_PAGE)) {
        center(g,page==WEATHER_PAGE?"WEATHER":"NEXT SALAH",77,&FreeSans9pt7b);
        center(g,"Choose your city",117);
        center(g,"Menu > Choose city (phone)",145);
    } else if (page==WEATHER_PAGE) {
        center(g,data.location.city,77,&FreeSans9pt7b);
        if (data.weatherValid) {
            center(g,String(static_cast<int>(round(data.temperatureF))),130,&FreeSerif24pt7b,72);
            g.drawCircle(112,100,2,WHITE); smallText(g,"F",119,101);
            weatherIcon(g,153,105,data.weatherCode,data.isDay);
            center(g,condition(data.weatherCode,data.isDay),158);
            const uint32_t age=now>=data.weatherAt?now-data.weatherAt:0;
            center(g,String(age>2700?"Cached ":"Updated ")+duration(age)+" ago",177);
        } else { center(g,"Weather not synced",121); center(g,"Connect saved Wi-Fi",151); }
        center(g,data.location.fromIp?"Wi-Fi location (approx)":"Manual city",190);
    } else if (page==BATTERY_PAGE) {
        center(g,"BATTERY",77,&FreeSans9pt7b);
        const bool estimated=battery.valid&&battery.estimateValid;
        const int percent=estimated?battery.estimatedPercent:0;
        center(g,estimated?String("~")+percent+"%":String("--%"),130,&FreeSerif24pt7b);
        g.drawRoundRect(43,149,110,24,3,WHITE); g.fillRect(153,156,5,10,WHITE);
        if (estimated) g.fillRect(47,153,102*percent/100,16,WHITE);
        center(g,battery.valid?String(battery.volts,2)+" V - estimate":"Battery reading unavailable",183);
        center(g,usb?"Charging (USB)":"Battery power",192);
    } else if (page==PRAYER_PAGE) {
        center(g,"NEXT SALAH",57);
        if (!next.valid) { center(g,"Sync prayer calendar",103); center(g,DataService::methodName(data.options.method),130); return; }
        center(g,String(SALAH_NAMES[next.index])+" "+clockText(next.at),95,&FreeSerif18pt7b);
        center(g,String(dateKey(next.at)!=dateKey(now)?"Tomorrow: ":"In ")+duration(next.at-now),106);
        g.drawRect(29,119,125,5,WHITE); g.fillRect(30,120,static_cast<int>(123*next.elapsed),3,WHITE);
        smallText(g,String(static_cast<int>(round(next.elapsed*100)))+"%",163,117);
        const PrayerDay *today=nullptr;
        for (size_t i=0;i<data.dayCount;++i) if (data.days[i].date==dateKey(now)) today=&data.days[i];
        if (!today) { center(g,"Today's cache unavailable",151); return; }
        for (int p=0;p<5;++p) {
            const int y=134+p*12;
            const bool selected=today->salah[p]==next.at;
            if (selected) { g.fillRect(14,y-1,172,10,WHITE); g.setTextColor(BLACK); }
            smallText(g,SALAH_NAMES[p],20,y); smallText(g,clockText(today->salah[p]),147,y);
            g.setTextColor(WHITE);
        }
        center(g,String(DataService::methodName(data.options.method))+" / "+(data.options.school?"Hanafi":"standard"),192);
    } else if (page==MOON_PAGE) {
        const MoonPhase phase=moonPhase(now);
        moon(g,100,99,34,phase,data.location.latitude);
        center(g,String(static_cast<int>(round(100*phase.fraction)))+"% illuminated",157,&FreeSans9pt7b);
        center(g,moonDescription(phase.phase),174);
        center(g,next.valid?String("Next ")+SALAH_NAMES[next.index]+" "+clockText(next.at):"Prayer calendar needs sync",191);
    } else {
        center(g,"CONNECTIVITY",76,&FreeSans9pt7b);
        center(g,String("Wi-Fi: ")+(connections.wifiConnected?"Connected":connections.wifiEnabled?"Not connected":"Off"),95);
        center(g,String("Bluetooth: ")+(connections.bluetoothConnected?"Connected":connections.bluetoothEnabled?"Not connected":"Off"),112);
        const SyncStatus &last=connections.lastSync;
        if (last.attempted) {
            center(g,String("Last Wi-Fi link: ")+(last.wifiConnected?"OK":"Failed"),134);
            const uint32_t age=now>=last.checkedAt?now-last.checkedAt:0;
            center(g,String("Data sync: ")+(last.succeeded?"OK":"Failed")+" "+duration(age)+" ago",149);
            g.setFont(nullptr); g.setTextWrap(true); g.setCursor(10,165); g.print(last.detail); g.setTextWrap(false);
        } else {
            center(g,"No data sync this session",143);
            center(g,"Settings > Sync saved city",163);
        }
        center(g,"Radios sleep between updates",190);
    }
}
