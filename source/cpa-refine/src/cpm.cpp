// libCarPlayMenu.so — native backend of the "CarPlay Advanced Settings" menu plugin (iDrive 5/6, HMI 006_017_006 and ID5_1703-490 Build 139).
// A native HMI plugin app, like libActiveSeating.so / libSecurityMenu.so.
//   pluginAppInfo = { u16 1, u16 0, name, vendor, u32 rhmiVersion 1, create, destroy }
//   create(IDispatcher&, const char* name, const Bundle& params, const Bundle& config) -> IPluginApp*
//   builds a bmw::PluginApp with the framework's constructor and gives it a copy of the vtable with onInit replaced,
//   to register the menu handlers (CarPlayMenu.xml). The entry button and the submenu come from the DescFile.
//   ABI mapped by the NBT-AAD project (github.com/Sq00ky/Supra-iDrive6-Android-Auto).
//
// Menu (CarPlayMenu.xml; raAction / raBoolModel; texts in texts.py):
//   CarPlay Advanced Settings
//     5 / 12   Full-screen CarPlay          MINI layout with a 1180 px CarPlay slot (pbwpatch.h), ln -sP, and the reads of the
//                                           CARPLAY_FULLSCREEN flag in CCarPlayActivity forced on (kFsCode): no coding needed
//                                           (BMW: the HMI's common layout, the whole screen; brandMini)
//     8 / 19   CarPlay directions in HUD    CarPlay maneuver (librghook) drawn on the cluster's HUDTerminal over MOST (hud.h)
//                                           (on an Ethernet KOMBI, G-series / J29: sent by librghook-kombi.so itself, src/rgkombi.cpp)
//     (144       Restart CarPlay            1.4.3 .. v1.5.01; taken out in v1.5.03: it ended CarPlay without a new session)
//     196 / 197  Restart head unit          v1.5.02: usb.sh reboot (by mm-ipod)
//     151 / 152, 155 / 156 Copy logs to USB, Install update from USB (v1.4; usb.sh)
//     Setup (v1.5: state 159; "Car and HUD type" and "Debug logs" moved in from the main menu)
//       120 > Car and HUD type (1.4.2)      124-128 / 129-133: Automatic / BMW 6WA cluster / BMW 6WB cluster / BMW 6WB cluster + HUD /
//                                           MINI = hud_car auto / 6wa / 6wb / 6wb_hud / mini (1.4.0; hud.h readCar: the layout, the
//                                           picture box and the windscreen-HUD copies chosen instead of detected);
//                                           163 / 164: MINI + HUD = mini_hud (ghackt 1.5.3, issue #45: the picture on both terminals)
//       80 > Debug logs (v1.3; "HUD effects" until v1.2): 147 / 148 CarPlay debug log, 108 / 109 HUD debug log. Fill (84 / 85),
//                                           Blink (88 / 89) and Effect colour (96-98 / 99-101) stay defined, without a row (v1.1)
//       (167 / 168 Show the next turn, hud_next, and 171 / 172 Shorten long street names, hud_street_fit: v1.5 .. v1.8.02, taken
//        out in v1.8.03 with what they did; the ids and file names stay unused)
//       v1.8.03 (the owner, 2026-12-09), on by default (the file present = off), hud.h reads them every 5 s (optRead):
//       230 / 231 HUD: arrival time instead of time left  hud_eta (v1.9.18; v1.8.03-v1.9.17: Time left before street name,
//                                                         hud_time_off, the street line's "0:14 · street", taken out)
//       234 / 235 Street name and drive time (off navi)  hud_offnavi_off: the position screen without a route
//       238 / 239 Compass (off navi)                     hud_compass_off: its compass and tape (v1.8.04: on its own too)
//       242 / 243 Song title on change                   hud_song_off: "♬ title - artist" for 5 s when the song changes
//       v1.9.05 had two more rows (250-257, texts 64 / 65: Quick redraw on a new turn, Scroll long street names); v1.9.06 takes
//       both out (the quick redraw is always on, the switch file hud_fast_off still stops it; the scroll is gone). Not used again.
//       (175 / 176 Lanes in cluster lane row, hud_lane_row: v1.5 test builds only, taken out with the lane row itself)
//                                           (ghackt 1.5.4's "Large lane arrows" is left out: our own lanes on a 6WB)
//     iDrive control
//       6 / 17   Enable knob tilts          carplay_tilt patch (src/tilt_006.json) in the HMI's memory
//       Touchpad
//         7 / 18   Enable touchpad          CarPlay's own touchpad (Connectivity's carplay.ini) + the hook on CCarPlayActivity::
//                                           handleTouchInput that the three below need; one finger goes to CarPlay's touchpad
//         46 / 47  Tap touchpad as click    a short one-finger tap = knob press (CarPlay's touchpad has no select)
//         Touchpad sensitivity              52-54 / 55-57: Low / Medium / High = touchpad_mm 100 / 175 / 250 (how far a slide moves)
//         30 / 32  Two fingers tap to back  a short two-finger tap = back, two-finger slides = tilts
//       61 / 62  Enable rotation as zoom    knob rotation = a pinch on a hidden two-finger CarPlay touchscreen (libcppinch.so, pinch.c)
//     (9       Restart to apply             taken out in v1.6: Restart head unit leaves safe mode and reboots)
// Test switches without a menu row (files in kCfgDir): media_gestures (two fingers: volume over MOST, hud.h, and track, iAP2PlaybackControl;
// only with "Enable touchpad" and without "Two fingers"), touchpad_tilts (one finger = tilts every kStep, as before 2026-11-12).
// The options are stored in kCfgDir (they survive an HMI restart). Addresses: per HmiMain3D build (kBuilds); every word is checked before
// it is written, so another HMI version only logs the error and changes nothing.
extern "C" {
void *malloc(__SIZE_TYPE__);
void free(void *);
void *memcpy(void *, const void *, __SIZE_TYPE__);
void *memset(void *, int, __SIZE_TYPE__);
int open(const char *, int, ...);
long write(int, const void *, unsigned long);
int close(int);
int unlink(const char *);
int mkdir(const char *, unsigned);
void *mmap(void *, unsigned long, int, int, int, long);
int munmap(void *, unsigned long);
int msync(void *, unsigned long, int);
int getpid(void);
int kill(int, int);
int snprintf(char *, unsigned long, const char *, ...);
long read(int, void *, unsigned long);
int pathmgr_symlink(const char *path, const char *symlink);
int pathmgr_unlink(const char *path);
int chmod(const char *, unsigned);
int spawnl(int, const char *, const char *, ...);
char *getenv(const char *);
long lseek(int, long, int);
int rename(const char *, const char *);
}
#define O_WRONLY 1
#define O_CREAT  0x100
#define O_APPEND 8
#define O_TRUNC  0x200

inline void *operator new(__SIZE_TYPE__, void *p) {
  return p;
}  // placement new
// clang calls these EABI helpers for memsets of aligned blocks; QNX libc.so.3 does not export them (the HMI refuses the plugin:
// "Unresolved symbols"). Local to the plugin.
extern "C" __attribute__((visibility("hidden"))) void __aeabi_memclr8(void *p, __SIZE_TYPE__ n) {
  memset(p, 0, n);
}
extern "C" __attribute__((visibility("hidden"))) void __aeabi_memclr4(void *p, __SIZE_TYPE__ n) {
  memset(p, 0, n);
}
extern "C" __attribute__((visibility("hidden"))) void __aeabi_memclr(void *p, __SIZE_TYPE__ n) {
  memset(p, 0, n);
}
extern "C" __attribute__((visibility("hidden"))) void __aeabi_memcpy8(void *d, const void *s, __SIZE_TYPE__ n) {
  memcpy(d, s, n);
}
extern "C" __attribute__((visibility("hidden"))) void __aeabi_memcpy4(void *d, const void *s, __SIZE_TYPE__ n) {
  memcpy(d, s, n);
}
extern "C" __attribute__((visibility("hidden"))) void __aeabi_memcpy(void *d, const void *s, __SIZE_TYPE__ n) {
  memcpy(d, s, n);
}

namespace bmw {
class IDispatcher;
class Bundle;
class Parcel;
template <typename T>
class BasicString {
public:
  BasicString(const T *s);
  ~BasicString();
  T *m_data;
};
enum RHMIInterfaceVersion {
  RHMI_INTERFACE_VERSION_1 = 1
};
// Delegate<bool, const Parcel&, void, void, void> -> the addHandler handler (object + stub)
template <typename R, typename A1, typename A2, typename A3, typename A4>
struct Delegate {
  void *object;
  R (*stub)(void *, A1);
};
typedef Delegate<bool, const Parcel &, void, void, void> ActionDelegate;
class PluginApp {
public:
  PluginApp(IDispatcher &disp, BasicString<char> name, unsigned major, unsigned minor, RHMIInterfaceVersion rhmi,
            const Bundle &params, const Bundle &config);              // _ZN3bmw9PluginAppC1E...
  void addHandler(unsigned actionId, const ActionDelegate &handler);  // _ZN3bmw9PluginApp10addHandlerEjRK...
  void updateModel(unsigned modelId, bool value);                     // _ZN3bmw9PluginApp11updateModelEjb
  void updateModel(unsigned modelId, const BasicString<char> &value);  // CPA Refine: a Richtext label (TaxiMeter's setText)
  bool onInit();                                                      // _ZN3bmw9PluginApp6onInitEv (base)
  unsigned char m_storage[0x200];
};
}  // namespace bmw

namespace {

typedef unsigned u32;
typedef unsigned short u16;
typedef unsigned char u8;

const char *const kLog = "/dev/shmem/carplaymenu.log";
// "Enable fullscreen": the MINI iDrive 5 layout with the wide CarPlay slot (pbwpatch.h), written to kCfgDir and linked over the original
// with a path-manager link (ln -sP). The HMI reads the layouts when it starts: applies at the next HMI start.
// The HMI reads /opt/hmi/data/ro/... (-ro=, starter.cfg) and /opt/hmi/data is a launcher link to the ID5 folder: boot.sh links both
// paths, and so does the plugin. Both links are removed before the original is read (with only one, it read its own copy, did not
// recognise it and deleted it: fullscreen worked every other start).
const char *const kSsmPaths[2] = { "/opt/hmi/data/ro/mini/id5/widget/generated/Spec_State_Merged.pbw",
                                   "/opt/hmi/ID5/data/ro/mini/id5/widget/generated/Spec_State_Merged.pbw" };
const char *const kSsmFs = "/var/opt/hmi/data/rw/carplaymenu/Spec_State_Merged.pbw";
// BMW (and BMW i, Rolls-Royce): their brand packages have no CarPlay state for iDrive 5, the HMI's common layout has it (pbwpatch.h,
// "BMW"). Its patched copy has a name of its own, so boot.sh links each file over its own two paths.
const char *const kSsmCommonPaths[2] = { "/opt/hmi/data/ro/common/widget/generated/Spec_State_Merged.pbw",
                                         "/opt/hmi/ID5/data/ro/common/widget/generated/Spec_State_Merged.pbw" };
const char *const kSsmCommonFs = "/var/opt/hmi/data/rw/carplaymenu/Spec_State_Merged-common.pbw";
const char *const kCfgDir = "/var/opt/hmi/data/rw/carplaymenu";  // one file per option, present = on
const char *const kRestart = "/dev/shmem/carplaymenu-restart";   // restart request (when restart.sh cannot run)

// v1.5.02: every line also goes to the same name in kCfgDir/logs (on the disk: /dev/shmem is gone after a reboot), at most kKeptMax
// bytes a boot (boot.sh turns the file into .1 .. .4 at every boot; usb.sh copies all five to the stick). Before /var is linked:
// the disk's own path, as boot.sh. 8 MB (512 KB at first: the HUD debug log's lines filled it in 5 minutes, car 2026-12-01; v1.5.03); five
// boots at most 40 MB of the ~400 MB free on /var.
const char *const kKeptLogs[2] = { "/var/opt/hmi/data/rw/carplaymenu/logs", "/fs/sda1/opt/hmi/data/ID5/carplaymenu/logs" };
const long kKeptMax = 8L * 1024 * 1024;
long g_keptBytes = -1;  // -1: not opened yet; then the file's size, kKeptMax + 1 once full
void writeLine(int fd, const char *s, int n) {
  long w = write(fd, s, n);
  (void)w;
  w = write(fd, "\n", 1);
  (void)w;
}
void keepLine(const char *s, int n) {
  if (g_keptBytes > kKeptMax)
    return;
  int fd = -1;
  for (int i = 0; i < 2 && fd < 0; i++) {
    char p[96];
    snprintf(p, sizeof p, "%s/carplaymenu.log", kKeptLogs[i]);
    fd = open(p, O_WRONLY | O_CREAT | O_APPEND, 0666);
    if (fd < 0 && g_keptBytes < 0) {  // the first line: the folder may not be there yet
      mkdir(kKeptLogs[i], 0777);
      fd = open(p, O_WRONLY | O_CREAT | O_APPEND, 0666);
    }
  }
  if (fd < 0)
    return;
  if (g_keptBytes < 0) {
    long sz = lseek(fd, 0, 2 /* SEEK_END */);
    g_keptBytes = sz > 0 ? sz : 0;
  }
  if (g_keptBytes + n + 1 > kKeptMax) {
    static const char full[] = "CarPlayMenu: kept log full (8 MB): nothing more in logs/carplaymenu.log this boot";
    writeLine(fd, full, sizeof full - 1);
    g_keptBytes = kKeptMax + 1;
  } else {
    writeLine(fd, s, n);
    g_keptBytes += n + 1;
  }
  close(fd);
}
void logLine(const char *s) {
  int n = 0;
  while (s[n] && n < 240)
    n++;
  int fd = open(kLog, O_WRONLY | O_CREAT | O_APPEND, 0666);
  if (fd >= 0) {
    writeLine(fd, s, n);
    close(fd);
  }
  keepLine(s, n);
}

bool flagGet(const char *path) {
  int fd = open(path, 0);
  if (fd < 0)
    return false;
  close(fd);
  return true;
}
// Switch debug_log: the per-event lines (touchpad gestures, knob directions, HUD calls) only with it. Read once, on first use; also
// on the disk, as boot.sh's wrappers do, in case /var is not linked yet.
bool debugLog() {
  static int on = -1;
  if (on < 0)
    on = flagGet("/var/opt/hmi/data/rw/carplaymenu/debug_log") || flagGet("/fs/sda1/opt/hmi/data/ID5/carplaymenu/debug_log");
  return on;
}
void dlogLine(const char *s) {  // logLine with debug_log only
  if (debugLog())
    logLine(s);
}
void flagSet(const char *path, bool on) {
  if (on) {
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd >= 0) {
      long w = write(fd, "1", 1);
      (void)w;
      close(fd);
    }
  } else {
    unlink(path);
  }
}

// ---- options -----------------------------------------------------------------------------------------------------------------------
struct Option {
  const char *file;
  unsigned action, model;
  const char *label;
  bool on;
  bool inv;  // v1.8.03: the file says off (on by default)
};
// The files and ids of earlier versions stay (an update keeps what was on; loadOptions converts the old menu).
enum {
  OPT_FS,
  OPT_KNOB,
  OPT_PAD,
  OPT_TAP,
  OPT_TWO,
  OPT_ZOOM,
  OPT_HUD,
  OPT_FILL,
  OPT_BLINK,
  OPT_HUDDBG,
  OPT_DBG,  // v1.1: "CarPlay debug log" (debug_log) in HUD effects (v1.3: "Debug logs")
  OPT_TIME,     // v1.8.03: Setup > Time left before street name; v1.9.18: HUD: arrival time instead of time left (hud_eta)
  OPT_OFFNAVI,  // v1.8.03: Setup > Street name and drive time (off navi)
  OPT_COMPASS,  // v1.8.03: Setup > Compass (off navi)
  OPT_SONG,     // v1.8.03: Setup > Song title on change
  OPT_BITMAP,   // v1.9.16: Setup > HUD bitmap guidance
  OPT_WSPORT,  // CPA Refine 1.4.1_Test: HUD 위젯 > 스포츠 모드 시 인디케이터 (on by default; the everyday screen: kScreen)
  OPT_RSPORT,  // CPA Refine 1.4.5_Test: CarPlay 경로안내 설정 > 스포츠 모드 시 인디케이터: the same over a CarPlay route
  OPT_N
};
Option g_options[OPT_N] = {
  { "fullscreen", 5, 12, "Full-screen CarPlay", false },
  { "remap_knob", 6, 17, "Enable knob tilts", false },
  { "remap_touchpad", 7, 18, "Enable touchpad", false },
  { "tap_click", 46, 47, "Tap touchpad as click", false },
  { "two_finger", 30, 32, "Two fingers tap to back", false },
  { "knob_zoom", 61, 62, "Enable rotation as zoom", false },
  { "hud_guidance", 8, 19, "CarPlay directions in the HUD", false },
  { "hud_fill", 84, 85, "Fill toward the turn", false },
  { "hud_blink", 88, 89, "Blink near the turn", false },
  { "hud_debug", 108, 109, "HUD debug log", false },  // hud.h checks the file every 5 s: in the HMI and in mm-ipod (HUD-only)
  { "debug_log", 147, 148, "CarPlay debug log", false },  // CPA Refine 1.1.0: rghook reads it every 5 s ("카플레이 로그 수집")
  // v1.8.03: on unless the file is there; hud.h reads them every 5 s (in mm-ipod with the HUD-only menu)
  { "hud_eta", 230, 231, "HUD: arrival time instead of time left", false },  // v1.9.18 (hud_time_off before: its row reused)
  { "hud_offnavi_off", 234, 235, "Street name and drive time (off navi)", true, true },
  { "hud_compass_off", 238, 239, "Compass (off navi)", true, true },
  { "hud_song_off", 242, 243, "Song title on change", true, true },
  { "hud_bitmap_off", 470, 471, "HUD bitmap guidance", true, true },  // v1.9.18: on by default (v1.9.16-17: hud_bitmap, off)
  // CPA Refine 1.4.1_Test: the RPM screen in Sport, whatever the everyday screen (1.4.5_Test: OFF too) (src/widget.h reads it every 2 s).
  // The everyday screen itself (hud_widget, hud_widget_rpm) is kScreen's; hud_widget_song_off and hud_shift_light are out (widgetCarry)
  { "hud_sport_rpm_off", 774, 775, "HUD widget: RPM gauge in Sport", true, true },
  { "hud_route_sport_off", 780, 781, "CarPlay route: RPM gauge in Sport", true, true },  // 1.4.5_Test
};
bool g_media, g_padTilts;  // test switches media_gestures, touchpad_tilts

// "Touchpad sensitivity": radio buttons for the touchpad's size in Connectivity's carplay.ini (touchpad_mm, iniwide.h kConnPad); the
// iPhone moves further per slide on a bigger pad (car 2026-11-12: 50 and 100 mm slow, 250 mm good).
struct Level {
  unsigned action, model;
  u32 mm;
  const char *label;
};
const Level kSens[3] = { { 52, 55, 100, "Low" }, { 53, 56, 175, "Medium" }, { 54, 57, 250, "High" } };  // High = the car's 250
const char *const kPadMm = "/var/opt/hmi/data/rw/carplaymenu/touchpad_mm";
u32 flagNum(const char *path, u32 def, u32 lo, u32 hi);
u32 padMm() {
  return flagNum(kPadMm, 250, 10, 1000);
}
int sensLevel(u32 mm) {
  return mm < 138 ? 0 : mm < 213 ? 1 : 2;
}  // a hand-written value shows as the nearest level

// "HUD effects > Effect colour": radio buttons for hud_colour, the fill / blink colour index (hud.h); F54 palette at night
// (hud_probe.sh colours, 2026-11-13): 5 orange, 3 grey, 4 white (the route's own colour)
struct Colour {
  unsigned action, model;
  u32 index;
  const char *label;
  int pad;
};
const Colour kColours[3] = { { 96, 99, 5, "Orange", 0 }, { 97, 100, 3, "Grey", 0 }, { 98, 101, 4, "White", 0 } };
const char *const kHudColour = "/var/opt/hmi/data/rw/carplaymenu/hud_colour";
// CPA Refine 1.4.1_Test (the owner, 2026-12-22): page "HUD 위젯" (711): the everyday (D, S) screen, one of three. OFF: no hud_widget;
// 곡 정보: hud_widget; 시프트 인디케이터: hud_widget and hud_widget_rpm (always the RPM screen, whatever hud_sport_rpm_off says).
struct ScreenRow {
  unsigned action, model;
  const char *label;
};
const ScreenRow kScreen[3] = { { 690, 691, "off" }, { 694, 695, "song" }, { 772, 773, "RPM gauge" } };
const int kScreenN = 3;
const char *const kWidgetOn = "/var/opt/hmi/data/rw/carplaymenu/hud_widget";
const char *const kWidgetRpm = "/var/opt/hmi/data/rw/carplaymenu/hud_widget_rpm";
// CPA Refine 1.4.0_Test: page "Red Zone Setting" (741): the red zone, 4500 .. 7000 in steps of 500 (the owner: diesel cars too; a
// 520d's red zone is 5500), 6500 without a file (the owner, 2026-12-22). The rest follows from it: the
// yellow zone and the blinking from 85 % of it, the first light from half of it (1.4.4_Test, the owner: earlier; 9/10 and 9/14 before). A level writes hud_shift_rpm
// "<first> <blink> <red>" (src/widget.h reads it every 2 s). 1.4.1_Test: no 끄기 (743 / 752 unused): the lights belong to the gauge.
struct ShiftLv {
  unsigned action, model;
  u32 red, blink, first;
};
const ShiftLv kShift[6] = { { 744, 753, 4500, 3825, 2250 }, { 745, 754, 5000, 4250, 2500 },
                            { 746, 755, 5500, 4675, 2750 }, { 747, 756, 6000, 5100, 3000 }, { 748, 757, 6500, 5525, 3250 },
                            { 749, 758, 7000, 5950, 3500 } };
const int kShiftN = 6;
const unsigned kTextShift = 771;  // the page's line: "Red 6500 Blink 5525 Lights 3250"
const char *const kShiftRpm = "/var/opt/hmi/data/rw/carplaymenu/hud_shift_rpm";
int colourLevel() {
  u32 c = flagNum(kHudColour, 5, 0, 31);
  for (int k = 0; k < 3; k++)
    if (kColours[k].index == c)
      return k;
  return -1;
}

// "Car and HUD type" (1.4.0; in the main menu since 1.4.2): radio buttons for hud_car, which hud.h reads when it starts (readCar). The words and
// what each sets are in hud.h; Automatic keeps the detection.
struct CarType {
  unsigned action, model;
  const char *word, *label;
};
// MINI + HUD (mini_hud): 1.5.3, ghackt/Carplay-advanced-installer issue #45 (CPA_own: ids 163/164; upstream's 147/148 are our CarPlay debug log)
// BMW G series (g_series): v1.9.01, also writes kombi_g (the Ethernet KOMBI's G series changes, rgkombi.cpp / kombi.h); hud.h reads
// the word as Automatic
const int kNCars = 7;
// clang-format off
const CarType kCars[kNCars] = { { 124, 129, "auto", "Other (automatic)" },
                                { 125, 130, "6wa", "BMW 6WA cluster" },
                                { 126, 131, "6wb", "BMW 6WB cluster" },
                                { 127, 132, "6wb_hud", "BMW 6WB cluster + HUD" },
                                { 128, 133, "mini", "MINI" },
                                { 163, 164, "mini_hud", "MINI + HUD" },
                                { 246, 247, "g_series", "BMW G series (Ethernet cluster)" } };
// clang-format on
const char *const kHudCar = "/var/opt/hmi/data/rw/carplaymenu/hud_car";
// the radio button for the word in hud_car (no file or a word it does not know: Automatic)
int carLevel() {
  char w[16] = { 0 };
  int fd = open(kHudCar, 0);
  if (fd < 0)
    return 0;
  long n = read(fd, w, sizeof w - 1);
  close(fd);
  if (n < 0)
    n = 0;
  w[n] = 0;
  for (long i = 0; i < n; i++) {
    if (w[i] >= 'A' && w[i] <= 'Z')
      w[i] = (char)(w[i] - 'A' + 'a');
    if (w[i] == '-')
      w[i] = '_';
    if (w[i] == '\n' || w[i] == '\r' || w[i] == ' ')
      w[i] = 0;
  }
  for (int k = kNCars - 1; k > 0; k--) {
    const char *a = w, *b = kCars[k].word;
    while (*b && *a == *b)
      a++, b++;
    if (!*b && !*a)
      return k;
  }
  return 0;
}

void optPath(int i, char *buf, unsigned cap) {
  snprintf(buf, cap, "%s/%s", kCfgDir, g_options[i].file);
}
void loadOptions() {
  char p[128];
  for (int i = 0; i < OPT_N; i++) {
    optPath(i, p, sizeof p);
    g_options[i].on = g_options[i].inv ? !flagGet(p) : flagGet(p);
  }
  // v1.9.09: one "Debug log" row (Setup) for debug_log and hud_debug; a car with only one of them on gets both
  if (g_options[OPT_DBG].on != g_options[OPT_HUDDBG].on) {
    bool on = g_options[OPT_DBG].on || g_options[OPT_HUDDBG].on;
    mkdir(kCfgDir, 0777);
    for (int i = OPT_HUDDBG; i <= OPT_DBG; i++) {
      g_options[i].on = on;
      optPath(i, p, sizeof p);
      flagSet(p, on);
    }
  }
  snprintf(p, sizeof p, "%s/hud_lane_row", kCfgDir);  // v1.5: the cluster's lane row is gone (hud.h no longer reads it)
  unlink(p);
  snprintf(p, sizeof p, "%s/media_gestures", kCfgDir);
  g_media = flagGet(p);
  snprintf(p, sizeof p, "%s/touchpad_tilts", kCfgDir);
  g_padTilts = flagGet(p);
  // The menu of 2026-11-12 ("iDrive control"): every touchpad gesture needs "Enable touchpad", and a tap selects only with "Tap
  // touchpad as click". Switches from the menu before that keep doing what they did: once, on the first start with this plugin.
  snprintf(p, sizeof p, "%s/menu_v2", kCfgDir);
  if (!flagGet(p)) {
    mkdir(kCfgDir, 0777);
    char q[128];
    if ((g_options[OPT_TWO].on || g_media) && !g_options[OPT_PAD].on) {
      g_options[OPT_PAD].on = true;
      optPath(OPT_PAD, q, sizeof q);
      flagSet(q, true);
    }
    if (g_options[OPT_PAD].on) {
      g_options[OPT_TAP].on = true;
      optPath(OPT_TAP, q, sizeof q);
      flagSet(q, true);
    }
    flagSet(p, true);
    logLine("CarPlayMenu: switches of the old menu carried over (Enable touchpad / Tap touchpad as click)");
  }
  unlink(kRestart);
}

// ---- code patches in HmiMain3D ----------------------------------------------------------------------------------------------------
// The executable's text cannot be made writable: the page is replaced by a private anonymous copy.
// The words are written into the temporary copy before the swap, so the page is without code only during the mmap+memcpy.
struct Word {
  u32 addr, orig, neu;
};
// kTilt006 / kTilt1703 / kTilt1607 / kTilt1903 / kTilt1807: generated by build.sh from src/tilt_*.json
#include "out/tilt.inc"
// "Full-screen CarPlay" without the CARPLAY_FULLSCREEN coding. With it, variant 0x9C71 is set and CCarPlayActivity keeps it at +0x108
// (in the constructors, 0x43cd5c / 0x43ce68); with the flag it hides the side panel and sets IsCarPlayFullscreen in state 74001, which
// the MINI layout of fullscreenOn() uses for the 1180 px slot (the BMW common layout: the whole screen). The constructors run before
// the plugin loads, so the reads of the flag are what is forced "on": the six ldrb [rN, #0x108] in CCarPlayActivity and the variant
// query at 0x43c0c0 (blx -> mov r0, #1).
// clang-format off
const Word kFsCode[] = {
  { 0x43bbe0, 0xe5d00108, 0xe3a00001 },  // ldrb r0, [r0, #0x108] -> mov r0, #1
  { 0x43bbfc, 0xe5d00108, 0xe3a00001 },
  { 0x43c9ec, 0xe5d43108, 0xe3a03001 },  // ldrb r3, [r4, #0x108] -> mov r3, #1
  { 0x43d1f0, 0xe5d43108, 0xe3a03001 },
  { 0x43e4d0, 0xe5d43108, 0xe3a03001 },
  { 0x43e974, 0xe5d43108, 0xe3a03001 },
  { 0x43c0c0, 0xe12fff33, 0xe3a00001 },  // isVariantSet(0x9C71): blx r3 -> mov r0, #1
};
// The same seven places in ID5_1903-490-1837J Build 41 (issue #10): the getters, the reads in CCarPlayActivity and the variant query
// (movw r1, #0x9c71 before it). The fifth read is ldrb r3, [r5, #0x108] (the activity in r5, 006: r4), which is why the installer's
// scan (window f5) does not find the flag code in this build; mapped by hand from the stock file (sha256 027cf939...).
const Word kFsCode1903[] = {
  { 0x44d0dc, 0xe5d00108, 0xe3a00001 },  // ldrb r0, [r0, #0x108] -> mov r0, #1
  { 0x44d0f8, 0xe5d00108, 0xe3a00001 },
  { 0x44defc, 0xe5d43108, 0xe3a03001 },  // ldrb r3, [r4, #0x108] -> mov r3, #1
  { 0x44e770, 0xe5d43108, 0xe3a03001 },
  { 0x44fa40, 0xe5d53108, 0xe3a03001 },  // ldrb r3, [r5, #0x108] -> mov r3, #1
  { 0x44fee8, 0xe5d43108, 0xe3a03001 },
  { 0x44d5d0, 0xe12fff33, 0xe3a00001 },  // isVariantSet(0x9C71): blx r3 -> mov r0, #1
};
// The same seven places in ID5_1807-490-1809H Build 29 (BMW F11 retrofit, ghackt/Carplay-advanced-installer issue #2): 006_017_006's
// code moved by 0x2f28 (the last two reads by 0x2f40), all found by the installer's scan (f1..f7) and checked against the stock file
// (sha256 5e74cde5...); the variant query follows movw r1, #0x9c71 as in 006.
const Word kFsCode1807[] = {
  { 0x43eb08, 0xe5d00108, 0xe3a00001 },  // ldrb r0, [r0, #0x108] -> mov r0, #1
  { 0x43eb24, 0xe5d00108, 0xe3a00001 },
  { 0x43f914, 0xe5d43108, 0xe3a03001 },  // ldrb r3, [r4, #0x108] -> mov r3, #1
  { 0x440118, 0xe5d43108, 0xe3a03001 },
  { 0x441410, 0xe5d43108, 0xe3a03001 },
  { 0x4418b4, 0xe5d43108, 0xe3a03001 },
  { 0x43efe8, 0xe12fff33, 0xe3a00001 },  // isVariantSet(0x9C71): blx r3 -> mov r0, #1
};
// clang-format on

// ---- HMI builds ---------------------------------------------------------------------------------------------------------------------
// Addresses and offsets that depend on HmiMain3D. The build is chosen from version.txt; every word is still checked before it is written.
//   006_017_006  ID5_1803-510-1749MA Build 71
//   1703         ID5_1703-490-1650ZD Build 139 (NBTevo_M17345I, read from a car), mapped by matching functions with 006_017_006.
//                CCarPlayActivity::handleTouchInput 0x8f55cc and handleControllerInput 0x8f5e94 have the same code; CTouchData has one
//                more field before the finger list (list at +8/+0xc, origin at +0x1c, time at +0x18, each field 4 bytes later).
//                The CARPLAY_FULLSCREEN flag does not exist in this build's CCarPlayActivity (the getters return constants): "Full-screen
//                CarPlay" only changes the size, the layout's slot and side panel (names in strings; MINI pbw::patchFixed, BMW
//                pbw::patchCommon1703) and carplay.ini; no HMI word is written.
//   1607         ID5_1607-490-1610T Build 153 (NBTevo_ID5_1607_Release, BMW F20, read from a car; issue #8), mapped from 1703.
//                handleTouchInput 0x8b4d24 is restructured (each finger copied into the activity's own lists at +0xb8 / +0xc4 before
//                the send), but takes the same CTouchData (list +8/+0xc, origin +0x1c, 10-byte fingers) and has the same entry.
//                handleControllerInput 0x8b568c is 1703's code; the proxies of *(activity + 0xb0) sit 0xfc lower (controller +0x4d64,
//                playback +0x51b4, touchpad +0x4dd0, touchscreen +0x4e3c); the two send functions (0x1ec2a24 controller, 0x1ec2984
//                playback) are 0xa0 apart as in 1703 and serialise the same fields. No CARPLAY_FULLSCREEN flag. Its common layout
//                (202 KB) names everything by index (no LT_State_CarPlay string): pbw::patchCommon1607 widens the CarPlay state
//                (index 21238) as patchCommon1703 does (pbwBmw 3; tested in a BMW F20, 1.2.12), carplay.ini to 1440 / 1280. Its MINI
//                layout (17 KB) has no such state: a MINI of this build keeps the option off (pbw 0).
//   1903         ID5_1903-490-1837J Build 41 (NBTevo_ID5_1903_Release, head unit NBTevo_Q18491I; BMW F25 X3 issue #9, BMW F36 issue #10).
//                Found by the installer's scan and checked by hand against the stock HmiMain3D (sha256 027cf939...): handleTouchInput
//                0x44d53c and handleControllerInput 0x44e644 are 006's code (CTouchData +4/+8, origin +0x18), the proxies are 006's
//                (+0x4e60, +0x52b0), the send functions 0x2137d88 / 0x2137ce8; the controller send keeps "pressed" in r7 (tilt_1903.json).
//                It has 006's CARPLAY_FULLSCREEN flag (+0x108, kFsCode1903). Its common layout names its operands with strings (as
//                1703) but is already keyed on IsCarPlayFullscreen like 006's (pbw::hasFullscreenNamed): the flag is all it takes.
//   1807         ID5_1807-490-1809H Build 29 (NBTevo_ID5_1807_Release; BMW F11 NBT Evo retrofit, 6WB cluster with HUD;
//                ghackt/Carplay-advanced-installer issue #2). The installer's scan finds every place; checked by hand against the stock
//                HmiMain3D (sha256 5e74cde5...): handleTouchInput 0x43ef54 and handleControllerInput are 006_017_006's code moved by
//                0x2f28 (CTouchData +4/+8, time +0x14, origin +0x18; proxies +0x4e60 / +0x52b0), the send functions 0x1fd9fe4 /
//                0x1fd9f44 (0xa0 apart, the hook prologue push {r4-r8,fp,lr}; add fp,sp,#0x18 checked); "pressed" in r7 as in 1903
//                (tilt_1807.json). 006's CARPLAY_FULLSCREEN flag (+0x108, kFsCode1807). Its layouts and carplay.ini were not seen:
//                pbw 1 / pbwBmw 1 as 006 (the layout is checked, nothing written if it is not keyed on IsCarPlayFullscreen), ini 1
//                (iniwide.h only rewrites the narrow 900_540 / 800_480 sections and writes nothing if they are not there).
struct Build {
  const char *id, *tag;
  u32 touchFn, ctlSetFn, ctlProxy, playFn, playObj;  // see the touchpad hook below
  u32 tdFirst, tdEnd, tdTime, tdOrigin;  // CTouchData: finger list [first, end), time (ms), origin (1 screen, 2/3 touchpad)
  const Word *tilt;
  u32 tiltN;
  const Word *fs;
  u32 fsN;     // CARPLAY_FULLSCREEN flag reads forced on (0 = no flag)
  u32 pbw;     // MINI layout: 1 = pbw::patch (006, IsCarPlayFullscreen ?), 2 = pbw::patchFixed
  u32 pbwBmw;  // common layout (BMW): 1 = already "IsCarPlayFullscreen ? screenW" (pbw::hasFullscreen006 / hasFullscreenNamed,
               // nothing written),
               // 2 = pbw::patchCommon1703, 3 = pbw::patchCommon1607 (names as indices)
  u32 ini;     // 1 = carplay.ini full width too (iniwide.h: 1184 on the MINI, 1440 / 1280 on a BMW); 0 = layout only
};
// clang-format off
const Build kBuilds[] = {
  { "ID5_1803-510-1749MA Build 71", "006_017_006",
    /* touchFn, ctlSetFn, ctlProxy, playFn, playObj */ 0x43c02c, 0x1fd0d8c, 0x4e60, 0x1fd0cec, 0x52b0,
    /* tdFirst, tdEnd, tdTime, tdOrigin */             4, 8, 0x14, 0x18,
    /* tilt */ kTilt006, sizeof kTilt006 / sizeof kTilt006[0],
    /* fs */   kFsCode, sizeof kFsCode / sizeof kFsCode[0],
    /* pbw, pbwBmw, ini */ 1, 1, 1 },
  { "ID5_1703-490-1650ZD Build 139", "1703-490 Build 139",
    /* touchFn, ctlSetFn, ctlProxy, playFn, playObj */ 0x8f55cc, 0x20d9e50, 0x4e60, 0x20d9db0, 0x52b0,
    /* tdFirst, tdEnd, tdTime, tdOrigin */             8, 0xc, 0x18, 0x1c,
    /* tilt */ kTilt1703, sizeof kTilt1703 / sizeof kTilt1703[0],
    /* fs */   0, 0,                      // no CARPLAY_FULLSCREEN flag in this build
    /* pbw, pbwBmw, ini */ 2, 2, 1 },     // ini 1: the iPhone renders 1184 wide in the car (2026-11-12); 1180 kept it at "connecting"
  { "ID5_1607-490-1610T Build 153", "1607-490 Build 153",
    /* touchFn, ctlSetFn, ctlProxy, playFn, playObj */ 0x8b4d24, 0x1ec2a24, 0x4d64, 0x1ec2984, 0x51b4,
    /* tdFirst, tdEnd, tdTime, tdOrigin */             8, 0xc, 0x18, 0x1c,
    /* tilt */ kTilt1607, sizeof kTilt1607 / sizeof kTilt1607[0],
    /* fs */   0, 0,                      // no CARPLAY_FULLSCREEN flag in this build
    /* pbw, pbwBmw, ini */ 0, 3, 1 },     // common layout by index (patchCommon1607); the MINI layout has no CarPlay state
  { "ID5_1903-490-1837J Build 41", "1903-490 Build 41",
    /* touchFn, ctlSetFn, ctlProxy, playFn, playObj */ 0x44d53c, 0x2137d88, 0x4e60, 0x2137ce8, 0x52b0,
    /* tdFirst, tdEnd, tdTime, tdOrigin */             4, 8, 0x14, 0x18,
    /* tilt */ kTilt1903, sizeof kTilt1903 / sizeof kTilt1903[0],
    /* fs */   kFsCode1903, sizeof kFsCode1903 / sizeof kFsCode1903[0],
    /* pbw, pbwBmw, ini */ 1, 1, 0 },     // common layout keyed on IsCarPlayFullscreen (checked, nothing written); MINI: not seen;
                                          // ini 0: its carplay.ini is already 1440 / 1280 wide in every section (as 007's)
  { "ID5_1807-490-1809H Build 29", "1807-490 Build 29",
    /* touchFn, ctlSetFn, ctlProxy, playFn, playObj */ 0x43ef54, 0x1fd9fe4, 0x4e60, 0x1fd9f44, 0x52b0,
    /* tdFirst, tdEnd, tdTime, tdOrigin */             4, 8, 0x14, 0x18,
    /* tilt */ kTilt1807, sizeof kTilt1807 / sizeof kTilt1807[0],
    /* fs */   kFsCode1807, sizeof kFsCode1807 / sizeof kFsCode1807[0],
    /* pbw, pbwBmw, ini */ 1, 1, 1 },     // as 006_017_006, whose code it is
};
// clang-format on
const Build *g_build;  // 0 = unknown build: menu only, nothing is written into the HMI

const char *const kVersion = "/opt/hmi/ID5/data/ro/version.txt";
bool contains(const char *s, const char *w) {
  for (; *s; s++) {
    int k = 0;
    while (w[k] && s[k] == w[k])
      k++;
    if (!w[k])
      return true;
  }
  return false;
}
// build.tab: the installer's scan of an HMI build that is not in kBuilds (hmi_scan in carplay-advanced.sh, from HmiMain3D itself).
// It is used only when its first line ("hmi <version line>") is the running HMI's version line; every word is still compared with
// its expected original before it is written (patchWords), so a wrong scan changes nothing. Lines: "<name> <hex>" for the Build
// values, "tilt|fs <addr> <orig> <new>" for the patch words, "#" comments.
const char *const kBuildTab = "/var/opt/hmi/data/rw/Plugins/CarPlayMenu/build.tab";
Build g_tab;
Word g_tabTilt[40], g_tabFs[16];
char g_tabText[4096];

const char *hexWord(const char *p, u32 *out) {
  while (*p == ' ')
    p++;
  u32 n = 0;
  int k = 0;
  for (;; p++, k++) {
    int d = *p >= '0' && *p <= '9' ? *p - '0' : *p >= 'a' && *p <= 'f' ? *p - 'a' + 10 : -1;
    if (d < 0)
      break;
    n = n * 16 + (u32)d;
  }
  *out = n;
  return k ? p : 0;
}
u32 strLen(const char *s) {
  u32 n = 0;
  while (s[n])
    n++;
  return n;
}
bool startsWith(const char *s, const char *w) {
  while (*w)
    if (*s++ != *w++)
      return false;
  return true;
}
bool loadBuildTab(const char *version) {
  int fd = open(kBuildTab, 0);
  if (fd < 0)
    return false;
  long n = read(fd, g_tabText, sizeof g_tabText - 1);
  close(fd);
  if (n <= 0)
    return false;
  g_tabText[n] = 0;
  static const char *const kNames[] = { "touchFn",  "ctlSetFn", "ctlProxy", "playFn", "playObj", "tdFirst",
                                        "tdEnd",    "tdTime",   "tdOrigin", "pbw",    "pbwBmw",  "ini" };
  u32 *const fields[] = { &g_tab.touchFn, &g_tab.ctlSetFn, &g_tab.ctlProxy, &g_tab.playFn, &g_tab.playObj, &g_tab.tdFirst,
                          &g_tab.tdEnd,   &g_tab.tdTime,   &g_tab.tdOrigin, &g_tab.pbw,    &g_tab.pbwBmw,  &g_tab.ini };
  u32 seen = 0, nt = 0, nf = 0;
  bool hmiOk = false, bad = false;
  for (char *l = g_tabText; *l && !bad;) {
    char *e = l;
    while (*e && *e != '\n')
      e++;
    char *next = *e ? e + 1 : e;
    *e = 0;
    if (startsWith(l, "hmi ")) {
      const char *a = l + 4, *b = version;
      while (*a && *a == *b)
        a++, b++;
      hmiOk = !*a && !*b;
    } else if (startsWith(l, "tilt ") || startsWith(l, "fs ")) {
      bool tilt = l[0] == 't';
      Word w;
      const char *p = hexWord(l + (tilt ? 5 : 3), &w.addr);
      p = p ? hexWord(p, &w.orig) : 0;
      p = p ? hexWord(p, &w.neu) : 0;
      if (!p || (tilt ? nt >= sizeof g_tabTilt / sizeof g_tabTilt[0] : nf >= sizeof g_tabFs / sizeof g_tabFs[0]))
        bad = true;
      else if (tilt)
        g_tabTilt[nt++] = w;
      else
        g_tabFs[nf++] = w;
    } else if (*l && *l != '#') {
      u32 i = 0;
      while (i < sizeof kNames / sizeof kNames[0] && !(startsWith(l, kNames[i]) && l[strLen(kNames[i])] == ' '))
        i++;
      if (i == sizeof kNames / sizeof kNames[0] || !hexWord(l + strLen(kNames[i]), fields[i]))
        bad = true;
      else
        seen |= 1u << i;
    }
    l = next;
  }
  char b[240];
  if (bad || !hmiOk || seen != (1u << (sizeof kNames / sizeof kNames[0])) - 1) {
    snprintf(b, sizeof b, "CarPlayMenu: build.tab not used (%s)", bad ? "unreadable line" : !hmiOk ? "for another HMI build" : "values missing");
    logLine(b);
    return false;
  }
  g_tab.id = version;
  g_tab.tag = "scanned (build.tab)";
  g_tab.tilt = nt ? g_tabTilt : 0;
  g_tab.tiltN = nt;
  g_tab.fs = nf ? g_tabFs : 0;
  g_tab.fsN = nf;
  return true;
}

void detectBuild() {
  static char v[160];   // g_tab.id points here when build.tab is used
  int fd = open(kVersion, 0);
  long n = fd >= 0 ? read(fd, v, sizeof v - 1) : -1;
  if (fd >= 0)
    close(fd);
  if (n < 0)
    n = 0;
  v[n] = 0;
  for (long i = 0; i < n; i++)
    if (v[i] == '\n' || v[i] == '\r') {
      v[i] = 0;
      break;
    }
  g_build = 0;
  for (u32 i = 0; i < sizeof kBuilds / sizeof kBuilds[0]; i++)
    if (contains(v, kBuilds[i].id))
      g_build = &kBuilds[i];
  if (!g_build && loadBuildTab(v))
    g_build = &g_tab;
  char b[240];
  if (g_build)
    snprintf(b, sizeof b, "CarPlayMenu: HMI build %s (%s)", g_build->tag, v);
  else
    snprintf(b, sizeof b, "CarPlayMenu: HMI build '%s': no HMI patch for it (not needed: the menu and HUD directions work)", v);  // 1.2.0
  logLine(b);
}

#define PROT_RW              0x300
#define PROT_RWX             0x700
#define MAP_PRIV_ANON        0x80002
#define MAP_PRIV_ANON_FIXED  0x80012
#define MS_INVALIDATE_ICACHE 0x10

bool writePage(u32 pg, const Word *w, u32 n) {
  u8 *tmp = (u8 *)mmap(0, 0x1000, PROT_RW, MAP_PRIV_ANON, -1, 0);
  if ((long)tmp == -1) {
    logLine("CarPlayMenu: patch: mmap tmp failed");
    return false;
  }
  memcpy(tmp, (void *)pg, 0x1000);
  for (u32 i = 0; i < n; i++)
    if ((w[i].addr & ~0xfffu) == pg)
      *(u32 *)(tmp + (w[i].addr & 0xfff)) = w[i].neu;
  void *r = mmap((void *)pg, 0x1000, PROT_RWX, MAP_PRIV_ANON_FIXED, -1, 0);
  if ((long)r == -1) {
    munmap(tmp, 0x1000);
    logLine("CarPlayMenu: patch: mmap fixed failed");
    return false;
  }
  memcpy((void *)pg, tmp, 0x1000);
  munmap(tmp, 0x1000);
  msync((void *)pg, 0x1000, MS_INVALIDATE_ICACHE);
  return true;
}
// Checks all originals (a word that already has the new value counts as done); nothing is written if any differs.
bool patchWords(const char *name, const Word *w, u32 n) {
  char b[160];
  for (u32 i = 0; i < n; i++) {
    u32 cur = *(volatile u32 *)w[i].addr;
    if (cur != w[i].orig && cur != w[i].neu) {
      snprintf(b, sizeof b, "CarPlayMenu: %s: word at %x is %x, expected %x: other HMI build, nothing written", name, w[i].addr,
               cur, w[i].orig);
      logLine(b);
      return false;
    }
  }
  u32 done[16];
  u32 nd = 0;
  for (u32 i = 0; i < n; i++) {
    u32 pg = w[i].addr & ~0xfffu, k = 0;
    while (k < nd && done[k] != pg)
      k++;
    if (k < nd)
      continue;
    if (nd == 16 || !writePage(pg, w, n))
      return false;
    done[nd++] = pg;
  }
  snprintf(b, sizeof b, "CarPlayMenu: %s: %u words written", name, n);
  logLine(b);
  return true;
}

// ---- controller touchpad ("Enable touchpad" and its options) --------------------------------------------------------------------
// CCarPlayActivity::handleTouchInput (0x43c02c) gets the CTouchData of the controller's touchpad (origin 2/3) and sends it to CarPlay as
// CarPlayTouchPadInput. With "Enable touchpad" (OPT_PAD) the hook decides per gesture (from the first finger down to the last one up)
// what goes to CarPlay:
//   * one finger goes on to CarPlay's touchpad (declared in Connectivity's carplay.ini, iniwide.h); with the test switch touchpad_tilts it
//     scrolls instead: every kStep of slide from the anchor is a tilt in the dominant direction, already while moving, and the anchor
//     moves along. The tilt goes out through the same send handleControllerInput uses (CAuxIn_CarPlayControllerInput,
//     0x1fd0d8c: proxy, rotation, press, back, up, down, left, right, voice).
//   * "Tap touchpad as click" (OPT_TAP): a short one-finger tap = press (CarPlay's touchpad has no select).
//   * "Two fingers" (OPT_TWO): two-finger slides (their centre) = tilts, a short two-finger tap = back.
//   * test switch media_gestures (without "Two fingers"): two fingers up/down change the volume every kVolStep while sliding
//     (AudioMaster VolumeActual over MOST, hud.h); right/left, once per gesture, next/previous track (the
//     CAuxIn_iAP2PlaybackControl request to the iPhone that the HMI uses for the steering wheel's track buttons).
// Two fingers only become a slide if the centre moves more than the distance between them changes; otherwise it is a pinch and goes to
// CarPlay as a two-finger touchpad (original code + libcppinch.so in Connectivity; in the car the controller does not report the second
// finger's position, so this does not happen). Screen touches (origin 1) and the touchpad without "Enable touchpad" go to the original code.
// Per build (Build): touchFn = CCarPlayActivity::handleTouchInput(this, CTouchData**); ctlSetFn = CPxyAuxiliaryInput::
// CAuxIn_CarPlayControllerInput "Set", at *(activity + 0xb0) + ctlProxy (as in handleControllerInput); playFn =
// CAuxIn_iAP2PlaybackControl "StartResult"(u8 code), at *(activity + 0xb0) + playObj (CDevExternalDevicesSkipDevice: +0x52b0).
const int kStep = 64;     // slide per tilt, of 0..511
const int kVolStep = 40;  // vertical two-finger slide per volume step
const int kTrack = 90;    // horizontal two-finger slide to change track
const int kDecide = 24;   // movement before deciding between slide and pinch
const u32 kTapMs = 350;   // tap: shorter than this and without moving kDecide

typedef void (*TouchFn)(void *, void **);
typedef void (*CtlSetFn)(void *, u32 rot, u32 press, u32 back, u32 up, u32 down, u32 left, u32 right, u32 voice);
typedef int (*PlayFn)(void *, u32 code);
TouchFn g_touchOrig;
bool g_touchHooked;

struct Finger {
  bool on;
  int x0, y0, x, y;
};
Finger g_fingers[2];
enum Mode {
  M_NONE,
  M_ONE,
  M_UNDECIDED,
  M_PINCH,
  M_ARROWS,
  M_VOLUME,
  M_TRACK,
  M_PASS
};
struct Gesture {
  bool active;
  u32 t0;
  int maxF, first;
  bool moved;
  int travel;
  int ax, ay;
  Mode two;
  bool fwd;
  int dist0;
};  // first: id of the 1st finger
Gesture g_gesture;

void ctlSend(void *act, u32 rot, int dir, u32 on, u32 press = 0, u32 back = 0) {
  void *proxy = (void *)(*(u32 *)((u8 *)act + 0xb0) + g_build->ctlProxy);
  u32 d[4] = { 0, 0, 0, 0 };
  if (dir >= 0)
    d[dir] = on;
  ((CtlSetFn)g_build->ctlSetFn)(proxy, rot, press, back, d[0], d[1], d[2], d[3], 0);
}
void ctlDirection(void *act, int dir) {  // 0 up, 1 down, 2 left, 3 right
  static const char *const nm[4] = { "up", "down", "left", "right" };
  char b[80];
  snprintf(b, sizeof b, "CarPlayMenu: touchpad -> %s", nm[dir]);
  dlogLine(b);
  ctlSend(act, 0, dir, 1);
  ctlSend(act, 0, dir, 0);
}
void ctlButton(void *act, bool back) {
  dlogLine(back ? "CarPlayMenu: touchpad two-finger tap -> back" : "CarPlayMenu: touchpad tap -> select");
  if (back) {
    ctlSend(act, 0, -1, 0, 0, 1);
    ctlSend(act, 0, -1, 0, 0, 0);
  } else {
    ctlSend(act, 0, -1, 0, 1, 0);
    ctlSend(act, 0, -1, 0, 0, 0);
  }
}
void playControl(void *act, bool next) {  // track button: press (0x80 | code) and release (code); 2 next, 3 previous
  void *obj = (void *)(*(u32 *)((u8 *)act + 0xb0) + g_build->playObj);
  u32 c = next ? 2 : 3;
  dlogLine(next ? "CarPlayMenu: media gesture -> next track" : "CarPlayMenu: media gesture -> previous track");
  ((PlayFn)g_build->playFn)(obj, 0x80 | c);
  ((PlayFn)g_build->playFn)(obj, c);
}
void mediaVolume(int steps);  // hud.h: AudioMaster VolumeActual Increment / Decrement
int absInt(int v) {
  return v < 0 ? -v : v;
}
// direction of a slide (dx, dy): 0 up, 1 down, 2 left, 3 right
int dirOf(int dx, int dy) {
  return absInt(dx) > absInt(dy) ? (dx > 0 ? 3 : 2) : (dy > 0 ? 1 : 0);
}

void padWrite(const Finger *f);
// Calls the original code with each finger's state changed: from -> to (0 = all) — "move" becomes "down" in the first send of a gesture
// that starts in the middle, and all become "up" (3) when the gesture stops going to CarPlay.
void origWith(void *self, void **ref, u8 from, u8 to) {
  u8 *td = (u8 *)*ref, *e = *(u8 **)(td + g_build->tdEnd);
  u8 saved[2] = { 0, 0 };
  int k = 0;
  for (u8 *q = *(u8 **)(td + g_build->tdFirst); q && q + 10 <= e && k < 2; q += 10, k++) {
    saved[k] = q[7];
    if (!from || q[7] == from)
      q[7] = to;
  }
  g_touchOrig(self, ref);
  k = 0;
  for (u8 *q = *(u8 **)(td + g_build->tdFirst); q && q + 10 <= e && k < 2; q += 10, k++)
    q[7] = saved[k];
}

// The first event after the hook goes to the log with the start of the CTouchData, to check the build's offsets in a car.
void logTouchHeader(const u8 *td) {
  static bool done;
  if (done || !td)
    return;
  done = true;
  const u32 *w = (const u32 *)td;
  char b[200];
  snprintf(b, sizeof b, "CarPlayMenu: touch data (%s): %x %x %x %x %x %x %x %x", g_build->tag, w[0], w[1], w[2], w[3], w[4], w[5],
           w[6], w[7]);
  logLine(b);
}

// Test switch touch_log: the first 120 touchpad events after the HMI starts go to the log raw (origin, time, entry bytes), to read
// how the car's controller reports one and two fingers.
void logTouchRaw(const u8 *td) {
  static int left = -1;
  if (left < 0) {
    char p[128];
    snprintf(p, sizeof p, "%s/touch_log", kCfgDir);
    left = flagGet(p) ? 120 : 0;
  }
  if (left <= 0 || !td)
    return;
  left--;
  const u8 *f = *(u8 *const *)(td + g_build->tdFirst), *e = *(u8 *const *)(td + g_build->tdEnd);
  long n = (f && e > f) ? (long)(e - f) : 0;
  if (n > 48)
    n = 48;
  char b[200];
  int o = snprintf(b, sizeof b, "CarPlayMenu: touch raw org %u t %u n %ld:", *(const u32 *)(td + g_build->tdOrigin),
                   *(const u32 *)(td + g_build->tdTime), (long)((f && e > f) ? e - f : 0));
  for (long i = 0, k = 0; i < n && o < (int)sizeof b - 4; i++, k = k == 9 ? 0 : k + 1)  // a space before each 10-byte entry
    o += snprintf(b + o, sizeof b - o, "%s%02x", k ? "" : " ", f[i]);
  logLine(b);
}

void touchHook(void *self, void **ref) {
  u8 *td = ref ? (u8 *)*ref : 0;
  logTouchHeader(td);
  logTouchRaw(td);
  u32 origin = td ? *(u32 *)(td + g_build->tdOrigin) : 0;
  bool pad = g_options[OPT_PAD].on, tapClick = g_options[OPT_TAP].on, two = g_options[OPT_TWO].on, media = g_media && !two;
  if (!pad || (origin != 2 && origin != 3)) {
    g_touchOrig(self, ref);
    return;
  }
  u32 now = *(u32 *)(td + g_build->tdTime);  // time of the touch (ms), from the CTouchData
  Gesture &gesture = g_gesture;
  u8 *f = *(u8 **)(td + g_build->tdFirst), *e = *(u8 **)(td + g_build->tdEnd);
  int fingersBefore = g_fingers[0].on + g_fingers[1].on;  // fingers before this event: the last movement may come with the release
  // finger: u16 x, u16 y, u16 z, u8 type, u8 state (1 down, 2 move, 3 up), u8 id. In the car (HMI 1703, touch_log 2026-11-12) the
  // second finger comes without a position: x = y = z = 0xffff and the same id 0 as the first; it counts as finger 2 resting on finger 1
  // (the two-finger slide moves with the first one's point; a pinch cannot be measured).
  for (int k = 0; f && f + 10 <= e; f += 10, k++) {
    u32 id = f[8];
    int x = *(u16 *)f, y = *(u16 *)(f + 2);
    u8 st = f[7];
    bool blind = x == 0xffff && y == 0xffff;
    if (blind) {
      if (k == 0)
        continue;
      id = 1;
      x = g_fingers[0].x;
      y = g_fingers[0].y;
    }
    if (id > 1)
      continue;
    Finger &g = g_fingers[id];
    if (st == 1 || (st == 2 && !g.on)) {
      g.on = true;
      g.x0 = g.x = x;
      g.y0 = g.y = y;
    } else if (st == 2) {
      g.x = x;
      g.y = y;
    } else {
      g.on = false;
      g.x = x;
      g.y = y;
    }
  }
  int fingersDown = g_fingers[0].on + g_fingers[1].on;
  if (fingersDown && !gesture.active) {  // start of the gesture
    gesture.active = true;
    gesture.t0 = now;
    gesture.maxF = 0;
    gesture.moved = false;
    gesture.travel = 0;
    gesture.two = M_NONE;
    gesture.fwd = false;
    gesture.first = g_fingers[0].on ? 0 : 1;
    gesture.ax = g_fingers[gesture.first].x;
    gesture.ay = g_fingers[gesture.first].y;
  }
  bool oneMine = g_padTilts && !two;  // one finger: our tilts (touchpad_tilts); otherwise it goes to CarPlay as touchpad
  if (fingersDown > gesture.maxF) {
    gesture.maxF = fingersDown;
    if (fingersDown == 2) {  // the second finger came: anchor at the centre, starting distance for the pinch
      gesture.ax = (g_fingers[0].x + g_fingers[1].x) / 2;
      gesture.ay = (g_fingers[0].y + g_fingers[1].y) / 2;
      gesture.dist0 = absInt(g_fingers[0].x - g_fingers[1].x) + absInt(g_fingers[0].y - g_fingers[1].y);
      gesture.two = M_UNDECIDED;
      if (gesture.fwd) {
        origWith(self, ref, 0, 3);
        gesture.fwd = false;
      }  // the finger that went to CarPlay leaves; two fingers wait for the decision
    }
  }
  bool lift = fingersDown < fingersBefore;  // the final position of the finger that lifted still counts (an idle HMI merges events)
  if (gesture.maxF == 1 && (fingersDown == 1 || (lift && fingersBefore == 1))) {  // ---- one finger ----
    const Finger &a = g_fingers[gesture.first];
    gesture.travel =
        absInt(a.x - a.x0) + absInt(a.y - a.y0) > gesture.travel ? absInt(a.x - a.x0) + absInt(a.y - a.y0) : gesture.travel;
    if (oneMine) {
      int dx = a.x - gesture.ax, dy = a.y - gesture.ay;
      if (absInt(dx) >= kStep || absInt(dy) >= kStep) {
        ctlDirection(self, dirOf(dx, dy));
        gesture.ax = a.x;
        gesture.ay = a.y;
        gesture.moved = true;
      }
    } else {
      g_touchOrig(self, ref);
      gesture.fwd = fingersDown > 0;
    }
  } else if (gesture.maxF == 2 && (fingersDown == 2 || (lift && fingersBefore == 2))) {  // ---- two fingers ----
    int cx = (g_fingers[0].x + g_fingers[1].x) / 2, cy = (g_fingers[0].y + g_fingers[1].y) / 2, dx = cx - gesture.ax,
        dy = cy - gesture.ay;
    int dd = absInt(g_fingers[0].x - g_fingers[1].x) + absInt(g_fingers[0].y - g_fingers[1].y) - gesture.dist0;
    if (gesture.two == M_UNDECIDED && (absInt(dx) >= kDecide || absInt(dy) >= kDecide || absInt(dd) >= kDecide)) {
      bool slide = absInt(dx) + absInt(dy) > absInt(dd);
      if (!slide)
        gesture.two = M_PINCH;
      else if (two)
        gesture.two = M_ARROWS;
      else if (media)
        gesture.two = absInt(dx) > absInt(dy) ? M_TRACK : M_VOLUME;
      else
        gesture.two = M_PASS;
      gesture.moved = true;
      if (gesture.two == M_PINCH)
        dlogLine("CarPlayMenu: touchpad two fingers -> pinch to CarPlay");
      if (gesture.two == M_PASS)
        dlogLine("CarPlayMenu: touchpad two fingers -> passed to CarPlay");
    }
    if (gesture.two == M_PINCH || gesture.two == M_PASS) {
      if (gesture.fwd)
        g_touchOrig(self, ref);
      else if (!lift) {
        origWith(self, ref, 2, 1);
        gesture.fwd = true;
      }
    } else if (gesture.two == M_ARROWS) {
      if (absInt(dx) >= kStep || absInt(dy) >= kStep) {
        ctlDirection(self, dirOf(dx, dy));
        gesture.ax = cx;
        gesture.ay = cy;
      }
    } else if (gesture.two == M_VOLUME) {
      if (absInt(dy) >= kVolStep) {
        int n = dy / kVolStep;
        mediaVolume(-n);
        gesture.ay += n * kVolStep;
      }  // up (smaller y) = louder
    } else if (gesture.two == M_TRACK) {
      if (absInt(dx) >= kTrack) {
        playControl(self, dx > 0);
        gesture.two = M_NONE;
      }  // once per gesture
    }
  } else if (gesture.fwd)
    g_touchOrig(self, ref);              // a finger leaving a gesture that went to CarPlay
  if (!fingersDown && gesture.active) {  // ---- end of the gesture ----
    gesture.active = false;
    bool tap = !gesture.moved && now - gesture.t0 < kTapMs && gesture.travel < kDecide &&
               (gesture.two == M_UNDECIDED || gesture.two == M_NONE);
    if (tap && gesture.maxF == 2 && two)
      ctlButton(self, true);
    else if (tap && gesture.maxF == 1 && (tapClick || oneMine))
      ctlButton(self, false);  // CarPlay's touchpad has no select (car)
    if (gesture.fwd)
      gesture.fwd = false;
  }
  padWrite(g_fingers);  // both fingers for libcppinch.so (pinch in Connectivity)
}

// ---- knob directions ------------------------------------------------------------------------------------------------------------
// Up/down/left/right never reach the iPhone through the HMI's controller message: Connectivity turns it into a KnobEvent without
// directions (button type, rotation, pressed), and the knob HID has X/Y only with [KnobInput] NudgeSupport (iniwide.h). Found in the car
// (HMI ID5_1703-490) and the same in 006_017_006. So the send function (CAuxIn_CarPlayControllerInput "Set", g_build->ctlSetFn) is hooked:
// every direction there — the controller tilts once the carplay_tilt patch routes them here, and the touchpad gestures (ctlSend) —
// goes to /dev/shmem/carplaymenu-knob, where libcppinch.so in Connectivity turns it into CCarplayServiceMgr::setKnobEvt(..., x, y, 0)
// (src/pinch.c); the HMI's own call goes on with the directions cleared (they came out as "select" otherwise).
const char *const kKnob = "/dev/shmem/carplaymenu-knob";
void knobWrite(int x, int y, u32 released = 0) {  // struct knob in pinch.c; "ms" carries the flag: 1 = the direction x, y let go
  struct {
    u32 magic, seq, ms;
    int x, y;
  } r;
  static u32 seq;
  r.magic = 0x4b4e4231u;
  r.seq = ++seq;
  r.ms = released;
  r.x = x;
  r.y = y;
  int fd = open(kKnob, O_WRONLY | O_CREAT | O_TRUNC, 0666);
  if (fd < 0)
    return;
  long w = write(fd, &r, sizeof r);
  (void)w;
  close(fd);
}
CtlSetFn g_ctlOrig;
bool g_ctlHooked;
// A call without a direction after one is its release: written with the flag, so libcppinch can repeat a held tilt until then (its
// test switch knob_repeat); the direction goes with it, in case the press was overwritten before libcppinch read it (the touchpad
// sends both at once). The test switch ctl_log logs every call (to see what the controller sends while a tilt is held).
bool g_ctlHeld;
int g_ctlX, g_ctlY;
void controllerHook(void *proxy, u32 rot, u32 press, u32 back, u32 up, u32 down, u32 left, u32 right, u32 voice) {
  static int logLeft = -1;
  if (logLeft < 0) {
    char p[128];
    snprintf(p, sizeof p, "%s/ctl_log", kCfgDir);
    logLeft = flagGet(p) ? 200 : 0;
  }
  if (logLeft > 0) {
    logLeft--;
    char b[120];
    snprintf(b, sizeof b, "CarPlayMenu: ctl #%d rot=%d press=%u back=%u up=%u down=%u left=%u right=%u voice=%u", 200 - logLeft,
             (int)rot, press, back, up, down, left, right, voice);
    logLine(b);
  }
  if (up || down || left || right) {
    int x = right ? 1 : left ? -1 : 0, y = down ? 1 : up ? -1 : 0;
    knobWrite(x, y);
    g_ctlHeld = true;
    g_ctlX = x;
    g_ctlY = y;
    char b[64];
    snprintf(b, sizeof b, "CarPlayMenu: knob direction x=%d y=%d", x, y);
    dlogLine(b);
  } else if (g_ctlHeld) {
    knobWrite(g_ctlX, g_ctlY, 1);
    g_ctlHeld = false;
  }
  if (rot || press || back || voice || !(up || down || left || right))  // a direction alone is not passed on
    g_ctlOrig(proxy, rot, press, back, 0, 0, 0, 0, voice);
}
// Entry hook: the first two instructions (push {r4-r8,fp,lr}; add fp,sp,#0x18 in both builds) go to a trampoline.
bool installCtlHook() {
  if (g_ctlHooked)
    return true;
  if (!g_build) {
    logLine("CarPlayMenu: knob: unknown HMI build, not hooked");
    return false;
  }
  u32 fn = g_build->ctlSetFn, *p = (u32 *)fn;
  if (p[0] != 0xe92d49f0 || p[1] != 0xe28db018) {
    logLine("CarPlayMenu: knob: controller send not found (other HMI build), not hooked");
    return false;
  }
  u32 *t = (u32 *)mmap(0, 0x1000, PROT_RWX, MAP_PRIV_ANON, -1, 0);
  if ((long)t == -1) {
    logLine("CarPlayMenu: knob: mmap failed");
    return false;
  }
  t[0] = p[0];
  t[1] = p[1];
  t[2] = 0xe51ff004;
  t[3] = fn + 8;
  msync(t, 0x1000, MS_INVALIDATE_ICACHE);
  g_ctlOrig = (CtlSetFn)(void *)t;
  Word w[2] = { { fn, 0xe92d49f0, 0xe51ff004 }, { fn + 4, 0xe28db018, (u32)(void *)&controllerHook } };
  g_ctlHooked = patchWords("knob directions hook", w, 2);
  return g_ctlHooked;
}

bool installTouchHook() {
  if (g_touchHooked)
    return true;
  if (!g_build) {
    logLine("CarPlayMenu: touchpad: unknown HMI build, not hooked");
    return false;
  }
  const u32 kTouchFn = g_build->touchFn;
  u32 *p = (u32 *)kTouchFn;
  if (p[0] != 0xe92d4ff0 || p[1] != 0xe28db020 || *(u32 *)g_build->ctlSetFn != 0xe92d49f0 ||
      *(u32 *)g_build->playFn != 0xe92d4870) {
    logLine("CarPlayMenu: touchpad: handleTouchInput / controller send not found (other HMI build), not hooked");
    return false;
  }
  u32 *t = (u32 *)mmap(0, 0x1000, PROT_RWX, MAP_PRIV_ANON, -1, 0);  // trampoline: the 2 original instructions and the jump back
  if ((long)t == -1) {
    logLine("CarPlayMenu: touchpad: mmap failed");
    return false;
  }
  t[0] = p[0];
  t[1] = p[1];
  t[2] = 0xe51ff004;
  t[3] = kTouchFn + 8;  // ldr pc,[pc,#-4]
  msync(t, 0x1000, MS_INVALIDATE_ICACHE);
  g_touchOrig = (TouchFn)(void *)t;
  Word w[2] = { { kTouchFn, 0xe92d4ff0, 0xe51ff004 }, { kTouchFn + 4, 0xe28db020, (u32)(void *)&touchHook } };
  g_touchHooked = patchWords("touchpad hook", w, 2);
  return g_touchHooked;
}

}  // namespace
#include "pbwpatch.h"
#include "iniwide.h"
#ifdef CPM_HUD_ONLY
// CPA Refine 1.1.4 (G series only): the HUD-only menu draws nothing on MOST (the KOMBI gets the guidance from librghook-kombi.so in
// mm-ipod), so hud.h (the MOST HUDTerminal drawing, its pictures and its MOST client) is not built in; the few calls left in this file
// are these stand-ins. Before 1.1.4 the menu only listened for the BMW navigation's MOST set-up here ("no MOST set-up to learn").
extern "C" {
void *dlopen(const char *, int);
void *dlsym(void *, const char *);
int pthread_create(int *, const void *, void *(*)(void *), void *);
int usleep(unsigned);
int sched_yield(void);
void *calloc(__SIZE_TYPE__, __SIZE_TYPE__);
struct hud_timespec {
  long sec;
  long nsec;
};
int clock_gettime(int, struct hud_timespec *);
}
namespace hud {
void (*g_log)(const char *) = 0;
bool (*g_debug)() = 0;
u32 nowMs() {
  hud_timespec t;
  clock_gettime(2 /* CLOCK_MONOTONIC */, &t);
  return (u32)(t.sec * 1000 + t.nsec / 1000000);
}
void learnSetup() {}
void enable(bool) {}
void start() {}
bool volume(int) {
  return false;
}
}  // namespace hud
#else
#error "CPA Refine 1.1.4 builds the HUD-only menu only (-DCPM_HUD_ONLY): the full plugin and hud.h are gone (G series only)"
#endif
extern "C" int pthread_detach(int);  // v1.5.03: was declared by cprestart.h (Restart CarPlay, taken out)
namespace {

bool touchAny() {
  return g_options[OPT_PAD].on;
}  // the touchpad options act only with "Enable touchpad"
// "Media gestures", volume: the same request as a volume control on MOST, AudioMaster (0x20/00) VolumeActual (0x200) Increment /
// Decrement with the number of steps (u8, like the Increment sends of the HMI's CPxyAudioMaster proxy), through hud.h's MOST client.
void mediaVolume(int steps) {
  if (!steps)
    return;
  char b[80];
  snprintf(b, sizeof b, "CarPlayMenu: media gesture -> volume %s%d", steps > 0 ? "+" : "", steps);
  dlogLine(b);
  if (!hud::volume(steps))
    logLine("CarPlayMenu: media gesture: AudioMaster not reachable on MOST");
}

// The size the iPhone draws comes from Connectivity's carplay.ini (section 750_480 on the MINI, 711_480 with display resolution 1; the same
// file in 006_017_006 and 1703): without changing it, the 750 px video would be stretched over the 1180 slot. A copy with both sections at
// 1184 (Width, PhysicalWidth 194; dstw 1180: the iPhone declines 1180, iniwide.h) is linked over it (ln -sP); Connectivity reads it when
// it starts (restart.sh restarts the CONN_MOCCA package; boot.sh makes the link again). On a BMW the sections are 900_540 (10.25") and
// 800_480 (8.8"), made 1440 x 540 and 1280 x 480: the whole screen, as the common layout's full-width slot.
const char *const kIni = "/opt/conn/data/carplay/carplay.ini";
const char *const kIniFs = "/var/opt/hmi/data/rw/carplaymenu/carplay.ini";
bool fsAvailable();
bool g_fsOk;  // fullscreenOn() put the wide layout in place (or the HMI's own full-width slot is there)
bool brandMini();
bool knobDirs() {
  return g_options[OPT_KNOB].on || touchAny();
}  // the knob directions are used (tilts or touchpad gestures)
bool needConn() {
  return knobDirs() || g_options[OPT_ZOOM].on;
}  // Connectivity with libcppinch.so (directions, rotation as zoom)
// Connectivity's working copy (ini::patchConn): what CarPlay reads, once, when Connectivity starts; boot.sh links the plugin's copy
// before that. The template copy below stays for the case Connectivity writes the working copy anew (coding change).
const char *const kConn = "/var/opt/conn/carplay/carplay.ini";
const char *const kConnFs = "/var/opt/hmi/data/rw/carplaymenu/carplay-conn.ini";
// a number in a test switch file (e.g. touchpad_mm "80"), def if absent or out of lo..hi
u32 flagNum(const char *path, u32 def, u32 lo, u32 hi) {
  int fd = open(path, 0);
  if (fd < 0)
    return def;
  char b[16];
  long n = read(fd, b, sizeof b - 1);
  close(fd);
  u32 v = 0;
  bool any = false;
  for (long i = 0; i < n && b[i] >= '0' && b[i] <= '9' && v < 100000; i++) {
    v = v * 10 + (u32)(b[i] - '0');
    any = true;
  }
  return any && v >= lo && v <= hi ? v : def;
}
bool connIniApply(bool wide, bool nudge, bool pad, bool ts) {
  pathmgr_unlink(kConn);  // reads Connectivity's own file
  if (!wide && !nudge && !pad && !ts) {
    unlink(kConnFs);
    logLine("CarPlayMenu: Connectivity's carplay.ini: original");
    return true;
  }
  int fd = open(kConn, 0);
  if (fd < 0) {
    unlink(kConnFs);
    logLine("CarPlayMenu: Connectivity's carplay.ini not there (yet)");
    return false;
  }
  const u32 cap = 64 * 1024;
  u8 *b = (u8 *)malloc(cap), *o = (u8 *)malloc(cap + 512);
  u32 n = 0, m = 0;
  long r;
  while (b && o && n < cap && (r = read(fd, b + n, cap - n)) > 0)
    n += (u32)r;
  close(fd);
  // the touchpad's size for the iPhone, which scales a slide by it ("Touchpad sensitivity"; 50 and 100 mm felt slow in the car, 250 better)
  u32 mm = padMm();
  char ps[200];
  snprintf(ps, sizeof ps, ini::kConnPad, mm, mm);
  // test switch screen_size "<width> <height> <mm wide> <mm high>" (with Full-screen): what the iPhone is told, for size tries
  char sw[24], sh[24], spw[32], sph[32];
  const char *scr[4] = { 0, 0, 0, 0 };
  char sl[64] = "";
  const char *ww = "Width=1184";  // the full-screen width patchConn used
  {
    u32 v[4] = { 0, 0, 0, 0 };
    int k = 0;
    int fd = open("/var/opt/hmi/data/rw/carplaymenu/screen_size", 0);
    if (fd >= 0) {
      char t[64];
      long r = read(fd, t, sizeof t - 1);
      close(fd);
      for (long j = 0; j < r && k < 4; j++)
        if (t[j] >= '0' && t[j] <= '9') {
          v[k] = v[k] * 10 + (u32)(t[j] - '0');
          if (j + 1 == r || t[j + 1] < '0' || t[j + 1] > '9')
            k++;
        }
    }
    if (k >= 1 && v[0] >= 320 && v[0] <= 4096) {
      snprintf(sw, sizeof sw, "Width=%u", v[0]);
      scr[0] = sw;
    }
    if (k >= 2 && v[1] >= 240 && v[1] <= 2160) {
      snprintf(sh, sizeof sh, "Height=%u", v[1]);
      scr[1] = sh;
    }
    if (k >= 3 && v[2] >= 50 && v[2] <= 1000) {
      snprintf(spw, sizeof spw, "PhysicalWidth=%u", v[2]);
      scr[2] = spw;
    }
    if (k >= 4 && v[3] >= 20 && v[3] <= 1000) {
      snprintf(sph, sizeof sph, "PhysicalHeight=%u", v[3]);
      scr[3] = sph;
    }
    if (wide && k)
      snprintf(sl, sizeof sl, " screen_size %u x %u, %u x %u mm", v[0], v[1], v[2], v[3]);
  }
  if (b && o && n < cap)
    m = ini::patchConn(b, n, o, wide, nudge, pad ? ps : 0, ts, scr, &ww);
  if (m) {
    int w = open(kConnFs, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (w < 0 || write(w, o, m) != (long)m)
      m = 0;
    if (w >= 0)
      close(w);
  }
  free(b);
  free(o);
  if (!m) {
    unlink(kConnFs);
    logLine("CarPlayMenu: Connectivity's carplay.ini: not the expected sections, left as it is");
    return false;
  }
  if (pathmgr_symlink(kConnFs, kConn) != 0) {
    logLine("CarPlayMenu: Connectivity's carplay.ini: ln -sP failed");
    return false;
  }
  char lb[220];
  snprintf(lb, sizeof lb, "CarPlayMenu: Connectivity's carplay.ini linked:%s%s%s%s%s%s%s (read when Connectivity starts)",
           wide ? " " : "", wide ? ww + 6 : "", wide ? " wide" : "", sl, nudge ? " NudgeSupport" : "", pad ? " touchpad" : "",
           ts ? " touchscreen" : "");
  logLine(lb);
  if (pad) {
    snprintf(lb, sizeof lb, "CarPlayMenu: touchpad for CarPlay: 0..511, %u x %u mm, primary input", mm, mm);
    logLine(lb);
  }
  return true;
}
// The copies of carplay.ini for what is switched on: 1184 wide (fullscreen, on builds with ini 1 or the test switch fullscreen_ini),
// NudgeSupport (knob directions) and, in the working copy, the touchpad ("Enable touchpad") and the hidden touchscreen that "Enable
// rotation as zoom" pinches on. Nothing: the originals again.
bool iniApply() {
  // only with the wide layout in place: a full-width picture in the stock slot would be cut off (e.g. a scanned build whose layout
  // pbwpatch.h does not know)
  bool wide = g_options[OPT_FS].on && fsAvailable() && g_fsOk &&
              (g_build->ini || flagGet("/var/opt/hmi/data/rw/carplaymenu/fullscreen_ini"));
  bool nudge = knobDirs();
  connIniApply(wide, nudge, touchAny(), g_options[OPT_ZOOM].on);
  pathmgr_unlink(kIni);  // reads the original
  if (!wide && !nudge) {
    unlink(kIniFs);
    logLine("CarPlayMenu: carplay.ini: original");
    return true;
  }
  int fd = open(kIni, 0);
  if (fd < 0) {
    logLine("CarPlayMenu: carplay.ini not found");
    return false;
  }
  const u32 cap = 64 * 1024;
  u8 *b = (u8 *)malloc(cap), *o = (u8 *)malloc(cap + 64);
  u32 n = 0, m = 0;
  long r;
  while (b && o && n < cap && (r = read(fd, b + n, cap - n)) > 0)
    n += (u32)r;
  close(fd);
  if (b && o && n < cap)
    m = ini::patch(b, n, o, wide, nudge, !brandMini());
  if (m) {
    int w = open(kIniFs, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (w < 0 || write(w, o, m) != (long)m)
      m = 0;
    if (w >= 0)
      close(w);
  }
  free(b);
  free(o);
  if (!m) {
    unlink(kIniFs);
    logLine("CarPlayMenu: carplay.ini: not the expected sections, left as it is");
    return false;
  }
  if (pathmgr_symlink(kIniFs, kIni) != 0) {
    logLine("CarPlayMenu: carplay.ini: ln -sP failed");
    return false;
  }
  char lb[120];
  snprintf(lb, sizeof lb, "CarPlayMenu: carplay.ini linked:%s%s (Connectivity reads it when it starts)",
           !wide         ? ""
           : brandMini() ? " 1184 wide"
                         : " full width (900_540 1440, 800_480 1280)",
           nudge ? " NudgeSupport" : "");
  logLine(lb);
  return true;
}

// Which layout has the CarPlay state: MINI's own (mini/id5, kSsmPaths) or the HMI's common one (BMW, BMW i, Rolls-Royce;
// kSsmCommonPaths). The launcher exports the coded brand to the processes it starts (sloginfo "StarterPlugin: ENV: HMI_BRAND=02" on
// the MINI; the others by the order of the coding's va_HMI_BRAND values: 00 BMW, 01 BMW i, 03 Rolls-Royce, 04 BMW M, 05 J29; only 02
// seen in a car). The folder alone does not say it: which brand packages a unit carries follows its part number (the smaller-screen
// parts carry the MINI one whatever the car). Without the variable, a unit with the MINI layout counts as a MINI (the behaviour
// before BMW support).
u8 g_brand;  // 0 = not looked up yet, 1 = MINI, 2 = other
bool brandMini() {
  if (!g_brand) {
    const char *v = getenv("HMI_BRAND");
    char b[120];
    if (v && v[0] == '0' && v[1] >= '0' && v[1] <= '5' && !v[2]) {
      g_brand = v[1] == '2' ? 1 : 2;
      snprintf(b, sizeof b, "CarPlayMenu: brand HMI_BRAND=%s: %s layout", v, g_brand == 1 ? "MINI" : "common (BMW)");
    } else {
      int fd = open(kSsmPaths[0], 0);
      if (fd < 0)
        fd = open(kSsmPaths[1], 0);
      if (fd >= 0)
        close(fd);
      g_brand = fd >= 0 ? 1 : 2;
      snprintf(b, sizeof b, "CarPlayMenu: brand: HMI_BRAND %s, %s layout", v ? "has an unknown value" : "not set",
               g_brand == 1 ? "MINI layout present: MINI" : "no MINI layout: common (BMW)");
    }
    logLine(b);
  }
  return g_brand == 1;
}
// The layout patch of this build for this car's brand (0 = none)
u32 fsLayout() {
  return !g_build ? 0 : brandMini() ? g_build->pbw : g_build->pbwBmw;
}
bool fsAvailable() {
  return fsLayout() != 0;
}
// MINI: writes kSsmFs from the original MINI layout and links both MINI paths (kSsmPaths) to it. BMW: the same with the common layout
// (kSsmCommonFs, kSsmCommonPaths), or on 006_017_006 only checks that the common layout already has the full-width slot. The original
// is read without the links, removed first; the other brand's links and copy go.
bool fullscreenLayout();
bool fullscreenOn() {
  g_fsOk = fullscreenLayout();
  return g_fsOk;
}
bool fullscreenLayout() {
  if (!fsAvailable()) {
    logLine("CarPlayMenu: fullscreen: not available on this HMI build, nothing changed");
    return false;
  }
  bool mini = brandMini();
  const char *const *paths = mini ? kSsmPaths : kSsmCommonPaths;
  const char *fs = mini ? kSsmFs : kSsmCommonFs;
  u32 kind = fsLayout();
  for (int i = 0; i < 2; i++) {
    pathmgr_unlink(kSsmPaths[i]);
    pathmgr_unlink(kSsmCommonPaths[i]);
  }
  unlink(mini ? kSsmCommonFs : kSsmFs);
  {  // made again every time from the original: a plugin update changes it (1703: + the panel)
    int fd = -1;
    for (int i = 0; i < 2 && fd < 0; i++)
      fd = open(paths[i], 0);
    if (fd < 0) {
      logLine(mini ? "CarPlayMenu: fullscreen: MINI layout not found" : "CarPlayMenu: fullscreen: common layout not found");
      return false;
    }
    const u32 cap = mini ? 256 * 1024 : 1024 * 1024;  // the common layout: 223 KB (006), 429 KB (1703), 453 KB (1903)
    u8 *b = (u8 *)malloc(cap), *o = (u8 *)malloc(cap + 256);
    u32 n = 0;
    long r;
    while (b && o && n < cap && (r = read(fd, b + n, cap - n)) > 0)
      n += (u32)r;
    close(fd);
    if (!mini && kind == 1) {  // 006 / 1903: the HMI's own full-width slot, nothing to write
      bool ok = b && o && n < cap && (pbw::hasFullscreen006(b, n) || pbw::hasFullscreenNamed(b, n));
      free(b);
      free(o);
      unlink(fs);
      logLine(ok ? "CarPlayMenu: fullscreen: common layout has the full-width slot (IsCarPlayFullscreen), no layout change"
                 : "CarPlayMenu: fullscreen: not the common iDrive 5 layout of this HMI build, nothing changed");
      return ok;
    }
    u32 m = (b && o && n < cap) ? (!mini       ? (kind == 3 ? pbw::patchCommon1607(b, n, o) : pbw::patchCommon1703(b, n, o))
                                   : kind == 2 ? pbw::patchFixed(b, n, o)
                                               : pbw::patch(b, n, o))
                                : 0;
    if (m) {
      int w = open(fs, O_WRONLY | O_CREAT | O_TRUNC, 0644);
      if (w < 0 || write(w, o, m) != (long)m)
        m = 0;
      if (w >= 0)
        close(w);
    }
    // a layout keyed on IsCarPlayFullscreen needs the HMI's flag code (kind 1), which the build table (or the scan) did not give
    bool keyed = !m && !mini && b && n < cap && pbw::hasFullscreenNamed(b, n);
    free(b);
    free(o);
    if (!m) {
      unlink(fs);
      logLine(keyed  ? "CarPlayMenu: fullscreen: the common layout is keyed on IsCarPlayFullscreen, but no CARPLAY_FULLSCREEN flag "
                       "code is known for this HMI build, nothing changed"
              : mini ? "CarPlayMenu: fullscreen: not the MINI iDrive 5 layout of this HMI build, nothing changed"
                     : "CarPlayMenu: fullscreen: not the common iDrive 5 layout of this HMI build, nothing changed");
      return false;
    }
    logLine("CarPlayMenu: fullscreen: wide CarPlay layout written");
  }
  int linked = 0;
  for (int i = 0; i < 2; i++)
    linked += pathmgr_symlink(fs, paths[i]) == 0;
  if (!linked) {
    logLine("CarPlayMenu: fullscreen: ln -sP failed");
    return false;
  }
  logLine("CarPlayMenu: fullscreen: layout linked (HMI reads it when it starts)");
  return true;
}
// "Add route guidance to HUD", part 1: the iPhone only sends guidance to an accessory that declares it in its iAP2 identification. That is
// done by librghook.so (src/rghook.c) inside mm-ipod, the iAP2 process Connectivity starts: it puts the route guidance messages and a
// RouteGuidanceDisplayComponent into IdentificationInformation, asks for StartRouteGuidanceUpdates and writes what arrives to
// /dev/shmem/carplaymenu-routeguidance. To get into mm-ipod whoever starts it, /opt/conn/bin/carplay/mm-ipod is shadowed (ln -sP) by a script
// that puts librghook.so in front of LD_PRELOAD (it passes the other write() calls on) and runs a copy of the original binary. Applies at mm-ipod's next start.
const char *const kMmipod = "/opt/conn/bin/carplay/mm-ipod";
const char *const kMmipodBin = "/var/opt/hmi/data/rw/carplaymenu/bin/mm-ipod";  // same name: slay/pidin find it
const char *const kMmipodWrap = "/var/opt/hmi/data/rw/carplaymenu/mm-ipod";
const char *const kRghook = "/var/opt/hmi/data/rw/Plugins/CarPlayMenu/librghook.so";
long fileSize(const char *path) {  // -1 = no such file (or not readable)
  int fd = open(path, 0);
  if (fd < 0)
    return -1;
  long n = lseek(fd, 0, 2 /* SEEK_END */);
  close(fd);
  return n;
}
long elfSize(const char *path) {  // the size of an ELF file; -1 = none, or not ELF (a script: another installer's wrapper)
  int fd = open(path, 0);
  if (fd < 0)
    return -1;
  u8 m[4] = { 0, 0, 0, 0 };
  long k = read(fd, m, 4);
  long n = k == 4 && m[0] == 0x7f && m[1] == 'E' && m[2] == 'L' && m[3] == 'F' ? lseek(fd, 0, 2 /* SEEK_END */) : -1;
  close(fd);
  return n;
}
// The copy is made as <to>.tmp, checked against the original's size and only then renamed into place (1.4.4). Until then it was
// written under its own name: a power cut during the copy (1-2 MB) left a cut binary that was never copied again (only a missing copy
// was), so mm-ipod or Connectivity could not start while the option stayed on.
bool copyFile(const char *from, const char *to, unsigned mode) {
  char tmp[160];
  snprintf(tmp, sizeof tmp, "%s.tmp", to);
  int in = open(from, 0);
  if (in < 0)
    return false;
  int out = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, mode);
  if (out < 0) {
    close(in);
    return false;
  }
  static u8 b[16384];
  long r, total = 0;
  bool ok = true;
  while ((r = read(in, b, sizeof b)) > 0) {
    if (write(out, b, (unsigned long)r) != r) {
      ok = false;
      break;
    }
    total += r;
  }
  long want = lseek(in, 0, 2 /* SEEK_END */);
  close(in);
  close(out);
  if (!ok || r < 0 || total != want || fileSize(tmp) != want) {
    unlink(tmp);
    return false;
  }
  chmod(tmp, mode);
  if (rename(tmp, to) != 0) {
    unlink(tmp);
    return false;
  }
  return true;
}
// A system binary shadowed (ln -sP) by a script that puts a library of ours in front of LD_PRELOAD and runs a copy of the original
// (same name, for slay/pidin/starter). Applies at the process's next start; boot.sh makes the link again at every boot.
struct Shadow {
  const char *sys, *bin, *wrap, *preload, *pre, *label;
};
const Shadow kRouteGuidanceShadow = {
  kMmipod, kMmipodBin, kMmipodWrap, kRghook, "[ -d /var/iap ] || mkdir -p /var/iap\n", "route guidance: mm-ipod"
};
// "Remap iDrive touch panel", two-finger pinch: libcppinch.so (src/pinch.c) in Connectivity replaces CarPlay's touchpad HID
// with a two-finger one; the second finger comes from the file touchHook writes (kPad).
const Shadow kConnectivityShadow = { "/opt/conn/bin/Connectivity",
                                     "/var/opt/hmi/data/rw/carplaymenu/bin/Connectivity",
                                     "/var/opt/hmi/data/rw/carplaymenu/Connectivity",
                                     "/var/opt/hmi/data/rw/Plugins/CarPlayMenu/libcppinch.so",
                                     "",
                                     "touchpad pinch: Connectivity" };
bool shadowOn(const Shadow &s) {
  char b[200];
  if (!flagGet(s.preload)) {
    snprintf(b, sizeof b, "CarPlayMenu: %s: %s missing in the plugin folder", s.label, s.preload);
    logLine(b);
    return false;
  }
  pathmgr_unlink(s.sys);  // reads the original, not its own script
  mkdir("/var/opt/hmi/data/rw/carplaymenu/bin", 0777);
  // The copy again when it is missing or not a binary, or when its size is not the original's (1.4.4): a copy cut by a power cut, or
  // one from before a software update of the head unit (an old binary with the new libraries) kept mm-ipod / Connectivity from
  // running. Only ever from an ELF original: a system path that is not one (another installer's script) leaves a good copy alone.
  long want = elfSize(s.sys), have = elfSize(s.bin);
  if (have < 0 || (want > 0 && have != want)) {
    if (want <= 0) {
      snprintf(b, sizeof b, "CarPlayMenu: %s: %s is not a binary%s", s.label, s.sys, have < 0 ? ": nothing to copy" : ": the copy kept");
      logLine(b);
      if (have < 0)
        return false;
    } else {
      if (have >= 0 || flagGet(s.bin)) {
        snprintf(b, sizeof b, "CarPlayMenu: %s: the copy (%ld bytes) is not the original (%ld bytes): copied again", s.label, have,
                 want);
        logLine(b);
      }
      if (!copyFile(s.sys, s.bin, 0755)) {
        snprintf(b, sizeof b, "CarPlayMenu: %s: binary not copied", s.label);
        logLine(b);
        return false;
      }
    }
  }
  // In the car /var is a link the launcher makes during boot: the wrapper uses the same files on the disk if it does not exist yet.
  const char *rw = "/var/opt/hmi/data/rw/";
  u32 rl = 0;
  while (rw[rl])
    rl++;
  const char *pre = s.preload, *bin = s.bin;
  bool rel = true;
  for (u32 k = 0; k < rl; k++)
    if (pre[k] != rw[k] || bin[k] != rw[k])
      rel = false;
  // 1.4.4: the process starts even when a file of ours is gone: without the library if it is missing, and the original binary from
  // the disk (/fs/sda0, not through this link) if the copy is missing (before, exec failed and CarPlay / Connectivity did not start).
  char sc[1024];
  int n;
  if (rel)
    n = snprintf(sc, sizeof sc,
                 "#!/bin/ksh\n# CarPlayMenu: %s with %s\nR=/var/opt/hmi/data/rw; [ -d $R ] || R=/fs/sda1/opt/hmi/data/ID5\n"
                 "%sL=$R/%s\nB=$R/%s\n[ -x $B ] || B=/fs/sda0%s\n[ -f $L ] && export LD_PRELOAD=$L${LD_PRELOAD:+:$LD_PRELOAD}\n"
                 "exec $B \"$@\"\n",
                 s.label, s.preload, s.pre, pre + rl, bin + rl, s.sys);
  else
    n = snprintf(sc, sizeof sc,
                 "#!/bin/ksh\n# CarPlayMenu: %s with %s\n%sL=%s\nB=%s\n[ -x $B ] || B=/fs/sda0%s\n"
                 "[ -f $L ] && export LD_PRELOAD=$L${LD_PRELOAD:+:$LD_PRELOAD}\nexec $B \"$@\"\n",
                 s.label, s.preload, s.pre, s.preload, s.bin, s.sys);
  int fd = n > 0 && n < (int)sizeof sc ? open(s.wrap, O_WRONLY | O_CREAT | O_TRUNC, 0755) : -1;
  if (fd < 0 || write(fd, sc, (unsigned long)n) != n) {
    if (fd >= 0)
      close(fd);
    snprintf(b, sizeof b, "CarPlayMenu: %s: wrapper not written", s.label);
    logLine(b);
    return false;
  }
  close(fd);
  chmod(s.wrap, 0755);
  if (pathmgr_symlink(s.wrap, s.sys) != 0) {
    snprintf(b, sizeof b, "CarPlayMenu: %s: ln -sP failed", s.label);
    logLine(b);
    return false;
  }
  snprintf(b, sizeof b, "CarPlayMenu: %s now loads %s (from its next start)", s.label, s.preload);
  logLine(b);
  return true;
}
void shadowOff(const Shadow &s) {
  pathmgr_unlink(s.sys);
  unlink(s.wrap);
  char b[160];
  snprintf(b, sizeof b, "CarPlayMenu: %s: original binary again (from its next start)", s.label);
  logLine(b);
}
bool routeGuidanceOn() {
  return shadowOn(kRouteGuidanceShadow);
}
// Connectivity with libcppinch.so: knob directions (tilts, touchpad gestures), rotation as zoom and the two-finger touchpad (pinch).
// The test switch no_pinch in kCfgDir only keeps the one-finger touchpad HID (the library reads it); the rest still needs the library.
bool connOn() {
  return shadowOn(kConnectivityShadow);
}
void routeGuidanceOff() {
  shadowOff(kRouteGuidanceShadow);
}

// Both touchpad fingers for libcppinch.so in Connectivity (struct pad in pinch.c), at every touchpad event.
const char *const kPad = "/dev/shmem/carplaymenu-pad";
void padWrite(const Finger *f) {
  struct {
    u32 magic, seq, ms;
    u16 x1, y1, x2, y2;
    u8 down1, down2, pad[2];
  } r;
  static u32 seq;
  r.magic = 0x50414432u;
  r.seq = ++seq;
  r.ms = hud::nowMs();
  r.x1 = (u16)f[0].x;
  r.y1 = (u16)f[0].y;
  r.x2 = (u16)f[1].x;
  r.y2 = (u16)f[1].y;
  r.down1 = f[0].on;
  r.down2 = f[1].on;
  r.pad[0] = r.pad[1] = 0;
  int fd = open(kPad, O_WRONLY | O_CREAT | O_TRUNC, 0666);
  if (fd < 0)
    return;
  long w = write(fd, &r, sizeof r);
  (void)w;
  close(fd);
}

void fullscreenOff() {
  g_fsOk = false;
  for (int i = 0; i < 2; i++) {
    pathmgr_unlink(kSsmPaths[i]);
    pathmgr_unlink(kSsmCommonPaths[i]);
  }
  unlink(kSsmFs);
  unlink(kSsmCommonFs);
  logLine("CarPlayMenu: fullscreen: original layout");
}

// Bootloop guard (boot.sh): boot.sh writes boot_pending at every boot; a boot counts as good once the HMI has run kStableS with the
// plugin, and then the file goes. Three failed boots in a row put boot.sh in safe mode (safe_mode): nothing below is applied, the menu
// only saves the switches. "Restart to apply" leaves safe mode, and its reboot does not count as a failed boot.
const char *const kBootPending = "/var/opt/hmi/data/rw/carplaymenu/boot_pending";
const char *const kSafeMode = "/var/opt/hmi/data/rw/carplaymenu/safe_mode";
const u32 kStableS = 60;
bool g_safe;
namespace usb {
void countText();
}
void *stableThread(void *) {
  for (u32 i = 0; i < kStableS * 2; i++)
    usleep(500000);
  unlink(kBootPending);
  usb::countText();  // 1.4.7_Test
  logLine(g_safe ? "CarPlayMenu: boot guard: HMI up for a minute (safe mode stays until Restart to apply)"
                 : "CarPlayMenu: boot guard: HMI up for a minute, this boot counts as good");
  return 0;
}
void startStableTimer() {
  int t;
  if (pthread_create(&t, 0, stableThread, 0) == 0)
    return;
  unlink(kBootPending);  // no timer: the old rule (the plugin started)
  logLine("CarPlayMenu: boot guard: timer thread failed, boot counted as good now");
}

// Applied when the plugin loads (HMI start), from what was stored: hence "Restart to apply".
#ifdef CPM_HUD_ONLY
// The HUD-only menu (libCarPlayMenu-hud.so, installed as libCarPlayMenu.so by the turn-by-turn-only install, --hud): the same plugin
// with only "CarPlay directions in HUD", "HUD effects" and "Effect colour" in its menu (plugin/CarPlayMenu-hud.xml). It patches no HMI
// code and installs no hook, so any build will do. The directions are drawn from mm-ipod (librghook-most / -kombi, which read the same
// switch files when a CarPlay session starts), so every row applies at the next CarPlay connection. On iDrive 6 it shows only with the
// car coded for apps (A4A); without that the HMI never starts it and nothing else changes (boot.sh skips its bootloop guard: hud_only).
const bool kHudOnly = true;
#else
const bool kHudOnly = false;
#endif
inline bool inHudMenu(int i) {
  return i == OPT_HUD || i == OPT_DBG || i == OPT_SONG || i >= OPT_WSPORT;  // 1.3.2_Test: + the widget page;  // CPA Refine 1.1.0: the KOMBI's rows only  // v1.1: fill, blink
                                                                                                                 // and colour left
}

void applyAtStart() {
  char b[200];
  if (kHudOnly) {
    snprintf(b, sizeof b, "CarPlayMenu: start (HUD-only menu): hud=%d fill=%d blink=%d colour=%u", g_options[OPT_HUD].on,
             g_options[OPT_FILL].on, g_options[OPT_BLINK].on, flagNum(kHudColour, 5, 0, 31));
    logLine(b);
    hud::g_log = logLine;
    hud::g_debug = debugLog;
    hud::learnSetup();  // 1.4.9 (issue #13): the navigation's set-up, now, for mm-ipod's handles; only listens
    return;  // nothing else to apply: mm-ipod reads the switches when CarPlay connects
  }
  if (g_safe) {
    logLine("CarPlayMenu: SAFE MODE (boot.sh: 3 failed boots in a row): no switch applied; Restart to apply leaves safe mode");
    return;
  }
  snprintf(b, sizeof b, "CarPlayMenu: start: fullscreen=%d knob=%d touchpad=%d (%u mm) tap=%d two-finger=%d zoom=%d hud=%d%s%s",
           g_options[OPT_FS].on, g_options[OPT_KNOB].on, g_options[OPT_PAD].on, padMm(), g_options[OPT_TAP].on,
           g_options[OPT_TWO].on, g_options[OPT_ZOOM].on, g_options[OPT_HUD].on, g_media ? " media_gestures" : "",
           g_padTilts ? " touchpad_tilts" : "");
  logLine(b);
  if (debugLog())
    logLine("CarPlayMenu: debug_log: per-event lines on");
  hud::g_log = logLine;
  hud::g_debug = debugLog;
  if (kHudOnly && !g_options[OPT_HUD].on)
    routeGuidanceOn();  // 1.4.3_Test: the link always (the wrapper 1.4.2 deleted with the switch off is written again)
  if (g_options[OPT_HUD].on) {
    routeGuidanceOn();
    hud::enable(true);
  }  // the iPhone sends guidance (librghook) + drawing on the HUDTerminal (hud.h)
  if (g_options[OPT_FS].on && fsAvailable()) {
    fullscreenOn();  // the link goes away at a reboot: made again for the next HMI start
    if (g_build->fsN)
      patchWords("carplay_fullscreen (no CARPLAY_FULLSCREEN coding needed)", g_build->fs, g_build->fsN);
  } else if (g_options[OPT_FS].on)
    logLine("CarPlayMenu: fullscreen: not available on this HMI build");
  if (g_options[OPT_KNOB].on) {
    if (g_build)
      patchWords("carplay_tilt", g_build->tilt, g_build->tiltN);
    else
      logLine("CarPlayMenu: carplay_tilt: unknown HMI build");
  }
  if (touchAny())
    installTouchHook();
  if (knobDirs())
    installCtlHook();
  if (needConn())
    connOn();  // directions and zoom: Connectivity with libcppinch.so (its next start)
  iniApply();  // width, NudgeSupport, touchpad, touchscreen (Connectivity's next start)
  if (g_media && touchAny() && !g_options[OPT_TWO].on)
    hud::start();  // MOST client for the volume
}

// ---- menu handlers ------------------------------------------------------------------------------------------------------------------
bmw::PluginApp *g_app;
void cdsStart(bmw::PluginApp *self);  // below

void setOpt(int i, bool on) {
  Option &o = g_options[i];
  o.on = on;
  char p[128];
  optPath(i, p, sizeof p);
  mkdir(kCfgDir, 0777);
  flagSet(p, o.inv ? !on : on);
  g_app->updateModel(o.model, on);
}
// What applies at once: the HUD drawing and "Tap touchpad as click" / "Two fingers" with the touchpad hook already installed (it reads the
// options at every touch). After "Restart to apply": full screen (layout read at the HMI start), controller tilts (patch at the plugin's
// start), the touchpad, the sensitivity and the zoom (carplay.ini and libcppinch.so, read when Connectivity starts) and the iPhone's
// guidance (mm-ipod with librghook.so).
bool toggle(int i) {
  bool on = !g_options[i].on;
  setOpt(i, on);
  if (g_safe) {  // saved only: applied after Restart to apply, which leaves safe mode
    char b[160];
    snprintf(b, sizeof b, "CarPlayMenu: %s -> %s (safe mode: applies after restart)", g_options[i].label, on ? "ON" : "OFF");
    logLine(b);
    return true;
  }
  if (i >= OPT_WSPORT) {  // CPA Refine 1.3.2_Test: the widget (src/widget.h) reads its switches every 2 s
    char b[160];
    snprintf(b, sizeof b, "CarPlayMenu: %s -> %s (applies within 2 s)", g_options[i].label, on ? "ON" : "OFF");
    logLine(b);
    if (on)
      cdsStart(g_app);  // 1.4.1_Test: subscribed now if not since the start
    return true;
  }
  if (i == OPT_TIME || i == OPT_OFFNAVI || i == OPT_COMPASS || i == OPT_SONG || i == OPT_BITMAP) {  // v1.8.03: the HUD reads them every 5 s
    char b[160];
    snprintf(b, sizeof b, "CarPlayMenu: %s -> %s (applies within 5 s)", g_options[i].label, on ? "ON" : "OFF");
    logLine(b);
    return true;
  }
  if (i == OPT_HUDDBG) {  // no restart: the HUD (here, or in mm-ipod with the HUD-only menu) sees the file within 5 s
    char b[200];
    snprintf(b, sizeof b, "CarPlayMenu: %s -> %s (HUDTerminal calls and answers go to %s)", g_options[i].label, on ? "ON" : "OFF",
             kHudOnly ? "/var/iap/rghook.log" : "this log");
    logLine(b);
    return true;
  }
  if (i == OPT_DBG) {  // v1.1: mm-ipod reads debug_log when a CarPlay session starts; this menu's own lines after a restart
    // v1.9.09 (the owner, 2026-12-13): one "Debug log" row for both logs: hud_debug (the HUD's calls, seen within 5 s) follows it
    {  // the file only: its model has no row (the HUD-only menu does not even define it)
      char q[128];
      g_options[OPT_HUDDBG].on = on;
      optPath(OPT_HUDDBG, q, sizeof q);
      flagSet(q, on);
    }
    char b[200];
    snprintf(b, sizeof b, "CarPlayMenu: %s -> %s (CPA Refine: mm-ipod sees it within 5 s; the lines go to /var/iap/rghook.log)",
             g_options[i].label, on ? "ON" : "OFF");
    logLine(b);
    return true;
  }
  if (kHudOnly) {  // the HUD-only menu: mm-ipod (route guidance and drawing) reads it all when CarPlay connects
    // CPA Refine 1.4.3_Test: off, the mm-ipod link stays (boot.sh makes it always): the song, the widget and the USB rows come from
    // there too; rgkombi.cpp draws no arrows without the switch
    if (i == OPT_HUD && on)
      routeGuidanceOn();
    char b[160];
    snprintf(b, sizeof b, "CarPlayMenu: %s -> %s (applies at once, or at the next CarPlay connection)", g_options[i].label, on ? "ON" : "OFF");
    logLine(b);
    return true;
  }
  bool now = i == OPT_HUD;
  if (i == OPT_FS) {
    if (on && !fsAvailable()) {
      setOpt(OPT_FS, false);
      fullscreenOn();
      return true;
    }  // logs why, the switch goes back to off
    if (on)
      fullscreenOn();
    else
      fullscreenOff();
    iniApply();
  }
  if (i == OPT_HUD) {
    if (on)
      routeGuidanceOn();
    else
      routeGuidanceOff();
    hud::enable(on);
  }
  if (i == OPT_FILL || i == OPT_BLINK) {  // read when the HUD starts
    char b[160];
    snprintf(b, sizeof b, "CarPlayMenu: %s -> %s (applies after restart)", g_options[i].label, on ? "ON" : "OFF");
    logLine(b);
    return true;
  }
  if (i == OPT_KNOB || i == OPT_PAD || i == OPT_TAP || i == OPT_TWO || i == OPT_ZOOM) {
    if ((i == OPT_TAP || i == OPT_TWO) && g_touchHooked)
      now = true;
    if (touchAny())
      installTouchHook();
    if (knobDirs())
      installCtlHook();
    if (needConn())
      connOn();
    else
      shadowOff(kConnectivityShadow);  // Connectivity and carplay.ini: after the restart
    iniApply();
  }
  char b[160];
  snprintf(b, sizeof b, "CarPlayMenu: %s -> %s%s", g_options[i].label, on ? "ON" : "OFF", now ? "" : " (applies after restart)");
  logLine(b);
  return true;
}
// "Touchpad sensitivity": one of the radio buttons; the others go off (the HMI does not do it for a plugin's models)
bool setSens(int k) {
  char v[16];
  int n = snprintf(v, sizeof v, "%u", kSens[k].mm);
  mkdir(kCfgDir, 0777);
  int fd = open(kPadMm, O_WRONLY | O_CREAT | O_TRUNC, 0666);
  if (fd >= 0) {
    long w = write(fd, v, (unsigned long)n);
    (void)w;
    close(fd);
  }
  for (int j = 0; j < 3; j++)
    g_app->updateModel(kSens[j].model, j == k);
  if (touchAny() && !g_safe)
    iniApply();  // the touchpad's size in Connectivity's carplay.ini
  char b[120];
  snprintf(b, sizeof b, "CarPlayMenu: Touchpad sensitivity -> %s (%u mm, applies after restart)", kSens[k].label, kSens[k].mm);
  logLine(b);
  return true;
}
bool setColour(int k) {
  char v[16];
  int n = snprintf(v, sizeof v, "%u", kColours[k].index);
  mkdir(kCfgDir, 0777);
  int fd = open(kHudColour, O_WRONLY | O_CREAT | O_TRUNC, 0666);
  if (fd >= 0) {
    long w = write(fd, v, (unsigned long)n);
    (void)w;
    close(fd);
  }
  for (int j = 0; j < 3; j++)
    g_app->updateModel(kColours[j].model, j == k);
  char b[120];
  snprintf(b, sizeof b, "CarPlayMenu: Effect colour -> %s (%u, applies after restart)", kColours[k].label, kColours[k].index);
  logLine(b);
  return true;
}
// (v1.9.16-v1.9.17 "HUD night colours": radio buttons 490-492 / 493-495 for hud_night_col; v1.9.18 the owner: the folder out, the
// night colours are the default "Orange and sky blue". Ids 480-513 and texts 109-117 not to be used again.)
bool onColOrange(void *, const bmw::Parcel &) {
  return setColour(0);
}
bool onColGrey(void *, const bmw::Parcel &) {
  return setColour(1);
}
bool onColWhite(void *, const bmw::Parcel &) {
  return setColour(2);
}
bool setCar(int k) {
  mkdir(kCfgDir, 0777);
  int fd = open(kHudCar, O_WRONLY | O_CREAT | O_TRUNC, 0666);
  if (fd >= 0) {
    unsigned long n = 0;
    while (kCars[k].word[n])
      n++;
    long w = write(fd, kCars[k].word, n);
    (void)w;
    close(fd);
  }
  {  // v1.9.01: kombi_g present only with BMW G series (read by mm-ipod at the next CarPlay connection)
    char kg[96];
    snprintf(kg, sizeof kg, "%s/kombi_g", kCfgDir);
    if (k == kNCars - 1) {
      int f = open(kg, O_WRONLY | O_CREAT | O_TRUNC, 0666);
      if (f >= 0) {
        long w = write(f, "1", 1);
        (void)w;
        close(f);
      }
    } else
      unlink(kg);
  }
  for (int j = 0; j < kNCars; j++)
    g_app->updateModel(kCars[j].model, j == k);
  char b[160];
  snprintf(b, sizeof b, "CarPlayMenu: Car and HUD type -> %s (hud_car %s; %s)", kCars[k].label, kCars[k].word,
           kHudOnly ? "applies at the next CarPlay connection, or Restart head unit" : "applies after Restart to apply");
  logLine(b);
  return true;
}
bool onCar0(void *, const bmw::Parcel &) {
  return setCar(0);
}
bool onCar1(void *, const bmw::Parcel &) {
  return setCar(1);
}
bool onCar2(void *, const bmw::Parcel &) {
  return setCar(2);
}
bool onCar3(void *, const bmw::Parcel &) {
  return setCar(3);
}
bool onCar4(void *, const bmw::Parcel &) {
  return setCar(4);
}
bool onCar6(void *, const bmw::Parcel &) {
  return setCar(6);
}
bool onCar5(void *, const bmw::Parcel &) {
  return setCar(5);
}
bool onFullscreen(void *, const bmw::Parcel &) {
  return toggle(OPT_FS);
}
bool onKnob(void *, const bmw::Parcel &) {
  return toggle(OPT_KNOB);
}
bool onPad(void *, const bmw::Parcel &) {
  return toggle(OPT_PAD);
}
bool onTap(void *, const bmw::Parcel &) {
  return toggle(OPT_TAP);
}
bool onTwo(void *, const bmw::Parcel &) {
  return toggle(OPT_TWO);
}
bool onZoom(void *, const bmw::Parcel &) {
  return toggle(OPT_ZOOM);
}
bool onHud(void *, const bmw::Parcel &) {
  return toggle(OPT_HUD);
}
bool onFill(void *, const bmw::Parcel &) {
  return toggle(OPT_FILL);
}
bool onHudDbg(void *, const bmw::Parcel &) {
  return toggle(OPT_HUDDBG);
}
bool onBlink(void *, const bmw::Parcel &) {
  return toggle(OPT_BLINK);
}
bool onDbg(void *, const bmw::Parcel &) {
  return toggle(OPT_DBG);
}
bool onTime(void *, const bmw::Parcel &) {  // v1.8.03
  return toggle(OPT_TIME);
}
bool onOffNavi(void *, const bmw::Parcel &) {
  return toggle(OPT_OFFNAVI);
}
bool onCompass(void *, const bmw::Parcel &) {
  return toggle(OPT_COMPASS);
}
bool onSong(void *, const bmw::Parcel &) {
  return toggle(OPT_SONG);
}
bool onBitmap(void *, const bmw::Parcel &) {  // v1.9.16
  return toggle(OPT_BITMAP);
}
bool onWSport(void *, const bmw::Parcel &) {  // CPA Refine 1.4.1_Test
  return toggle(OPT_WSPORT);
}
bool onRSport(void *, const bmw::Parcel &) {  // CPA Refine 1.4.5_Test
  return toggle(OPT_RSPORT);
}
bool onSensLow(void *, const bmw::Parcel &) {
  return setSens(0);
}
bool onSensMid(void *, const bmw::Parcel &) {
  return setSens(1);
}
bool onSensHigh(void *, const bmw::Parcel &) {
  return setSens(2);
}
// "Restart to apply" (action 9, restart.sh): taken out in v1.6; "Restart head unit" (196) leaves safe mode now and reboots by mm-ipod
// (usb.sh reboot, as in v1.5.02; no second way: bugfinderx 1.6.3's appreset followed by an ECU reset 5 s later was reported to
// reset the head unit's settings). The id stays unused.

// "Restart CarPlay" (action 144 / model 179 / text 32, 1.4.3, cprestart.h): taken out of the menu in v1.5.03. In the car (F33, wireless
// CarPlay, 2026-12-01) mm-ipod stopped as meant, but no new CarPlay session came in the next minutes (Connectivity waits for the
// iPhone to connect again): it only ended CarPlay. "Restart head unit" (196) does what it was for. The ids stay unused.

// v1.4: "Copy logs to USB" (action 151, model 152) and "Install update from USB" (action 155, model 156), right under "> Setup"
// in both menus: usb.sh in the plugin folder does the work (the logs to the stick's top folder; the newest CPA_own_v...
// folder on the stick installed, HUD-only). Asked of librghook in mm-ipod first (/dev/shmem/carplaymenu-usbreq, rghook.c
// usb_watch_step: mm-ipod may write the stick and install where the HMI may not); when nothing there takes it within 3 s (no
// CarPlay session) the plugin starts usb.sh itself. In a thread of its own, one at a time; usb.sh's result file decides the tick:
// on for 5 s after a success. Every step in /dev/shmem/carplaymenu.log, usb.sh's in /dev/shmem/carplaymenu-usb.log.
namespace usb {
const unsigned kActCopy = 151, kModelCopy = 152, kActUpdate = 155, kModelUpdate = 156;
// v1.5.02: "Restart head unit" (action 196, model 197): usb.sh reboot (the logs kept, then appreset or libcpreboot.so as the
// installer's restart). Asked of mm-ipod (root) first: the HMI's own reboot did not take (ghackt 1.4.1, "sysmgr_reboot returned").
const unsigned kActReboot = 196, kModelReboot = 197;
const char *const kOwnerKey = "/var/opt/hmi/data/rw/carplaymenu/owner.key";  // kept by the installer when the key matched
// v1.6.05: the Tests folder (pixel pattern 216/217, distance bar 221/222) taken out, its tests done; tools/tests_menu.py adds it again
// 216 / 217: v1.6.06-v1.6.08 Tests > Test: bar scale / bar range (out in v1.6.09: done, the bar's range is 229); v1.7.01: Test: HUD lane cell
const unsigned kActVersion = 207, kModelVersion = 209;  // v1.6: the main page's last row, the version (text 53 from VERSION); a press logs it
alignas(8) const char kScript[] = "/var/opt/hmi/data/rw/Plugins/CarPlayMenu/usb.sh";
const char *const kReq = "/dev/shmem/carplaymenu-usbreq";      // rghook.c RG_USB_REQ
const char *const kRes = "/dev/shmem/carplaymenu-usb.result";  // usb.sh: "run ...", then "ok ..." / "fail ..."
// CPA Refine 1.1.0: the update page's status, hint and version lines (Richtext models of tools/refine_menu.py), as TaxiMeter's and
// MHD Refine's: English, at most 36 characters a line (the HMI reads text sent at run time as Latin-1)
const unsigned kTextStatus = 630, kTextHint = 631, kTextVersion = 632;  // 633: the main page's version until 1.4.6
const unsigned kTextBlankMain = 634;  // CPA Refine 1.1.4: the empty line over the main page's version (as TaxiMeter's page)
// CPA Refine 1.4.7_Test: "되돌리고 재부팅": usb.sh back installs the version before again (its release folder kept by the installer,
// carplay-advanced.sh keep_previous, which writes its version to kPrevFile). Its row is in a _Test build's menu only.
const unsigned kActBack = 814, kModelBack = 815, kTextBack = 637, kTextBackStatus = 638, kTextBackHint = 639;
const char *const kPrevFile = "/var/opt/hmi/data/rw/carplaymenu/prev_version";
const unsigned kTextSafe = 635, kTextSafeHint = 636;  // CPA Refine 1.4.7_Test: the safe mode page's two lines
void setText(unsigned model, const char *text) {
  if (!g_app || !kHudOnly)
    return;
  char safe[40];
  unsigned i = 0;
  for (; text && text[i] && i + 1 < sizeof safe && i < 36; ++i)
    safe[i] = (unsigned char)text[i] < 0x80 ? text[i] : '?';
  safe[i] = 0;
  g_app->updateModel(model, bmw::BasicString<char>(safe));
}
void status(const char *st, const char *hint) {
  setText(kTextStatus, st);
  setText(kTextHint, hint ? hint : "");
}
void safeStatus(const char *st, const char *hint) {  // 1.4.7_Test
  setText(kTextSafe, st);
  setText(kTextSafeHint, hint);
}
void backStatus(const char *st, const char *hint) {  // 1.4.7_Test
  setText(kTextBackStatus, st);
  setText(kTextBackHint, hint);
}
// the kept previous version, "" if none (or the same as this one)
void prevVersion(char *v, unsigned cap) {
  long n = 0;
  int fd = open(kPrevFile, 0);
  if (fd >= 0) {
    n = read(fd, v, cap - 1);
    close(fd);
  }
  unsigned i = 0;
  while ((long)i < n && v[i] > ' ')
    i++;
  v[i] = 0;
  const char *me = CPA_VERSION;
  for (i = 0; v[i] && v[i] == me[i]; i++) {
  }
  if (!v[i] && !me[i])
    v[0] = 0;
}
void backInit() {
  char v[24], a[40];
  prevVersion(v, sizeof v);
  if (v[0])
    snprintf(a, sizeof a, "%s -> %s", CPA_VERSION, v);
  else
    snprintf(a, sizeof a, "No previous version kept");
  setText(kTextBack, a);
  backStatus("", "");
}
// CPA Refine 1.4.7_Test (the owner, 2026-12-26): the safe mode page's last line, the count as boot.sh's guard will use it at the next
// boot: boot_strikes while this boot has not run its minute (boot_pending there), 0 once it has (or after "해제하고 재부팅", which
// removes boot_pending at once). At 2 boot.sh goes into safe mode and starts from 0 again; at 2 in safe mode it turns the plugin off.
const unsigned kTextCount = 640;
void countText() {
  char b[8], a[40];
  long n = 0;
  unsigned c = 0;
  int fd = flagGet(kBootPending) ? open("/var/opt/hmi/data/rw/carplaymenu/boot_strikes", 0) : -1;
  if (fd >= 0) {
    n = read(fd, b, sizeof b);
    close(fd);
  }
  for (long i = 0; i < n && i < 2 && b[i] >= '0' && b[i] <= '9'; i++)
    c = c * 10 + (unsigned)(b[i] - '0');
  snprintf(a, sizeof a, flagGet(kSafeMode) ? "Short boots in safe mode: %u / 2" : "Short boots in a row: %u / 2", c);
  setText(kTextCount, a);
}
bool has(const char *s, const char *w) {
  for (; *s; s++) {
    unsigned i = 0;
    while (w[i] && s[i] == w[i])
      i++;
    if (!w[i])
      return true;
  }
  return false;
}
// usb.sh's result line ("ok ..." / "fail ...") in two short lines
void statusOf(int kind, int st, const char *line) {
  char a[40], b[40];
  if (st < 2 && kind == 3) {
    backStatus("No answer from usb.sh", "Copy logs to USB for details");
    return;
  }
  if (st < 2) {
    status("No answer from usb.sh", "See the log on the USB stick");
    return;
  }
  const char *t = line[0] == 'o' ? line + 3 : line + 5;  // after "ok " / "fail "
  if (kind == 0) {
    if (st == 2) {
      unsigned n = 0;
      bool any = false;
      for (const char *q = t; *q >= '0' && *q <= '9'; q++)
        n = n * 10 + (unsigned)(*q - '0'), any = true;
      if (any)
        snprintf(a, sizeof a, "Copied %u files", n);
      else
        snprintf(a, sizeof a, "Logs copied");
      status(a, "Wait 2 s, then take out the USB");
      return;
    }
    if (has(t, "no USB") || has(t, "stick") || has(t, "no writable"))
      status("No USB stick found", "Insert USB and try again");
    else {
      snprintf(b, sizeof b, "%s", t);
      status("Copy failed", b);
    }
    return;
  }
  if (kind == 3) {  // 1.4.7_Test
    if (st == 2)
      backStatus("Previous version installed", "Restarting in 3 s");
    else if (has(t, "no previous"))
      backStatus("No previous version kept", "Install it from USB");
    else if (has(t, "SHA256") || has(t, "missing") || has(t, "check"))
      backStatus("Check failed: SHA256", "This version kept");
    else if (has(t, "another"))
      backStatus("Busy, try again later", "This version kept");
    else
      backStatus("Failed", "This version kept");
    return;
  }
  if (kind == 1) {
    if (st == 2) {
      const char *v = 0;  // the installed folder's version: after its last "_v"
      for (const char *q = t; *q && *q != ' '; q++)
        if (q[0] == '_' && q[1] == 'v')
          v = q + 2;
      unsigned k = 0;
      char ver[16];
      while (v && v[k] && v[k] != ' ' && v[k] != ':' && k + 1 < sizeof ver)
        ver[k] = v[k], k++;
      ver[k] = 0;
      snprintf(a, sizeof a, k ? "Installed v%s" : "Update installed", ver);
      status(a, "Restarting in 3 s");
      return;
    }
    if (has(t, "no update folder"))
      status("No update on USB", "Folder with SHA256SUMS needed");
    else if (has(t, "SHA256") || has(t, "missing") || has(t, "check"))
      status("Check failed: SHA256", "Old version kept");
    else if (has(t, "HUD-only"))
      status("Update failed: not HUD-only", "Old version kept");
    else
      status("Update failed", "Old version kept");
    return;
  }
}
volatile int g_busy;
volatile int g_rebootQueued;  // v1.6: "Restart head unit" pressed while another one runs: done right after it
volatile unsigned g_runs;      // v1.6: runs started, so a finished run's tick is not taken off by an older one
// 0 nothing yet, 1 running, 2 ok, 3 failed; the line in line
int result(char *line, unsigned cap) {
  int fd = open(kRes, 0);
  if (fd < 0)
    return 0;
  long n = read(fd, line, cap - 1);
  close(fd);
  if (n <= 0)
    return 0;
  line[n] = 0;
  for (long i = 0; i < n; i++)
    if (line[i] == '\n')
      line[i] = 0;
  return line[0] == 'r' ? 1 : line[0] == 'o' ? 2 : line[0] == 'f' ? 3 : 0;
}
// CPA Refine 1.3.2_Test (the 8-byte rule, NEXTHUD AGENTS.md): the words handed to spawnl() 8-byte aligned
alignas(8) const char kActCopyW[] = "copy";
alignas(8) const char kActUpdateW[] = "update";
alignas(8) const char kActRebootW[] = "reboot";
alignas(8) const char kActBackW[] = "back";  // 1.4.7_Test
alignas(8) const char kKshPath[] = "/bin/ksh";
alignas(8) const char kKshArg0[] = "ksh";
alignas(8) const char kWhoHmi[] = "hmi";
alignas(8) const char *const kActs[4] = {kActCopyW, kActUpdateW, kActRebootW, kActBackW};
const unsigned kModels[4] = {kModelCopy, kModelUpdate, kModelReboot, kModelBack};
void *thread(void *a) {
  int kind = (int)(long)a;
again:
  unsigned run = __atomic_add_fetch(&g_runs, 1, __ATOMIC_ACQ_REL);
  if (kind == 2) {  // v1.6: "Restart to apply" is gone: a reboot asked for, not a failed boot, and out of safe mode
    g_rebootQueued = 0;
    unlink(kBootPending);
    if (g_safe) {
      unlink(kSafeMode);
      logLine("CarPlayMenu: leaving safe mode: the switches apply after the restart");
    }
    countText();  // 1.4.7_Test: 0 now
  }
  bool up = kind == 1;
  alignas(8) const char *act = kActs[kind];
  if (kind == 0)
    status("Copying logs...", "");
  else if (kind == 1)
    status("Checking USB update...", "");
  else if (kind == 3)
    backStatus("Installing previous version...", "Do not turn off the car");
  else
    safeStatus("Safe mode off, restarting...", "Please wait");
  unsigned model = kModels[kind];
  char m[200], line[160];
  unlink(kRes);
  char r[40];
  int k = snprintf(r, sizeof r, "USB1 %u %s\n", hud::nowMs(), act);
  int fd = open(kReq, O_WRONLY | O_CREAT | O_TRUNC, 0666);
  if (fd >= 0) {
    write(fd, r, (unsigned long)k);
    close(fd);
  }
  int st = 0;
  // mm-ipod takes it within 0.3 s, without CarPlay the widget's process after 1.2 s (src/widget.h usbService; opening the HUD may
  // hold it a few seconds): 8 s (3 s until 1.4.2), the request is good for 10
  for (int t = 0; t < 40 && !(st = result(line, sizeof line)); t++)
    usleep(200000);
  if (!st) {
    unlink(kReq);
    usleep(400000);  // mm-ipod may have taken it just now: usb.sh then says so first
    st = result(line, sizeof line);
  }
  if (!st) {
    int pid = flagGet(kScript) ? spawnl(3 /* P_NOWAITO */, kKshPath, kKshArg0, kScript, act, kWhoHmi, (char *)0) : -1;
    snprintf(m, sizeof m, "CarPlayMenu: USB %s: taken by neither mm-ipod nor the widget: usb.sh started here (pid %d)", act, pid);
    logLine(m);
    if (pid == -1) {
      logLine(flagGet(kScript) ? "CarPlayMenu: USB: usb.sh could not be started" : "CarPlayMenu: USB: usb.sh is not in the plugin folder");
      if (kind == 3)
        backStatus("Needs a CarPlay connection", "Connect CarPlay and try again");
      else if (kind != 2)
        status("Needs a CarPlay connection", "Connect CarPlay and try again");
      else  // safe_mode is gone already: any restart will do
        safeStatus("Safe mode off, restart failed", "Hold the volume knob to restart");
      if (flagGet(kScript))  // v1.5.03: the HMI may not start it (car 2026-12-01, pid -1): say what works instead
        logLine(kind == 2 ? "CarPlayMenu: Restart head unit: not done: it needs a CarPlay connection (mm-ipod runs usb.sh); connect "
                            "CarPlay and press it again"
                          : "CarPlayMenu: USB: it needs a CarPlay connection (mm-ipod runs usb.sh); connect CarPlay and press it again");
      g_rebootQueued = 0;
      g_busy = 0;
      return 0;
    }
  } else
    logLine("CarPlayMenu: USB: usb.sh started (its log says by whom)");
  // 100 ms a step. v1.6 (car, 2026-12-03: an update stuck at "installing" kept every row "busy" for 15 minutes): an update 3 min
  // (an install takes well under one; usb.sh goes on by itself and its log tells the rest), a copy 2 min, a reboot 3 min (it may
  // first wait 2 min for another run)
  for (unsigned t = 0, end = kind == 0 ? 1200u : 1800u; t < end; t++) {
    st = result(line, sizeof line);
    if (st >= 2)
      break;
    usleep(100000);
  }
  snprintf(m, sizeof m, "CarPlayMenu: USB %s: %s", act, st >= 2 ? line : "no answer from usb.sh");
  logLine(m);
  if (kind != 2)
    statusOf(kind, st, line);
  else if (st != 2)
    safeStatus("Safe mode off, restart failed", "Hold the volume knob to restart");
  if (st < 2 && up)
    logLine("CarPlayMenu: USB update: the menu waits no longer; if usb.sh is stuck, \"Copy logs to USB\" still copies what it wrote "
            "and \"Restart head unit\" restarts after 2 more minutes without a line from it");
  if (kind != 2 && __atomic_exchange_n(&g_rebootQueued, 0, __ATOMIC_ACQ_REL)) {  // v1.6: the restart asked for meanwhile, now
    logLine("CarPlayMenu: Restart head unit: the one asked for meanwhile, now");
    kind = 2;
    goto again;
  }
  g_busy = 0;  // v1.6: the next press is taken at once (the tick's 5 s held every row "busy")
  if (kind != 2 && g_rebootQueued && !__atomic_exchange_n(&g_busy, 1, __ATOMIC_ACQ_REL)) {  // asked for just as this one ended
    g_rebootQueued = 0;
    logLine("CarPlayMenu: Restart head unit: the one asked for meanwhile, now");
    kind = 2;
    goto again;
  }
  if (st == 2 && g_app) {
    // v1.9.05 (the owner, 2026-12-11): "Install update from USB" and "Copy logs to USB" keep their tick (it goes with the row's
    // next press, which takes it off at once, or the restart); the copy's 1 s after usb.sh's "ok" (hu-omap has no sync: the owner
    // never had a copy cut short with no wait at all, the stick takes a moment to pull). The restart's for 5 s as before (the 5 s
    // had no other reason).
    // CPA Refine 1.1.4 (the owner, 2026-12-16): as TaxiMeter's rows, the tick goes off again after a run: shown 2 s after the
    // copy's "ok" (the copy's 1 s wait first) or the update's, 5 s after the restart's
    if (kind == 0)
      usleep(1000000);
    if (g_runs != run)  // pressed again meanwhile: that run ticks
      return 0;
    g_app->updateModel(model, true);
    usleep(kind == 2 ? 5000000 : 2000000);
    if (g_runs == run)
      g_app->updateModel(model, false);
  }
  return 0;
}
bool start(int kind) {
  unsigned model = kModels[kind];
  if (g_app)
    g_app->updateModel(model, false);  // on the HMI's thread: the tick off until it worked
  if (__atomic_exchange_n(&g_busy, 1, __ATOMIC_ACQ_REL)) {
    if (kind == 2) {  // v1.6: never lost: done as soon as the running one ends
      g_rebootQueued = 1;
      logLine("CarPlayMenu: Restart head unit: another one is running: the restart follows it");
      if (!__atomic_exchange_n(&g_busy, 1, __ATOMIC_ACQ_REL)) {  // it ended just now: started here
        g_rebootQueued = 0;
        goto go;
      }
      return true;
    }
    if (kind == 3)  // CPA Refine 1.4.8_Test: said on its page (it was only logged; the other rows' page shows what is running)
      backStatus("Busy: another task is running", "Wait a moment and press again");
    logLine("CarPlayMenu: USB: busy with the last one");
    return true;
  }
go:
  logLine(kind == 1 ? "CarPlayMenu: Install update from USB" : kind == 2 ? "CarPlayMenu: Restart head unit" : kind == 3 ? "CarPlayMenu: Back to the previous version" : "CarPlayMenu: Copy logs to USB");
  int t;
  if (pthread_create(&t, 0, thread, (void *)(long)kind) != 0) {
    g_busy = 0;
    logLine("CarPlayMenu: USB: thread failed");
  } else
    pthread_detach(t);
  return true;
}
bool onCopy(void *, const bmw::Parcel &) {
  return start(0);
}
bool onUpdate(void *, const bmw::Parcel &) {
  return start(1);
}
bool onReboot(void *, const bmw::Parcel &) {
  // CPA Refine 1.4.7_Test (the owner, 2026-12-26): "해제하고 재부팅" on the safe mode page: thread() removes safe_mode, then usb.sh
  // restarts the unit. Out of safe mode a press does nothing (no restart by mistake).
  if (kHudOnly && !g_safe) {
    if (g_app)
      g_app->updateModel(kModelReboot, false);
    safeStatus("Not in safe mode", "Nothing to do");
    logLine("CarPlayMenu: leave safe mode: pressed, but not in safe mode");
    return true;
  }
  return start(2);
}
bool onBack(void *, const bmw::Parcel &) {  // 1.4.7_Test
  char v[24];
  prevVersion(v, sizeof v);
  if (!v[0]) {
    if (g_app)
      g_app->updateModel(kModelBack, false);
    backStatus("No previous version kept", "Install it from USB");
    logLine("CarPlayMenu: back to the previous version: none kept");
    return true;
  }
  return start(3);
}
// v1.7.01: Tests > Test: HUD lane cell (action 216, model 217; v1.7.04: Test: lane alignment, v1.7.05: Test: lane cell), v1.7.02: Test: cluster lane row,
// v1.7.03: Test: cluster layers (action 221, model 222); the owner's
// menu only. They ask the HUD's drawing (hud.h alignTestStep / clusterTestStep, in mm-ipod with the HUD-only menu, else here) through
// the test channel; only where the installer kept the owner's key
// v1.7.09: the one row left (216 Test: lane cell and 226 Test: picture mask out, their tests done; aligntest / masktest / clustertest /
// lanerowtest still run from the test channel). v1.7.10: three rows (Test: lane probe out, its test done; probetest still runs from
// the test channel): 216 Test: quick, 221 Test: HUD texts, 226 Test: cluster lanes (hud.h scriptStep). v1.7.12: the one row 221
// Test: HUD text shift (216 and 226 out, their tests done; staletest / abtest / lanegallery still run from the test channel).
// v1.7.13: the row is Test: camera warning (camtest; shifttest still on the test channel). v1.8.01: Test: street texts (streettest).
// v1.8.02: Test: v1.8.02 (v1802test: the colon's fall-backs, a note in front of a song, the compass's bridges; streettest out)
// v1.9.06: Test: separators (septest: five separators after the time left; v1802test out)
// (221, model 222: v1.9.06 Test: separators, out in v1.9.14: done, kept as it was; septest still on the test channel)
const char *const kHudCmd = "/dev/shmem/carplaymenu-hudcmd";
bool askTest(unsigned model, const char *word, const char *name) {
  if (g_app)
    g_app->updateModel(model, false);
  char m[160];
  int k = open(kOwnerKey, 0);
  if (k < 0) {
    snprintf(m, sizeof m, "CarPlayMenu: Test: %s: no owner key, nothing done", name);
    logLine(m);
    return true;
  }
  close(k);
  unsigned n = 0;
  while (word[n])
    n++;
  int fd = open(kHudCmd, O_WRONLY | O_CREAT | O_TRUNC, 0666);
  bool ok = fd >= 0 && write(fd, word, n) == (long)n;
  if (fd >= 0)
    close(fd);
  snprintf(m, sizeof m, ok ? "CarPlayMenu: Test: %s: asked" : "CarPlayMenu: Test: %s: the request could not be written", name);
  logLine(m);
  return true;
}
// v1.9.09's Test: type 0 vs 4 (txtest, still on the test channel) and "Force transmission type 4" (226 / 216): out in v1.9.14, done
// (the owner, 2026-12-14: type 4 showed the same and gave nothing; the switch hud_tx stays the installer's --hud-tx)
// v1.9.12 (the owner, 2026-12-14): Test: bitmap ("bmtest", hud.h bmThread): which HUD and cluster cells take a C05 picture
// v2.0: the row is Test: picture swap ("bgswap", hud.h bgSwapTest); bmtest stays on the test channel
const unsigned kActTest5 = 440, kModelTest5 = 441;
bool onTest5(void *, const bmw::Parcel &) {
  return askTest(kModelTest5, "bgswap\n", "picture swap on the HUD (about 70 s, parked, no route, film the HUD)");
}
// v1.9.13 (the owner: one button each): Test: bitmap on the cluster ("bmtestk": the cluster's cells alone)
const unsigned kActTest6 = 450, kModelTest6 = 451;
bool onTest6(void *, const bmw::Parcel &) {
  // v2.0: the row is Test: sample screens ("demotest", hud.h demoGuide); bmtestk stays on the test channel
  return askTest(kModelTest6, "demotest\n", "sample screens on the cluster and the HUD (2 minutes, parked, no route, photos)");
}
// v1.9.14 (the owner: a test a thing to film): Test: headlights ("bmtestn": polygon and bitmap lanes, the lights, the HUD off and on)
const unsigned kActTest7 = 460, kModelTest7 = 461;
bool onTest7(void *, const bmw::Parcel &) {
  return askTest(kModelTest7, "bmtestn\n", "headlights (about 2 minutes, parked, no route, film the HUD, follow the street line)");
}
bool onVersion(void *, const bmw::Parcel &) {  // v1.6: shows the version (the row's text); a press only logs it
  if (g_app)
    g_app->updateModel(kModelVersion, false);
  logLine("CarPlayMenu: version CPA_own v" CPA_VERSION);
  return true;
}

}  // namespace usb

// (v1.5 test builds only: the Tests folder, actions 183 / 186 / 189, models 184 / 187 / 190; left out of the release, ids unused)

// (CPA Refine 1.1.0: the song tests' radio buttons, actions 602..614, models 606..617; out since 1.1.1, the code since 1.1.4)

// CPA Refine 1.4.1_Test: the everyday screen (711): 0 off, 1 song, 2 RPM gauge
int screenNow() {
  return !flagGet(kWidgetOn) ? 0 : flagGet(kWidgetRpm) ? 2 : 1;
}
bool setScreen(int k) {
  mkdir(kCfgDir, 0777);
  flagSet(kWidgetRpm, k == 2);  // before hud_widget, so the widget never opens with the other screen
  flagSet(kWidgetOn, k > 0);
  for (int j = 0; j < kScreenN; j++)
    g_app->updateModel(kScreen[j].model, j == k);
  char b[96];
  snprintf(b, sizeof b, "CarPlayMenu: HUD widget -> %s%s", kScreen[k].label, g_safe ? " (safe mode: after restart)" : " (applies within 2 s)");
  logLine(b);
  if (k > 0)
    cdsStart(g_app);
  return true;
}
bool onScreen0(void *, const bmw::Parcel &) { return setScreen(0); }
bool onScreen1(void *, const bmw::Parcel &) { return setScreen(1); }
bool onScreen2(void *, const bmw::Parcel &) { return setScreen(2); }
// Once, on the first start with this menu: 1.3.4 .. 1.4.0's switches as the new rows (hud_* files come along in an update).
//   - a widget that was off stays off; song info off and no shift light = nothing was ever shown: off; else the song
//   - 1.4.0_Test's shift light (M, off by default) says nothing about Sport: that row starts on, the red zone stays
void widgetCarry() {
  const char *mark = "/var/opt/hmi/data/rw/carplaymenu/hud_menu_v3";
  const char *songOff = "/var/opt/hmi/data/rw/carplaymenu/hud_widget_song_off";
  const char *light = "/var/opt/hmi/data/rw/carplaymenu/hud_shift_light";
  if (flagGet(mark))
    return;
  mkdir(kCfgDir, 0777);
  bool lit = flagGet(light), noSong = flagGet(songOff);
  if (noSong && !lit)
    flagSet(kWidgetOn, false);
  unlink(songOff);
  unlink(light);
  flagSet(mark, true);
  char b[128];
  snprintf(b, sizeof b, "CarPlayMenu: widget switches carried over: %s, RPM gauge in Sport %s", kScreen[screenNow()].label,
           g_options[OPT_WSPORT].on ? "on" : "off");
  logLine(b);
}
// 1.4.5_Test, once: the one Sport switch becomes two (the widget's, the route's): both as the one was. A widget its own guard had
// turned off stays off altogether, as the Sport rows work without hud_widget now.
void sportCarry() {
  const char *mark = "/var/opt/hmi/data/rw/carplaymenu/hud_menu_v4";
  if (flagGet(mark))
    return;
  mkdir(kCfgDir, 0777);
  if (!flagGet(kWidgetOn) && flagGet("/var/opt/hmi/data/rw/carplaymenu/widget_failed")) {
    g_options[OPT_WSPORT].on = false;
    flagSet("/var/opt/hmi/data/rw/carplaymenu/hud_sport_rpm_off", true);
  }
  if (!g_options[OPT_WSPORT].on) {
    g_options[OPT_RSPORT].on = false;
    flagSet("/var/opt/hmi/data/rw/carplaymenu/hud_route_sport_off", true);
  }
  flagSet(mark, true);
  logLine(g_options[OPT_RSPORT].on ? "CarPlayMenu: Sport switches: both on" : "CarPlayMenu: Sport switches: both off");
}

// CPA Refine 1.4.0_Test: the shift light page (741): the red zone, hud_shift_rpm's third number (the nearest level; no file: 6500,
// src/widget.h's default)
int shiftLevel() {
  u32 red = 6500;
  int fd = open(kShiftRpm, 0);
  if (fd >= 0) {
    char b[48];
    long n = read(fd, b, sizeof b - 1);
    close(fd);
    if (n > 0) {
      b[n] = 0;
      u32 v[3] = { 0, 0, 0 };
      const char *q = b;
      for (int i = 0; i < 3; i++) {
        while (*q == ' ' || *q == '\t')
          q++;
        for (; *q >= '0' && *q <= '9'; q++)
          v[i] = v[i] * 10 + (u32)(*q - '0');
      }
      if (v[2] >= 1000 && v[2] <= 9000)
        red = v[2];
      else if (v[1] >= 1000 && v[1] <= 9000)
        red = v[1] + 500;  // a file of two numbers (blink only)
    }
  }
  int best = 0;
  for (int k = 1; k < kShiftN; k++) {
    u32 d0 = red > kShift[best].red ? red - kShift[best].red : kShift[best].red - red;
    u32 d1 = red > kShift[k].red ? red - kShift[k].red : kShift[k].red - red;
    if (d1 < d0)
      best = k;
  }
  return best;
}
void shiftText(int k) {
  char t[40];
  snprintf(t, sizeof t, "Red %u Blink %u Lights %u", (unsigned)kShift[k].red, (unsigned)kShift[k].blink,
           (unsigned)kShift[k].first);
  usb::setText(kTextShift, t);
}
bool setShift(int k) {
  char v[32];
  int n = snprintf(v, sizeof v, "%u %u %u\n", (unsigned)kShift[k].first, (unsigned)kShift[k].blink, (unsigned)kShift[k].red);
  mkdir(kCfgDir, 0777);
  int fd = open(kShiftRpm, O_WRONLY | O_CREAT | O_TRUNC, 0666);
  if (fd >= 0) {
    long w = write(fd, v, (unsigned long)n);
    (void)w;
    close(fd);
  }
  for (int j = 0; j < kShiftN; j++)
    g_app->updateModel(kShift[j].model, j == k);
  shiftText(k);
  char b[120];
  snprintf(b, sizeof b, "CarPlayMenu: shift light: red %u, blink %u, lights %u", (unsigned)kShift[k].red, (unsigned)kShift[k].blink,
           (unsigned)kShift[k].first);
  logLine(b);
  return true;
}
bool onShift0(void *, const bmw::Parcel &) { return setShift(0); }
bool onShift1(void *, const bmw::Parcel &) { return setShift(1); }
bool onShift2(void *, const bmw::Parcel &) { return setShift(2); }
bool onShift3(void *, const bmw::Parcel &) { return setShift(3); }
bool onShift4(void *, const bmw::Parcel &) { return setShift(4); }
bool onShift5(void *, const bmw::Parcel &) { return setShift(5); }

// own vtable: a copy of bmw::PluginApp's vtable with onInit replaced.
enum {
  kSlotOnInit = 22,
  kVtblSlots = 41
};  // vtable _ZTVN3bmw9PluginAppE = 0xac = 2 header + 41 slots
void *g_vtbl[2 + kVtblSlots];

// ---- 1.4.0_Test: the RPM, the gear and the drive mode for the widget from the HMI's Car Data Service (CDS) --------------------------------------
// Taken from G30-NEXTHUD's cpm.cpp (v3.0 .. v3.82, the same PolyForm Noncommercial licence): the HMI's plugin framework lets a plugin
// subscribe to CDS properties by name (bmw::PluginApp::cdsAddPropertyChangedEventHandler); the values come back as JSON text on the
// plugin thread (this plugin's connector has asyncCallbacks yes). Nothing is asked on the car's networks: the HMI already gets these
// values for its own screens and only calls us when one changes. Only engine.RPMSpeed and driving.gear (NEXTHUD's car log: the RPM
// many times a second; the gear 1 N, 2 R, 3 P, 4 D without a gear, 5..12 the gears 1..8).
// 1.4.1_Test (the owner, 2026-12-22): + the drive mode, driving.mode35up (NEXTHUD's car log: 2, 3 Sport,
// 4 Comfort, 9 Eco: it looks like MOST CF0's numbers, which the taxi meter confirmed on this car (docs/MOST_signals.md): 1 Sport, 2 Sport+,
// 3 Sport Individual, 4 .. 6 Comfort, 7 .. 9 Eco, 10 Adaptive; so 1 .. 3 are Sport);
// driving.mode never came in that car: its values are only logged here (another numbering). Both framework calls are looked up at run
// time (dlsym): a firmware without them only logs it, the plugin still loads. The record is written at once for a new gear or mode,
// for the RPM only while the widget wants it (its want file, looked at once a second: "<ms> <1: always, 0: in Sport>") and at most
// every 20 ms (100 until 1.4.3_Test). File hud_no_cds in the settings folder turns it off.
// 1.4.0_Test (the owner: why at every start?): subscribed only with an RPM screen chosen, at the start or when the menu does so,
// and never in safe mode, so a car without it runs nothing of this and safe mode gets out of a fault in it.
alignas(8) const char *const kCdsProps[4] = { "engine.RPMSpeed", "driving.gear", "driving.mode35up", "driving.mode" };
enum { kCdsRpm, kCdsGear, kCdsMode, kCdsModeOld, kCdsN };
alignas(8) const char kCdsFile[] = "/dev/shmem/carplaymenu-cds.state";
alignas(8) const char kCdsWant[] = "/dev/shmem/carplaymenu-gauge.want";
alignas(8) volatile int g_cdsVal[kCdsN] = { -1, -1, -1, -1 };
alignas(8) volatile u32 g_cdsCount[kCdsN], g_cdsRpmMs;
alignas(8) u32 g_cdsWrote, g_cdsWantMs, g_cdsLogMs;
alignas(8) bool g_cdsWant, g_cdsAlways, g_cdsDone, g_cdsStarted;
struct CdsDelegate {  // bmw::Delegate<bool, const bmw::BasicString<unsigned short>&, void, void, void>: object + stub
  void *object;
  bool (*stub)(void *, const void *);
};
typedef void (*CdsAddFn)(bmw::PluginApp *, bmw::BasicString<char> &, unsigned, const CdsDelegate &);
typedef void (*PostFn)(bmw::PluginApp *, void *, unsigned);
CdsAddFn g_cdsAdd;
PostFn g_post;
alignas(8) void *g_runVtbl[5];  // bmw::Runnable's vtable copied: [offset, typeinfo, D1, D0, run]
struct RunObj {
  void **vptr;
};
alignas(8) RunObj g_run;

// the first number after the key (or after the first ':' when key is 0); -1 none
int cdsNum(const char *s, const char *key) {
  const char *v = 0;
  if (key) {
    u32 kn = 0;
    while (key[kn])
      kn++;
    for (const char *q = s; *q && !v; q++) {
      if (*q != '"')
        continue;
      u32 k = 0;
      while (k < kn && q[1 + k] == key[k])
        k++;
      if (k == kn && q[1 + kn] == '"')
        v = q + 2 + kn;
    }
  } else {
    for (const char *q = s; *q && !v; q++)
      if (*q == ':')
        v = q + 1;
  }
  if (!v)
    return -1;
  while (*v == ' ' || *v == ':')
    v++;
  if (*v < '0' || *v > '9')
    return -1;
  int n = 0;
  while (*v >= '0' && *v <= '9' && n < 100000)
    n = n * 10 + (*v++ - '0');
  return n;
}

// the widget's want file holds its nowMs() (the same monotonic clock); fresh for 3 s, as the worker takes it
bool cdsWanted(u32 now) {
  if (g_cdsWantMs && now - g_cdsWantMs < 1000)
    return g_cdsWant;
  g_cdsWantMs = now ? now : 1;
  alignas(8) char b[24];
  int fd = open(kCdsWant, 0);
  bool w = false;
  if (fd >= 0) {
    long n = read(fd, b, sizeof b - 1);
    close(fd);
    if (n > 0) {
      b[n] = 0;
      u32 t = 0;
      for (const char *p = b; *p >= '0' && *p <= '9'; p++)
        t = t * 10 + (u32)(*p - '0');
      for (const char *p = b; *p; p++)
        if (*p == ' ')
          g_cdsAlways = p[1] == '1';
      u32 d = now - t;
      w = t && (d < 3000 || (d & 0x80000000u));  // 1.4.1_Test: written after our `now`: fresh
    }
  }
  if (w != g_cdsWant)
    logLine(w ? "CarPlayMenu: CDS: the widget wants the RPM: writing carplaymenu-cds.state" : "CarPlayMenu: CDS: the widget stopped wanting the RPM");
  g_cdsWant = w;
  return w;
}

// one fixed NUL-padded record written over the old one (QNX's /dev/shmem has no rename(); O_TRUNC would leave an empty moment)
void cdsWrite(u32 now) {
  alignas(8) char b[80];
  int n = snprintf(b, sizeof b, "t=%u\nrpm=%d\ngear=%d\nmode=%d\nend\n", g_cdsRpmMs, g_cdsVal[kCdsRpm], g_cdsVal[kCdsGear],
                   g_cdsVal[kCdsMode]);
  if (n <= 0 || n >= (int)sizeof b)
    return;
  for (int i = n; i < (int)sizeof b; i++)
    b[i] = 0;
  int fd = open(kCdsFile, O_WRONLY | O_CREAT, 0666);
  if (fd < 0)
    return;
  long w = write(fd, b, sizeof b);
  (void)w;
  close(fd);
  g_cdsWrote = now ? now : 1;
}

// 1.4.2_Test (2026-12-23): the callback runs on the HMI's own shared thread, so it only keeps the value: no file, no log line there
// (until 1.4.1 up to ten record writes a second, and a line on the flash for each of the first 60 gears; a stall there may hold the
// HMI's screens). Our own thread (cdsThread) writes the record and the log. Each value has one writer, the callback; the thread
// looks every 50 ms (10 while the RPM screen is up), so the last RPM before the engine stops is written too (the 100 ms rule in the callback could drop it).
alignas(8) char g_cdsRaw[kCdsN][96];  // the first value of each, as it came
bool cdsChanged(void *obj, const void *val) {
  u32 i = (u32)(unsigned long)obj;
  if (i >= kCdsN)
    return true;
  const u16 *p = val ? *(const u16 *const *)val : 0;  // BasicString's first member: its characters
  alignas(8) char nv[96];
  u32 n = 0;
  while (p && p[n] && n + 1 < sizeof nv) {
    u16 c = p[n];
    nv[n] = (c >= 0x20 && c < 0x7f) ? (char)c : '?';
    n++;
  }
  nv[n] = 0;
  g_cdsVal[i] = i == kCdsGear ? cdsNum(nv, "gear") : i == kCdsModeOld ? cdsNum(nv, "mode") : cdsNum(nv, 0);
  if (!g_cdsCount[i])
    for (u32 k = 0; k <= n; k++)
      g_cdsRaw[i][k] = nv[k];
  if (i == kCdsRpm) {
    u32 now = hud::nowMs();
    g_cdsRpmMs = now ? now : 1;
  }
  __sync_synchronize();  // the value before its count, which the thread looks at
  g_cdsCount[i] = g_cdsCount[i] + 1;
  return true;
}

// one look of our thread at the values kept above
void cdsStep(u32 now) {
  alignas(8) static int was[kCdsN] = { -1, -1, -1, -1 };
  alignas(8) static u32 lines[kCdsN], rpmSeen;
  bool write = false;
  for (u32 i = 0; i < kCdsN; i++) {
    u32 c = g_cdsCount[i];
    __sync_synchronize();
    if (!c)
      continue;
    int v = g_cdsVal[i];
    if (!lines[i]) {  // the first value: its form in the log
      alignas(8) char b[160];
      snprintf(b, sizeof b, "CarPlayMenu: CDS %s first = %s", kCdsProps[i], g_cdsRaw[i]);
      logLine(b);
      lines[i] = 1;
    } else if (i != kCdsRpm && v != was[i] && lines[i] < 60) {
      alignas(8) char b[120];
      snprintf(b, sizeof b, "CarPlayMenu: CDS %s = %d (#%u)", kCdsProps[i], v, c);
      logLine(b);
      lines[i]++;
    }
    if (v != was[i] && (i == kCdsGear || i == kCdsMode))
      write = true;  // a new gear or drive mode: at once, wanted or not
    was[i] = v;
  }
  if (now - g_cdsLogMs >= 60000) {  // a line a minute: how often the values come
    if (g_cdsLogMs) {
      alignas(8) char b[120];
      snprintf(b, sizeof b, "CarPlayMenu: CDS rpm %d (%u values), gear %d (%u values), mode %d (%u values)", g_cdsVal[kCdsRpm],
               g_cdsCount[kCdsRpm], g_cdsVal[kCdsGear], g_cdsCount[kCdsGear], g_cdsVal[kCdsMode], g_cdsCount[kCdsMode]);
      logLine(b);
    }
    g_cdsLogMs = now ? now : 1;
  }
  bool sport = g_cdsVal[kCdsMode] >= 1 && g_cdsVal[kCdsMode] <= 3;
  u32 rc = g_cdsCount[kCdsRpm];
  if (cdsWanted(now) && (g_cdsAlways || sport) && rc != rpmSeen && (!g_cdsWrote || now - g_cdsWrote >= 20))
    write = true;
  if (write) {
    rpmSeen = rc;
    cdsWrite(now);
  }
}
void *cdsThread(void *) {
  for (;;) {
    // 1.4.4_Test: each RPM at once while the RPM screen is up (the car sends about ten a second): up to 0.15 s less behind
    usleep(g_cdsWant && (g_cdsAlways || (g_cdsVal[kCdsMode] >= 1 && g_cdsVal[kCdsMode] <= 3)) ? 10000 : 50000);
    cdsStep(hud::nowMs());
  }
  return 0;
}

void cdsRegister() {
  for (u32 i = 0; i < kCdsN; i++) {
    bmw::BasicString<char> nm(kCdsProps[i]);
    alignas(8) CdsDelegate dl;
    dl.object = (void *)(unsigned long)i;
    dl.stub = &cdsChanged;
    g_cdsAdd(g_app, nm, 0, dl);
  }
  logLine("CarPlayMenu: CDS: engine.RPMSpeed, driving.gear, driving.mode35up, driving.mode registered");
}
void runNoop(void *) {}
void runRun(void *) {  // the plugin thread, 1.5 s after onInit (as the open plugins do: the connector is up by then)
  if (!g_cdsDone) {
    g_cdsDone = true;
    cdsRegister();
  }
}
void *cdsSym(const char *name) {
  void *f = dlsym((void *)-2 /* RTLD_DEFAULT on QNX */, name);
  if (!f) {
    void *h = dlopen(0, 2);
    if (h)
      f = dlsym(h, name);
  }
  return f;
}
void cdsStart(bmw::PluginApp *self) {
  if (g_cdsStarted)
    return;
  int scr = screenNow();  // 1.4.1_Test: only with an RPM screen that can come
  if (g_safe || (scr != 2 && !g_options[OPT_WSPORT].on && !g_options[OPT_RSPORT].on)) {
    logLine(g_safe ? "CarPlayMenu: CDS: not subscribed (safe mode)" : "CarPlayMenu: CDS: not subscribed (no RPM screen chosen)");
    return;
  }
  g_cdsStarted = true;
  if (flagGet("/var/opt/hmi/data/rw/carplaymenu/hud_no_cds")) {
    logLine("CarPlayMenu: CDS: off (hud_no_cds)");
    return;
  }
  g_cdsAdd = (CdsAddFn)cdsSym("_ZN3bmw9PluginApp33cdsAddPropertyChangedEventHandlerERNS_11BasicStringIcEEjRKNS_8DelegateIbRKNS1_ItEEvvvEE");
  g_post = (PostFn)cdsSym("_ZN3bmw9PluginApp4postEPNS_8RunnableEj");
  void **base = (void **)cdsSym("_ZTVN3bmw8RunnableE");
  alignas(8) char b[160];
  snprintf(b, sizeof b, "CarPlayMenu: CDS: subscribe %s, post %s, Runnable vtable %s", g_cdsAdd ? "found" : "MISSING",
           g_post ? "found" : "MISSING", base ? "found" : "missing");
  logLine(b);
  if (!g_cdsAdd || !g_post)
    return;
  if (base)
    memcpy(g_runVtbl, base, sizeof g_runVtbl);
  else
    g_runVtbl[0] = g_runVtbl[1] = 0;
  g_runVtbl[2] = (void *)&runNoop;
  g_runVtbl[3] = (void *)&runNoop;
  g_runVtbl[4] = (void *)&runRun;
  g_run.vptr = g_runVtbl + 2;
  int th;  // 1.4.2_Test: before the values can come; without it nothing would write them: not subscribed
  if (pthread_create(&th, 0, cdsThread, 0) != 0) {
    logLine("CarPlayMenu: CDS: no thread for the record: not subscribed");
    return;
  }
  pthread_detach(th);
  g_post(self, &g_run, 1500);
}

bool appOnInit(bmw::PluginApp *self) {
  typedef bool (*Stub)(void *, const bmw::Parcel &);
  static const Stub stubs[] = { onFullscreen, onKnob, onPad,    onTap, onTwo, onZoom,   onHud,
                                onFill,       onBlink, onHudDbg, onDbg, onTime, onOffNavi,
                                onCompass,    onSong, onBitmap, onWSport, onRSport };
  // v1.9.06: one handler for every row of g_options (v1.9.05 added two rows and no handlers: they did nothing in the car)
  static_assert(sizeof stubs / sizeof stubs[0] == OPT_N, "a handler for every option row");
  static const Stub sens[3] = { onSensLow, onSensMid, onSensHigh };
  for (int i = 0; i < OPT_N; i++) {
    if (kHudOnly && !inHudMenu(i))
      continue;  // rows the HUD-only menu does not have
    bmw::ActionDelegate d;
    d.object = self;
    d.stub = stubs[i];
    self->addHandler(g_options[i].action, d);
  }
  for (int k = 0; k < 3 && !kHudOnly; k++) {
    bmw::ActionDelegate d;
    d.object = self;
    d.stub = sens[k];
    self->addHandler(kSens[k].action, d);
  }
  static const Stub cols[3] = { onColOrange, onColGrey, onColWhite };
  for (int k = 0; k < 3 && !kHudOnly; k++) {  // v1.1: the HUD-only menu has no Effect colour page
    bmw::ActionDelegate d;
    d.object = self;
    d.stub = cols[k];
    self->addHandler(kColours[k].action, d);
  }
  static const Stub cars[kNCars] = { onCar0, onCar1, onCar2, onCar3, onCar4, onCar5, onCar6 };
  for (int k = 0; k < kNCars && !kHudOnly; k++) {  // CPA Refine: no car type page in the HUD-only menu
    bmw::ActionDelegate d;
    d.object = self;
    d.stub = cars[k];
    self->addHandler(kCars[k].action, d);
  }
  {  // v1.4: both menus
    bmw::ActionDelegate d;
    d.object = self;
    d.stub = usb::onCopy;
    self->addHandler(usb::kActCopy, d);
    d.stub = usb::onUpdate;
    self->addHandler(usb::kActUpdate, d);
    d.stub = usb::onReboot;
    self->addHandler(usb::kActReboot, d);  // v1.5.02
    if (kHudOnly) {
      d.stub = usb::onBack;
      self->addHandler(usb::kActBack, d);  // 1.4.7_Test
    }
    d.stub = usb::onVersion;
    self->addHandler(usb::kActVersion, d);  // v1.6
    d.stub = usb::onTest5;
    self->addHandler(usb::kActTest5, d);  // v1.9.12, the owner's Tests folder (no row in the other menu: never pressed there)
    d.stub = usb::onTest6;
    self->addHandler(usb::kActTest6, d);  // v1.9.13
    d.stub = usb::onTest7;
    self->addHandler(usb::kActTest7, d);  // v1.9.14
  }
  static const Stub shifts[kShiftN] = { onShift0, onShift1, onShift2, onShift3, onShift4, onShift5 };
  for (int k = 0; k < kShiftN && kHudOnly; k++) {  // CPA Refine 1.4.0_Test: the shift light page
    bmw::ActionDelegate d;
    d.object = self;
    d.stub = shifts[k];
    self->addHandler(kShift[k].action, d);
  }
  static const Stub screens[kScreenN] = { onScreen0, onScreen1, onScreen2 };
  for (int k = 0; k < kScreenN && kHudOnly; k++) {  // CPA Refine 1.4.1_Test: the widget page
    bmw::ActionDelegate d;
    d.object = self;
    d.stub = screens[k];
    self->addHandler(kScreen[k].action, d);
  }
  // CPA Refine 1.1.1: the song tests' radio buttons (actions 602..614) are out of the menu: no handlers
  bool ok = self->onInit();  // non-virtual call = the base implementation
  for (int i = 0; i < OPT_N; i++)
    if (!kHudOnly || inHudMenu(i))
      self->updateModel(g_options[i].model, g_options[i].on);
  int lv = sensLevel(padMm());
  for (int k = 0; k < 3 && !kHudOnly; k++)
    self->updateModel(kSens[k].model, k == lv);
  int cl = colourLevel();
  for (int k = 0; k < 3 && !kHudOnly; k++)
    self->updateModel(kColours[k].model, k == cl);
  int ct = carLevel();
  for (int k = 0; k < kNCars && !kHudOnly; k++)
    self->updateModel(kCars[k].model, k == ct);
  self->updateModel(usb::kModelReboot, false);  // 1.4.7_Test: the HUD-only menu has the row too (safe mode page)
  if (!kHudOnly)
    self->updateModel(usb::kModelVersion, false);
  self->updateModel(usb::kModelCopy, false);
  self->updateModel(usb::kModelUpdate, false);
  if (kHudOnly) {  // CPA Refine 1.1.0
    usb::setText(usb::kTextVersion, "CPA Refine v" CPA_VERSION CPA_LABEL);
    usb::setText(usb::kTextBlankMain, " ");
    self->updateModel(usb::kModelBack, false);  // 1.4.7_Test
    usb::backInit();
    int sl = shiftLevel();  // 1.4.0_Test
    for (int k = 0; k < kShiftN; k++)
      self->updateModel(kShift[k].model, k == sl);
    shiftText(sl);
    int sn = screenNow();  // 1.4.1_Test
    for (int k = 0; k < kScreenN; k++)
      self->updateModel(kScreen[k].model, k == sn);
    // CPA Refine 1.3.2_Test: boot.sh's bootloop guard now runs for this menu too (2 failed boots: safe mode); a USB install leaves it
    if (flagGet(kSafeMode))
      usb::status("Safe mode: 2 failed boots", "Version row: leave safe mode");
    else if (flagGet("/var/opt/hmi/data/rw/carplaymenu/widget_failed"))
      usb::status("HUD widget off: a reset", "Copy logs to USB for details");
    else
      usb::status("", "");
    usb::safeStatus(g_safe ? "Safe mode is ON" : "Safe mode is OFF", g_safe ? "CPA functions are off" : "Nothing to do");
    usb::countText();  // 1.4.7_Test
  }
  logLine("CarPlayMenu: onInit, handlers registered");
  if (kHudOnly)
    cdsStart(self);  // 1.4.0_Test: the RPM, the gear and the drive mode for the RPM screen (CDS), 1.5 s later on the plugin thread; only with one chosen
  return ok;
}

}  // namespace

extern "C" void *CarPlayMenu_create(bmw::IDispatcher &disp, const char *name, const bmw::Bundle &params,
                                    const bmw::Bundle &config) {
  void *obj = malloc(0x200);
  if (!obj)
    return 0;
  memset(obj, 0, 0x200);
  new (obj) bmw::PluginApp(disp, bmw::BasicString<char>(name ? name : "CarPlayMenu"), 1, 0, bmw::RHMI_INTERFACE_VERSION_1, params,
                           config);
  void **base = *reinterpret_cast<void ***>(obj);  // bmw::PluginApp's vtable (entry point)
  memcpy(g_vtbl, base - 2, sizeof(g_vtbl));        // [offset-to-top, typeinfo, 41 slots]
  g_vtbl[2 + kSlotOnInit] = reinterpret_cast<void *>(&appOnInit);
  *reinterpret_cast<void ***>(obj) = g_vtbl + 2;
  g_app = reinterpret_cast<bmw::PluginApp *>(obj);
  logLine("CarPlayMenu: create ok");
  detectBuild();
  loadOptions();
  if (kHudOnly)
    widgetCarry(), sportCarry();  // CPA Refine 1.4.1_Test, 1.4.5_Test
  g_safe = flagGet(kSafeMode);
  applyAtStart();
  startStableTimer();  // boot.sh's bootloop guard: boot_pending goes after kStableS
  return obj;
}
extern "C" void CarPlayMenu_destroy(void *app) {
  if (!app)
    return;
  void **vt = *reinterpret_cast<void ***>(app);  // vtable[0] = complete destructor (~D1), without free
  reinterpret_cast<void (*)(void *)>(vt[0])(app);
  free(app);
}

struct pai {
  unsigned version;
  const char *name;
  const char *vendor;
  unsigned rhmi;
  void *create;
  void *destroy;
};
__attribute__((used, visibility("default"))) struct pai pluginAppInfo = {
  1, "CarPlay Advanced Settings", "CarPlay Advanced", 1, (void *)CarPlayMenu_create, (void *)CarPlayMenu_destroy
};
