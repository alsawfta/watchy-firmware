#include "FaceGallery.h"
#include "FaceMath.h"
#include "Scene.h"
#include <Fonts/FreeSerif9pt7b.h>
#include <Fonts/FreeSerif18pt7b.h>
#include <Fonts/FreeSans9pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>
#include <Fonts/FreeSansBold24pt7b.h>

using namespace FaceMath;
namespace {
constexpr uint16_t K=0,W=0xffff;
WalkState walk;
FlockState flock;

String timeText(uint32_t now,const char *format="%H:%M:%S") {
    const tm local=localTime(now); char value[40]; strftime(value,sizeof(value),format,&local); return value;
}
String upper(String value) { value.toUpperCase(); return value; }
void text(Adafruit_GFX &g,const String &value,int x,int y,uint16_t color=K) {
    g.setFont(nullptr); g.setTextSize(1); g.setTextColor(color); g.setCursor(x,y); g.print(value);
}
void centered(Adafruit_GFX &g,const String &value,int y,const GFXfont *font=nullptr,int x=100,uint16_t color=K) {
    g.setTextColor(color); Scene::center(g,value,y,font,x);
}
String countdown(uint32_t seconds) {
    char value[18]; snprintf(value,sizeof(value),"%02lu:%02lu:%02lu",static_cast<unsigned long>(seconds/3600),
        static_cast<unsigned long>(seconds/60%60),static_cast<unsigned long>(seconds%60)); return value;
}
String hoursMinutes(uint32_t seconds) {
    return String(seconds/3600)+"h "+String(seconds/60%60)+"m";
}
void footClock(Adafruit_GFX &g,uint32_t now,uint16_t color=K) {
    centered(g,timeText(now),179,&FreeSerif18pt7b,100,color);
    centered(g,upper(timeText(now,"%a %d %b")),190,nullptr,100,color);
}
void dottedCircle(Adafruit_GFX &g,int cx,int cy,int radius,int dots,uint16_t color) {
    for (int i=0;i<dots;++i) { const double a=i*2*kPi/dots; g.drawPixel(cx+lround(radius*cos(a)),cy+lround(radius*sin(a)),color); }
}
void moonReference(Adafruit_GFX &g,int cx,int cy,int r,const MoonPhase &phase,double latitude,uint16_t color,bool texture=true) {
    const double z=2*phase.fraction-1;
    const double lx=sqrt(bounded(1-z*z,0,1))*(phase.phase<0.5?1:-1)*(latitude<0?-1:1);
    // Keep illuminated terrain white on both light and dark watch faces.
    // The dark limb needs its own fill when the surrounding canvas is white.
    if (color==K) g.fillCircle(cx,cy,r,K);
    for (int y=-r;y<=r;++y) for (int x=-r;x<=r;++x) {
        const double nx=double(x)/r,ny=double(y)/r,sq=nx*nx+ny*ny;
        if (sq<=1&&nx*lx+sqrt(1-sq)*z>0) {
            const bool crater=texture&&r>15&&hash((x+71)*811+(y+71)*313)%11<2;
            if (!crater) g.drawPixel(cx+x,cy+y,W);
        }
    }
    g.drawCircle(cx,cy,r,color);
}
template<int Radius> const double *moonSurface() {
    // Sphere geometry never changes with time or illumination. Keep its exact
    // double values, avoiding thousands of repeated square roots per frame.
    static double normal[(2*Radius+1)*(2*Radius+1)];
    static bool ready=false;
    if (!ready) {
        for (int y=-Radius;y<=Radius;++y) for (int x=-Radius;x<=Radius;++x) {
            const double nx=double(x)/Radius,ny=double(y)/Radius,sq=nx*nx+ny*ny;
            normal[(y+Radius)*(2*Radius+1)+x+Radius]=sq<=1?sqrt(1-sq):-1;
        }
        ready=true;
    }
    return normal;
}
void moon(Adafruit_GFX &g,int cx,int cy,int r,const MoonPhase &phase,double latitude,uint16_t color,bool texture=true) {
    const double *normal=r==31?moonSurface<31>():r==10?moonSurface<10>():r==4?moonSurface<4>():nullptr;
    if (!normal) { moonReference(g,cx,cy,r,phase,latitude,color,texture); return; }
    const double z=2*phase.fraction-1;
    const double lx=sqrt(bounded(1-z*z,0,1))*(phase.phase<0.5?1:-1)*(latitude<0?-1:1);
    if (color==K) g.fillCircle(cx,cy,r,K);
    for (int y=-r;y<=r;++y) for (int x=-r;x<=r;++x) {
        const double nz=normal[(y+r)*(2*r+1)+x+r];
        if (nz>=0&&double(x)/r*lx+nz*z>0) {
            const bool crater=texture&&r>15&&hash((x+71)*811+(y+71)*313)%11<2;
            if (!crater) g.drawPixel(cx+x,cy+y,W);
        }
    }
    g.drawCircle(cx,cy,r,color);
}
SunTimes sunFor(const SavedData &data,uint32_t now) {
    if (!data.location.configured()) return {};
    static uint32_t cachedDate=0; static double lat=1000,lon=1000; static SunTimes cached{};
    const uint32_t date=dateKey(localTime(now));
    if (cachedDate!=date||lat!=data.location.latitude||lon!=data.location.longitude) {
        cachedDate=date; lat=data.location.latitude; lon=data.location.longitude; cached=sunTimes(now,lat,lon);
    }
    return cached;
}
void sunIcon(Adafruit_GFX &g,int x,int y,int r,uint16_t color) {
    g.drawCircle(x,y,r,color);
    for (int i=0;i<12;++i) { const double a=i*kPi/6; g.drawLine(x+lround((r+3)*cos(a)),y+lround((r+3)*sin(a)),x+lround((r+6)*cos(a)),y+lround((r+6)*sin(a)),color); }
}
void stars(Adafruit_GFX &g,uint32_t now,int y0,int height,uint16_t color) {
    for (unsigned i=0;i<23;++i) {
        const uint32_t seed=hash(i+7654); const int x=5+seed%190,y=y0+(seed>>9)%height;
        if ((now+i*3)%9==0) continue;
        g.drawPixel(x,y,color);
        if ((now+i)%13==0) { g.drawFastHLine(x-1,y,3,color); g.drawFastVLine(x,y-1,3,color); }
    }
}

// Spur wheels share one module (1.9 pixels per tooth). Each child is placed
// one sum of pitch radii from its parent; mesh angles enforce tooth/gap phase.
struct Gear { float x,y; uint8_t teeth; int8_t parent; };
constexpr float MODULE=1.9f;
const Gear GEARS[]={
    {75,86,24,-1}, {118.53371f,82.19129f,22,0}, {121.84563f,120.04669f,18,1},
    {94.19142f,143.25132f,20,2}, {81.59863f,48.57731f,16,0}
};
double gearAngle(unsigned i,double driver) {
    if (!i) return driver;
    const Gear &gear=GEARS[i],&parent=GEARS[gear.parent];
    const double line=atan2(gear.y-parent.y,gear.x-parent.x);
    const double angle=gearAngle(gear.parent,driver);
    return line+kPi-(kPi-parent.teeth*(line-angle))/gear.teeth;
}
void gearReference(Adafruit_GFX &g,const Gear &wheel,double angle) {
    const double pitch=wheel.teeth*MODULE/2,root=pitch-MODULE*0.9,tip=pitch+MODULE*0.7;
    // Four alternating flanks per tooth make a readable cut-metal silhouette.
    for (unsigned i=0;i<wheel.teeth*4;++i) {
        const double a=angle+(i-1.5)*2*kPi/(wheel.teeth*4),b=angle+(i-0.5)*2*kPi/(wheel.teeth*4);
        const double r=(i%4==1||i%4==2)?tip:root,r2=((i+1)%4==1||(i+1)%4==2)?tip:root;
        g.drawLine(lround(wheel.x+r*cos(a)),lround(wheel.y+r*sin(a)),lround(wheel.x+r2*cos(b)),lround(wheel.y+r2*sin(b)),W);
    }
    g.drawCircle(lround(wheel.x),lround(wheel.y),lround(root-2),W);
    for (unsigned s=0;s<5;++s) {
        const double a=angle+s*2*kPi/5;
        const int x=wheel.x+(root-4)*cos(a),y=wheel.y+(root-4)*sin(a);
        g.drawLine(wheel.x,wheel.y,x,y,W); g.drawLine(wheel.x+1,wheel.y,x+1,y,W);
    }
    g.fillCircle(wheel.x,wheel.y,5,W); g.fillCircle(wheel.x,wheel.y,3,K);
    g.drawLine(wheel.x-1,wheel.y-1,wheel.x+1,wheel.y+1,W);
}
void gear(Adafruit_GFX &g,const Gear &wheel,double angle) {
    const double pitch=wheel.teeth*MODULE/2,root=pitch-MODULE*0.9,tip=pitch+MODULE*0.7;
    const double step=2*kPi/(wheel.teeth*4),cs=cos(step),sn=sin(step);
    double c=cos(angle-1.5*step),s=sin(angle-1.5*step);
    int x=lround(wheel.x+root*c),y=lround(wheel.y+root*s);
    for (unsigned i=0;i<wheel.teeth*4;++i) {
        const double nextC=c*cs-s*sn,nextS=s*cs+c*sn;
        const double radius=((i+1)%4==1||(i+1)%4==2)?tip:root;
        const int nx=lround(wheel.x+radius*nextC),ny=lround(wheel.y+radius*nextS);
        g.drawLine(x,y,nx,ny,W); x=nx; y=ny; c=nextC; s=nextS;
    }
    g.drawCircle(lround(wheel.x),lround(wheel.y),lround(root-2),W);
    for (unsigned spoke=0;spoke<5;++spoke) {
        const double a=angle+spoke*2*kPi/5;
        const int x=wheel.x+(root-4)*cos(a),y=wheel.y+(root-4)*sin(a);
        g.drawLine(wheel.x,wheel.y,x,y,W); g.drawLine(wheel.x+1,wheel.y,x+1,y,W);
    }
    g.fillCircle(wheel.x,wheel.y,5,W); g.fillCircle(wheel.x,wheel.y,3,K);
    g.drawLine(wheel.x-1,wheel.y-1,wheel.x+1,wheel.y+1,W);
}
void hand(Adafruit_GFX &g,double angle,int length,int width) {
    const double dx=sin(angle),dy=-cos(angle),px=cos(angle),py=sin(angle);
    const int tx=100+lround(length*dx),ty=100+lround(length*dy);
    const int bx=100-lround(9*dx),by=100-lround(9*dy);
    g.fillTriangle(bx+lround(width*px),by+lround(width*py),bx-lround(width*px),by-lround(width*py),tx,ty,W);
    g.fillTriangle(bx+lround((width-1)*px),by+lround((width-1)*py),bx-lround((width-1)*px),by-lround((width-1)*py),tx-lround(3*dx),ty-lround(3*dy),K);
}
void skeleton(Adafruit_GFX &g,uint32_t now) {
    const tm local=localTime(now); const double seconds=local.tm_hour*3600+local.tm_min*60+local.tm_sec;
    g.fillScreen(W); g.fillCircle(100,100,72,K); g.drawCircle(100,100,96,K); g.drawCircle(100,100,73,K);
    for (unsigned i=0;i<60;++i) {
        const double a=i*kPi/30; const int inner=i%5?92:89;
        g.drawLine(100+lround(inner*sin(a)),100-lround(inner*cos(a)),100+lround(95*sin(a)),100-lround(95*cos(a)),K);
    }
    for (int i=1;i<=12;++i) {
        const double a=i*kPi/6; const int cx=100+lround(82*sin(a)),cy=100-lround(82*cos(a));
        centered(g,String(i),cy+6,&FreeSerif9pt7b,cx);
    }
    // Bridges sit behind the wheels; moving spokes are visible through them.
    g.fillTriangle(52,64,61,58,136,128,W); g.fillTriangle(61,58,143,120,136,128,W);
    g.fillTriangle(77,149,70,146,112,44,W); g.fillTriangle(77,149,112,44,120,46,W);
    for (unsigned i=0;i<5;++i) gear(g,GEARS[i],gearAngle(i,(now%19800)*2*kPi/60));
    g.drawCircle(100,99,16,W); dottedCircle(g,100,99,13,32,W);
    g.fillRoundRect(65,151,71,21,3,W); g.drawRoundRect(65,151,71,21,3,K);
    centered(g,upper(timeText(now,"%a %d")),167,&FreeSans9pt7b);
    // Actual civil time drives each hand, including the hour hand's fraction.
    hand(g,fmod(seconds,43200.0)*2*kPi/43200,44,5);
    hand(g,fmod(seconds,3600.0)*2*kPi/3600,64,4);
    const double secondAngle=local.tm_sec*kPi/30;
    const int sx=100+lround(82*sin(secondAngle)),sy=100-lround(82*cos(secondAngle));
    g.drawLine(100,100,sx,sy,W); g.drawLine(101,100,sx+1,sy,W);
    g.drawLine(100,100,sx,sy,K); g.fillCircle(sx,sy,2,K); g.drawCircle(sx,sy,3,W);
    g.fillCircle(100,100,6,W); g.fillCircle(100,100,3,K);
}
void randomWalk(Adafruit_GFX &g,uint32_t now) {
    advanceWalk(walk,now); g.fillScreen(W);
    text(g,"A DIFFERENT",8,8); text(g,"PATH TODAY",8,18);
    text(g,upper(timeText(now,"%a")),171,8); text(g,upper(timeText(now,"%d %b")),153,18);
    for (unsigned j=1;j<walk.count;++j) {
        const unsigned i=(walk.head+WALK_POINTS-walk.count+j)%WALK_POINTS,previous=(i+WALK_POINTS-1)%WALK_POINTS;
        const TracePoint &a=walk.points[previous],&b=walk.points[i];
        if (j<walk.count/3&&j%2) g.drawPixel(b.x+4,b.y+33,K);
        else g.drawLine(a.x+4,a.y+33,b.x+4,b.y+33,K);
    }
    g.fillCircle(walk.x+4,walk.y+33,3,K); g.drawCircle(walk.x+4,walk.y+33,4,W);
    footClock(g,now); text(g,"RANDOM WALK",8,146);
}
void burn(Adafruit_GFX &g,uint32_t now,const DisplayOptions &options) {
    g.fillScreen(W); const DayWindow day=dayWindow(now,options.wakeHour,options.sleepHour);
    centered(g,"QUIET BURN",15,&FreeSans9pt7b);
    const int height=5+lround(91*day.remaining),top=145-height;
    g.fillRoundRect(42,top,34,height,2,K);
    for (int x=45;x<74;x+=4) g.drawLine(x,top+3,x-1,143,W);
    g.fillCircle(43,top+8,3,K); g.fillCircle(75,top+15,3,K);
    g.drawLine(58,top,59,top-7,K); g.drawFastHLine(30,146,59,K); g.drawFastHLine(34,149,51,K);
    if (day.active) {
        const int drift=int(hash(now)%7)-3,y=top-13;
        g.fillTriangle(49,y+6,68,y+6,61+drift,y-18,K); g.fillCircle(58,y+3,9,K);
        g.fillTriangle(55,y+8,64,y+8,58-drift,y-6,W);
    }
    centered(g,String(day.secondsLeft/3600)+"h",82,&FreeSansBold12pt7b,139);
    centered(g,String(day.secondsLeft/60%60)+"m",109,&FreeSansBold12pt7b,139);
    centered(g,day.before?"BEGINS AT":day.active?"LEFT TODAY":"REST TIME",128,nullptr,139);
    char end[8]; snprintf(end,sizeof(end),"%02u:00",day.before?options.wakeHour:options.sleepHour);
    centered(g,end,141,nullptr,139); footClock(g,now);
}
void celestial(Adafruit_GFX &g,const SavedData &data,uint32_t now) {
    g.fillScreen(K); const MoonPhase phase=moonPhase(now); const SunTimes sun=sunFor(data,now);
    centered(g,upper(timeText(now,"%a %d %b %Y")),7,nullptr,100,W);
    const Hijri date=civilHijri(localTime(now));
    const char *months[]={"MUHARRAM","SAFAR","RABI I","RABI II","JUMADA I","JUMADA II","RAJAB","SHABAN","RAMADAN","SHAWWAL","DHU QADAH","DHU HIJJAH"};
    centered(g,String(date.day)+" "+months[date.month-1]+" "+String(date.year)+" AH CIVIL",19,nullptr,100,W);
    centered(g,timeText(now),52,&FreeSerif18pt7b,100,W);
    moon(g,52,94,31,phase,data.location.latitude,W);
    String description=upper(moonDescription(phase.phase)); const int split=description.indexOf(' ');
    centered(g,split>0?description.substring(0,split):description,72,nullptr,141,W);
    centered(g,split>0?description.substring(split+1):String(""),83,nullptr,141,W);
    centered(g,String(lround(phase.fraction*100))+"% LIT",106,&FreeSans9pt7b,141,W);
    centered(g,String(phase.phase*29.53059,1)+"D MOON AGE ~",116,nullptr,141,W);
    text(g,"SUNRISE",9,136,W); text(g,sun.valid?timeText(sun.rise,"%H:%M"):"--:--",61,136,W);
    text(g,"SUNSET",111,136,W); text(g,sun.valid?timeText(sun.set,"%H:%M"):"--:--",162,136,W);
    String daylight = "CHOOSE CITY FOR DAYLIGHT";
    if (sun.valid) daylight = String("DAYLIGHT ") + hoursMinutes(sun.set-sun.rise);
    else if (data.location.configured()) daylight = sun.alwaysUp ? "POLAR DAY" : "POLAR NIGHT";
    centered(g,daylight,148,nullptr,100,W);
    for (int x=0;x<200;++x) {
        const int y=183+5*sin(x*0.11)+7*sin(x*0.037+1);
        g.drawLine(x,y,x,199,W);
        if (x%3==0) g.drawLine(x,y+4,x,199,K);
    }
    for (int x=15;x<185;x+=2) g.drawPixel(x,182-lround(22*sin((x-15)*kPi/170)),W);
    if (sun.valid&&now>=sun.rise&&now<=sun.set) {
        const double p=bounded((double(now)-sun.rise)/(sun.set-sun.rise),0,1);
        const int x=15+lround(170*p),y=182-lround(22*sin(p*kPi));
        g.fillCircle(x,y,3,W);
    }
    stars(g,now,156,16,W);
}
void adaptive(Adafruit_GFX &g,uint32_t now) {
    advanceFlock(flock,now); g.fillScreen(W); centered(g,"COMPLEX ADAPTIVE",16,&FreeSans9pt7b);
    for (unsigned i=0;i<AGENTS;++i) {
        const Agent &a=flock.agents[i];
        for (unsigned j=i+1;j<AGENTS;++j) {
            const Agent &b=flock.agents[j]; const float dx=b.x-a.x,dy=b.y-a.y;
            if (dx*dx+dy*dy<26*26) {
                for (int step=0;step<8;++step) if (step%2==0) g.drawPixel(8+lround(a.x+dx*step/8),29+lround(a.y+dy*step/8),K);
            }
        }
        const float speed=sqrtf(a.vx*a.vx+a.vy*a.vy),vx=a.vx/speed,vy=a.vy/speed;
        const int x=8+lround(a.x),y=29+lround(a.y);
        g.drawLine(x-lround(5*vx),y-lround(5*vy),x,y,K);
        g.fillTriangle(x+lround(3*vx),y+lround(3*vy),x-lround(2*vx+2*vy),y-lround(2*vy-2*vx),x-lround(2*vx-2*vy),y-lround(2*vy+2*vx),K);
    }
    centered(g,"LOCAL RULES / SHARED MOTION",147); footClock(g,now);
}
void orbital(Adafruit_GFX &g,const SavedData &data,uint32_t now) {
    g.fillScreen(W); const SunTimes sun=sunFor(data,now); const MoonPhase phase=moonPhase(now);
    text(g,"SUNRISE",3,5); text(g,"SUNSET",160,5);
    text(g,sun.valid?timeText(sun.rise,"%H:%M"):"--:--",7,17);
    text(g,sun.valid?timeText(sun.set,"%H:%M"):"--:--",164,17);
    centered(g,timeText(now,"%H:%M"),31,&FreeSerif18pt7b);
    centered(g,timeText(now,"%S"),36);
    dottedCircle(g,100,111,64,108,K); dottedCircle(g,100,111,44,75,K);
    for (int x=25;x<177;x+=4) g.drawPixel(x,111,K);
    for (int y=47;y<177;y+=4) g.drawPixel(100,y,K);
    sunIcon(g,100,111,9,K);
    const double longitude=solarLongitude(now/86400.0+2440587.5-2451545)+kPi;
    const int ex=100+lround(44*cos(longitude)),ey=111+lround(44*sin(longitude));
    g.fillCircle(ex,ey,8,W); g.drawCircle(ex,ey,8,K);
    for (int y=-6;y<=6;++y) for (int x=-6;x<=6;++x) if (x*x+y*y<45&&hash((x+20)*519+(y+20)*191)%7<3) g.drawPixel(ex+x,ey+y,K);
    dottedCircle(g,ex,ey,13,30,K);
    const double ml=moonLongitude(now);
    const int mx=ex+lround(13*cos(ml)),my=ey+lround(13*sin(ml));
    g.fillCircle(mx,my,4,W); moon(g,mx,my,4,phase,data.location.latitude,K,false);
    const tm local=localTime(now); const double a=local.tm_sec*kPi/30-kPi/2;
    g.fillCircle(100+lround(64*cos(a)),111+lround(64*sin(a)),3,K);
    text(g,"SECONDS",79,180);
    moon(g,169,151,10,phase,data.location.latitude,K,false);
    centered(g,String(lround(phase.fraction*100))+"%",166,nullptr,169);
    centered(g,"A SMALL PART OF A WHOLE",191);
    for (unsigned i=0;i<12;++i) {
        const uint32_t h=hash(i+898); const int x=5+h%190,y=49+(h>>10)%120;
        const int dx=x-100,dy=y-111; if (dx*dx+dy*dy<70*70) continue;
        if ((now+i)%6) g.drawPixel(x,y,K);
    }
}
void branch(Adafruit_GFX &g,double x,double y,double length,double angle,unsigned depth,uint32_t seed,double remaining,uint32_t now) {
    const double sway=sin(now*0.32+seed%31)*0.018*(7-depth);
    const double nx=x+length*sin(angle+sway),ny=y-length*cos(angle+sway);
    g.drawLine(lround(x),lround(y),lround(nx),lround(ny),K);
    if (depth>4) g.drawLine(lround(x)+1,lround(y),lround(nx)+1,lround(ny),K);
    if (!depth) {
        if ((hash(seed)%10000)/10000.0<remaining) {
            g.fillCircle(lround(nx),lround(ny),2,K); g.drawPixel(lround(nx)-1,lround(ny)-1,W);
        }
        return;
    }
    const double spread=0.33+(hash(seed)%24)*0.01;
    branch(g,nx,ny,length*0.74,angle-spread,depth-1,hash(seed+51),remaining,now);
    branch(g,nx,ny,length*0.71,angle+spread,depth-1,hash(seed+91),remaining,now);
}
void tree(Adafruit_GFX &g,uint32_t now,const DisplayOptions &options) {
    g.fillScreen(W); const DayWindow day=dayWindow(now,options.wakeHour,options.sleepHour);
    centered(g,"THE TREE OF TODAY",15,&FreeSans9pt7b);
    branch(g,100,145,30,0,6,hash(dateKey(localTime(now))),day.remaining,now);
    g.drawLine(24,146,176,146,K);
    for (int i=0;i<16;++i) { const int x=28+hash(i+22)%145; g.drawPixel(x,148+hash(i)%3,K); }
    footClock(g,now);
}
void horizonBar(Adafruit_GFX &g,int y,const char *name,const String &value,double remaining,uint32_t now) {
    text(g,name,12,y); g.setFont(nullptr); int16_t x0,y0; uint16_t width,height;
    g.getTextBounds(value,0,0,&x0,&y0,&width,&height); text(g,value,188-width,y);
    g.drawRect(12,y+14,176,13,K); const int fill=lround(172*remaining);
    g.fillRect(14,y+16,fill,9,K);
    for (int x=15;x<14+fill;x+=4) g.drawFastVLine(x,y+17,7,W);
    if (fill>2) g.drawPixel(13+fill,y+16+(now%7),W);
}
void threeHorizons(Adafruit_GFX &g,uint32_t now,const DisplayOptions &options) {
    g.fillScreen(W); const Horizons h=horizons(now,options.wakeHour,options.sleepHour);
    centered(g,timeText(now),40,&FreeSerif18pt7b);
    horizonBar(g,53,"TODAY",String(lround(100*h.day))+"% LEFT",h.day,now);
    char hour[12]; snprintf(hour,sizeof(hour),"%02lu:%02lu",static_cast<unsigned long>(h.hourLeft/60),static_cast<unsigned long>(h.hourLeft%60));
    horizonBar(g,98,"THIS HOUR",hour,h.hour,now);
    horizonBar(g,143,"THIS WEEK",String(h.weekLeft/86400.0,1)+" DAYS",h.week,now);
    centered(g,upper(timeText(now,"%a %d %b")),187); centered(g,"THREE HORIZONS",3);
}
void sandGlass(Adafruit_GFX &g,uint32_t now,const DisplayOptions &options) {
    g.fillScreen(W); const DayWindow day=dayWindow(now,options.wakeHour,options.sleepHour);
    centered(g,"THE SAND GLASS",14,&FreeSans9pt7b);
    const int cx=62,top=25,neck=85,bottom=145,half=41;
    g.fillRoundRect(17,18,90,7,2,K); g.fillRoundRect(17,146,90,7,2,K);
    g.drawLine(21,25,21,145,K); g.drawLine(103,25,103,145,K);
    g.drawLine(24,25,cx-3,neck,K); g.drawLine(100,25,cx+3,neck,K);
    g.drawLine(cx-3,neck,24,bottom,K); g.drawLine(cx+3,neck,100,bottom,K);
    const double upperHeight=60*sqrt(day.remaining),lowerHeight=60*(1-sqrt(1-day.elapsed));
    for (int y=top;y<=bottom;++y) {
        const bool upper=y<neck&&y>=neck-upperHeight;
        const bool lower=y>neck&&y>=bottom-lowerHeight;
        if (!upper&&!lower) continue;
        const int width=lround(half*abs(y-neck)/60.0)-3;
        for (int x=cx-width;x<=cx+width;++x) if (hash(x*1723+y*927)%5<3) g.drawPixel(x,y,K);
    }
    if (day.active) for (int y=neck;y<bottom-lowerHeight-1;++y) if ((y+now)%5<2) g.drawPixel(cx+(y+now)%2,y,K);
    centered(g,String(lround(day.remaining*100))+"%",86,&FreeSansBold12pt7b,151);
    centered(g,"OF TODAY",107,nullptr,151); centered(g,"REMAINS",118,nullptr,151);
    centered(g,hoursMinutes(day.secondsLeft),140,nullptr,151); footClock(g,now);
}
void remainingHours(Adafruit_GFX &g,uint32_t now,const DisplayOptions &options) {
    g.fillScreen(W); const DayWindow day=dayWindow(now,options.wakeHour,options.sleepHour);
    centered(g,"AWAKE TIME",17,&FreeSans9pt7b);
    centered(g,String(day.secondsLeft/3600.0,1),76,&FreeSansBold24pt7b);
    centered(g,"HOURS LEFT",103,&FreeSansBold12pt7b);
    char sleep[16]; snprintf(sleep,sizeof(sleep),"UNTIL %02u:00",options.sleepHour); centered(g,sleep,117);
    centered(g,countdown(day.secondsLeft),143,&FreeSans9pt7b);
    for (int x=0;x<200;++x) {
        const int ridge=169+lround(6*sin(x*0.042+now*0.08)+4*sin(x*0.12));
        for (int y=ridge;y<190;++y) if ((x+y)%3) g.drawPixel(x,y,K);
    }
    centered(g,timeText(now),192);
}
}

void FaceGallery::render(Adafruit_GFX &g,uint8_t face,const SavedData &data,uint32_t now,const DisplayOptions &options) {
    g.setTextSize(1); g.setTextWrap(false);
    switch (face) {
        case SKELETON_FACE:skeleton(g,now);break;
        case WALK_FACE:randomWalk(g,now);break;
        case BURN_FACE:burn(g,now,options);break;
        case CELESTIAL_FACE:celestial(g,data,now);break;
        case ADAPTIVE_FACE:adaptive(g,now);break;
        case ORBITAL_FACE:orbital(g,data,now);break;
        case TREE_FACE:tree(g,now,options);break;
        case HORIZONS_FACE:threeHorizons(g,now,options);break;
        case SAND_FACE:sandGlass(g,now,options);break;
        case HOURS_FACE:remainingHours(g,now,options);break;
        default:g.fillScreen(K);break;
    }
}

bool FaceGallery::selfTest() {
    if (!FaceMath::selfTest()) return false;
    GFXcanvas1 reference(200,200),optimized(200,200);
    if (!reference.getBuffer()||!optimized.getBuffer()) return false;
    bool identical=true;
    for (double driver:{0.0,0.7,9.0,209.8}) for (unsigned i=0;i<5;++i) {
        reference.fillScreen(K); optimized.fillScreen(K);
        gearReference(reference,GEARS[i],gearAngle(i,driver)); gear(optimized,GEARS[i],gearAngle(i,driver));
        identical=identical&&!memcmp(reference.getBuffer(),optimized.getBuffer(),5000);
    }
    for (int radius:{4,10,31}) for (double fraction:{0.12,0.5,0.61,1.0})
        for (double latitude:{45.0,-45.0}) for (uint16_t color:{K,W}) {
            const MoonPhase phase{fraction,fraction<0.5?0.1:0.8,0};
            reference.fillScreen(color==K?W:K); optimized.fillScreen(color==K?W:K);
            moonReference(reference,100,100,radius,phase,latitude,color);
            moon(optimized,100,100,radius,phase,latitude,color);
            identical=identical&&!memcmp(reference.getBuffer(),optimized.getBuffer(),5000);
        }
    Serial.printf("LORENZ_GRAPHICS_EQUIVALENCE passed=%d gear_cases=20 moon_cases=48\n",identical);
    if (!identical) return false;
    // Check meshing geometry and the tooth/gap invariant at multiple times.
    for (unsigned i=1;i<5;++i) {
        const Gear &a=GEARS[GEARS[i].parent],&b=GEARS[i];
        if (fabs(hypot(b.x-a.x,b.y-a.y)-(a.teeth+b.teeth)*MODULE/2)>0.02) return false;
        for (double t:{0.0,0.7,9.0}) {
            const double phi=atan2(b.y-a.y,b.x-a.x);
            const double phase=a.teeth*(phi-gearAngle(b.parent,t))+b.teeth*(phi+kPi-gearAngle(i,t));
            if (fabs(remainder(phase-kPi,2*kPi))>0.0001) return false;
            const double parentSpeed=(gearAngle(b.parent,t+0.1)-gearAngle(b.parent,t))/0.1;
            const double childSpeed=(gearAngle(i,t+0.1)-gearAngle(i,t))/0.1;
            if (fabs(parentSpeed*a.teeth+childSpeed*b.teeth)>0.0001) return false;
        }
    }
    FlockState sample{}; advanceFlock(sample,1893456000);
    for (unsigned s=0;s<100;++s) flockStep(sample);
    for (const Agent &a:sample.agents) if (!isfinite(a.x)||!isfinite(a.y)||a.x<0||a.x>=184||a.y<0||a.y>=110) return false;
    return true;
}
