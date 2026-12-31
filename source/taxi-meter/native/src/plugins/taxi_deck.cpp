// TaxiMeter: a Korean-style taxi fare meter on the head unit (joke app, read-only).
// v1.8.6: the speed and the engine speed come from the HMI itself (its Car Data Service, CDS: driving.speedActual and
// engine.RPMSpeed), checked against the DME's on a drive in the car. The worker that asked the DME over the
// diagnostic link until then is gone (git history, 1.8.5_Test), nothing is asked of the car any more. The six buttons (late
// night / out of city / sports+ / discount / ride / reset and start) are selectable screen buttons that raise raActions 41..45 and 67. All
// fare logic lives in taxi_meter.c, which has host tests.
// OPTIONS > 설정 (state 101): "드라이브 모드 연동" (v1.8.5: the drive mode from the HMI itself, driving.mode35up of its
// Car Data Service, see cdsSubscribe; v1.7.0 asked MOST for it; the SPORT family switches sports+ on, other modes off, see applySportLink; while linked the sports+ button
// only marks the log, see markTap), "로그를 USB에 복사" (taxi_log.c: the last 3 starts' logs) and
// "USB에서 업데이트 설치" (taxi_update.c, on a thread of its own; the user restarts iDrive afterwards).
// "유상 운송 금지 안내" (v1.8.1) opens state 111, one picture; the HMI does that by itself (hmiAction 68).
// v1.8.0: the ride is kept in TAXI_DATA_DIR/ride (saveRide) and comes back, ended, at the next start; 운행 시작 goes on
// from it and the 리셋 후 시작 button (raAction 67, only while the ride is ended; v1.9.0: it starts, too) starts over at 4,800 won.
// v1.9.0 "할증 자동" (on unless unticked): 심야 by the clock, 시외 by the city the car is in (navigation.GPSPosition of the
// CDS and the map in taxi_city.c) against the one the ride began in. See taxi_auto_step. No position is ever logged.
#include "plugin_factory.h"
#include "taxi_meter.h"
#include "taxi_log.h"
#include "taxi_update.h"
#include "taxi_time.h"
#include "taxi_city.h"
#include <dlfcn.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

namespace {
const unsigned kTaxiPoll = 0x54415849u;   // "TAXI"
// Read-only plugin folder (where the IDEmu emulator, and a factory-style install, put plugins).
const char kPluginDirRo[] = "/opt/hmi/ID5/data/ro/Plugins/TaxiMeter";
#ifndef TAXI_VERSION
#define TAXI_VERSION "?"
#endif
static const char kReleaseLabel[] = "_build by burrow";   // after the version on the settings page
const char kPrefSportLink[] = "sport_link";
const char kPrefAutoOff[] = "surcharge_auto_off";           // v1.9.0: there only when 할증 자동 is unticked
const time_t kClockSet = 1767225600;                         // 2026-01-01: an earlier clock has not been set yet
const char kRideFile[] = "ride";                              // v1.8.0: the saved ride (taxi_ride_format)
const uint64_t kStatusHoldMs = 10000;                        // a message on the settings page stays this long
// CDS calls only when a value changes. A running engine's speed changes about ten times a second (the car's log), so with neither
// value moving for this long while the car drives, the HMI has stopped telling. Standing or engine off, silence is normal.
// The page slides away when it is left: the preview's picture comes back only after that, or it shows in between (the owner saw
// it on DDU, 2026-12-28; the same time as there).
const uint64_t kCoverMs = 700;
const uint64_t kNoSpeedMs = 5000;                             // no speed this long after opening is logged
const uint64_t kCdsSilentMs = 5000;
const uint64_t kCdsSilentNoRpmMs = 30000;                    // without the engine speed: a steady speed alone may stay the same
const uint64_t kBackgroundLimitMs = 3ull * 60 * 60 * 1000;   // a ride left running with the screen closed stops after 3 h
const unsigned kTickMs = 5000;            // the copy checkbox shows its tick this long, as in CarPlay Advanced
const char kPluginsDir[] = "/var/opt/hmi/data/ID5/Plugins";
const char kPluginDir[] = "/var/opt/hmi/data/ID5/Plugins/TaxiMeter";
const char kBackupsDir[] = "/var/opt/hmi/data/ID5/PluginBackups";
const uint64_t kMarkGroupMs = 1500;        // v1.7.0: taps of the sports+ button this close together are one mark
const uint64_t kBlinkMs = 300;             // each tap flips the sports+ button image this long

// One update at a time. File-level, not a member: the thread may outlive a plugin instance at an HMI shutdown.
struct UpdateJob {
    volatile int state;                   // 0 idle, 1 running, 2 finished (result below)
    taxi_update_result result;
    char version[32];
    char detail[256];
};
UpdateJob g_update;

// v1.8.5: the drive mode from the HMI's Car Data Service (CDS), as HUD Advanced (cpa-refine/src/cpm.cpp) does on this car: a
// plugin registers a property once and the HMI calls it with the value at once and at every change. Nothing is asked on the
// car's networks. The call comes on the HMI's own shared thread: it only keeps the number, no file, no log line there.
// File-level, not members: there is no way known to take the registration back, so the call may outlive a plugin instance.
const char kCdsMode[] = "driving.mode35up";
volatile int g_cds_mode = -1;             // the last value (CF0's numbers), -1: none
volatile unsigned g_cds_count;            // how many came
const void* g_cds_owner;                  // the plugin instance that is registered
typedef bmw::Delegate<bool, const bmw::BasicString<unsigned short>&> CdsDelegate;
typedef void (*CdsAdd)(bmw::PluginApp*, bmw::BasicString<char>&, unsigned, const CdsDelegate&);

bool cdsChanged(void*, const bmw::BasicString<unsigned short>& value) {
    const unsigned short* text = *reinterpret_cast<const unsigned short* const*>(&value);   // its only member
    g_cds_mode = taxi_cds_mode(text);
    __sync_synchronize();
    g_cds_count = g_cds_count + 1;
    return true;
}
// The speed (km/h) and the engine speed, the same way. The car gives {"speedActual":32} and {"RPMSpeed":1251}.
struct CdsSignal {
    const char* name;
    volatile long tenths;                 // -1: none
    volatile unsigned count;
    char raw[72];                         // the first value as it came, for the log
    volatile int have_raw;
};
enum { CDS_SPEED = 0, CDS_RPM = 1, CDS_SIGNALS = 2 };
CdsSignal g_signal[CDS_SIGNALS] = {{"driving.speedActual", -1, 0, {0}, 0}, {"engine.RPMSpeed", -1, 0, {0}, 0}};
const void* g_signal_owner;

bool cdsSignal(void* obj, const bmw::BasicString<unsigned short>& value) {     // the HMI's shared thread, as cdsChanged
    CdsSignal* c = static_cast<CdsSignal*>(obj);
    const unsigned short* text = *reinterpret_cast<const unsigned short* const*>(&value);
    c->tenths = taxi_cds_tenths(text);
    if (!c->have_raw && text) {
        unsigned i = 0;
        for (; text[i] && i + 1 < sizeof c->raw; ++i) c->raw[i] = text[i] >= 32 && text[i] < 127 ? static_cast<char>(text[i]) : '?';
        c->raw[i] = 0;
        __sync_synchronize();
        c->have_raw = 1;
    }
    __sync_synchronize();
    c->count = c->count + 1;
    return true;
}
// v1.9.0: the position, the same way, while 할증 자동 is on.
const char kCdsPosition[] = "navigation.GPSPosition";
volatile int g_lat, g_lon, g_pos_ok;
volatile unsigned g_pos_seq;              // odd while the call below writes
const void* g_pos_owner;

bool cdsPosition(void*, const bmw::BasicString<unsigned short>& value) {       // the HMI's shared thread, as cdsChanged
    const unsigned short* text = *reinterpret_cast<const unsigned short* const*>(&value);
    int lat = 0, lon = 0;
    const int ok = taxi_cds_position(text, &lat, &lon);
    g_pos_seq = g_pos_seq + 1;
    __sync_synchronize();
    g_lat = lat; g_lon = lon; g_pos_ok = ok;
    __sync_synchronize();
    g_pos_seq = g_pos_seq + 1;
    return true;
}
// Looked up at run time: a firmware without it only leaves a log line, the plugin still loads.
CdsAdd cdsAdd() {
    void* f = dlsym(RTLD_DEFAULT,
        "_ZN3bmw9PluginApp33cdsAddPropertyChangedEventHandlerERNS_11BasicStringIcEEjRKNS_8DelegateIbRKNS1_ItEEvvvEE");
    return reinterpret_cast<CdsAdd>(f);
}

void* updateThread(void*) {
    taxi_update_paths p;
    p.roots = 0; p.plugins = kPluginsDir; p.backups = kBackupsDir; p.data = TAXI_DATA_DIR; p.stamp = 0;
    g_update.result = taxi_update_from_usb(&p, g_update.version, sizeof g_update.version,
                                           g_update.detail, sizeof g_update.detail);
    __sync_synchronize();
    g_update.state = 2;
    return 0;
}
}

class TaxiDeck : public bmw::PluginApp {
    unsigned generation_;
    bool visible_;
    uint64_t opened_;
    int kph_, rpm_;                      // the values of now, -1: none
    unsigned heard_count_;               // how many values had come, and when that last changed
    uint64_t heard_ms_;
    int applied_mode_;                   // the driving mode last applied to sports+ (TAXI_MODE_UNKNOWN: the button decides)
    taxi_session session_;
    taxi_log log_;
    bool sport_link_;
    bool auto_on_;                       // v1.9.0: 할증 자동
    taxi_auto auto_;
    unsigned pos_seen_;                  // the g_pos_seq that city_ is from
    int city_;                           // 0: no position
    bool city_said_;                     // the first position was logged (only that there is one)
    bool was_live_;
    bool link_logged_up_;                 // v1.7.1: last link line written was "up"
    bool wait_noted_;                     // v1.8.2: no speed since the screen was opened: noted once
    uint64_t tick_until_;
    uint64_t hidden_since_;              // when the screen was closed during a ride (0: not in the background)
    bool background_stopped_;            // the 3 h limit was reached: paused until the screen is opened again
    uint64_t status_until_;              // the message on the settings page is cleared then (0: stays)
    int logged_kph_, logged_rpm_state_, logged_gate_;   // v1.5 speed/rpm log: last values written (-2: none yet)
    unsigned mark_no_;                   // v1.7.0: marks since this start (#1, #2, ...)
    unsigned mark_taps_;                 // taps in the open mark (0: none open)
    uint64_t mark_last_;                 // the last tap
    uint64_t blink_until_;               // the sports+ button image is flipped until then
    int noted_mode_;                     // the last drive mode value logged as unseen (OTHER)
    bool signal_said_[CDS_SIGNALS];       // the first values were logged
    bool covered_;                       // the menu's preview: its picture is shown, the meter's own are blank
    uint64_t cover_at_;                  // the preview's picture comes back then (0: not waiting)
    bool cds_first_;                     // the first value from the HMI was logged
    uint64_t cds_from_;                  // the drive mode is registered from then on (1.5 s after the start, as HUD Advanced)
    bool ride_ready_;                    // v1.8.0: the saved ride was read; saves are allowed from now on
    bool ride_save_failed_;              // the last save failed (logged once)

    // The meter counts while its screen is open, and also with the screen closed while a ride is running
    // (운행 시작 ... 운행 중지), so the fare keeps going while the driver looks at the map. Not after the 3 h limit.
    bool active() const { return visible_ || (session_.meter.running && !background_stopped_); }
    char version_[32];

    void note(const char* level, const char* text) { taxi_log_line(&log_, level, text); }
    // The car's HMI reads strings sent at run time as Latin-1 (v1.4 showed Korean as mojibake on the car, fine in
    // IDEmu), so status lines are English ASCII; anything else is replaced by '?' as a last guard.
    // The settings page shows about 36 characters per line. v1.8.1: one line for messages (the hint line made room for
    // the notice button), empty at rest: a message goes after kStatusHoldMs, unless keep is set.
    void status(const char* text, bool keep = false) {
        setText(TAXI_TEXT_STATUS, text);
        status_until_ = text[0] && !keep ? taxi_mono_ms() + kStatusHoldMs : 0;
    }
    // 0: the car has not said it yet (right after the start): the button decides until then.
    bool modeKnown() const { return sport_link_ && g_cds_mode > 0; }
    // Once per instance, from the poll (the plugin's own thread), and only while the drive mode is linked.
    void cdsSubscribe(uint64_t now) {
        if (!sport_link_ || g_cds_owner == this || now < cds_from_) return;
        g_cds_owner = this;
        const CdsAdd add = cdsAdd();
        if (!add) { note("ERROR", "drive mode: this HMI has no CDS subscription; the sports+ button decides"); return; }
        bmw::BasicString<char> name(kCdsMode);
        CdsDelegate call;
        call.m_obj = 0;
        call.m_exec = &cdsChanged;
        add(this, name, 0u, call);
        note("INFO", "drive mode: registered (CDS driving.mode35up)");
    }
    // Whether the drive mode is linked or not: once per instance.
    void signalSubscribe(uint64_t now) {
        if (g_signal_owner == this || now < cds_from_) return;
        g_signal_owner = this;
        const CdsAdd add = cdsAdd();
        if (!add) { note("ERROR", "speed: this HMI has no CDS subscription: the meter cannot run"); return; }
        for (int i = 0; i < CDS_SIGNALS; ++i) {
            bmw::BasicString<char> name(g_signal[i].name);
            CdsDelegate call;
            call.m_obj = &g_signal[i];
            call.m_exec = &cdsSignal;
            add(this, name, 0u, call);
        }
        note("INFO", "speed: registered (CDS driving.speedActual, engine.RPMSpeed)");
    }
    void positionSubscribe(uint64_t now) {
        if (!auto_on_ || g_pos_owner == this || now < cds_from_) return;
        g_pos_owner = this;
        const CdsAdd add = cdsAdd();
        if (!add) { note("ERROR", "position: this HMI has no CDS subscription; the out-of-city button decides"); return; }
        bmw::BasicString<char> name(kCdsPosition);
        CdsDelegate call;
        call.m_obj = 0;
        call.m_exec = &cdsPosition;
        add(this, name, 0u, call);
        note("INFO", "position: registered (CDS navigation.GPSPosition)");
    }
    // v1.9.0: 심야 and 시외 by themselves. Every poll, but the map is asked only for a new position.
    void autoSurcharge(uint64_t now) {
        const unsigned seq = g_pos_seq;
        __sync_synchronize();
        if (seq != pos_seen_ && !(seq & 1u)) {
            const int lat = g_lat, lon = g_lon, ok = g_pos_ok;
            __sync_synchronize();
            if (g_pos_seq == seq) {
                pos_seen_ = seq;
                city_ = ok ? taxi_city_at(lat, lon) : 0;
                if (city_ && !city_said_) { city_said_ = true; note("INFO", "position: there, on the map"); }
            }
        }
        const time_t clock = time(0);
        struct tm kst;
        const int pct = clock >= kClockSet && taxi_kst(clock, &kst) ? taxi_late_pct(kst.tm_hour) : -1;
        const int home = session_.meter.home;
        const int did = taxi_auto_step(&auto_, &session_.meter, static_cast<double>(now) / 1000.0, auto_on_ ? 1 : 0, pct, city_);
        if (did & TAXI_AUTO_LATE) {
            char text[64];
            snprintf(text, sizeof text, "auto: late night %s (%d %%)", session_.meter.late ? "on" : "off", pct);
            note("INFO", text);
        }
        if (did & TAXI_AUTO_OUT) note("INFO", session_.meter.out ? "auto: out of the city the ride began in: on" : "auto: out of city off");
        if (home != session_.meter.home) note("INFO", "auto: the ride's city is set");
        if (did && visible_) redraw(false);
    }
    void readSignals(uint64_t now) {
        const long speed = g_signal[CDS_SPEED].tenths, rpm = g_signal[CDS_RPM].tenths;
        kph_ = speed < 0 ? -1 : static_cast<int>((speed + 5) / 10);
        rpm_ = rpm < 0 ? -1 : static_cast<int>(rpm / 10);
        const unsigned count = g_signal[CDS_SPEED].count + g_signal[CDS_RPM].count;
        if (count != heard_count_) { heard_count_ = count; heard_ms_ = now; }
        for (int i = 0; i < CDS_SIGNALS; ++i) {
            if (signal_said_[i] || !g_signal[i].have_raw) continue;
            signal_said_[i] = true;
            char text[128];
            snprintf(text, sizeof text, "speed: %s first = %s", g_signal[i].name, g_signal[i].raw);
            note("INFO", text);
        }
    }
    void cdsNote() {
        if (cds_first_ || !g_cds_count) return;
        cds_first_ = true;
        const int mode = g_cds_mode;
        char text[64];
        if (mode < 0) snprintf(text, sizeof text, "drive mode: the HMI gives no value");
        else snprintf(text, sizeof text, "drive mode: first value %d", mode);
        note(mode < 0 ? "WARN" : "INFO", text);
    }
    // v1.7.0: while the drive mode is linked the sports+ button only marks the log. Taps within kMarkGroupMs are
    // one mark ("x2" = the plus mode, "x3" = individual, by the user's own convention); each tap flips the button
    // image for kBlinkMs, no text on screen. The mark is written once the taps stop, with the signal values then.
    void markTap(uint64_t now) {
        if (!mark_taps_ || now - mark_last_ >= kMarkGroupMs) { ++mark_no_; mark_taps_ = 0; }
        ++mark_taps_;
        mark_last_ = now;
        blink_until_ = now + kBlinkMs;
        updateModel(TAXI_MODEL_BTN_SPORT, bmw::ImageID(session_.meter.sport ? TAXI_IMG_BTN_SPORT_OFF : TAXI_IMG_BTN_SPORT_ON));
    }
    void markTick(uint64_t now) {
        if (blink_until_ && now >= blink_until_) {
            blink_until_ = 0;
            updateModel(TAXI_MODEL_BTN_SPORT, bmw::ImageID(session_.meter.sport ? TAXI_IMG_BTN_SPORT_ON : TAXI_IMG_BTN_SPORT_OFF));
        }
        if (!mark_taps_ || now - mark_last_ < kMarkGroupMs) return;
        char text[96];
        const int value = g_cds_mode;
        snprintf(text, sizeof text, "MARK #%u x%u mode=%s (%d)", mark_no_, mark_taps_,
                 taxi_mode_name(taxi_mode_from_cf0(value)), value);
        mark_taps_ = 0;
        note("INFO", text);
    }
    void setText(unsigned model, const char* text) {
        char safe[200];
        unsigned i = 0;
        for (; text && text[i] && i + 1 < sizeof safe; ++i)
            safe[i] = (static_cast<unsigned char>(text[i]) < 0x80) ? text[i] : '?';
        safe[i] = 0;
        updateModel(model, bmw::BasicString<char>(safe));
    }

    // v1.8.0: writes the ride to TAXI_DATA_DIR/ride. Called when the car stops during a ride, when the fare goes up
    // while it stands, on every button and when the screen closes or the plugin ends; never while driving.
    // why: written to the log with the fare (0: not logged, for the waiting-time saves).
    void saveRide(const char* why) {
        if (!ride_ready_) return;            // before the saved ride is read nothing may overwrite it
        char text[TAXI_RIDE_TEXT_MAX];
        if (taxi_ride_format(&session_.meter, text, sizeof text) < 0) return;
        const bool ok = taxi_data_write(&log_, kRideFile, text) != 0;
        taxi_session_saved(&session_);
        if (!ok && !ride_save_failed_) note("ERROR", "could not save the ride: the fare is lost at power-off");
        else if (ok && ride_save_failed_) note("INFO", "ride saved again");
        else if (ok && why) {
            char line[96];
            snprintf(line, sizeof line, "ride saved (%s): %d won, %.2f km", why, session_.meter.fare_won,
                     session_.meter.dist_m / 1000.0);
            note("INFO", line);
        }
        ride_save_failed_ = !ok;
    }
    void restoreRide() {
        char text[TAXI_RIDE_TEXT_MAX];
        const int n = taxi_data_read(&log_, kRideFile, text, sizeof text);
        if (n >= 0 && taxi_ride_parse(&session_.meter, text)) {
            if (sport_link_) taxi_ride_forget_sport(&session_.meter);   // v1.8.3: the car's mode decides, once it is known
            char line[96];
            snprintf(line, sizeof line, "last ride restored: %d won, %.2f km (ride ended)", session_.meter.fare_won,
                     session_.meter.dist_m / 1000.0);
            note("INFO", line);
            taxi_session_saved(&session_);
        } else if (n >= 0) {
            note("WARN", "saved ride unreadable: starting at the base fare");
        }
        ride_ready_ = true;
    }

    // "드라이브 모드 연동": a change of the drive mode sets sports+ (the SPORT family on, every other mode off; a value
    // never seen on the car counts as off and is logged once). Unchecked, or while there is no signal, the button decides.
    void applySportLink() {
        const int value = g_cds_mode;
        const int mode = modeKnown() ? taxi_mode_from_cf0(value) : TAXI_MODE_UNKNOWN;
        if (taxi_mode_sport(mode) < 0) { applied_mode_ = TAXI_MODE_UNKNOWN; return; }
        if (mode == TAXI_MODE_OTHER && value != noted_mode_) {
            noted_mode_ = value;
            char text[96];
            snprintf(text, sizeof text, "drive mode value %d not known yet: sports+ off", value);
            note("WARN", text);
        }
        if (mode == applied_mode_) return;
        applied_mode_ = mode;
        const int on = taxi_mode_sport(mode);
        if (on != session_.meter.sport) taxi_set_sport(&session_.meter, on);
        char text[96];
        snprintf(text, sizeof text, "drive mode %s (%d): sports+ %s", taxi_mode_name(mode), value, on ? "on" : "off");
        note("INFO", text);
    }

    void shutdown() {
        visible_ = false;
        ++generation_;
    }
    void postPoll() {
        bmw::Parcel data;
        data.writeUInt32(kTaxiPoll);
        data.writeUInt32(generation_);
        post(bmw::Message(0x40000003u, data), visible_ ? 25u : 150u);
    }

    // Sends only the models whose image changed since the last call (everything when force is set).
    void redraw(bool force) {
        if (covered_) return;                 // the preview: only its picture; everything is sent when the page is opened
        unsigned models[TAXI_SLOTS], images[TAXI_SLOTS];
        int count = taxi_session_changes(&session_, force ? 1 : 0, models, images);
        for (int i = 0; i < count; ++i) updateModel(models[i], bmw::ImageID(images[i]));
    }

    bool silent(uint64_t now) const {
        return kph_ > 0 && rpm_ != 0 && now - heard_ms_ >= (rpm_ < 0 ? kCdsSilentNoRpmMs : kCdsSilentMs);
    }
    const char* lossReason(uint64_t now) const {
        if (!g_signal[CDS_SPEED].count) return "the HMI has given no speed yet";
        if (kph_ < 0) return "the HMI gives no speed value";
        if (silent(now)) return "the HMI sends no new values";
        return "the speed is not usable (see the speed lines)";
    }

    // v1.5: what the car reports, written only when it changes: the engine goes on/off/unknown, the speed moves
    // 10 km/h or more, or a sample is overruled (engine off with a speed, or an impossible value).
    void logSpeed(int gate) {
        const int rpm_state = rpm_ < 0 ? -1 : rpm_ == 0 ? 0 : 1;
        int kph = kph_;
        if (rpm_ == 0 && kph > TAXI_SPEED_MAX_KMH) kph = 0;   // v1.7.1: engine off, the DME's default 255
        const bool odd = gate == TAXI_GATE_ENGINE_OFF || gate == TAXI_GATE_BAD;
        const int diff = kph > logged_kph_ ? kph - logged_kph_ : logged_kph_ - kph;
        if (logged_kph_ != -2 && rpm_state == logged_rpm_state_ && gate == logged_gate_ &&
            (odd ? kph == logged_kph_ : diff < 10)) return;
        char text[160];
        snprintf(text, sizeof text, "speed %d km/h, rpm %d%s", kph, rpm_,
                 gate == TAXI_GATE_ENGINE_OFF ? " -> engine off: counted as 0 km/h" :
                 gate == TAXI_GATE_BAD ? " -> impossible speed: ignored, meter paused" :
                 rpm_ < 0 ? " (rpm not given: speed used as is)" : "");
        note(odd ? "WARN" : "INFO", text);
        logged_kph_ = kph; logged_rpm_state_ = rpm_state; logged_gate_ = gate;
    }

    // The meter runs while active() and the HMI gives the speed; otherwise it pauses.
    void step(uint64_t now) {
        if (!visible_ && hidden_since_ && !background_stopped_ && session_.meter.running &&
            now - hidden_since_ >= kBackgroundLimitMs) {
            background_stopped_ = true;       // forgotten ride
            note("INFO", "ride kept running 3 h with the screen closed: background counting stopped");
        }
        if (!active()) return;
        double speed = 0.0;
        const int gate = taxi_speed_gate(kph_, rpm_, &speed);
        const bool fresh = kph_ >= 0 && !silent(now);
        if (fresh) logSpeed(gate);
        const bool live = fresh && (gate == TAXI_GATE_OK || gate == TAXI_GATE_ENGINE_OFF);
        if (live != was_live_) {              // logged on change only, never per sample
            if (!live && now - opened_ > kNoSpeedMs) {
                char text[128];
                snprintf(text, sizeof text, "speed link lost: %s; meter paused", lossReason(now));
                note("ERROR", text);
                link_logged_up_ = false;
            }
            else if (live && !link_logged_up_) note("INFO", "speed there (from the HMI)");
            if (live) link_logged_up_ = true;   // v1.7.1: "link up" only after a logged loss (or the first time)
            was_live_ = live;
            wait_noted_ = true;               // from here on a loss is logged above
        }
        if (!live && !wait_noted_ && now - opened_ > kNoSpeedMs) {
            wait_noted_ = true;               // v1.8.2: a start without a speed left nothing in the log before
            char text[128];
            snprintf(text, sizeof text, "no speed 5 s after opening: %s", lossReason(now));
            note("WARN", text);
            link_logged_up_ = false;          // so the link coming up is logged with its time
        }
        applySportLink();
        taxi_session_tick(&session_, static_cast<double>(now) / 1000.0, live ? speed : 0, live ? 1 : 0);
        const int due = taxi_session_save_due(&session_, live ? speed : 0, live ? 1 : 0);
        if (due) saveRide(due == TAXI_SAVE_STOP ? "car stopped" : 0);   // the waiting-time saves are not logged
        if (visible_) redraw(false);          // in the background only the numbers move; drawn when shown again
    }

    // The menu shows this page as the app's preview: one picture (the owner, 2026-12-27) until the page is opened, which only the
    // focus tells (the page is visible in the preview too). A button does it as well, should the focus not come. The picture is
    // transparent around the unicorn, because the car's preview shows more to the left than a page can draw: so the meter's own
    // pictures are blank meanwhile.
    void cover(bool on) {
        cover_at_ = 0;
        if (on == covered_) return;
        showCover(on);
    }
    void showCover(bool on) {
        cover_at_ = 0;
        static const unsigned labels[3][2] = {{TAXI_MODEL_LBL_DIST, TAXI_IMG_LBL_DIST}, {TAXI_MODEL_LBL_DRIVE, TAXI_IMG_LBL_DRIVE},
                                              {TAXI_MODEL_LBL_LOW, TAXI_IMG_LBL_LOW}};   // never change: not among the slots
        covered_ = on;
        if (on) {
            blink_until_ = 0;
            for (int i = 0; i < TAXI_SLOTS; ++i) updateModel(taxi_slot_model[i], bmw::ImageID(TAXI_IMG_HIT));
        }
        for (int i = 0; i < 3; ++i) updateModel(labels[i][0], bmw::ImageID(on ? static_cast<unsigned>(TAXI_IMG_HIT) : labels[i][1]));
        updateModel(TAXI_MODEL_COVER, bmw::ImageID(on ? TAXI_IMG_COVER : TAXI_IMG_HIT));
        redraw(true);                         // nothing while covered
    }
    bool focus(const bmw::Parcel& event) {
        bool opened;
        if (event.readBool(opened) && opened) cover(false);
        return true;
    }

    // The settings or the notice, opened from the meter: coming back shows the meter at once, not the picture first.
    bool subpage(const bmw::Parcel& event) {
        bool show;
        if (event.readBool(show) && show) cover(false);
        return true;
    }

    bool visibility(const bmw::Parcel& event) {
        bool show;
        if (!event.readBool(show)) return true;
        if (!show && !covered_) cover_at_ = taxi_mono_ms() + kCoverMs;   // OPTIONS takes only the focus: nothing changes
        if (show == visible_) return true;
        const bool counted = hidden_since_ && !background_stopped_;   // kept counting while closed
        visible_ = show;
        if (show) {
            hidden_since_ = 0;
            background_stopped_ = false;
            if (!counted) {
                was_live_ = false;
                opened_ = taxi_mono_ms();
                wait_noted_ = false;
                taxi_session_resume(&session_);   // the time the screen was closed without a ride is not charged
            }
            redraw(true);
        } else if (session_.meter.running) {
            saveRide("screen closed");
            hidden_since_ = taxi_mono_ms();     // ride on: the meter keeps going
            background_stopped_ = false;
            note("INFO", "screen closed during a ride: counting in the background");
        } else {
            was_live_ = false;
        }
        return true;
    }

    template <unsigned Id> bool onButton(const bmw::Parcel&) {
        cover(false);
        if (Id == TAXI_ACT_SPORT && modeKnown()) { markTap(taxi_mono_ms()); return true; }
        if (Id == TAXI_ACT_RESET && session_.meter.running) {
            note("INFO", "reset ignored: end the ride first");
            return true;
        }
        taxi_action(&session_.meter, Id);
        if (Id == TAXI_ACT_RESET && auto_on_) session_.meter.out = 0;    // the new ride's city is this one
        redraw(false);
        saveRide(Id == TAXI_ACT_RESET ? "reset, ride on" : Id == TAXI_ACT_RIDE ? (session_.meter.running ? "ride on" : "ride ended")
                                                                               : 0);   // surcharge buttons: saved, not logged
        return true;
    }

    bool onSportLink(const bmw::Parcel&) {
        const bool want = !sport_link_;
        if (!taxi_pref_set(&log_, kPrefSportLink, want ? 1 : 0)) {
            note("ERROR", "could not save the sport link setting");
            status("Settings not saved");
        } else {
            sport_link_ = want;
            note("INFO", want ? "drive mode link on (from the HMI; the sports+ button marks the log)" : "drive mode link off");
            status("");                   // v1.6: no message for the sport link
        }
        updateModel(TAXI_BOOL_SPORT_LINK, sport_link_);
        applySportLink();
        return true;
    }

    bool onAuto(const bmw::Parcel&) {
        const bool want = !auto_on_;
        if (!taxi_pref_set(&log_, kPrefAutoOff, want ? 0 : 1)) {
            note("ERROR", "could not save the automatic surcharge setting");
            status("Settings not saved");
        } else {
            auto_on_ = want;
            taxi_auto_init(&auto_);
            note("INFO", want ? "automatic surcharges on (late night, out of city)" : "automatic surcharges off");
            status("");
        }
        updateModel(TAXI_BOOL_AUTO, auto_on_);
        return true;
    }

    bool onUpdate(const bmw::Parcel&) {
        updateModel(TAXI_BOOL_UPDATE, false);
        if (g_update.state != 0) { status("Update in progress, please wait", true); return true; }
        g_update.state = 1;
        __sync_synchronize();
        pthread_t thread;
        pthread_attr_t attr;
        pthread_attr_init(&attr);
        pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
        const int failed = pthread_create(&thread, &attr, updateThread, 0);
        pthread_attr_destroy(&attr);
        if (failed) {
            g_update.state = 0;
            note("ERROR", "update: thread could not be started");
            status("Cannot start update");
            return true;
        }
        note("INFO", "update from USB started");
        status("Checking USB update...", true);
        return true;
    }

    void updateFinished() {
        const taxi_update_result r = g_update.result;
        char text[200];
        switch (r) {
        case TAXI_UPD_OK: snprintf(text, sizeof text, "Installed v%s, restart iDrive", g_update.version); break;
        case TAXI_UPD_NO_STICK: snprintf(text, sizeof text, "USB not found"); break;
        case TAXI_UPD_NOT_FOUND: snprintf(text, sizeof text, "No TaxiMeter package on USB"); break;
        case TAXI_UPD_NOT_ARM:
        case TAXI_UPD_WRONG_APP: snprintf(text, sizeof text, "Not a TaxiMeter update (no change)"); break;
        case TAXI_UPD_COPY: snprintf(text, sizeof text, "Copy failed (no change)"); break;
        case TAXI_UPD_SWAP_RESTORED: snprintf(text, sizeof text, "Replace failed, old version kept"); break;
        case TAXI_UPD_SWAP: snprintf(text, sizeof text, "Failed: do not restart, check SSH"); break;
        default: snprintf(text, sizeof text, "Update check failed (no change)"); break;
        }
        status(text, r == TAXI_UPD_OK || r == TAXI_UPD_SWAP);        // these two stay: they say what to do next
        if (r == TAXI_UPD_OK) updateModel(TAXI_BOOL_UPDATE, true);   // stays ticked until the restart
        char line[320];
        snprintf(line, sizeof line, "update: %s", g_update.detail);
        note(r == TAXI_UPD_OK ? "INFO" : "ERROR", line);
        __sync_synchronize();
        g_update.state = 0;
    }

    bool onCopyLogs(const bmw::Parcel&) {
        updateModel(TAXI_BOOL_COPY_LOGS, false);
        note("INFO", "copy logs to USB");
        int count = 0, same = 0;
        char where[128], text[160];
        const taxi_usb_result r = taxi_log_copy_usb(&log_, 0, 0, &count, &same, where, sizeof where);
        if (r == TAXI_USB_OK && (count > 0 || same > 0)) {
            if (count == 0) snprintf(text, sizeof text, "Logs already on USB: %d files", same);
            else if (same > 0) snprintf(text, sizeof text, "Logs copied: %d new, %d on USB", count, same);
            else snprintf(text, sizeof text, "Logs copied: %d files", count);
            updateModel(TAXI_BOOL_COPY_LOGS, true);
            tick_until_ = taxi_mono_ms() + kTickMs;
        } else if (r == TAXI_USB_NO_STICK) {
            snprintf(text, sizeof text, "USB not found");
        } else if (r == TAXI_USB_NO_LOGS) {
            snprintf(text, sizeof text, "No logs to copy");
        } else {
            snprintf(text, sizeof text, "Copy failed: USB is read-only");
        }
        status(text);
        char line[300];
        snprintf(line, sizeof line, "%s (%s)", text, where);
        note(r == TAXI_USB_OK && (count > 0 || same > 0) ? "INFO" : "ERROR", r == TAXI_USB_OK && (count > 0 || same > 0) ? line : text);
        return true;
    }

public:
    TaxiDeck(bmw::IDispatcher& d, bmw::BasicString<char> name, unsigned maj, unsigned min,
             bmw::RHMIInterfaceVersion version, const bmw::Bundle& cfg, const bmw::Bundle& res)
        : PluginApp(d, name, maj, min, version, cfg, res), generation_(0), visible_(false), opened_(0), kph_(-1), rpm_(-1),
          heard_count_(0), heard_ms_(0), applied_mode_(TAXI_MODE_UNKNOWN), sport_link_(false), auto_on_(true),
          pos_seen_(0), city_(0), city_said_(false), was_live_(false), link_logged_up_(false),
          wait_noted_(false), tick_until_(0), hidden_since_(0), background_stopped_(false), status_until_(0), logged_kph_(-2),
          logged_rpm_state_(-2), logged_gate_(-2), mark_no_(0), mark_taps_(0), mark_last_(0), blink_until_(0), noted_mode_(-1),
          covered_(false), cover_at_(0), cds_first_(false), cds_from_(0), ride_ready_(false), ride_save_failed_(false) {
        version_[0] = 0;
        memset(&log_, 0, sizeof log_);
        taxi_auto_init(&auto_);
        taxi_session_init(&session_);
    }
    virtual ~TaxiDeck() { saveRide(0); shutdown(); if (g_cds_owner == this) g_cds_owner = 0; if (g_signal_owner == this) g_signal_owner = 0; if (g_pos_owner == this) g_pos_owner = 0; }
    virtual bool onFinalize() { saveRide("plugin end"); shutdown(); return true; }
    virtual bool onInit() {
        saveRide(0);                           // a second start keeps the ride it had (no-op the first time)
        shutdown();
        taxi_session_init(&session_);
        ride_ready_ = false;
        taxi_log_open(&log_, TAXI_DATA_DIR);   // this start's log; the two before are kept as .1 and .2
        taxi_read_version(kPluginDir, version_, sizeof version_);
        if (!strcmp(version_, "?")) taxi_read_version(kPluginDirRo, version_, sizeof version_);
        if (!strcmp(version_, "?")) snprintf(version_, sizeof version_, "%s", TAXI_VERSION);   // set by the build
        {
            char text[64];
            snprintf(text, sizeof text, "TaxiMeter v%s started", version_);
            note("INFO", text);
        }
        sport_link_ = taxi_pref_get(&log_, kPrefSportLink) != 0;
        auto_on_ = !taxi_pref_get(&log_, kPrefAutoOff);
        taxi_auto_init(&auto_);
        city_said_ = false;
        restoreRide();
        typedef bmw::Delegate<bool, const bmw::Parcel&> Action;
        Action action;
        action.m_obj = this;
        action.m_exec = &Action::execImpl<TaxiDeck, &TaxiDeck::visibility>;
        addHandler(100u, 11u, action);
        action.m_exec = &Action::execImpl<TaxiDeck, &TaxiDeck::focus>;
        addHandler(100u, 1u, action);
        action.m_exec = &Action::execImpl<TaxiDeck, &TaxiDeck::subpage>;
        addHandler(static_cast<unsigned>(TAXI_STATE_SETTINGS), 11u, action);
        addHandler(static_cast<unsigned>(TAXI_STATE_NOTICE), 11u, action);
        action.m_exec = &Action::execImpl<TaxiDeck, &TaxiDeck::onButton<TAXI_ACT_DISCOUNT> >;
        addHandler(static_cast<unsigned>(TAXI_ACT_DISCOUNT), action);
        action.m_exec = &Action::execImpl<TaxiDeck, &TaxiDeck::onButton<TAXI_ACT_LATE> >;
        addHandler(static_cast<unsigned>(TAXI_ACT_LATE), action);
        action.m_exec = &Action::execImpl<TaxiDeck, &TaxiDeck::onButton<TAXI_ACT_OUT> >;
        addHandler(static_cast<unsigned>(TAXI_ACT_OUT), action);
        action.m_exec = &Action::execImpl<TaxiDeck, &TaxiDeck::onButton<TAXI_ACT_SPORT> >;
        addHandler(static_cast<unsigned>(TAXI_ACT_SPORT), action);
        action.m_exec = &Action::execImpl<TaxiDeck, &TaxiDeck::onButton<TAXI_ACT_RIDE> >;
        addHandler(static_cast<unsigned>(TAXI_ACT_RIDE), action);
        action.m_exec = &Action::execImpl<TaxiDeck, &TaxiDeck::onButton<TAXI_ACT_RESET> >;
        addHandler(static_cast<unsigned>(TAXI_ACT_RESET), action);
        action.m_exec = &Action::execImpl<TaxiDeck, &TaxiDeck::onSportLink>;
        addHandler(static_cast<unsigned>(TAXI_ACT_SPORT_LINK), action);
        action.m_exec = &Action::execImpl<TaxiDeck, &TaxiDeck::onAuto>;
        addHandler(static_cast<unsigned>(TAXI_ACT_AUTO), action);
        action.m_exec = &Action::execImpl<TaxiDeck, &TaxiDeck::onCopyLogs>;
        addHandler(static_cast<unsigned>(TAXI_ACT_COPY_LOGS), action);
        action.m_exec = &Action::execImpl<TaxiDeck, &TaxiDeck::onUpdate>;
        addHandler(static_cast<unsigned>(TAXI_ACT_UPDATE), action);
        updateModel(TAXI_BOOL_SPORT_LINK, sport_link_);
        updateModel(TAXI_BOOL_AUTO, auto_on_);
        updateModel(TAXI_BOOL_COPY_LOGS, false);
        updateModel(TAXI_BOOL_UPDATE, false);
        {
            char text[64];
            // Shown only: VERSION, tags and the update check keep the plain number. A test build shows "_Test" alone.
            snprintf(text, sizeof text, "TaxiMeter v%s%s", version_, strstr(version_, "_Test") ? "" : kReleaseLabel);
            updateModel(TAXI_TEXT_VERSION, bmw::BasicString<char>(text));
            status("");
        }
        applied_mode_ = TAXI_MODE_UNKNOWN;
        cds_from_ = taxi_mono_ms() + 1500;
        showCover(true);
        for (int i = 0; i < CDS_SIGNALS; ++i) signal_said_[i] = false;
        postPoll();
        return true;
    }
    virtual bool invokeDataUpdate(unsigned key, const bmw::Parcel& data) {
        if (key != kTaxiPoll) return PluginApp::invokeDataUpdate(key, data);
        unsigned generation;
        if (!data.readUInt32(generation)) return false;
        if (generation != generation_) return true;
        const uint64_t now = taxi_mono_ms();
        cdsSubscribe(now);
        cdsNote();
        signalSubscribe(now);
        readSignals(now);
        positionSubscribe(now);
        autoSurcharge(now);
        if (cover_at_ && now >= cover_at_) cover(true);
        if (g_update.state == 2) { __sync_synchronize(); updateFinished(); }
        if (tick_until_ && now >= tick_until_) {
            updateModel(TAXI_BOOL_COPY_LOGS, false);
            tick_until_ = 0;
        }
        step(now);
        markTick(now);
        if (status_until_ && now >= status_until_) status("");
        postPoll();
        return true;
    }
};

extern "C" {
PluginAppInfo pluginAppInfo = {1, "TaxiMeter", "owner-development", 1,
                               create_app<TaxiDeck>, destroy_app};
}
