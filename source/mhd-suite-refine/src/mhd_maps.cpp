// MHD+ Suite Refine - based on ID6 Apps MhdMaps (MIT License, (c) 2026 ID6 Apps contributors)
// Changes: one main screen with map tiles, exhaust valve toggle (AUTO<->OPEN) and Max Cooling
// toggle (OFF<->ON). Tiles change only after the DME accepts a request. No status text.
// v1.6.0: OPTIONS > DME Fault Code (state 102): iDriveDeck's Engine Fault Codes app inside this one. Reads the
// DME's codes only when asked, four a page, and clears them on a second press within 5 s (v1.6.3). The worker is mhd-maps-qnx
// itself (src/workers/dme_worker.c).
// v1.7.0: OPTIONS > MHD+ SUITE SETTING > "MHD Map Logging Mode" (mhd_logging.h): while it is on, this app, HUD Advanced and DDU ask the
// car nothing. The settings rows are pictures under blank buttons (tools/make_setting.py).
// v1.6.4: the menu's preview picture comes back 0.7 s after the app is out of sight (mhd_preview.h).
// v1.5.4: the screen uses the whole area the car shows (x 16..1243, y 11..465, as the taxi meter); the workers come
// with the package (built from the iDriveDeck sources in src/workers), so iDriveDeck is no longer needed; a good
// USB update keeps only the newest MhdMaps backup.
// v1.5.1: status lines in English ASCII (the car HMI reads run-time strings as Latin-1, as on the taxi meter);
// the boot popup is replaced by a one-line notice image shown the first time the screen opens; logs are copied
// into one "MHD Suite Refine Log" folder on the stick (v1.6.3: in the stick's "logs" folder).
// v1.5: OPTIONS > MHD+ SUITE SETTING: "로그를 USB에 복사" (mhd_log.c, the last 5 starts) and "USB에서 업데이트 설치"
// (mhd_update.c, on a thread of its own), version at the bottom. Both modules come from TaxiMeter (same author).
// The saved map moved to MHD_DATA_DIR (an update replaces the plugin folder); the old file is still read.
// v1.4: exhaust valve cycles AUTO -> ON (open) -> OFF (closed) -> AUTO.
// v1.3: the DME keeps its map slot across restarts, so the last accepted map is saved to a file
// and shown at start. Only when that file cannot be read does the app show a popup and switch the
// car to Map 1, retrying every 15 s for up to 2 min (the DME may still be asleep at boot).
#include "plugin_factory.h"
#include "diagnostic_worker.h"
#include "diagnostic_gateway.h"
#include "mhd_codes.h"
#include "mhd_log.h"
#include "mhd_logging.h"
#include "mhd_preview.h"
#include "mhd_update.h"
#include <pthread.h>
#include <stdio.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>

namespace {
const unsigned kMapPoll = 0x4d48444du;
const char kMapWorker[] = "/var/opt/hmi/data/ID5/Plugins/MhdMaps/mhd-maps-qnx";
const char kFlapWorker[] = "/var/opt/hmi/data/ID5/Plugins/MhdMaps/exhaust-flap-worker-qnx";
const char kGatewayFile[] = "/var/opt/hmi/data/ID5/Plugins/MhdMaps/gateway-ip.txt";
const char kLastMapFile[] = MHD_DATA_DIR "/last-map.txt";
const char kOldLastMapFile[] = "/var/opt/hmi/data/ID5/Plugins/MhdMaps/last-map.txt"; // v1.3
const char kPluginsDir[] = "/var/opt/hmi/data/ID5/Plugins";
const char kPluginDir[] = "/var/opt/hmi/data/ID5/Plugins/MhdMaps";
const char kPluginDirRo[] = "/opt/hmi/ID5/data/ro/Plugins/MhdMaps"; // IDEmu / read-only installs
const char kBackupsDir[] = "/var/opt/hmi/data/ID5/PluginBackups";
#ifndef MHD_VERSION
#define MHD_VERSION "?"
#endif
static const char kReleaseLabel[] = "_build by burrow";   // after the version on the settings page
// OPTIONS > MHD+ SUITE SETTING (see MhdMaps.xml)
const unsigned kActCopyLogs = 48u, kActUpdate = 49u, kActLogging = 55u;
// each row's picture is followed by the same row with its tick
const unsigned kRowLogging = 84u, kRowCopyLogs = 85u, kRowUpdate = 86u, kGuideModel = 87u;
const unsigned kRowImage = 56431u, kGuideImage = 56437u, kLoggingImage = 56438u;
const unsigned kTextStatus = 93u, kTextHint = 98u, kTextVersion = 99u;   // v1.5.2: hint line between status and version
const unsigned kTickClear = 0x4d484254u;   // the copy checkbox shows its tick 5 s
const unsigned kUpdateWatch = 0x4d484255u; // polls the update thread
const unsigned kTickMs = 5000u;

// One update at a time. File-level: the thread may outlive a plugin instance at an HMI shutdown.
struct UpdateJob {
    volatile int state;   // 0 idle, 1 running, 2 finished
    mhd_update_result result;
    char version[32];
    char detail[256];
};
UpdateJob g_update;

void* updateThread(void*) {
    mhd_update_paths p;
    p.roots = 0; p.plugins = kPluginsDir; p.backups = kBackupsDir; p.data = MHD_DATA_DIR; p.stamp = 0;
    g_update.result = mhd_update_from_usb(&p, g_update.version, sizeof g_update.version,
                                          g_update.detail, sizeof g_update.detail);
    __sync_synchronize();
    g_update.state = 2;
    return 0;
}
const unsigned kBootMap = 0x4d484242u;  // base-map retry event
const unsigned kNoticeHide = 0x4d484250u;
const unsigned kBaseMap = 1u;
const unsigned kBootTries = 8u;          // every 15 s for 2 min
const unsigned kBootRetryMs = 15000u;
// "DME 맵 설정을 불러올 수 없습니다. Map1으로 전환합니다." is drawn into an image (Korean cannot be sent as text)
const unsigned kNoticeModel = 81u, kNoticeImage = 56401u, kBlankImage = 56002u;
const unsigned kNoticeMs = 6000u;

// Request kinds, as the workers take them.
const unsigned kMap = 1u;     // mhd-maps-qnx --map 1..4
const unsigned kFlap = 2u;    // exhaust-flap-worker-qnx --flap 0=auto 1=open
const unsigned kCooling = 3u; // mhd-maps-qnx --cooling 0=off 1=on
const unsigned kCodes = 4u;   // mhd-maps-qnx --codes
const unsigned kClear = 5u;   // mhd-maps-qnx --clear

// OPTIONS > DME Fault Code (see MhdMaps.xml, state 102)
const unsigned kActReadCodes = 50u, kActNextCodes = 51u, kActClearCodes = 52u, kActSaveCodes = 54u;
const unsigned kTextCodesHead = 100u;                       // 101..104 codes, 105..108 descriptions
const unsigned kTextCodeRow = 101u, kTextCodeWhat = 105u;
const unsigned kClearAsk = 0x4d484256u;   // takes "Press again" away
const unsigned kPreviewBack = 0x4d484257u;   // the menu's preview picture may return

// Image models (see MhdMaps.xml) and their images.
const unsigned kMapModel = 70u;      // 70..73 for maps 1..4
const unsigned kValveModel = 74u;
const unsigned kCoolingModel = 75u;
const unsigned kMapImage = 56101u;   // 56101..56104 normal
const unsigned kMapImageOn = 56111u; // 56111..56114 selected
const unsigned kValveAuto = 56301u, kValveOpen = 56302u, kValveClosed = 56303u;
const unsigned kCoolingOff = 56311u, kCoolingOn = 56312u;
// The menu shows the first page as its preview. Until the page is really opened it holds only the logo picture
// (tools/make_preview.py), then the logo goes and the tiles come.
const unsigned kLogoModel = 60u, kLogoImage = 56000u;
const unsigned kPreviewModel = 83u, kPreviewImage = 56420u;
const unsigned kPage = 100u, kPageSetting = 101u, kPageCodes = 102u, kEventFocus = 1u, kEventVisible = 11u;
}

class MhdMaps : public bmw::PluginApp {
    pid_t child_;
    int pipe_;
    unsigned generation_;
    char result_[MHD_CODES_TEXT];   // the code list is the longest reply
    size_t used_;
    unsigned pendingKind_;
    unsigned pendingValue_;
    // Shown state. Defaults match the car after a fresh start: Map 1, valve AUTO, cooling OFF.
    unsigned map_;
    unsigned valve_; // worker values: 0 auto, 1 open (ON), 2 closed (OFF)
    bool coolingOn_;
    unsigned bootTries_; // base-map requests sent; only used when the saved map could not be read
    bool bootDone_;
    bool noticePending_; // no saved map: show the notice the first time the screen opens
    bool visible_;
    bool opened_;        // the tiles are shown, not the menu's preview picture
    bool updating_;
    bool logging_;       // MHD Map Logging Mode: nothing is sent to the car
    bool bootQueued_;    // a base-map retry is on its way
    mhd_log log_;
    char version_[32];
    mhd_codes codes_;
    unsigned codesPage_;
    time_t codesAt_;   // when the shown list was read
    mhd_confirm clearAsk_;
    mhd_preview preview_;

    void note(const char* level, const char* text) { mhd_log_line(&log_, level, text); }
    // English ASCII only: anything else is replaced by '?' as a last guard (see v1.5.1 above)
    // v1.5.2: the settings page shows about 36 characters per line, so a message is a status line and an optional
    // hint line below it (both cleared when only a status is given).
    void setText(unsigned model, const char* text) {
        char safe[200];
        unsigned i = 0;
        for (; text && text[i] && i + 1 < sizeof safe; ++i)
            safe[i] = (static_cast<unsigned char>(text[i]) < 0x80) ? text[i] : '?';
        safe[i] = 0;
        updateModel(model, bmw::BasicString<char>(safe));
    }
    void status(const char* text, const char* hint = "") {
        setText(kTextStatus, text);
        setText(kTextHint, hint);
        updateModel(kGuideModel, bmw::ImageID(kBlankImage));   // it lies on the same two rows
    }
    void tick(unsigned model, bool on) {
        updateModel(model, bmw::ImageID(kRowImage + (model - kRowLogging) * 2u + (on ? 1u : 0u)));
    }
    // The two rows under the settings: the logging mode's guide, unless an update still has something to say there.
    void showGuide() {
        if (updating_) return;
        status("");
        if (logging_) updateModel(kGuideModel, bmw::ImageID(kGuideImage));
    }
    // The line at the bottom of the main screen. The menu's preview keeps it blank.
    void showLine() { updateModel(kNoticeModel, bmw::ImageID(logging_ && opened_ ? kLoggingImage : kBlankImage)); }
    void postKey(unsigned key, unsigned delay) {
        bmw::Parcel data;
        data.writeUInt32(key);
        data.writeUInt32(0u);
        post(bmw::Message(0x40000003u, data), delay);
    }

    // 0 when the file is missing or unreadable
    static unsigned readMap(const char* path) {
        unsigned value = 0u;
        FILE* f = fopen(path, "r");
        if (f) {
            if (fscanf(f, "%u", &value) != 1) value = 0u;
            fclose(f);
        }
        return value >= 1u && value <= 4u ? value : 0u;
    }
    static unsigned loadMap() {
        const unsigned value = readMap(kLastMapFile);
        return value ? value : readMap(kOldLastMapFile);
    }
    static void saveMap(unsigned value) {
        mkdir(MHD_DATA_DIR, 0755);
        FILE* f = fopen(kLastMapFile, "w");
        if (!f) return;
        fprintf(f, "%u\n", value);
        fclose(f);
    }

    void showTiles() {
        updateModel(kLogoModel, bmw::ImageID(opened_ ? kLogoImage : kBlankImage));
        updateModel(kPreviewModel, bmw::ImageID(opened_ ? kBlankImage : kPreviewImage));
        if (logging_) showLine();
        if (!opened_) {
            for (unsigned i = kMapModel; i <= kCoolingModel; ++i) updateModel(i, bmw::ImageID(kBlankImage));
            return;
        }
        for (unsigned i = 0; i < 4u; ++i)
            updateModel(kMapModel + i, bmw::ImageID((i + 1u == map_ ? kMapImageOn : kMapImage) + i));
        updateModel(kValveModel, bmw::ImageID(valve_ == 1u ? kValveOpen : valve_ == 2u ? kValveClosed : kValveAuto));
        updateModel(kCoolingModel, bmw::ImageID(coolingOn_ ? kCoolingOn : kCoolingOff));
    }
    static unsigned nowMs() {
        struct timespec t;
        clock_gettime(CLOCK_MONOTONIC, &t);
        return static_cast<unsigned>(t.tv_sec) * 1000u + static_cast<unsigned>(t.tv_nsec / 1000000);
    }
    void codesHead(const char* text) { setText(kTextCodesHead, text); }
    void showCodes() {
        char text[120];
        clearAsk_.armed = 0;                                 // the heading takes the question's place
        mhd_codes_head(&codes_, codesPage_, text, sizeof text);
        codesHead(text);
        for (unsigned i = 0; i < MHD_CODES_ROWS; ++i) {
            const char* what;
            mhd_codes_row(&codes_, codesPage_, i, text, sizeof text, &what);
            setText(kTextCodeRow + i, text);
            setText(kTextCodeWhat + i, what);
        }
    }
    void applyCodes() {
        char line[220];
        mhd_codes_parse(result_, &codes_);
        codesAt_ = time(0);
        codesPage_ = 0u;
        snprintf(line, sizeof line, "%s -> %s", pendingKind_ == kClear ? "clear engine codes" : "read engine codes",
                 codes_.head);
        note("INFO", line);
        for (const char* p = strstr(result_, "\nstep: "); p; p = strstr(p, "\nstep: ")) {   // v1.6.2: each answer of a clear
            ++p;
            snprintf(line, sizeof line, "clear %.*s", static_cast<int>(strcspn(p, "\r\n")), p);
            note("INFO", line);
        }
        for (unsigned i = 0; i < codes_.count; i += 8u) {   // eight codes a line
            int n = snprintf(line, sizeof line, "engine codes:");
            for (unsigned j = i; j < codes_.count && j < i + 8u; ++j)
                n += snprintf(line + n, sizeof line - n, " %06X/%02X", codes_.item[j].code, codes_.item[j].status);
            note("INFO", line);
        }
        pendingKind_ = 0u;
        showCodes();
    }
    void startCodes(unsigned kind) {
        if (pendingKind_ == kind) return;                    // pressed twice
        if (logging_) { codesHead("MHD Map Logging Mode is on"); return; }
        reap();
        if (updating_ || pipe_ >= 0 || child_ > 0) { codesHead("Diagnostics busy. Try again in a moment."); return; }
        request(kind, 0u);
        if (pendingKind_ != kind) { codesHead("Could not start diagnostics"); return; }
        mhd_codes_parse(kind == kClear ? "Clearing engine codes..." : "Reading codes...", &codes_);
        codesPage_ = 0u;
        showCodes();
    }
    bool onReadCodes(const bmw::Parcel&) { startCodes(kCodes); return true; }
    // Two presses instead of a confirmation page: the HMI showed that page as a preview when the cursor only passed by.
    bool onClearCodes(const bmw::Parcel&) {
        if (pendingKind_ == kCodes || pendingKind_ == kClear) return true;
        if (logging_) { startCodes(kClear); return true; }   // only says why not
        if (mhd_confirm_press(&clearAsk_, nowMs())) { startCodes(kClear); return true; }
        codesHead("Press again to clear codes");
        postKey(kClearAsk, MHD_CONFIRM_MS);
        return true;
    }
    bool onSaveCodes(const bmw::Parcel&) {
        if (pendingKind_ == kCodes || pendingKind_ == kClear) return true;
        clearAsk_.armed = 0;
        if (!mhd_codes_valid(&codes_)) { codesHead("Read the codes first, then save"); return true; }
        char where[320], line[400];
        const mhd_usb_result r = mhd_codes_save_usb(&codes_, codesAt_, version_, 0, where, sizeof where);
        const char* file = strrchr(where, '/');
        if (r == MHD_USB_OK) snprintf(line, sizeof line, "Saved to USB: %s", file ? file + 1 : where);
        else snprintf(line, sizeof line, "%s", r == MHD_USB_NO_STICK ? "USB not found" : "Save failed: USB is read-only or full");
        codesHead(line);   // the list stays; reading or turning the page brings its heading back
        note(r == MHD_USB_OK ? "INFO" : "ERROR", line);
        return true;
    }
    bool onNextCodes(const bmw::Parcel&) {
        if (pendingKind_ == kCodes || pendingKind_ == kClear) return true;
        codesPage_ = (codesPage_ + 1u) % mhd_codes_pages(&codes_);
        showCodes();
        return true;
    }
    // Only a reply that confirms the requested value changes the screen.
    void applyResult() {
        if (pendingKind_ == kCodes || pendingKind_ == kClear) { applyCodes(); return; }
        {
            static const char* const what[] = {"?", "map", "exhaust valve", "max cooling"};
            char line[220];
            snprintf(line, sizeof line, "%s %u -> %s", what[pendingKind_ <= 3u ? pendingKind_ : 0u], pendingValue_,
                     result_[0] ? result_ : "(no reply)");
            note(strstr(result_, "Accepted") || strstr(result_, "Confirmed") ? "INFO" : "ERROR", line);
        }
        if (pendingKind_ == kMap) {
            char expected[32];
            snprintf(expected, sizeof expected, "Accepted by DME: Map %u", pendingValue_);
            if (!strcmp(result_, expected)) {
                saveMap(pendingValue_); // also recreates a missing file
                map_ = pendingValue_;
                if (map_ == kBaseMap) bootDone_ = true;
            }
        } else if (pendingKind_ == kFlap) {
            static const char* const confirmed[] = {"Confirmed: Exhaust auto", "Confirmed: Exhaust open",
                                                    "Confirmed: Exhaust closed"};
            if (pendingValue_ <= 2u && !strcmp(result_, confirmed[pendingValue_])) valve_ = pendingValue_;
        } else if (pendingKind_ == kCooling) {
            if (pendingValue_ == 1u && !strcmp(result_, "Accepted by DME: Max Cooling on")) coolingOn_ = true;
            else if (pendingValue_ == 0u && !strcmp(result_, "Accepted by DME: Max Cooling off")) coolingOn_ = false;
        }
        pendingKind_ = 0u;
        showTiles();
    }
    void reap() {
        if (child_ <= 0) return;
        pid_t ended = waitpid(child_, 0, WNOHANG);
        if (ended == child_ || (ended < 0 && errno == ECHILD)) child_ = -1;
    }
    void stopWorker() {
        ++generation_;
        if (pipe_ >= 0) { close(pipe_); pipe_ = -1; }
        reap();
        if (child_ > 0) kill(child_, SIGTERM);
        pendingKind_ = 0u;
    }
    void postEvent(unsigned key, unsigned delay) {
        bmw::Parcel data;
        data.writeUInt32(key);
        data.writeUInt32(generation_);
        post(bmw::Message(0x40000003u, data), delay);
    }
    void postPoll() { postEvent(kMapPoll, 100u); }
    void openPage(bool open) {
        if (open) mhd_preview_open(&preview_);
        if (open == opened_) return;
        opened_ = open;
        showTiles();
    }
    // Focus comes when the page is opened, not while the menu only previews it (as on DDU, seen in the car). Losing it
    // changes nothing: the OPTIONS panel beside the page takes it too.
    bool focus(const bmw::Parcel& event) {
        bool in;
        if (event.readBool(in) && in) openPage(true);
        return true;
    }
    // The logo returns only when no page of the app has been in sight for 0.7 s: until then the page may still be sliding out.
    void sight(unsigned page, bool show) {
        if (mhd_preview_sight(&preview_, page, show, nowMs())) postKey(kPreviewBack, MHD_PREVIEW_MS);
    }
    template <unsigned Page> bool subVisibility(const bmw::Parcel& event) {
        bool show;
        if (!event.readBool(show)) return true;
        sight(Page - kPage, show);
        if (Page == kPageSetting && show && logging_) showGuide();   // after a copy's result
        return true;
    }
    bool visibility(const bmw::Parcel& event) {
        bool show;
        if (!event.readBool(show)) return true;
        if (show != visible_) note("INFO", show ? "page in sight" : "page out of sight");
        sight(0u, show);
        if (show == visible_) return true;
        visible_ = show;
        if (show && noticePending_ && !logging_) {
            noticePending_ = false;
            updateModel(kNoticeModel, bmw::ImageID(kNoticeImage));
            postKey(kNoticeHide, kNoticeMs);
            note("INFO", "notice shown: saved map could not be read, switching to Map 1");
        }
        return true;
    }
    void bootRequest() {
        if (bootQueued_ || bootDone_ || logging_ || bootTries_ >= kBootTries) return;
        reap();
        if (pipe_ < 0 && child_ <= 0) { // never interrupt a request the driver made
            ++bootTries_;
            request(kMap, kBaseMap);
        }
        bmw::Parcel data;
        data.writeUInt32(kBootMap);
        data.writeUInt32(0u);
        post(bmw::Message(0x40000003u, data), kBootRetryMs);
        bootQueued_ = true;
    }
    bool press(unsigned kind, unsigned value) {
        openPage(true);   // a pressed tile is on an open page, also if no focus event came
        return request(kind, value);
    }
    bool request(unsigned kind, unsigned value) {
        reap();
        if (logging_) return true;                 // every way to the car goes through here
        if (updating_) return true;                // the workers are being replaced
        if (pipe_ >= 0 || child_ > 0) return true; // one request at a time
        ++generation_;
        int channel[2];
        if (pipe(channel) < 0) return true;
        const char argument[] = {static_cast<char>('0' + value), 0};
        const bool codes = kind == kCodes || kind == kClear;
        const char* mode = kind == kMap ? "--map" : kind == kFlap ? "--flap" : kind == kCodes ? "--codes" :
                           kind == kClear ? "--clear" : "--cooling";
        const DiagnosticGateway gateway(kGatewayFile);
        const char* worker = kind == kFlap ? kFlapWorker : kMapWorker;
        const char* args[] = {worker, "--host", gateway.host(), mode, codes ? 0 : argument, 0};
        if (fcntl(channel[0], F_SETFL, O_NONBLOCK) >= 0 &&
            fcntl(channel[0], F_SETFD, FD_CLOEXEC) >= 0 && fcntl(channel[1], F_SETFD, FD_CLOEXEC) >= 0)
            child_ = launch(args, channel[1]);
        close(channel[1]);
        if (child_ < 0) {
            close(channel[0]);
            note("ERROR", kind == kFlap ? "exhaust-flap-worker-qnx could not be started" : "mhd-maps-qnx could not be started");
            return true;
        }
        pipe_ = channel[0];
        used_ = 0;
        pendingKind_ = kind;
        pendingValue_ = value;
        postPoll();
        return true;
    }
    template <unsigned Map> bool selectMap(const bmw::Parcel&) {
        if (logging_) return press(kMap, Map);     // refused: the boot request may still be needed later
        bootDone_ = true; // the driver's choice wins over the boot base-map request
        return press(kMap, Map);
    }
    // AUTO -> ON -> OFF -> AUTO
    bool toggleValve(const bmw::Parcel&) { return press(kFlap, valve_ == 0u ? 1u : valve_ == 1u ? 2u : 0u); }
    bool toggleCooling(const bmw::Parcel&) { return press(kCooling, coolingOn_ ? 0u : 1u); }

    // A request already running is left to finish (a map change or a clear is never cut off); no new one starts.
    bool onLogging(const bmw::Parcel&) {
        const bool on = !logging_;
        if (mhd_logging_set(MHD_LOGGING_FILE, on)) {
            note("ERROR", on ? "logging mode could not be turned on" : "logging mode could not be turned off");
            if (!updating_) status("Could not change the logging mode");
            return true;
        }
        logging_ = on;
        note("INFO", on ? "MHD Map Logging Mode on: nothing is sent to the car" : "MHD Map Logging Mode off");
        tick(kRowLogging, on);
        showGuide();
        showLine();
        if (!on) bootRequest();                    // does nothing unless no saved map was found at the start
        return true;
    }

    bool onCopyLogs(const bmw::Parcel&) {
        tick(kRowCopyLogs, false);
        note("INFO", "copy logs to USB");
        int count = 0, same = 0;
        char where[128], text[160], hint[64] = "";
        const mhd_usb_result r = mhd_log_copy_usb(&log_, 0, 0, &count, &same, where, sizeof where);
        if (r == MHD_USB_OK && (count > 0 || same > 0)) {
            const char* folder = strstr(where, "/" MHD_USB_LOGS "/");
            if (count == 0) snprintf(text, sizeof text, "Logs already on USB: %d files", same);
            else if (same > 0) snprintf(text, sizeof text, "Logs copied: %d new, %d on USB", count, same);
            else snprintf(text, sizeof text, "Logs copied: %d files", count);
            snprintf(hint, sizeof hint, "USB: %s", folder ? folder + 1 : where);
            tick(kRowCopyLogs, true);
            postKey(kTickClear, kTickMs);
        } else if (r == MHD_USB_NO_STICK) {
            snprintf(text, sizeof text, "USB not found");
        } else if (r == MHD_USB_NO_LOGS) {
            snprintf(text, sizeof text, "No logs to copy");
        } else {
            snprintf(text, sizeof text, "Copy failed: USB is read-only");
        }
        status(text, hint);
        char line[300];
        snprintf(line, sizeof line, "%s%s%s", text, hint[0] ? " - " : "", where);
        note(r == MHD_USB_OK && (count > 0 || same > 0) ? "INFO" : "ERROR", r == MHD_USB_OK && (count > 0 || same > 0) ? line : text);
        return true;
    }

    bool onUpdate(const bmw::Parcel&) {
        tick(kRowUpdate, false);
        if (g_update.state != 0) { status("Update in progress, please wait"); return true; }
        if (pendingKind_ == kClear) { status("Clearing codes, please wait"); return true; }   // never cut it off
        updating_ = true;
        stopWorker();                       // the workers may be replaced too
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
        status("Checking USB update...");
        postKey(kUpdateWatch, 500u);
        return true;
    }

    void updateFinished() {
        const mhd_update_result r = g_update.result;
        char text[200];
        const char* hint = "";
        switch (r) {
        case MHD_UPD_OK:
            snprintf(text, sizeof text, "Installed v%s", g_update.version);
            hint = "Park, hold volume knob to restart";
            break;
        case MHD_UPD_NO_STICK: snprintf(text, sizeof text, "USB not found"); break;
        case MHD_UPD_NOT_FOUND: snprintf(text, sizeof text, "No MHD update on USB"); break;
        case MHD_UPD_NOT_ARM:
        case MHD_UPD_WRONG_APP: snprintf(text, sizeof text, "Not an MHD+ Suite update"); hint = "Nothing changed"; break;
        case MHD_UPD_COPY: snprintf(text, sizeof text, "Copy failed (no change)"); break;
        case MHD_UPD_SWAP_RESTORED: snprintf(text, sizeof text, "Replace failed"); hint = "Old version kept"; break;
        case MHD_UPD_SWAP: snprintf(text, sizeof text, "Replace failed"); hint = "Do not restart - check via SSH"; break;
        default: snprintf(text, sizeof text, "Update check failed (no change)"); break;
        }
        status(text, hint);
        if (r == MHD_UPD_OK) tick(kRowUpdate, true);   // stays ticked until the restart
        char line[320];
        snprintf(line, sizeof line, "update: %s", g_update.detail);
        note(r == MHD_UPD_OK ? "INFO" : "ERROR", line);
        if (r != MHD_UPD_OK) updating_ = false; // after a good update the old workers are gone: wait for the restart
        __sync_synchronize();
        g_update.state = 0;
    }

public:
    MhdMaps(bmw::IDispatcher& d, bmw::BasicString<char> name, unsigned maj, unsigned min,
            bmw::RHMIInterfaceVersion version, const bmw::Bundle& cfg, const bmw::Bundle& res)
        : PluginApp(d, name, maj, min, version, cfg, res), child_(-1), pipe_(-1), generation_(0),
          used_(0), pendingKind_(0u), pendingValue_(0u), map_(1u), valve_(0u), coolingOn_(false),
          bootTries_(0u), bootDone_(true), noticePending_(false), visible_(false), opened_(false), updating_(false),
          logging_(mhd_logging_on(MHD_LOGGING_FILE) != 0), bootQueued_(false),
          codesPage_(0u), codesAt_(0) {
        version_[0] = 0;
        clearAsk_.armed = 0;
        clearAsk_.at = 0u;
        preview_.seen = 0u;
        preview_.waiting = 0;
        preview_.since = 0u;
        mhd_codes_parse("Select the button below to read codes", &codes_);
        mhd_log_open(&log_, MHD_DATA_DIR);   // this start's log; the two before are kept as .1 and .2
        mhd_read_version(kPluginDir, version_, sizeof version_);
        if (!strcmp(version_, "?")) mhd_read_version(kPluginDirRo, version_, sizeof version_);
        if (!strcmp(version_, "?")) snprintf(version_, sizeof version_, "%s", MHD_VERSION);
        const unsigned saved = loadMap();
        if (saved) map_ = saved;
        else { bootDone_ = false; noticePending_ = true; } // no saved map: switch the car to Map 1
        char line[120];
        if (saved) snprintf(line, sizeof line, "MHD+ Suite Refine v%s started: saved map %u", version_, saved);
        else snprintf(line, sizeof line, "MHD+ Suite Refine v%s started: no saved map, switching to Map 1", version_);
        note("INFO", line);
        if (logging_) note("INFO", "MHD Map Logging Mode is on: nothing is sent to the car");
    }
    virtual ~MhdMaps() { stopWorker(); }
    virtual bool onFinalize() { stopWorker(); return true; }
    virtual bool onInit() {
        stopWorker();
        typedef bmw::Delegate<bool, const bmw::Parcel&> Action;
        Action action;
        action.m_obj = this;
        action.m_exec = &Action::execImpl<MhdMaps, &MhdMaps::selectMap<1> >;
        addHandler(21u, action);
        action.m_exec = &Action::execImpl<MhdMaps, &MhdMaps::selectMap<2> >;
        addHandler(22u, action);
        action.m_exec = &Action::execImpl<MhdMaps, &MhdMaps::selectMap<3> >;
        addHandler(23u, action);
        action.m_exec = &Action::execImpl<MhdMaps, &MhdMaps::selectMap<4> >;
        addHandler(24u, action);
        action.m_exec = &Action::execImpl<MhdMaps, &MhdMaps::toggleValve>;
        addHandler(30u, action);
        action.m_exec = &Action::execImpl<MhdMaps, &MhdMaps::toggleCooling>;
        addHandler(31u, action);
        action.m_exec = &Action::execImpl<MhdMaps, &MhdMaps::visibility>;
        addHandler(kPage, kEventVisible, action);
        action.m_exec = &Action::execImpl<MhdMaps, &MhdMaps::subVisibility<kPageSetting> >;
        addHandler(kPageSetting, kEventVisible, action);
        action.m_exec = &Action::execImpl<MhdMaps, &MhdMaps::subVisibility<kPageCodes> >;
        addHandler(kPageCodes, kEventVisible, action);
        action.m_exec = &Action::execImpl<MhdMaps, &MhdMaps::focus>;
        addHandler(kPage, kEventFocus, action);
        action.m_exec = &Action::execImpl<MhdMaps, &MhdMaps::onCopyLogs>;
        addHandler(kActCopyLogs, action);
        action.m_exec = &Action::execImpl<MhdMaps, &MhdMaps::onUpdate>;
        addHandler(kActUpdate, action);
        action.m_exec = &Action::execImpl<MhdMaps, &MhdMaps::onLogging>;
        addHandler(kActLogging, action);
        action.m_exec = &Action::execImpl<MhdMaps, &MhdMaps::onReadCodes>;
        addHandler(kActReadCodes, action);
        action.m_exec = &Action::execImpl<MhdMaps, &MhdMaps::onNextCodes>;
        addHandler(kActNextCodes, action);
        action.m_exec = &Action::execImpl<MhdMaps, &MhdMaps::onClearCodes>;
        addHandler(kActClearCodes, action);
        action.m_exec = &Action::execImpl<MhdMaps, &MhdMaps::onSaveCodes>;
        addHandler(kActSaveCodes, action);
        showCodes();
        tick(kRowCopyLogs, false);
        tick(kRowUpdate, false);
        {
            char text[64];
            // Shown only: VERSION, tags and the update check keep the plain number. A test build shows "_Test" alone.
            // "Suite" is left out so the row stays within the 36 characters the car shows.
            snprintf(text, sizeof text, "MHD+ Refine v%s%s", version_, strstr(version_, "_Test") ? "" : kReleaseLabel);
            updateModel(kTextVersion, bmw::BasicString<char>(text));
        }
        showTiles(); // state lives in the constructor, so reopening the menu keeps it
        showLine();
        tick(kRowLogging, logging_);
        if (logging_) showGuide();
        else updateModel(kGuideModel, bmw::ImageID(kBlankImage));
        bootQueued_ = false;
        if (!bootDone_) bootRequest();
        return true;
    }
    virtual bool invokeDataUpdate(unsigned key, const bmw::Parcel& data) {
        if (key == kBootMap) { bootQueued_ = false; bootRequest(); return true; }
        if (key == kNoticeHide) { showLine(); return true; }
        if (key == kClearAsk) { if (mhd_confirm_expired(&clearAsk_, nowMs())) showCodes(); return true; }
        if (key == kPreviewBack) { if (mhd_preview_due(&preview_, nowMs())) openPage(false); return true; }
        if (key == kTickClear) { tick(kRowCopyLogs, false); return true; }
        if (key == kUpdateWatch) {
            __sync_synchronize();
            if (g_update.state == 2) updateFinished();
            else if (g_update.state == 1) postKey(kUpdateWatch, 500u);
            return true;
        }
        if (key != kMapPoll) return PluginApp::invokeDataUpdate(key, data);
        unsigned generation;
        if (!data.readUInt32(generation)) return false;
        if (generation != generation_) return true;
        if (pipe_ >= 0) {
            ssize_t n = read(pipe_, result_ + used_, sizeof result_ - 1 - used_);
            if (n > 0) used_ += static_cast<size_t>(n);
            else if (n == 0 || (errno != EINTR && errno != EAGAIN && errno != EWOULDBLOCK)) {
                close(pipe_);
                pipe_ = -1;
                while (used_ && (result_[used_ - 1] == '\n' || result_[used_ - 1] == '\r')) --used_;
                result_[used_] = 0;
                applyResult();
            }
        }
        reap();
        if (pipe_ >= 0 || child_ > 0) postPoll();
        return true;
    }
};

extern "C" {
PluginAppInfo pluginAppInfo = {1, "MhdMaps", "owner-development", 1,
                               create_app<MhdMaps>, destroy_app};
}
