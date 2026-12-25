// TaxiMeter: a Korean-style taxi fare meter on the head unit (joke app, read-only).
// Speed comes the LaunchDeck way (OBD PID 0x0D from the DME over the shared diagnostic link), from TaxiMeter's own
// worker (taxi_worker.c, installed as shift-deck-qnx): once a second, giving the link back after every read, with a
// status per sample so a lost speed is logged with its reason. The six buttons (night / late night / out of city / sports+ / ride /
// fare reset) are selectable screen buttons that raise raActions 41..45 and 67. All fare logic lives in taxi_meter.c, which has host tests.
// OPTIONS > 설정 (state 101): "드라이브 모드 연동" (v1.7.0: the drive mode the iDrive receives over MOST, read by the
// worker; the SPORT family switches sports+ on, other modes off, see applySportLink; while linked the sports+ button
// only marks the log, see markTap), "로그를 USB에 복사" (taxi_log.c: the last 3 starts' logs) and
// "USB에서 업데이트 설치" (taxi_update.c, on a thread of its own; the user restarts iDrive afterwards).
// "유상 운송 금지 안내" (v1.8.1) opens state 111, one picture; the HMI does that by itself (hmiAction 68).
// v1.8.0: the ride is kept in TAXI_DATA_DIR/ride (saveRide) and comes back, ended, at the next start; 운행 시작 goes on
// from it and the 요금 리셋 button (raAction 67, only while the ride is ended) starts over at 4,800 won.
#include "plugin_factory.h"
#include "diagnostic_worker.h"
#include "diagnostic_gateway.h"
#include "drive_frame.h"
#include "taxi_frame.h"
#include "gauge_core.h"
#include "taxi_meter.h"
#include "taxi_log.h"
#include "taxi_update.h"
#include "taxi_child.h"
#include "taxi_time.h"
#include <pthread.h>
#include <arpa/inet.h>
#include <stdio.h>
#include <sys/socket.h>
#include <sys/wait.h>

namespace {
const unsigned kTaxiPoll = 0x54415849u;   // "TAXI"
const char kTaxiWorker[] = "/var/opt/hmi/data/ID5/Plugins/TaxiMeter/shift-deck-qnx";
// Read-only plugin folder (where the IDEmu emulator, and a factory-style install, put plugins).
const char kTaxiWorkerRo[] = "/opt/hmi/ID5/data/ro/Plugins/TaxiMeter/shift-deck-qnx";
const char kPluginDirRo[] = "/opt/hmi/ID5/data/ro/Plugins/TaxiMeter";
#ifndef TAXI_VERSION
#define TAXI_VERSION "?"
#endif
static const char kReleaseLabel[] = "_build by burrow";   // after the version on the settings page
const char kTaxiGateway[] = "/var/opt/hmi/data/ID5/Plugins/TaxiMeter/gateway-ip.txt";
const char kPrefSportLink[] = "sport_link";
const char kRideFile[] = "ride";                              // v1.8.0: the saved ride (taxi_ride_format)
const uint64_t kWorkerSilentMs = 15000;                      // no frame this long: the worker counts as gone
const uint64_t kStatusHoldMs = 10000;                        // a message on the settings page stays this long
const char kLinkFile[] = TAXI_DATA_DIR "/link";                // v1.8.2: the diagnostic path that worked last (the worker's)
const char kProbeLog[] = TAXI_DATA_DIR "/logs/probe.log";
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
    int socket_;
    pid_t child_;
    unsigned generation_;
    bool visible_;
    uint64_t retry_at_, opened_;
    taxi_frame frame_;                   // the last sample, good or not
    uint64_t good_ms_;                   // when the last good speed arrived
    int applied_mode_;                   // the driving mode last applied to sports+ (TAXI_MODE_UNKNOWN: the button decides)
    taxi_session session_;
    taxi_log log_;
    bool sport_link_;
    bool was_live_;
    bool link_logged_up_;                 // v1.7.1: last link line written was "up"
    bool wait_noted_;                     // v1.8.2: no speed since the screen was opened: noted once
    bool worker_failed_;
    uint64_t tick_until_;
    pid_t stopped_;                      // the worker we stopped ourselves (its end is not an error)
    uint64_t exit_noted_;                // a crashing worker is restarted every second: noted at most every 30 s
    bool updating_;                      // no worker while the plugin folder is being replaced
    uint64_t hidden_since_;              // when the screen was closed during a ride (0: not in the background)
    bool background_stopped_;            // the 3 h limit was reached: paused until the screen is opened again
    uint64_t heard_ms_;                  // when the worker last sent anything (alive check, v1.6.1)
    uint64_t status_until_;              // the message on the settings page is cleared then (0: stays)
    int logged_kph_, logged_rpm_state_, logged_gate_;   // v1.5 speed/rpm log: last values written (-2: none yet)
    unsigned mark_no_;                   // v1.7.0: marks since this start (#1, #2, ...)
    unsigned mark_taps_;                 // taps in the open mark (0: none open)
    uint64_t mark_last_;                 // the last tap
    uint64_t blink_until_;               // the sports+ button image is flipped until then
    int noted_cf0_;                      // the last CF0 value logged as unseen (OTHER)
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
        status_until_ = text[0] && !keep ? bd_mono_ms() + kStatusHoldMs : 0;
    }
    bool modeKnown(uint64_t now) const {
        return sport_link_ && frame_.sampled_ms && now - frame_.sampled_ms < TAXI_STALE_MS && frame_.mode != TAXI_MODE_UNKNOWN;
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
    static void hex(char* out, unsigned size, int v) {
        if (v < 0) snprintf(out, size, "--"); else snprintf(out, size, "%02X", v & 0xff);
    }
    static const char* gearName(int gear, int program) {
        switch (gear) {
        case 0x03: return "P";
        case 0x02: return "R";
        case 0x01: return "N";
        case 0x05: return program == 0x01 ? "S" : program == 0x02 ? "M" : "D";
        case 0x00: return "none";
        default: return "?";
        }
    }
    void markTick(uint64_t now) {
        if (blink_until_ && now >= blink_until_) {
            blink_until_ = 0;
            updateModel(TAXI_MODEL_BTN_SPORT, bmw::ImageID(session_.meter.sport ? TAXI_IMG_BTN_SPORT_ON : TAXI_IMG_BTN_SPORT_OFF));
        }
        if (!mark_taps_ || now - mark_last_ < kMarkGroupMs) return;
        char cf0[4], gear[4], prog[4], text[160];
        hex(cf0, sizeof cf0, frame_.cf0); hex(gear, sizeof gear, frame_.gear); hex(prog, sizeof prog, frame_.program);
        snprintf(text, sizeof text, "MARK #%u x%u mode=%s (CF0 %s) gear=%s (228 %s, D09 %s)", mark_no_, mark_taps_,
                 taxi_mode_name(frame_.mode), cf0, gearName(frame_.gear, frame_.program), gear, prog);
        mark_taps_ = 0;
        note("INFO", text);
        FILE* f = fopen(kProbeLog, "a");                  // next to the raw MOST lines
        if (!f) return;
        char stamp[32];
        struct tm tmv;
        if (taxi_kst(time(0), &tmv)) strftime(stamp, sizeof stamp, "%m-%d %H:%M:%S", &tmv);
        else snprintf(stamp, sizeof stamp, "?");
        fprintf(f, "%s %s\n", stamp, text);
        fclose(f);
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
    void applySportLink(uint64_t now) {
        const int mode = modeKnown(now) ? frame_.mode : TAXI_MODE_UNKNOWN;
        if (taxi_mode_sport(mode) < 0) { applied_mode_ = TAXI_MODE_UNKNOWN; return; }
        if (mode == TAXI_MODE_OTHER && frame_.cf0 != noted_cf0_) {
            noted_cf0_ = frame_.cf0;
            char text[96];
            const int v = frame_.cf0 & 0xff;
            if (v == 0x00 || v == 0xff) snprintf(text, sizeof text, "drive mode value %02X (no data): sports+ off", v);
            else snprintf(text, sizeof text, "drive mode value %02X not known yet: sports+ off", v);
            note("WARN", text);
        }
        if (mode == applied_mode_) return;
        applied_mode_ = mode;
        const int on = taxi_mode_sport(mode);
        if (on != session_.meter.sport) taxi_set_sport(&session_.meter, on);
        char text[96];
        snprintf(text, sizeof text, "drive mode %s (CF0 %02X): sports+ %s", taxi_mode_name(mode), frame_.cf0 & 0xff,
                 on ? "on" : "off");
        note("INFO", text);
    }

    void reap() {
        if (child_ <= 0) return;
        int how = 0;
        if (taxi_child_gone(child_, bd_mono_ms() - heard_ms_ > kWorkerSilentMs, &how)) {
            const bool expected = child_ == stopped_;
            child_ = -1;
            stopped_ = -1;
            const uint64_t now = bd_mono_ms();
            if (!expected && (!exit_noted_ || now - exit_noted_ >= 30000)) {
                exit_noted_ = now;
                char text[128], why[48];
                taxi_child_describe(how, why, sizeof why);
                snprintf(text, sizeof text, "speed worker stopped unexpectedly (%s); restarted when the meter is open", why);
                note("ERROR", text);
            }
        }
    }
    void stopChild() {
        reap();
        if (child_ > 0) { stopped_ = child_; kill(child_, SIGTERM); }
    }
    void shutdown() {
        visible_ = false;
        ++generation_;
        stopChild();
        if (socket_ >= 0) { close(socket_); socket_ = -1; }
    }
    void postPoll() {
        bmw::Parcel data;
        data.writeUInt32(kTaxiPoll);
        data.writeUInt32(generation_);
        post(bmw::Message(0x40000003u, data), visible_ ? 25u : 150u);
    }

    // Sends only the models whose image changed since the last call (everything when force is set).
    void redraw(bool force) {
        unsigned models[TAXI_SLOTS], images[TAXI_SLOTS];
        int count = taxi_session_changes(&session_, force ? 1 : 0, models, images);
        for (int i = 0; i < count; ++i) updateModel(models[i], bmw::ImageID(images[i]));
    }

    bool liveAt(uint64_t now) const {
        return active() && good_ms_ && good_ms_ <= now && now - good_ms_ < TAXI_STALE_MS && frame_.kph >= 0;
    }
    const char* lossReason() const {
        if (!frame_.sampled_ms) return "the speed worker sends nothing";
        switch (frame_.status) {
        case TAXI_LINK_BUSY: return "diagnostics busy (another app holds the link)";
        case TAXI_LINK_REFUSED: return "the DME answered without a speed";
        case TAXI_LINK_OK: return "the DME speed is not usable (see the speed lines)";
        default: return "no reply from the gateway / MOST tunnel";
        }
    }

    // v1.5: what the DME reports, written only when it changes: the engine goes on/off/unknown, the speed moves
    // 10 km/h or more, or a sample is overruled (engine off with a speed, or an impossible value).
    void logSpeed(int gate) {
        const int rpm_state = frame_.rpm < 0 ? -1 : frame_.rpm == 0 ? 0 : 1;
        int kph = frame_.kph;
        if (frame_.rpm == 0 && kph > TAXI_SPEED_MAX_KMH) kph = 0;   // v1.7.1: engine off, DME default 255
        const bool odd = gate == TAXI_GATE_ENGINE_OFF || gate == TAXI_GATE_BAD;
        const int diff = kph > logged_kph_ ? kph - logged_kph_ : logged_kph_ - kph;
        if (logged_kph_ != -2 && rpm_state == logged_rpm_state_ && gate == logged_gate_ &&
            (odd ? kph == logged_kph_ : diff < 10)) return;
        char text[160];
        snprintf(text, sizeof text, "speed %d km/h, rpm %d%s", kph, frame_.rpm,
                 gate == TAXI_GATE_ENGINE_OFF ? " -> engine off: counted as 0 km/h" :
                 gate == TAXI_GATE_BAD ? " -> impossible speed: ignored, meter paused" :
                 frame_.rpm < 0 ? " (rpm not given: speed used as is)" : "");
        note(odd ? "WARN" : "INFO", text);
        logged_kph_ = kph; logged_rpm_state_ = rpm_state; logged_gate_ = gate;
    }

    // The meter runs while active() and speed samples are fresh; otherwise it pauses.
    void step(uint64_t now) {
        if (!visible_ && hidden_since_ && !background_stopped_ && session_.meter.running &&
            now - hidden_since_ >= kBackgroundLimitMs) {
            background_stopped_ = true;       // forgotten ride: stop talking to the car
            stopChild();
            note("INFO", "ride kept running 3 h with the screen closed: background counting stopped");
        }
        if (!active()) return;
        double speed = 0.0;
        const int gate = taxi_speed_gate(frame_.kph, frame_.rpm, &speed);
        const bool fresh = liveAt(now);
        if (fresh) logSpeed(gate);
        const bool live = fresh && (gate == TAXI_GATE_OK || gate == TAXI_GATE_ENGINE_OFF);
        if (live != was_live_) {              // logged on change only, never per sample
            if (!live && now - opened_ > TAXI_STALE_MS + 2000) {
                char text[128];
                snprintf(text, sizeof text, "speed link lost: %s; meter paused", lossReason());
                note("ERROR", text);
                link_logged_up_ = false;
            }
            else if (live && !link_logged_up_) note("INFO", frame_.transport == TAXI_VIA_MOST ? "speed link up (MOST tunnel)" :
                                        frame_.transport == TAXI_VIA_HSFZ ? "speed link up (gateway HSFZ)" : "speed link up");
            if (live) link_logged_up_ = true;   // v1.7.1: "link up" only after a logged loss (or the first time)
            was_live_ = live;
            wait_noted_ = true;               // from here on a loss is logged above
        }
        if (!live && !wait_noted_ && now - opened_ > TAXI_STALE_MS + 2000) {
            wait_noted_ = true;               // v1.8.2: a start without a speed left nothing in the log before
            char text[128];
            snprintf(text, sizeof text, "no speed 5 s after opening: %s", lossReason());
            note("WARN", text);
            link_logged_up_ = false;          // so the link coming up is logged with its time
        }
        applySportLink(now);
        taxi_session_tick(&session_, static_cast<double>(now) / 1000.0, live ? speed : 0, live ? 1 : 0);
        const int due = taxi_session_save_due(&session_, live ? speed : 0, live ? 1 : 0);
        if (due) saveRide(due == TAXI_SAVE_STOP ? "car stopped" : 0);   // the waiting-time saves are not logged
        if (visible_) redraw(false);          // in the background only the numbers move; drawn when shown again
    }

    bool visibility(const bmw::Parcel& event) {
        bool show;
        if (!event.readBool(show) || show == visible_) return true;
        const bool counted = hidden_since_ && !background_stopped_;   // kept counting while closed
        visible_ = show;
        if (show) {
            hidden_since_ = 0;
            background_stopped_ = false;
            if (!counted) {
                was_live_ = false;
                memset(&frame_, 0, sizeof frame_); good_ms_ = 0;
                retry_at_ = 0;
                opened_ = bd_mono_ms();
                wait_noted_ = false;
                taxi_session_resume(&session_);   // the time the screen was closed without a ride is not charged
            }
            redraw(true);
        } else if (session_.meter.running) {
            saveRide("screen closed");
            hidden_since_ = bd_mono_ms();     // ride on: worker and meter keep going
            background_stopped_ = false;
            note("INFO", "screen closed during a ride: counting in the background");
        } else {
            was_live_ = false;
            memset(&frame_, 0, sizeof frame_); good_ms_ = 0;
            stopChild();
        }
        return true;
    }

    template <unsigned Id> bool onButton(const bmw::Parcel&) {
        if (Id == TAXI_ACT_SPORT && modeKnown(bd_mono_ms())) { markTap(bd_mono_ms()); return true; }
        if (Id == TAXI_ACT_RESET && session_.meter.running) {
            note("INFO", "fare reset ignored: end the ride first");
            return true;
        }
        taxi_action(&session_.meter, Id);
        redraw(false);
        saveRide(Id == TAXI_ACT_RESET ? "fare reset" : Id == TAXI_ACT_RIDE ? (session_.meter.running ? "ride on" : "ride ended")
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
            note("INFO", want ? "drive mode link on (MOST, read-only; the sports+ button marks the log)" : "drive mode link off");
            status("");                   // v1.6: no message for the sport link
            stopChild();                  // restarted with / without the signal watch
            retry_at_ = 0;
        }
        updateModel(TAXI_BOOL_SPORT_LINK, sport_link_);
        applySportLink(bd_mono_ms());
        return true;
    }

    bool onUpdate(const bmw::Parcel&) {
        updateModel(TAXI_BOOL_UPDATE, false);
        if (g_update.state != 0) { status("Update in progress, please wait", true); return true; }
        updating_ = true;
        stopChild();                      // the worker binary is replaced too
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
            updating_ = false;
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
        updating_ = false;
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
            tick_until_ = bd_mono_ms() + kTickMs;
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
        : PluginApp(d, name, maj, min, version, cfg, res), socket_(-1), child_(-1), generation_(0),
          visible_(false), retry_at_(0), opened_(0), good_ms_(0), applied_mode_(TAXI_MODE_UNKNOWN), sport_link_(false), was_live_(false), link_logged_up_(false), wait_noted_(false), worker_failed_(false),
          tick_until_(0), stopped_(-1), exit_noted_(0), updating_(false), hidden_since_(0),
          background_stopped_(false), heard_ms_(0), status_until_(0), logged_kph_(-2), logged_rpm_state_(-2),
          logged_gate_(-2), mark_no_(0), mark_taps_(0), mark_last_(0), blink_until_(0), noted_cf0_(-1),
          ride_ready_(false), ride_save_failed_(false) {
        version_[0] = 0;
        memset(&frame_, 0, sizeof frame_); good_ms_ = 0;
        memset(&log_, 0, sizeof log_);
        taxi_session_init(&session_);
    }
    virtual ~TaxiDeck() { saveRide(0); shutdown(); }
    virtual bool onFinalize() { saveRide("plugin end"); shutdown(); return true; }
    virtual bool onInit() {
        saveRide(0);                           // a second start keeps the ride it had (no-op the first time)
        shutdown();
        memset(&frame_, 0, sizeof frame_); good_ms_ = 0;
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
        restoreRide();
        socket_ = socket(AF_INET, SOCK_DGRAM, 0);
        if (socket_ >= 0) {
            struct sockaddr_in address;
            memset(&address, 0, sizeof address);
            address.sin_family = AF_INET;
            address.sin_port = htons(TAXI_DRIVE_PORT);
            address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
            if (fcntl(socket_, F_SETFL, O_NONBLOCK) < 0 || fcntl(socket_, F_SETFD, FD_CLOEXEC) < 0 ||
                bind(socket_, reinterpret_cast<struct sockaddr*>(&address), sizeof address) < 0) {
                close(socket_);
                socket_ = -1;
            }
        }
        if (socket_ < 0) note("ERROR", "speed socket could not be opened: the meter cannot run");
        typedef bmw::Delegate<bool, const bmw::Parcel&> Action;
        Action action;
        action.m_obj = this;
        action.m_exec = &Action::execImpl<TaxiDeck, &TaxiDeck::visibility>;
        addHandler(100u, 11u, action);
        action.m_exec = &Action::execImpl<TaxiDeck, &TaxiDeck::onButton<TAXI_ACT_NIGHT> >;
        addHandler(static_cast<unsigned>(TAXI_ACT_NIGHT), action);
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
        action.m_exec = &Action::execImpl<TaxiDeck, &TaxiDeck::onCopyLogs>;
        addHandler(static_cast<unsigned>(TAXI_ACT_COPY_LOGS), action);
        action.m_exec = &Action::execImpl<TaxiDeck, &TaxiDeck::onUpdate>;
        addHandler(static_cast<unsigned>(TAXI_ACT_UPDATE), action);
        updateModel(TAXI_BOOL_SPORT_LINK, sport_link_);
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
        redraw(true);
        if (socket_ >= 0) postPoll();
        return true;
    }
    virtual bool invokeDataUpdate(unsigned key, const bmw::Parcel& data) {
        if (key != kTaxiPoll) return PluginApp::invokeDataUpdate(key, data);
        unsigned generation;
        if (!data.readUInt32(generation)) return false;
        if (generation != generation_ || socket_ < 0) return true;
        reap();
        uint64_t now = bd_mono_ms();
        if (g_update.state == 2) { __sync_synchronize(); updateFinished(); }
        if (active() && !updating_ && child_ <= 0 && now >= retry_at_) {
            const DiagnosticGateway gateway(kTaxiGateway);
            char port[8];
            snprintf(port, sizeof port, "%u", static_cast<unsigned>(TAXI_DRIVE_PORT));
            const char* worker = access(kTaxiWorker, X_OK) == 0 || access(kTaxiWorkerRo, X_OK) != 0 ? kTaxiWorker : kTaxiWorkerRo;
            const char* plain[] = {worker, "--host", gateway.host(), "--udp-port", port, "--interval", "1000",
                                   "--link-file", kLinkFile, 0};
            // v1.7.0: with the drive mode linked the worker watches what the iDrive receives over MOST (drive mode,
            // gear), read-only, and reports it in every frame.
            const char* watching[] = {worker, "--host", gateway.host(), "--udp-port", port, "--interval", "1000",
                                      "--link-file", kLinkFile, "--most-watch", "--log-dir", TAXI_DATA_DIR "/logs", 0};
            const char** args = sport_link_ ? watching : plain;
            child_ = launch(args, -1);
            heard_ms_ = now;                 // grace until its first frame
            retry_at_ = now + 1000;
            if (child_ <= 0 && !worker_failed_) note("ERROR", "speed worker could not be started (shift-deck-qnx)");
            else if (child_ > 0 && worker_failed_) note("INFO", "speed worker started again");
            worker_failed_ = child_ <= 0;
        }
        if (tick_until_ && now >= tick_until_) {
            updateModel(TAXI_BOOL_COPY_LOGS, false);
            tick_until_ = 0;
        }
        for (unsigned i = 0; i < 8; ++i) {
            taxi_frame next;
            ssize_t n = recv(socket_, &next, sizeof next, 0);
            if (n <= 0) break;
            if (n == sizeof next) heard_ms_ = now;
            if (n == sizeof next && active() && next.sampled_ms > frame_.sampled_ms && next.sampled_ms >= opened_ &&
                next.sampled_ms <= now && next.kph >= -1 && next.kph <= 255 &&
                next.status >= TAXI_LINK_OK && next.status <= TAXI_LINK_REFUSED &&
                next.mode >= TAXI_MODE_UNKNOWN && next.mode < TAXI_MODE_COUNT &&
                next.transport >= TAXI_VIA_NONE && next.transport <= TAXI_VIA_MOST && next.rpm >= -1 && next.rpm <= 16383 &&
                next.probe_pct >= -1 && next.probe_pct <= 104 && next.cf0 >= -1 && next.cf0 <= 255 &&
                next.gear >= -1 && next.gear <= 255 && next.program >= -1 && next.program <= 255) {
                frame_ = next;
                if (next.status == TAXI_LINK_OK && next.kph >= 0) good_ms_ = next.sampled_ms;
            }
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
