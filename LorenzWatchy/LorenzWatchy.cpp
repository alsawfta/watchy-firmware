#include "LorenzWatchy.h"
#include "Calculations.h"
#include "DataService.h"
#include "BatterySampler.h"
#include "BatteryGauge.h"
#include "BatteryEstimate.h"
#include "Animation.h"
#include "ScreenClean.h"
#include "FaceGallery.h"
#include "FaceMath.h"
#include "WifiHistory.h"
#include <WebServer.h>
#include <Fonts/FreeSans9pt7b.h>
#include <esp_bt.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <esp_timer.h>
#include <esp_rtc_time.h>
#include <Preferences.h>

extern RTC_DATA_ATTR bool alreadyInMenu;
namespace {
RTC_DATA_ATTR SavedData data;
RTC_DATA_ATTR LorenzTrace trace;
RTC_DATA_ATTR uint8_t page=0;
RTC_DATA_ATTR uint8_t selectedMenu=0;
RTC_DATA_ATTR uint32_t redrawCount=0;
RTC_DATA_ATTR ScreenCleanTimer cleanTimer{};
RTC_DATA_ATTR uint32_t screenCleans=0;
RTC_DATA_ATTR bool forceFull=true;
RTC_DATA_ATTR bool changedFace=false;
// Page identifiers occupy 0..PAGE_COUNT-1. Other layouts have their own
// identity so animation ticks and selector moves can remain partial updates.
enum ScreenContext : uint8_t {
    SETTINGS_SCREEN=PAGE_COUNT, PICKER_SCREEN, WIFI_SCREEN, NOTICE_SCREEN,
    UNKNOWN_SCREEN=UINT8_MAX
};
RTC_DATA_ATTR uint8_t presentedContext=UNKNOWN_SCREEN;
RTC_DATA_ATTR BatteryReading batteryCache{};
RTC_DATA_ATTR uint32_t batteryMeasuredAt=0;
RTC_DATA_ATTR uint32_t batterySampleTick=0,batteryAttemptTick=0;
RTC_DATA_ATTR bool batteryUsb=false;
RTC_DATA_ATTR uint32_t traceUpdatedAt=0;
RTC_DATA_ATTR uint32_t batteryFrames=0;
RTC_DATA_ATTR uint32_t batteryRenderMax=0;
struct EnergyStatistics {
    uint64_t startedUs,idleSleepUs,renderUs;
    uint32_t frames,sleepCalls,sleepRejected,earlyWakes;
    int32_t lastError;
};
RTC_DATA_ATTR EnergyStatistics energy{};
struct BatteryRun {
    bool active;
    uint64_t startedUs,sleepBaseUs,panelBaseUs;
    uint32_t frameBase,lastSavedHour,beganUtc,idleRejectBase,panelRejectBase;
    float startVolts;
};
RTC_DATA_ATTR BatteryRun batteryRun{};
uint32_t renderedAt=0;
uint64_t previousFrameMicros=0;
uint32_t frameIntervalMs=0;
uint32_t frameRenderMs=0;
bool partialFrame=false;
bool showDemo=false;
bool inspectUsb=false;
bool usbDiagnostics=false;
bool testLocationUpdate=false;
bool testNewFeatures=false;
constexpr uint8_t FLOWS[]={1,2,5,10,15,30,0};
constexpr uint8_t METHODS[]={2,3,1,4,5,15};
constexpr uint8_t MENU_ITEMS=18;
constexpr uint8_t AUTO_CLEAN_MENU=13;
constexpr uint8_t MENU_ROWS=8;
String htmlEscape(String text) {
    text.replace("&","&amp;"); text.replace("<","&lt;"); text.replace(">","&gt;"); text.replace("\"","&quot;"); text.replace("'","&#39;"); return text;
}
void releaseButtons() {
    const uint32_t start=millis();
    while ((digitalRead(MENU_BTN_PIN)==LOW||digitalRead(BACK_BTN_PIN)==LOW||digitalRead(UP_BTN_PIN)==LOW||digitalRead(DOWN_BTN_PIN)==LOW)&&millis()-start<2000) delay(15);
}
uint64_t pressedButtons() {
    uint64_t key=0;
    for (int pin:{MENU_BTN_PIN,BACK_BTN_PIN,UP_BTN_PIN,DOWN_BTN_PIN}) {
        if (digitalRead(pin)==LOW) key|=1ULL<<pin;
    }
    return key;
}
void enableInputWake() {
    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
    gpio_wakeup_disable(static_cast<gpio_num_t>(DISPLAY_BUSY));
    for (int pin:{MENU_BTN_PIN,BACK_BTN_PIN,UP_BTN_PIN,DOWN_BTN_PIN})
        gpio_wakeup_enable(static_cast<gpio_num_t>(pin),GPIO_INTR_LOW_LEVEL);
    gpio_wakeup_enable(static_cast<gpio_num_t>(USB_DET_PIN),GPIO_INTR_HIGH_LEVEL);
    esp_sleep_enable_gpio_wakeup();
}
void disableInputWake() {
    for (int pin:{MENU_BTN_PIN,BACK_BTN_PIN,UP_BTN_PIN,DOWN_BTN_PIN,USB_DET_PIN})
        gpio_wakeup_disable(static_cast<gpio_num_t>(pin));
    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
}
esp_err_t sleepForInput(uint64_t microseconds) {
    enableInputWake(); esp_sleep_enable_timer_wakeup(microseconds);
    const uint64_t began=esp_timer_get_time();
    const esp_err_t result=esp_light_sleep_start();
    const uint64_t elapsed=esp_timer_get_time()-began;
    ++energy.sleepCalls; energy.lastError=result;
    if (result==ESP_OK) energy.idleSleepUs+=elapsed;
    else ++energy.sleepRejected;
    disableInputWake(); return result;
}
void idleMenu() {
    // Browser setup and active radios retain their existing behavior.
    if (digitalRead(USB_DET_PIN)==HIGH||WiFi.getMode()!=WIFI_OFF||
        esp_bt_controller_get_status()==ESP_BT_CONTROLLER_STATUS_ENABLED) { delay(10); return; }
    if (sleepForInput(250000)!=ESP_OK) delay(10);
}
void trackBatteryRun(bool usb) {
    const uint64_t now=esp_rtc_get_time_us();
    if (!usb&&!batteryRun.active) {
        batteryRun={}; batteryRun.active=true; batteryRun.startedUs=now;
        batteryRun.sleepBaseUs=energy.idleSleepUs;
        batteryRun.panelBaseUs=WatchyDisplay::sleepStatistics.sleptUs;
        batteryRun.frameBase=energy.frames; batteryRun.beganUtc=time(nullptr);
        batteryRun.idleRejectBase=energy.sleepRejected;
        batteryRun.panelRejectBase=WatchyDisplay::sleepStatistics.rejected;
        batteryRun.startVolts=batteryCache.valid?batteryCache.volts:0;
        batteryRun.lastSavedHour=UINT32_MAX;
    }
    if (!batteryRun.active) return;
    const uint32_t seconds=(now-batteryRun.startedUs)/1000000ULL,hour=seconds/3600;
    if (usb||hour!=batteryRun.lastSavedHour) {
        Preferences store;
        if (store.begin("lorenz-power",false)) {
            store.putUInt("seconds",seconds); store.putUInt("start_utc",batteryRun.beganUtc);
            store.putUInt("frames",energy.frames-batteryRun.frameBase);
            const uint64_t asleep=energy.idleSleepUs-batteryRun.sleepBaseUs+
                WatchyDisplay::sleepStatistics.sleptUs-batteryRun.panelBaseUs;
            store.putULong64("sleep_us",asleep);
            store.putFloat("start_v",batteryRun.startVolts); store.putFloat("last_v",batteryCache.valid?batteryCache.volts:0);
            store.putUChar("face",DataService::displayOptions().face);
            store.putUChar("flow",data.options.flowSeconds); store.putBool("seconds_on",DataService::displayOptions().seconds);
            store.putUShort("clean_s",DataService::displayOptions().autoCleanSeconds);
            store.putBool("ended",usb); store.putBool("24h",seconds>=86400);
            // The USB interface can reset the CPU when a host reconnects;
            // retain the error counters with the on-watch run record too.
            store.putUInt("rejects",energy.sleepRejected-batteryRun.idleRejectBase);
            store.putUInt("p_rejects",WatchyDisplay::sleepStatistics.rejected-batteryRun.panelRejectBase); store.end();
        }
        batteryRun.lastSavedHour=hour;
    }
    if (usb) batteryRun.active=false;
}
struct AwakeDisplay {
    WatchyDisplay &panel;
    explicit AwakeDisplay(WatchyDisplay &value):panel(value) { panel.setBusyCallback(nullptr); }
    ~AwakeDisplay() { panel.setBusyCallback(WatchyDisplay::busyCallback); }
};
void recordClean(const char *reason) {
    cleanTimer.reset(esp_rtc_get_time_us());
    redrawCount=0; ++screenCleans;
    Serial.printf("LORENZ_CLEAN reason=%s rtc_us=%llu interval=%u\n",reason,
        static_cast<unsigned long long>(cleanTimer.lastCleanUs),DataService::displayOptions().autoCleanSeconds);
}
template<class Panel> bool present(Panel &panel,bool partial,uint8_t context,const char *reason=nullptr) {
    const bool changed=presentedContext!=context;
    const bool full=!partial||changed;
    panel.display(!full);
    presentedContext=context;
    if (full) recordClean(reason?reason:changed?"view":"requested");
    return full;
}
}

void LorenzWatchy::begin(bool demo, bool locateTest, bool featuresTest) {
    const bool reset=esp_sleep_get_wakeup_cause()==ESP_SLEEP_WAKEUP_UNDEFINED;
    if (reset||data.version!=DATA_VERSION) DataService::load(data);
    WifiHistory::load();
    // Arduino's prebuilt core has automatic DFS disabled. Use the supported
    // 80 MHz clock for normal work; TLS and curve fitting boost temporarily.
    const bool efficientClock=setCpuFrequencyMhz(80);
    if (reset) {
        energy={}; energy.startedUs=esp_rtc_get_time_us(); batteryRun={};
        presentedContext=UNKNOWN_SCREEN;
        WatchyDisplay::sleepStatistics={};
        Serial.printf("LORENZ_POWER_POLICY cpu_mhz=%u configured=%d display_backstop_ms=100 frame_seconds=1 features=preserved\n",getCpuFrequencyMhz(),efficientClock);
    }
    if (reset||trace.magic!=0x4c4f5245||!isfinite(trace.x)||!isfinite(trace.y)||!isfinite(trace.z)) initializeTrace(trace);
    if (reset) { page=TIME_PAGE; forceFull=true; redrawCount=0; cleanTimer={}; screenCleans=0; batteryCache={}; batteryMeasuredAt=0; batterySampleTick=batteryAttemptTick=0; traceUpdatedAt=0; batteryFrames=0; batteryRenderMax=0; }
    BatteryGauge::begin(reset);
    if (selectedMenu>=MENU_ITEMS) selectedMenu=0;
    if (reset && !data.location.configured()) selectedMenu=1; // Choose city on first setup.
    if (featuresTest) {
        data.options.flowSeconds=1;
        DataService::saveDisplayOptions({true,true});
    }
    applyLocationSettings();
    showDemo=demo;
    inspectUsb=demo;
    usbDiagnostics=demo;
    testLocationUpdate=locateTest;
    testNewFeatures=featuresTest;
    init();
}

void LorenzWatchy::applyLocationSettings() {
    const Location &location = data.location;
    settings.timezone = location.rule;
    settings.lat = location.configured() ? String(location.latitude,6) : String();
    settings.lon = location.configured() ? String(location.longitude,6) : String();
    setenv("TZ", location.rule, 1); tzset();
}

void LorenzWatchy::synchronize(bool locate) {
    AwakeDisplay awake(display.epd2);
    Scene::message(display,"UPDATING DATA",locate?"Finding location, setting the clock, then fetching weather and prayer calendars.":"Setting the clock and updating weather and prayer calendars for the saved city.");
    present(display,true,NOTICE_SCREEN);
    display.epd2.powerOff();
    char message[128];
    const bool success=DataService::sync(data,locate,message,sizeof(message));
    applyLocationSettings();
    Serial.printf("LORENZ_SYNC success=%d city=%s days=%u weather=%d\n",success,data.location.city,data.dayCount,data.weatherValid);
    Scene::message(display,success?"UPDATED":"USING SAVED DATA",message); present(display,true,NOTICE_SCREEN);
}

void LorenzWatchy::drawWatchFace() {
    if (testNewFeatures) {
        testNewFeatures=false;
        const bool linked=WifiHistory::connect();
        const bool saved=WifiHistory::persistenceVerified();
        WiFi.mode(WIFI_OFF);
        const bool rejoined=linked&&saved&&WifiHistory::select(0);
        Serial.printf("LORENZ_WIFI_HISTORY count=%u imported=%d persisted=%d selected_reconnect=%d connected=%d\n",WifiHistory::count(),WifiHistory::count()>0,saved,rejoined,linked);
        synchronize(false);
    }
    else if (testLocationUpdate) { testLocationUpdate=false; synchronize(true); }
    const uint32_t now=time(nullptr);
    if ((data.location.configured() || data.options.autoLocation) && now>1577836800 &&
        (data.lastAttempt==0||now<data.lastAttempt||now-data.lastAttempt>=1800)) synchronize(false);
    if ((page!=TIME_PAGE||DataService::displayOptions().face==LORENZ_FACE)&&flowDue(time(nullptr),traceUpdatedAt,data.options.flowSeconds)) {
        for (int i=0;i<18;++i) appendTrace(trace);
        ++trace.frame;
        traceUpdatedAt=time(nullptr);
    }
    const bool usb=digitalRead(USB_DET_PIN)==HIGH;
    // UI frames can update every second; battery charge changes more slowly.
    // Retain the last measurement through sleep and resample every 30s or
    // immediately when the USB power source changes. Do not cache a failure.
    const uint32_t batteryTick=static_cast<uint32_t>(esp_rtc_get_time_us()/1000000ULL);
    const bool due=!batteryCache.valid||!batterySampleTick||batteryTick<batterySampleTick||batteryTick-batterySampleTick>=30||usb!=batteryUsb;
    const bool fresh=due&&(!batteryAttemptTick||batteryTick<batteryAttemptTick||batteryTick-batteryAttemptTick>=5);
    if (fresh) {
        // Keep controller RAM, but idle the display's charge pump while
        // measuring. Its turn-on transient must not enter a battery sample.
        display.epd2.powerOff(); delay(40); batteryAttemptTick=batteryTick;
        BatteryReading sampled=BatterySampler::read(usbDiagnostics);
        if (sampled.valid) {
            batteryCache=sampled; batteryMeasuredAt=time(nullptr); batterySampleTick=batteryTick; batteryUsb=usb;
            BatteryGauge::update(batteryCache,usb,batteryMeasuredAt);
        } else if (!batterySampleTick||batteryTick-batterySampleTick>180) {
            batteryCache={};
        }
    }
    const BatteryReading &battery=batteryCache;
    pinMode(CHRG_STATUS_PIN,INPUT);
    const int statusPin=digitalRead(CHRG_STATUS_PIN);
    ConnectivityStatus connections{};
    connections.wifiEnabled=WiFi.getMode()!=WIFI_OFF;
    connections.wifiConnected=connections.wifiEnabled&&WiFi.status()==WL_CONNECTED;
    connections.bluetoothEnabled=esp_bt_controller_get_status()==ESP_BT_CONTROLLER_STATUS_ENABLED;
    if (connections.bluetoothEnabled&&BLEDevice::getInitialized()) {
        BLEServer *server=BLEDevice::getServer();
        connections.bluetoothConnected=server&&server->getConnectedCount()>0;
    }
    connections.lastSync=DataService::lastSync();
    display.epd2.asyncPowerOn();
    renderedAt=time(nullptr);
    Scene::face(display,trace,data,static_cast<FacePage>(page),renderedAt,battery,usb,connections);
    if (usbDiagnostics) {
        Serial.printf("LORENZ_POWER usb=%d voltage=%.3f raw=%u status_pin=%d valid=%d method=%s percent=%d tau_ms=%.3f error_mv=%.2f samples=%u fresh=%d age=%lu\n",usb,battery.volts,battery.raw,statusPin,battery.valid,battery.reconstructed?"rc":"direct",battery.valid?battery.estimatedPercent:-1,battery.timeConstantMs,battery.errorVolts*1000,battery.samples,fresh,static_cast<unsigned long>(batteryTick-batterySampleTick));
        Serial.flush();
    }
}

void LorenzWatchy::showWatchFace(bool partial) {
    RTC.read(currentTime);
    (void)partial;
    if (showDemo) {
        showDemo=false;
        checkFeatures();
        for (uint8_t p=0;p<PAGE_COUNT;++p) {
            page=p; drawWatchFace(); present(display,p!=0,page);
            Serial.printf("LORENZ_RENDER_OK page=%u\n",p); Serial.flush(); delay(1500);
        }
        page=TIME_PAGE; forceFull=false; redrawCount=0; cleanTimer.reset(esp_rtc_get_time_us());
        checkPanelResume();
        checkNavigation();
        checkAutoClean();
        forceFull=true;
    }
    const uint64_t frameStarted=esp_timer_get_time();
    drawWatchFace();
    // A scheduled clean uses elapsed RTC time, independently of frame counts,
    // flow speed, clock corrections and USB power changes.
    const bool requestedFull=forceFull||cleanTimer.due(esp_rtc_get_time_us(),DataService::displayOptions().autoCleanSeconds);
    const bool full=present(display,!requestedFull,page,
        requestedFull?(forceFull?(changedFace?"face":"startup"):"auto"):nullptr);
    frameIntervalMs=previousFrameMicros?static_cast<uint32_t>((frameStarted-previousFrameMicros)/1000):0;
    previousFrameMicros=frameStarted;
    frameRenderMs=static_cast<uint32_t>((esp_timer_get_time()-frameStarted)/1000);
    ++energy.frames; energy.renderUs+=esp_timer_get_time()-frameStarted;
    partialFrame=!full;
    if (digitalRead(USB_DET_PIN)==LOW&&!display.epd2.isHibernating()) {
        ++batteryFrames;
        if (!full&&frameRenderMs>batteryRenderMax) batteryRenderMax=frameRenderMs;
    }
    if (!full) ++redrawCount;
    changedFace=false;
    forceFull=false; guiState=WATCHFACE_STATE;
    trackBatteryRun(digitalRead(USB_DET_PIN)==HIGH);
    if (usbDiagnostics) { status(); Serial.flush(); }
}

void LorenzWatchy::status() {
    const time_t now=time(nullptr); tm local{}; char formatted[48];
    localtime_r(&now,&local); strftime(formatted,sizeof(formatted),"%Y-%m-%dT%H:%M:%S %Z %z",&local);
    const NextSalah next=nextSalah(data,now);
    const MoonPhase moon=moonPhase(now);
    Serial.printf("LORENZ_STATUS page=%u flow=%u frame=%lu time=%s city=%s timezone=%s units=F weather=%d temperature=%.1f days=%u method=%u school=%u next=%s next_at=%lu moon=%.1f%%\n",
        page,data.options.flowSeconds,static_cast<unsigned long>(trace.frame),formatted,data.location.city,data.location.timezone,
        data.weatherValid,data.temperatureF,data.dayCount,data.options.method,data.options.school,
        next.valid?SALAH_NAMES[next.index]:"unavailable",static_cast<unsigned long>(next.at),moon.fraction*100);
    Serial.printf("LORENZ_FRAME epoch=%lu tick_ms=%lu render_ms=%lu refresh=%s clock_seconds=%d twinkle=%d stars=%lu\n",
        static_cast<unsigned long>(renderedAt),static_cast<unsigned long>(frameIntervalMs),static_cast<unsigned long>(frameRenderMs),
        partialFrame?"partial":"full",DataService::displayOptions().seconds,DataService::displayOptions().twinkle,
        static_cast<unsigned long>(starFingerprint(trace.frame,DataService::displayOptions().twinkle)));
    Serial.printf("LORENZ_STACK configured_bytes=%u high_water_mark=%u\n",static_cast<unsigned>(getArduinoLoopTaskStackSize()),static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)));
    Serial.printf("LORENZ_REFRESH battery_frames=%lu battery_partial_max_ms=%lu panel_hibernating=%d usb=%d\n",
        static_cast<unsigned long>(batteryFrames),static_cast<unsigned long>(batteryRenderMax),display.epd2.isHibernating(),digitalRead(USB_DET_PIN)==HIGH);
    const uint16_t cleanSeconds=DataService::displayOptions().autoCleanSeconds;
    Serial.printf("LORENZ_SCREEN cleans=%lu partial_frames=%lu policy=%s auto_seconds=%u remaining_ms=%llu\n",
        static_cast<unsigned long>(screenCleans),static_cast<unsigned long>(redrawCount),cleanSeconds?"auto":"manual",cleanSeconds,
        static_cast<unsigned long long>(cleanSeconds?cleanTimer.remaining(esp_rtc_get_time_us(),cleanSeconds)/1000:0));
    Serial.printf("LORENZ_BATTERY valid=%d volts=%.3f percent=%d raw_percent=%d usb=%d\n",batteryCache.valid,batteryCache.volts,batteryCache.estimatedPercent,
        batteryCache.valid?batteryPercent(batteryCache.volts):-1,digitalRead(USB_DET_PIN)==HIGH);
    BatteryGauge::status();
    Serial.printf("LORENZ_FACE kind=%u name=%s period=%u wake=%u sleep=%u\n",DataService::displayOptions().face,
        watchFaceName(DataService::displayOptions().face),refreshPeriod(),DataService::displayOptions().wakeHour,DataService::displayOptions().sleepHour);
    const auto &panel=WatchyDisplay::sleepStatistics;
    Serial.printf("LORENZ_ENERGY cpu_mhz=%u elapsed_us=%llu idle_sleep_us=%llu panel_sleep_us=%llu idle_calls=%lu idle_rejected=%lu panel_calls=%lu panel_rejected=%lu early_wakes=%lu last_error=%ld frames=%lu free_heap=%u min_heap=%u\n",
        getCpuFrequencyMhz(),esp_rtc_get_time_us()-energy.startedUs,energy.idleSleepUs,panel.sleptUs,
        static_cast<unsigned long>(energy.sleepCalls),static_cast<unsigned long>(energy.sleepRejected),static_cast<unsigned long>(panel.calls),
        static_cast<unsigned long>(panel.rejected),static_cast<unsigned long>(energy.earlyWakes),static_cast<long>(energy.lastError),static_cast<unsigned long>(energy.frames),ESP.getFreeHeap(),ESP.getMinFreeHeap());
    Preferences ledger;
    if (ledger.begin("lorenz-power",true)) {
        Serial.printf("LORENZ_ENDURANCE elapsed_s=%lu frames=%lu sleep_us=%llu start_v=%.3f last_v=%.3f ended=%d completed_24h=%d face=%u clean_s=%u idle_rejected=%lu panel_rejected=%lu\n",
            static_cast<unsigned long>(ledger.getUInt("seconds")),static_cast<unsigned long>(ledger.getUInt("frames")),ledger.getULong64("sleep_us"),
            ledger.getFloat("start_v"),ledger.getFloat("last_v"),ledger.getBool("ended"),ledger.getBool("24h"),ledger.getUChar("face"),ledger.getUShort("clean_s"),
            static_cast<unsigned long>(ledger.getUInt("rejects",UINT32_MAX)),static_cast<unsigned long>(ledger.getUInt("p_rejects",UINT32_MAX)));
        ledger.end();
    }
}

void LorenzWatchy::checkPanelResume() {
    // Exercise the exact failing transition with the real panel: a warm
    // partial update, hibernation, then another partial update on the same
    // driver object. The old driver stayed asleep after the first cycle.
    drawWatchFace(); present(display,true,page);
    bool pass=true;
    for (unsigned cycle=0;cycle<3;++cycle) {
        display.hibernate();
        const uint64_t started=esp_timer_get_time();
        display.epd2.asyncPowerOn(); drawWatchFace(); present(display,true,page);
        const uint32_t elapsed=(esp_timer_get_time()-started)/1000;
        const bool resumed=!display.epd2.isHibernating()&&elapsed>=100&&elapsed<1000;
        pass=pass&&resumed;
        Serial.printf("LORENZ_PANEL_RESUME cycle=%u resumed=%d render_ms=%lu\n",cycle,resumed,static_cast<unsigned long>(elapsed));
    }
    Serial.printf("LORENZ_PANEL_TEST passed=%d cycles=3\n",pass);
}

void LorenzWatchy::checkNavigation() {
    const uint8_t originalMenu=selectedMenu;
    page=TIME_PAGE; guiState=WATCHFACE_STATE; forceFull=false;
    bool pass=true;
    const uint64_t keys[]={UP_BTN_MASK,DOWN_BTN_MASK,DOWN_BTN_MASK,DOWN_BTN_MASK,DOWN_BTN_MASK,DOWN_BTN_MASK,DOWN_BTN_MASK,DOWN_BTN_MASK,MENU_BTN_MASK,DOWN_BTN_MASK,UP_BTN_MASK,BACK_BTN_MASK};
    const uint8_t expectedPages[]={CONNECTIVITY_PAGE,TIME_PAGE,WEATHER_PAGE,BATTERY_PAGE,PRAYER_PAGE,MOON_PAGE,CONNECTIVITY_PAGE,TIME_PAGE,TIME_PAGE,TIME_PAGE,TIME_PAGE,TIME_PAGE};
    for (unsigned step=0;step<sizeof(keys)/sizeof(keys[0]);++step) {
        const uint64_t started=esp_timer_get_time();
        const uint32_t cleansBefore=screenCleans;
        applyButtons(keys[step]);
        const uint32_t elapsed=(esp_timer_get_time()-started)/1000;
        const bool expectedMenu=step>=8&&step<=10;
        // Every view replacement cleans once. Only the two selector moves
        // within Settings keep the same layout and must remain fast.
        const bool expectedClean=step!=9&&step!=10;
        const uint32_t cleans=screenCleans-cleansBefore;
        const bool correct=page==expectedPages[step]&&guiState==(expectedMenu?MAIN_MENU_STATE:WATCHFACE_STATE)&&
            cleans==(expectedClean?1u:0u)&&elapsed<(expectedClean?5000u:1000u);
        pass=pass&&correct;
        Serial.printf("LORENZ_NAVIGATION step=%u passed=%d render_ms=%lu menu=%d cleans=%lu expected_clean=%d\n",
            step,correct,static_cast<unsigned long>(elapsed),expectedMenu,static_cast<unsigned long>(cleans),expectedClean);
    }
    selectedMenu=originalMenu;
    Serial.printf("LORENZ_NAVIGATION_TEST passed=%d steps=12\n",pass);
}

void LorenzWatchy::usbCommand() {
    if (!Serial.available()) return;
    String command=Serial.readStringUntil('\n'); command.trim();
    if (command=="STATUS") status();
    else if (command=="SNAPSHOT") snapshot();
    else if (command=="PICKER") { chooseFace(); showWatchFace(true); }
    else if (command.startsWith("FACE ")) {
        const String value=command.substring(5);
        for (uint8_t face=0;face<WATCH_FACE_COUNT;++face) if (value==String(face)) { setWatchFace(face); break; }
    }
    else if (command.startsWith("CLEAN_SECONDS ")) {
        const String value=command.substring(14);
        for (uint16_t seconds:{0,60,120,180}) {
            if (value==String(seconds)) { setAutoClean(seconds); break; }
        }
    }
}

void LorenzWatchy::setWatchFace(uint8_t face) {
    if (!validWatchFace(face)) return;
    DisplayOptions options=DataService::displayOptions(); const bool changed=options.face!=face;
    options.face=face; DataService::saveDisplayOptions(options);
    if (changed) { changedFace=true; forceFull=true; }
    Preferences store; const bool opened=store.begin("lorenz",true);
    const bool persisted=opened&&store.getUChar("face",UINT8_MAX)==face;
    if (opened) store.end();
    Serial.printf("LORENZ_FACE_SELECTED kind=%u persisted=%d name=%s\n",face,persisted,watchFaceName(face));
}

void LorenzWatchy::drawFacePicker(uint8_t choice) {
    display.fillScreen(0); display.setTextColor(0xffff);
    Scene::center(display,String("WATCH FACES ")+String(choice+1)+"/"+WATCH_FACE_COUNT,18,&FreeSans9pt7b);
    display.setFont(nullptr); display.setTextWrap(false);
    const unsigned first=choice<MENU_ROWS?0:choice-MENU_ROWS+1;
    for (unsigned row=0;row<MENU_ROWS&&first+row<WATCH_FACE_COUNT;++row) {
        const unsigned i=first+row; const int y=35+row*17;
        if (i==choice) display.drawRoundRect(5,y-3,190,14,2,0xffff);
        display.setCursor(12,y); display.print(watchFaceName(i));
    }
    Scene::center(display,"Up / Down: choose a face",173);
    Scene::center(display,"Menu: use   Back: cancel",189);
    present(display,true,PICKER_SCREEN);
    Serial.printf("LORENZ_FACE_PICKER choice=%u name=%s selector=white-outline\n",choice,watchFaceName(choice)); Serial.flush();
}

bool LorenzWatchy::pickerKey(uint8_t &choice,uint64_t key) {
    if (key&BACK_BTN_MASK) { Serial.println("LORENZ_FACE_PICKER cancelled=1"); return true; }
    if (key&MENU_BTN_MASK) { setWatchFace(choice); return true; }
    if (key&UP_BTN_MASK) choice=(choice+WATCH_FACE_COUNT-1)%WATCH_FACE_COUNT;
    else if (key&DOWN_BTN_MASK) choice=(choice+1)%WATCH_FACE_COUNT;
    drawFacePicker(choice); return false;
}

void LorenzWatchy::chooseFace() {
    uint8_t choice=DataService::displayOptions().face; drawFacePicker(choice); releaseButtons();
    uint32_t interacted=millis();
    while (millis()-interacted<45000) {
        uint64_t key=pressedButtons();
        if (digitalRead(USB_DET_PIN)==HIGH&&Serial.available()) {
            String command=Serial.readStringUntil('\n'); command.trim();
            if (command=="PICKER_UP") key=UP_BTN_MASK;
            else if (command=="PICKER_DOWN") key=DOWN_BTN_MASK;
            else if (command=="PICKER_USE") key=MENU_BTN_MASK;
            else if (command=="PICKER_BACK") key=BACK_BTN_MASK;
        }
        if (key) { releaseButtons(); interacted=millis(); if (pickerKey(choice,key)) return; delay(80); }
        idleMenu();
    }
    Serial.println("LORENZ_FACE_PICKER timeout=1");
}

void LorenzWatchy::snapshot() {
    GFXcanvas1 canvas(200,200); if (!canvas.getBuffer()) return;
    ConnectivityStatus connections{}; connections.lastSync=DataService::lastSync();
    const uint32_t at=renderedAt?renderedAt:time(nullptr);
    Scene::face(canvas,trace,data,static_cast<FacePage>(page),at,batteryCache,digitalRead(USB_DET_PIN)==HIGH,connections);
    uint32_t hash=2166136261u;
    for (unsigned i=0;i<5000;++i) hash=(hash^canvas.getBuffer()[i])*16777619u;
    Serial.printf("LORENZ_FACE_BITMAP kind=%u page=%u epoch=%lu hash=%lu data=",DataService::displayOptions().face,page,
        static_cast<unsigned long>(at),static_cast<unsigned long>(hash));
    for (unsigned i=0;i<5000;++i) Serial.printf("%02x",canvas.getBuffer()[i]);
    Serial.println(); Serial.flush();
}

void LorenzWatchy::setAutoClean(uint16_t seconds) {
    if (!validCleanInterval(seconds)) return;
    DisplayOptions options=DataService::displayOptions(); options.autoCleanSeconds=seconds;
    DataService::saveDisplayOptions(options);
    cleanTimer.reset(esp_rtc_get_time_us());
    Preferences store;
    const bool opened=store.begin("lorenz",true);
    const bool persisted=opened&&store.getUShort("cleanSeconds",UINT16_MAX)==seconds;
    if (opened) store.end();
    Serial.printf("LORENZ_AUTO_CLEAN seconds=%u persisted=%d rtc_us=%llu\n",seconds,persisted,
        static_cast<unsigned long long>(cleanTimer.lastCleanUs));
}

void LorenzWatchy::checkAutoClean() {
    const DisplayOptions original=DataService::displayOptions();
    const uint8_t originalMenu=selectedMenu;
    bool pass=true;
    setAutoClean(0); selectedMenu=AUTO_CLEAN_MENU; guiState=MAIN_MENU_STATE;
    for (uint16_t expected:{60,120,180,0}) {
        applyButtons(MENU_BTN_MASK);
        Preferences store;
        const bool opened=store.begin("lorenz",true);
        pass=pass&&DataService::displayOptions().autoCleanSeconds==expected&&opened&&store.getUShort("cleanSeconds",UINT16_MAX)==expected;
        if (opened) store.end();
        Serial.printf("LORENZ_AUTO_CLEAN_MENU seconds=%u passed=%d\n",expected,pass);
    }
    setAutoClean(original.autoCleanSeconds); selectedMenu=originalMenu; guiState=WATCHFACE_STATE;
    Serial.printf("LORENZ_AUTO_CLEAN_MENU_TEST passed=%d restored=%u\n",pass,original.autoCleanSeconds);
}

void LorenzWatchy::checkFeatures() {
    if (!usbDiagnostics) return;
    GFXcanvas1 canvas(200,200);
    if (!canvas.getBuffer()) { Serial.println("LORENZ_FEATURES clock_pixels=0 stars_pixels=0"); return; }
    LorenzTrace sample=trace;
    ConnectivityStatus connections{};
    BatteryReading battery{}; battery.valid=true; battery.volts=4.12;
    uint32_t clockHashes[2]{},starHashes[2]{};
    const uint32_t base=time(nullptr)/60*60+9;
    for (unsigned frame=0;frame<2;++frame) {
        Scene::face(canvas,sample,data,TIME_PAGE,base+frame,battery,true,connections);
        clockHashes[frame]=starHashes[frame]=2166136261u;
        for (int y=0;y<200;++y) for (int x=0;x<200;++x) {
            if (y>=148&&y<184) clockHashes[frame]=(clockHashes[frame]^canvas.getPixel(x,y))*16777619u;
            if (y<143) starHashes[frame]=(starHashes[frame]^canvas.getPixel(x,y))*16777619u;
        }
        Serial.printf("LORENZ_BITMAP view=time frame=%u data=",frame);
        for (unsigned i=0;i<5000;++i) Serial.printf("%02x",canvas.getBuffer()[i]);
        Serial.println(); Serial.flush();
        ++sample.frame;
    }
    Serial.printf("LORENZ_FEATURES clock_pixels=%d stars_pixels=%d wifi_model=%d scheduling=%d\n",
        clockHashes[0]!=clockHashes[1],starHashes[0]!=starHashes[1],wifiHistorySelfTest(),animationSelfTest());
}

void LorenzWatchy::menu(bool partial) {
    const String labels[MENU_ITEMS]={String("Face: ")+watchFaceName(DataService::displayOptions().face),"Choose city (phone)","Sync saved city",
        String("Lorenz flow: ")+(data.options.flowSeconds?String(data.options.flowSeconds)+" seconds":"Static"),
        String("Clock seconds: ")+(DataService::displayOptions().seconds?"On":"Off")+" (Lorenz)",
        String("Lorenz stars: ")+(DataService::displayOptions().twinkle?"Twinkle":"Static"),
        String("Prayer method: ")+DataService::methodName(data.options.method),
        String("Asr: ")+(data.options.school?"Hanafi":"Standard"),
        String("Auto location: ")+(data.options.autoLocation?"On":"Off"),
        "Find city by IP","Saved Wi-Fi networks","Wi-Fi setup (browser)","Clean screen",
        String("Auto clean: ")+(DataService::displayOptions().autoCleanSeconds?String(DataService::displayOptions().autoCleanSeconds)+" seconds":"Manual"),"Calibrate full battery",
        String("Day starts: ")+String(DataService::displayOptions().wakeHour)+":00",String("Day ends: ")+String(DataService::displayOptions().sleepHour)+":00","About"};
    display.fillScreen(0); display.setTextColor(0xffff);
    Scene::center(display,String("SETTINGS ")+String(selectedMenu+1)+"/"+MENU_ITEMS,18,&FreeSans9pt7b);
    display.setFont(nullptr); display.setTextWrap(false);
    const unsigned first=selectedMenu<MENU_ROWS?0:selectedMenu-MENU_ROWS+1;
    for (unsigned row=0;row<MENU_ROWS&&first+row<MENU_ITEMS;++row) {
        const unsigned i=first+row;
        const int y=35+row*17;
        if (i==selectedMenu) display.drawRoundRect(5,y-3,190,14,2,0xffff);
        display.setCursor(10,y); display.print(labels[i]); display.setTextColor(0xffff);
    }
    Scene::center(display,"Menu: select   Back: exit",189);
    const bool scheduled=cleanTimer.due(esp_rtc_get_time_us(),DataService::displayOptions().autoCleanSeconds);
    const bool full=present(display,partial&&!scheduled,SETTINGS_SCREEN,scheduled?"auto":nullptr);
    guiState=MAIN_MENU_STATE; alreadyInMenu=false;
    Serial.printf("LORENZ_MENU selected=%u refresh=%s selector=white-outline\n",selectedMenu,full?"full":"partial");
    Serial.flush();
}

void LorenzWatchy::executeMenu() {
    switch(selectedMenu) {
        case 0:chooseFace(); break;
        case 1:manualPortal(); break;
        case 2:synchronize(false); break;
        case 3: {
            for (size_t i=0;i<sizeof(FLOWS);++i) if (FLOWS[i]==data.options.flowSeconds) { data.options.flowSeconds=FLOWS[(i+1)%sizeof(FLOWS)]; break; }
            traceUpdatedAt=0; DataService::save(data); break;
        }
        case 4: { DisplayOptions options=DataService::displayOptions(); options.seconds=!options.seconds; DataService::saveDisplayOptions(options); break; }
        case 5: { DisplayOptions options=DataService::displayOptions(); options.twinkle=!options.twinkle; DataService::saveDisplayOptions(options); break; }
        case 6: {
            for (size_t i=0;i<sizeof(METHODS);++i) if (METHODS[i]==data.options.method) { data.options.method=METHODS[(i+1)%sizeof(METHODS)]; break; }
            DataService::save(data); synchronize(false); break;
        }
        case 7:data.options.school^=1; DataService::save(data); synchronize(false); break;
        case 8:
            data.options.autoLocation=!data.options.autoLocation;
            DataService::save(data);
            if (data.options.autoLocation) synchronize(true);
            break;
        case 9:synchronize(true); break;
        case 10:chooseWifi(); break;
        case 11:wifiPortal(); data.lastAttempt=0; break;
        case 12: {
            present(display,false,SETTINGS_SCREEN,"manual"); break;
        }
        case 13:setAutoClean(nextCleanInterval(DataService::displayOptions().autoCleanSeconds)); break;
        case 14:calibrateBattery(); break;
        case 15: { DisplayOptions options=DataService::displayOptions(); do { options.wakeHour=(options.wakeHour+1)%24; } while(options.wakeHour==options.sleepHour); DataService::saveDisplayOptions(options); break; }
        case 16: { DisplayOptions options=DataService::displayOptions(); do { options.sleepHour=(options.sleepHour+1)%24; } while(options.sleepHour==options.wakeHour); DataService::saveDisplayOptions(options); break; }
        case 17: {
            Scene::message(display,"LORENZ WATCHY", "Watchy v3\nUp / Down: change view\n1/2/5/10/15/30s or Static\nClock seconds / twinkling\n3 saved Wi-Fi networks\nAladhan / Open-Meteo\nBattery % is estimated");
            present(display,true,NOTICE_SCREEN); delay(3500); break;
        }
    }
}

void LorenzWatchy::calibrateBattery() {
    if (digitalRead(USB_DET_PIN)==HIGH) {
        Scene::message(display,"FULL CALIBRATION","Fully charge first. Unplug USB, wait 2 minutes, then return here to set the full battery level.");
        present(display,true,NOTICE_SCREEN); delay(3000); return;
    }
    Scene::message(display,"SET FULL BATTERY?","Only after fully charging, unplugging USB and waiting 2 minutes.\n\nMenu: save as 100%\nBack: cancel");
    present(display,true,NOTICE_SCREEN); releaseButtons();
    const uint32_t started=millis();
    while (millis()-started<30000) {
        const uint64_t key=pressedButtons();
        if (key&BACK_BTN_MASK) { releaseButtons(); return; }
        if (key&MENU_BTN_MASK) {
            releaseButtons();
            const bool usb=digitalRead(USB_DET_PIN)==HIGH;
            display.epd2.powerOff(); delay(40);
            batteryCache=BatterySampler::read(false); batteryMeasuredAt=time(nullptr); batteryUsb=usb;
            batterySampleTick=static_cast<uint32_t>(esp_rtc_get_time_us()/1000000ULL); batteryAttemptTick=batterySampleTick;
            BatteryGauge::update(batteryCache,usb,batteryMeasuredAt);
            const bool saved=BatteryGauge::calibrateFull(batteryCache,usb,batteryMeasuredAt);
            if (saved) { batteryCache.estimatedPercent=100; batteryCache.estimateValid=true; }
            Scene::message(display,saved?"FULL LEVEL SAVED":"NOT READY",saved?"This battery voltage is now the 100% reference.":"Unplug USB and wait 2 minutes. Only calibrate after fully charging.");
            present(display,true,NOTICE_SCREEN); delay(2500); return;
        }
        idleMenu();
    }
}

void LorenzWatchy::handleButtonPress() {
    const uint64_t key=esp_sleep_get_ext1_wakeup_status();
    applyButtons(key);
}

void LorenzWatchy::applyButtons(uint64_t key) {
    for (int pin:{MENU_BTN_PIN,BACK_BTN_PIN,UP_BTN_PIN,DOWN_BTN_PIN}) pinMode(pin,INPUT_PULLUP);
    releaseButtons();
    if (guiState==MAIN_MENU_STATE) {
        if (key&BACK_BTN_MASK) { showWatchFace(true); return; }
        if (key&UP_BTN_MASK) selectedMenu=(selectedMenu+MENU_ITEMS-1)%MENU_ITEMS;
        else if (key&DOWN_BTN_MASK) selectedMenu=(selectedMenu+1)%MENU_ITEMS;
        else if (key&MENU_BTN_MASK) executeMenu();
        menu(true);
    } else {
        if (key&MENU_BTN_MASK) { menu(true); return; }
        if (key&UP_BTN_MASK) page=(page+PAGE_COUNT-1)%PAGE_COUNT;
        else if (key&DOWN_BTN_MASK) page=(page+1)%PAGE_COUNT;
        else if (key&BACK_BTN_MASK) page=TIME_PAGE;
        showWatchFace(true);
    }
}

void LorenzWatchy::manualPortal() {
    AwakeDisplay awake(display.epd2);
    if (!WifiHistory::connect()) {
        WiFi.mode(WIFI_OFF);
        if (!wifiPortal()) return;
        if (!WifiHistory::connect()) {
            Scene::message(display,"WI-FI NEEDED","Reconnect to Wi-Fi, then choose your city in Settings.");
            present(display,true,NOTICE_SCREEN); delay(2500); WiFi.mode(WIFI_OFF); return;
        }
    }
    WiFi.mode(WIFI_AP_STA);
    char password[12]; snprintf(password,sizeof(password),"%08lu",static_cast<unsigned long>(esp_random()%100000000));
    if (!WiFi.softAP("Lorenz Watchy",password)) {
        Scene::message(display,"SETUP FAILED","Could not open city setup. Reopen Choose city to retry.");
        present(display,true,NOTICE_SCREEN); delay(2000); WiFi.mode(WIFI_OFF); return;
    }
    WebServer server(80);
    bool saved=false;
    String query, region, country(data.location.country), feedback;
    std::vector<CityChoice> choices;
    const auto authorized=[&]() { if (server.authenticate("watchy",password)) return true; server.requestAuthentication(); return false; };
    const auto html=[&]() {
        String page = F("<!doctype html><html lang=en><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'><title>Watchy city setup</title><style>body{font:17px system-ui;max-width:32rem;margin:1rem auto;padding:1rem}input,button{font:inherit;width:100%;box-sizing:border-box;padding:.6rem;margin:.3rem 0 1rem}button{text-align:left}</style><h1>Choose your city</h1>");
        if (feedback.length()) page += "<p>" + htmlEscape(feedback) + "</p>";
        if (!choices.empty()) {
            page += F("<form method=post action=/save>");
            for (const CityChoice &choice : choices) {
                const Location &loc = choice.location;
                String label(loc.city);
                if (choice.district[0]) label += String(", ") + choice.district;
                if (loc.region[0]) label += String(", ") + loc.region;
                label += String(", ") + loc.country;
                page += "<button name=id value='" + String(choice.id) + "'>" + htmlEscape(label) +
                        "<br><small>" + String(loc.latitude,3) + ", " + String(loc.longitude,3) + "</small></button>";
            }
            page += F("</form>");
        }
        page += "<form method=post action=/search><label>City or postal code<input name=city maxlength=80 required value='" + htmlEscape(query) +
                "'></label><label>Country code (two letters)<input name=country minlength=2 maxlength=2 required value='" + htmlEscape(country) +
                "'></label><label>Full region or state (optional)<input name=region maxlength=80 value='" + htmlEscape(region) +
                "'></label><button>Search</button></form></html>";
        return page;
    };
    server.on("/",HTTP_GET,[&]() { if (authorized()) server.send(200,"text/html",html()); });
    server.on("/search",HTTP_POST,[&]() {
        if (!authorized()) return;
        query=server.arg("city"); region=server.arg("region"); country=server.arg("country");
        DataService::findCities(query, region, country, choices, feedback);
        server.send(200,"text/html; charset=utf-8",html());
    });
    server.on("/save",HTTP_POST,[&]() {
        if (!authorized()) return;
        const String chosenId = server.arg("id");
        for (const CityChoice &choice : choices) {
            if (chosenId != String(choice.id)) continue;
            saved = DataService::chooseCity(data, choice.location);
            if (saved) {
                server.send(200,"text/html; charset=utf-8","<h1>City saved</h1><p>" + htmlEscape(choice.location.city) +
                            "</p><p>Return to the watch while it syncs weather and prayer times.</p>");
            } else {
                feedback="Could not save to the watch. Try again.";
                server.send(500,"text/html; charset=utf-8",html());
            }
            return;
        }
        feedback="Search again and select a city from the results.";
        server.send(400,"text/html; charset=utf-8",html());
    });
    server.begin();
    String instructions=String("Join Wi-Fi: Lorenz Watchy\nPassword: ")+password+"\nOpen: 192.168.4.1\nLogin: watchy\nUse the same password\nBack cancels. Expires in 3m.";
    Scene::message(display,"MANUAL LOCATION",instructions.c_str()); present(display,true,NOTICE_SCREEN);
    const uint32_t start=millis();
    while (!saved&&millis()-start<180000&&digitalRead(BACK_BTN_PIN)!=LOW) { server.handleClient(); delay(15); }
    server.stop(); WiFi.softAPdisconnect(true); WiFi.mode(WIFI_OFF); btStop();
    if (saved) synchronize(false);
}

bool LorenzWatchy::wifiPortal() {
    AwakeDisplay awake(display.epd2);
    WiFiManager manager;
    manager.setDebugOutput(false);
    manager.setConfigPortalBlocking(false);
    manager.setConfigPortalTimeout(180);
    manager.setConnectTimeout(15);
    char password[12]; snprintf(password,sizeof(password),"%08lu",static_cast<unsigned long>(esp_random()%100000000));
    manager.setAPCallback([&](WiFiManager *) {
        const String instructions=String("Join: Lorenz Watchy\nPassword: ")+password+"\nOpen: 192.168.4.1\nChoose Wi-Fi and save.\nBack cancels. Expires in 3m.\nKeeps 3 connected networks.";
        Scene::message(display,"WI-FI SETUP",instructions.c_str()); present(display,true,NOTICE_SCREEN);
    });
    // Opening the browser portal must not erase the existing network or list.
    manager.startConfigPortal("Lorenz Watchy",password);
    if (!manager.getConfigPortalActive()) {
        Scene::message(display,"SETUP FAILED","Could not open the Wi-Fi setup portal. Saved networks are kept.");
        present(display,true,NOTICE_SCREEN); delay(2000); WiFi.mode(WIFI_OFF); return false;
    }
    releaseButtons();
    bool connected=false;
    const uint32_t started=millis();
    while (millis()-started<180000&&digitalRead(BACK_BTN_PIN)!=LOW) {
        if (manager.process()) { connected=WiFi.status()==WL_CONNECTED; break; }
        delay(15);
    }
    if (connected) { WifiHistory::rememberCurrent(); WifiHistory::select(0); }
    if (manager.getConfigPortalActive()) manager.stopConfigPortal();
    Scene::message(display,connected?"WI-FI SAVED":"SETUP CLOSED",connected?"The connected network is now in Saved Wi-Fi. Existing networks are kept.":"Saved networks are kept. Use Saved Wi-Fi to select one.");
    present(display,true,NOTICE_SCREEN); delay(1500);
    WiFi.mode(WIFI_OFF); btStop();
    return connected;
}

void LorenzWatchy::chooseWifi() {
    AwakeDisplay awake(display.epd2);
    const uint8_t choices=WifiHistory::count()+1;
    uint8_t selected=0;
    const auto draw=[&](bool partial) {
        display.fillScreen(0); display.setTextColor(0xffff);
        Scene::center(display,"SAVED WI-FI",29,&FreeSans9pt7b);
        Scene::center(display,"Last 3 connected networks",49);
        if (!WifiHistory::count()) Scene::center(display,"No saved networks yet",79);
        display.setFont(nullptr);
        for (unsigned i=0;i<choices;++i) {
            const int y=99+i*22;
            if (i==selected) display.drawRoundRect(5,y-4,190,17,2,0xffff);
            const String label=i<WifiHistory::count()?String(WifiHistory::preferred(i)?"* ":"")+WifiHistory::name(i):String("Add Wi-Fi (browser)");
            Scene::center(display,label,y);
        }
        Scene::center(display,"Menu: connect   Back: exit",190);
        present(display,partial,WIFI_SCREEN);
    };
    releaseButtons(); draw(true);
    uint32_t touched=millis();
    while (millis()-touched<60000) {
        const uint64_t key=pressedButtons();
        if (!key) { idleMenu(); continue; }
        delay(20); releaseButtons(); touched=millis();
        if (key&BACK_BTN_MASK) break;
        if (key&UP_BTN_MASK) selected=(selected+choices-1)%choices;
        else if (key&DOWN_BTN_MASK) selected=(selected+1)%choices;
        else if (key&MENU_BTN_MASK) {
            if (selected==WifiHistory::count()) wifiPortal();
            else {
                const String label=WifiHistory::name(selected);
                Scene::message(display,"CONNECTING",label.c_str()); present(display,true,NOTICE_SCREEN);
                if (WifiHistory::select(selected)) synchronize(false);
                else { Scene::message(display,"WI-FI FAILED","Could not connect to that saved network. Check its signal or password using browser setup."); present(display,true,NOTICE_SCREEN); delay(2500); }
                WiFi.mode(WIFI_OFF); btStop();
            }
            break;
        }
        draw(true);
    }
}

unsigned LorenzWatchy::refreshPeriod() const {
    if (page==TIME_PAGE&&DataService::displayOptions().face!=LORENZ_FACE) return 1;
    return facePeriod(data.options.flowSeconds,DataService::displayOptions().seconds,page==TIME_PAGE);
}

void LorenzWatchy::deepSleep() {
    for (int pin:{MENU_BTN_PIN,BACK_BTN_PIN,UP_BTN_PIN,DOWN_BTN_PIN}) {
        rtc_gpio_hold_dis(static_cast<gpio_num_t>(pin));
        rtc_gpio_deinit(static_cast<gpio_num_t>(pin)); pinMode(pin,INPUT_PULLUP);
    }
    pinMode(USB_DET_PIN,INPUT);
    releaseButtons();
    rtc_clk_32k_enable(true);
    bool diagnosticWindow=inspectUsb&&digitalRead(USB_DET_PIN)==HIGH;
    inspectUsb=false;
    const uint32_t diagnosticStarted=millis();
    while (guiState==WATCHFACE_STATE&&(refreshPeriod()==1||diagnosticWindow)) {
        if (diagnosticWindow&&millis()-diagnosticStarted>=90000) { diagnosticWindow=false; usbDiagnostics=false; }
        if (refreshPeriod()!=1&&!diagnosticWindow) break;
        timeval current{}; gettimeofday(&current,nullptr);
        const unsigned period=refreshPeriod();
        const uint64_t target=(static_cast<uint64_t>(current.tv_sec)/period+1)*period*1000000ULL;
        if (digitalRead(USB_DET_PIN)==HIGH) {
            // While charging, retain USB and handle buttons without rebooting
            // the processor between one-second display frames.
            while (!pressedButtons()&&digitalRead(USB_DET_PIN)==HIGH) {
                usbCommand();
                gettimeofday(&current,nullptr);
                if (static_cast<uint64_t>(current.tv_sec)*1000000ULL+current.tv_usec>=target) break;
                delay(5);
            }
        } else {
            diagnosticWindow=false; usbDiagnostics=false;
            // Keep controller RAM between one-second frames. Power down the
            // panel drive voltages without hibernating/resetting its state.
            display.epd2.powerOff(); RTC.clearAlarm();
            Serial.flush();
            // An early or rejected sleep is not a new animation tick. Resume
            // waiting for the same deadline unless a real input arrives.
            while (!pressedButtons()&&digitalRead(USB_DET_PIN)==LOW) {
                gettimeofday(&current,nullptr);
                const uint64_t epoch=static_cast<uint64_t>(current.tv_sec)*1000000ULL+current.tv_usec;
                if (epoch>=target) break;
                const esp_err_t result=sleepForInput(target-epoch);
                if (result!=ESP_OK) delay(5);
                gettimeofday(&current,nullptr);
                const uint64_t awakened=static_cast<uint64_t>(current.tv_sec)*1000000ULL+current.tv_usec;
                if (awakened<target&&!pressedButtons()&&digitalRead(USB_DET_PIN)==LOW) ++energy.earlyWakes;
            }
        }
        const uint64_t key=pressedButtons();
        if (key) applyButtons(key);
        else showWatchFace(true);
    }
    usbDiagnostics=false;
    display.hibernate(); RTC.clearAlarm();
    pinMode(USB_DET_PIN,INPUT);
    const bool plugged=digitalRead(USB_DET_PIN)==HIGH;
    esp_sleep_enable_ext0_wakeup(static_cast<gpio_num_t>(USB_DET_PIN),plugged?LOW:HIGH);
    rtc_gpio_set_direction(static_cast<gpio_num_t>(USB_DET_PIN),RTC_GPIO_MODE_INPUT_ONLY);
    rtc_gpio_pullup_en(static_cast<gpio_num_t>(USB_DET_PIN));
    esp_sleep_enable_ext1_wakeup(BTN_PIN_MASK,ESP_EXT1_WAKEUP_ANY_LOW);
    rtc_gpio_set_direction(static_cast<gpio_num_t>(UP_BTN_PIN),RTC_GPIO_MODE_INPUT_ONLY);
    rtc_gpio_pullup_en(static_cast<gpio_num_t>(UP_BTN_PIN)); rtc_clk_32k_enable(true);
    timeval now{}; gettimeofday(&now,nullptr);
    const unsigned period=guiState==MAIN_MENU_STATE?30:refreshPeriod();
    uint64_t until=(period-(now.tv_sec%period))*1000000ULL-now.tv_usec;
    const uint64_t cleanWait=cleanTimer.remaining(esp_rtc_get_time_us(),DataService::displayOptions().autoCleanSeconds);
    if (cleanWait<until) until=cleanWait;
    esp_sleep_enable_timer_wakeup(until<100000?100000:until);
    Serial.flush(); esp_deep_sleep_start();
}

bool LorenzWatchy::selfTest() {
    uint32_t before,after;
    bool pass=parsePrayerIso("2030-01-01T05:30:00+05:30",before)&&before==1893456000;
    pass=pass&&parsePrayerIso("2029-12-31T21:00:00-03:00",after)&&after==before;
    pass=pass&&!parsePrayerIso("2030-02-30T12:00:00+00:00",after);
    SavedData example{}; example.options.method=example.prayerMethod=2;
    example.dayCount=2; example.days[0].salah[4]=1000; example.days[1].salah[0]=2000;
    const NextSalah rollover=nextSalah(example,1000);
    pass=pass&&rollover.valid&&rollover.index==0&&rollover.at==2000;
    pass=pass&&!nextSalah(example,2000).valid;
    example.options.school=1; pass=pass&&!nextSalah(example,1000).valid;
    LorenzTrace test{}; initializeTrace(test);
    pass=pass&&isfinite(test.x)&&isfinite(test.y)&&isfinite(test.z);
    const MoonPhase newMoon=moonPhase(947182500), fullMoon=moonPhase(948436920);
    pass=pass&&newMoon.fraction<0.1&&fullMoon.fraction>0.9;
    const bool estimateOk=batteryEstimateSelfTest();
    Serial.printf("LORENZ_BATTERY_ESTIMATE_TEST passed=%d\n",estimateOk);
    Serial.printf("LORENZ_BATTERY_STABILITY_TEST passed=%d model=3 transitions=continuous clock=rtc median=5\n",estimateOk);
    const bool cleanOk=screenCleanSelfTest();
    Serial.printf("LORENZ_SCREEN_TIMER_TEST passed=%d intervals=0,60,120,180\n",cleanOk);
    const bool facesOk=FaceGallery::selfTest();
    Serial.printf("LORENZ_GALLERY_MATH_TEST passed=%d faces=%u gears=mesh-ratio-phase random_walk=bounded flock=local-rules\n",facesOk,WATCH_FACE_COUNT);
    return pass&&batteryCurveSelfTest()&&estimateOk&&animationSelfTest()&&wifiHistorySelfTest()&&cleanOk&&facesOk;
}
