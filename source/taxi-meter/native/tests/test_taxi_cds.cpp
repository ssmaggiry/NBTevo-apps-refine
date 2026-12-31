// The speed, the engine speed (v1.8.6) and the drive mode (v1.8.5) from the HMI (CDS) through the whole plugin: a stand-in framework below, the real taxi_deck.cpp.
// Runs in a folder of its own (TAXI_DATA_DIR is a relative path here).
#include "bmw_list.h"
#include <stdlib.h>
#include <string.h>
namespace bmw {                            // before their first use in the plugin
template <> BasicString<char>::BasicString(const char* s) : m_data(strdup(s)) {}
template <> BasicString<char>::BasicString(const BasicString& o) : m_data(strdup(o.m_data)) {}
template <> BasicString<char>::~BasicString() { free(m_data); }
}
#include "../src/plugins/taxi_deck.cpp"
#include <dirent.h>

namespace {
int fails, registered;
CdsDelegate cds, position, other[CDS_SIGNALS];
int positions;
int compared;
bool (*visibility_exec)(void*, const bmw::Parcel&);
bool (*focus_exec)(void*, const bmw::Parcel&);
bool (*settings_exec)(void*, const bmw::Parcel&);
unsigned cover_image, image_of[256];
bool (*action_exec[256])(void*, const bmw::Parcel&);
void* plugin;
unsigned generation_seen, sport_image;
unsigned reading;                          // what readUInt32 / readBool give
}
#define CHECK(c) do { if (!(c)) { ++fails; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

namespace bmw {
ImageID::ImageID(unsigned int i) : id(i), type(0) {}
Parcel::Parcel() {}
Parcel::~Parcel() {}
bool Parcel::readUInt32(unsigned int& v) const { v = reading; return true; }
bool Parcel::readBool(bool& v) const { v = reading != 0; return true; }
void Parcel::writeUInt32(unsigned int v) { generation_seen = v; }     // postPoll writes the generation last
Message::Message(unsigned int, const Parcel&) {}
Message::~Message() {}
PluginApp::PluginApp(IDispatcher&, BasicString<char>, unsigned int, unsigned int, RHMIInterfaceVersion, const Bundle&, const Bundle&) {}
PluginApp::~PluginApp() {}
void PluginApp::updateModel(unsigned int, const BasicString<char>&) {}
void PluginApp::updateModel(unsigned int, bool) {}
void PluginApp::updateModel(unsigned int m, const ImageID& i) {
    if (m == TAXI_MODEL_BTN_SPORT) sport_image = i.id;
    if (m == TAXI_MODEL_COVER) cover_image = i.id;
    if (m < 256) image_of[m] = i.id;
}
void PluginApp::addHandler(unsigned int a, const Delegate<bool, const Parcel&>& d) { if (a < 256) action_exec[a] = d.m_exec; }
void PluginApp::addHandler(unsigned int state, unsigned int event, const Delegate<bool, const Parcel&>& d) {
    if (state != 100u) { if (state == TAXI_STATE_SETTINGS) settings_exec = d.m_exec; return; }
    (event == 1u ? focus_exec : visibility_exec) = d.m_exec;
}
bool PluginApp::start() { return true; }
bool PluginApp::stop() { return true; }
bool PluginApp::activate() { return true; }
bool PluginApp::deactivate() { return true; }
bool PluginApp::init() { return true; }
bool PluginApp::finalize() { return true; }
void PluginApp::post(const Message&) {}
void PluginApp::post(const Message&, unsigned int) {}
void PluginApp::post(Runnable*) {}
void PluginApp::post(Runnable*, unsigned int) {}
bool PluginApp::getName() const { return true; }
bool PluginApp::getResourceFile(ResourceType::ResourceTypes) const { return true; }
bool PluginApp::getVersion(unsigned int&, unsigned int&, unsigned int&) const { return true; }
bool PluginApp::getRhmiVersion(RHMIInterfaceVersion&) const { return true; }
bool PluginApp::invokeCommand(unsigned int, const Parcel&) { return true; }
bool PluginApp::updateModel(unsigned int, const Parcel&, unsigned char) { return true; }
bool PluginApp::handleEvent(unsigned int, unsigned int, const Parcel&) { return true; }
bool PluginApp::invokeDataUpdate(unsigned int, const Parcel&) { return true; }
bool PluginApp::requestDataValue(unsigned int) { return true; }
bool PluginApp::onError(unsigned int, const BasicString<char>&) { return true; }
bool PluginApp::onInit() { return true; }
bool PluginApp::onFinalize() { return true; }
bool PluginApp::getCapabilities(const std::string&) { return true; }
bool PluginApp::onCheckAppAvailable() { return true; }
bool PluginApp::handleMessage(const Message&) { return true; }
bool PluginApp::invokeCommandWithMap(unsigned int, const Map<unsigned int, Variant>&) { return true; }
bool PluginApp::updateModelWithMap(unsigned int, const Map<unsigned int, Variant>&) { return true; }
bool PluginApp::handleEventWithMap(unsigned int, unsigned int, const Map<unsigned int, Variant>&) { return true; }
bool PluginApp::invokeCDSUpdate(BasicString<char>&, BasicString<unsigned short>&) { return true; }
bool PluginApp::invokeVoiceStateChanged(unsigned short) { return true; }
bool PluginApp::invokeAppManagerUpdate(const BasicString<char>&) { return true; }
bool PluginApp::invokeSdsEvent(unsigned int, const Map<unsigned int, Variant>&) { return true; }
class Bundle {};
class IDispatcher {};
}

// found by the plugin through dlsym (the program is linked with -rdynamic)
void cds_add(bmw::PluginApp*, bmw::BasicString<char>& name, unsigned, const CdsDelegate& d)
    __asm__("_ZN3bmw9PluginApp33cdsAddPropertyChangedEventHandlerERNS_11BasicStringIcEEjRKNS_8DelegateIbRKNS1_ItEEvvvEE");
__attribute__((visibility("default"))) void cds_add(bmw::PluginApp*, bmw::BasicString<char>& name, unsigned, const CdsDelegate& d) {
    const char* n = *reinterpret_cast<char* const*>(&name);
    for (int i = 0; i < CDS_SIGNALS; ++i)
        if (!strcmp(n, g_signal[i].name)) { other[i] = d; ++compared; return; }
    if (!strcmp(n, "navigation.GPSPosition")) { position = d; ++positions; return; }
    CHECK(!strcmp(n, "driving.mode35up"));
    cds = d;
    ++registered;
}

static void poll(bmw::PluginApp* a) {      // one tick of the plugin's own timer
    bmw::Parcel p;
    reading = generation_seen;
    a->invokeDataUpdate(kTaxiPoll, p);
}
static void value(const char* s, const CdsDelegate& cds = ::cds) {
    unsigned short w[120], *text = w;
    unsigned i = 0;
    for (; s[i]; ++i) w[i] = static_cast<unsigned char>(s[i]);
    w[i] = 0;
    cds.m_exec(cds.m_obj, reinterpret_cast<const bmw::BasicString<unsigned short>&>(text));
}
static char all[65536];                    // the log
static bool logged(const char* what) {
    FILE* f = fopen(TAXI_DATA_DIR "/logs/taxi.log", "r");
    if (!f) return false;
    all[fread(all, 1, sizeof all - 1, f)] = 0;
    fclose(f);
    return strstr(all, what) != 0;
}
static bool sport(bmw::PluginApp* a) { poll(a); return sport_image == TAXI_IMG_BTN_SPORT_ON; }

static void drive(bmw::PluginApp* a, int ms, bool rpm_moves = true) {       // the engine's speed keeps changing on a drive
    for (int t = 0; t < ms; t += 25) {
        if (rpm_moves) value(t / 25 % 2 ? "{\"RPMSpeed\":1512}" : "{\"RPMSpeed\":1520}", other[CDS_RPM]);
        poll(a);
        usleep(25000);
    }
}
static bool live() {                        // by the last line about it
    if (!logged("speed there")) return false;
    const char *up = 0, *down = 0, *q;
    for (q = all; (q = strstr(q, "speed there")) != 0; ++q) up = q;
    for (q = all; (q = strstr(q, "speed link lost")) != 0; ++q) down = q;
    return up > down;
}
static double metres() {                    // of the ride as it is saved
    reading = 0;
    bmw::Parcel p;
    visibility_exec(plugin, p);
    reading = 1;
    visibility_exec(plugin, p);
    focus_exec(plugin, p);
    char text[TAXI_RIDE_TEXT_MAX];
    FILE* f = fopen(TAXI_DATA_DIR "/ride", "r");
    if (!f) return -1;
    text[fread(text, 1, sizeof text - 1, f)] = 0;
    fclose(f);
    taxi_meter m;
    taxi_init(&m);
    return taxi_ride_parse(&m, text) ? m.dist_m : -1;
}
static long tenths(const char* s) {
    unsigned short w[80];
    unsigned i = 0;
    for (; s[i]; ++i) w[i] = static_cast<unsigned char>(s[i]);
    w[i] = 0;
    return taxi_cds_tenths(w);
}

// The meter's own pictures: every one blank, or every one there.
bool meter_pictures(bool blank) {
    for (int i = 0; i < TAXI_SLOTS; ++i) if ((image_of[taxi_slot_model[i]] == TAXI_IMG_HIT) != blank) return false;
    for (unsigned m = TAXI_MODEL_LBL_DIST; m <= TAXI_MODEL_LBL_LOW; ++m) if ((image_of[m] == TAXI_IMG_HIT) != blank) return false;
    return true;
}

int main() {
    CHECK(tenths("{\"RPMSpeed\":662}") == 6620 && tenths("{\"speedActual\": 63.27}") == 632 && tenths("{\"error\":401}") == -1);
    CHECK(tenths("") == -1 && tenths("{\"a\":-3}") == -1 && tenths("{\"a\":null}") == -1 && tenths("{\"a\":0}") == 0);
    bmw::IDispatcher d;
    bmw::Bundle b;
    bmw::PluginApp* a = create_app<TaxiDeck>(d, "TaxiMeter", b, b);
    bmw::Parcel p;
    plugin = static_cast<TaxiDeck*>(a);
    CHECK(a->onInit());
    reading = 1;
    visibility_exec(plugin, p);
    CHECK(cover_image == TAXI_IMG_COVER && meter_pictures(true)); // seen in the menu's preview only
    poll(a);
    CHECK(meter_pictures(true));                                  // the meter's step draws nothing there
    focus_exec(plugin, p);
    CHECK(cover_image == TAXI_IMG_HIT && meter_pictures(false));  // opened
    reading = 0;
    focus_exec(plugin, p);
    CHECK(cover_image == TAXI_IMG_HIT);                           // the focus elsewhere, the page still there
    visibility_exec(plugin, p);                                   // left: the page slides away as it was
    poll(a);
    CHECK(cover_image == TAXI_IMG_HIT && meter_pictures(false));
    reading = 1;
    visibility_exec(plugin, p);                                   // the menu's preview at once: no focus, so the picture still comes
    usleep(710000);
    poll(a);
    CHECK(cover_image == TAXI_IMG_COVER && meter_pictures(true));
    reading = 1;
    focus_exec(plugin, p);
    reading = 0;
    visibility_exec(plugin, p);                                   // to the settings and back: never the picture
    reading = 1;
    settings_exec(plugin, p);
    usleep(710000);
    poll(a);
    CHECK(cover_image == TAXI_IMG_HIT && meter_pictures(false));
    reading = 1;
    visibility_exec(plugin, p);
    focus_exec(plugin, p);
    reading = 0;
    visibility_exec(plugin, p);                                   // left and opened again quickly
    reading = 1;
    visibility_exec(plugin, p);
    focus_exec(plugin, p);
    usleep(710000);
    poll(a);
    CHECK(cover_image == TAXI_IMG_HIT && meter_pictures(false));
    reading = 0;
    visibility_exec(plugin, p);
    usleep(710000);
    poll(a);
    CHECK(cover_image == TAXI_IMG_COVER);
    reading = 1;
    visibility_exec(plugin, p);
    action_exec[TAXI_ACT_DISCOUNT](plugin, p);                       // a button does it too
    CHECK(cover_image == TAXI_IMG_HIT && meter_pictures(false));
    action_exec[TAXI_ACT_DISCOUNT](plugin, p);
    usleep(1600000);
    poll(a);
    CHECK(compared == CDS_SIGNALS && logged("speed: registered"));
    action_exec[TAXI_ACT_RIDE](plugin, p);
    drive(a, 300, false);
    CHECK(!logged("speed there"));                                // no value yet
    value("{\"speedActual\":72}", other[CDS_SPEED]);
    drive(a, 3000);
    CHECK(logged("speed: driving.speedActual first = {\"speedActual\":72}") && logged("engine.RPMSpeed first = {\"RPMSpeed\":15"));
    CHECK(logged("speed there (from the HMI)") && logged("speed 72 km/h, rpm 15"));
    double d1 = metres();
    CHECK(d1 > 54 && d1 < 66);                                    // 20 m/s for 3 s, at a steady speed: one value was enough
    drive(a, 6500, false);                                        // nothing new for 5 s on the move: paused
    CHECK(logged("speed link lost: the HMI sends no new values; meter paused"));
    double d2 = metres();
    CHECK(d2 - d1 > 90 && d2 - d1 < 110);
    value("{\"RPMSpeed\":0}", other[CDS_RPM]);                    // engine off: the car stands, whatever the speed says
    drive(a, 1000, false);
    CHECK(logged("engine off: counted as 0 km/h") && metres() - d2 < 1);
    value("{\"RPMSpeed\":700}", other[CDS_RPM]);
    value("{\"speedActual\":0}", other[CDS_SPEED]);
    drive(a, 5500, false);
    CHECK(metres() - d2 < 21 && live());                // standing: silence is no loss
    value("{\"error\":401}", other[CDS_SPEED]);
    drive(a, 100);
    CHECK(!live() && logged("the HMI gives no speed value"));
    value("{\"speedActual\":255}", other[CDS_SPEED]);
    drive(a, 100);
    CHECK(!live() && logged("impossible speed"));
    value("{\"speedActual\":0}", other[CDS_SPEED]);
    drive(a, 100);
    CHECK(live());
    action_exec[TAXI_ACT_RIDE](plugin, p);
    CHECK(registered == 0);                                       // not linked: nothing is registered
    action_exec[TAXI_ACT_SPORT_LINK](plugin, p);
    poll(a); poll(a);
    CHECK(registered == 1);                                       // linked: once
    CHECK(!sport(a));
    action_exec[TAXI_ACT_SPORT](plugin, p);                       // no value yet: the button decides
    CHECK(sport(a));
    value("{\"error\":401}");
    CHECK(sport(a) && logged("the HMI gives no value"));
    value("{\"mode\":4}");
    CHECK(!sport(a) && logged("drive mode COMFORT (4): sports+ off"));
    value("{\"mode\":3}");
    CHECK(sport(a) && logged("drive mode SPORT INDIVIDUAL (3): sports+ on"));
    action_exec[TAXI_ACT_SPORT](plugin, p);                       // linked: only a mark in the log
    usleep(1600000);
    CHECK(sport(a) && logged("MARK #1 x1 mode=SPORT INDIVIDUAL (3)"));
    value("{\"mode\":6}");
    CHECK(!sport(a) && logged("drive mode value 6 not known yet"));
    value("{\"mode\":2}");
    CHECK(sport(a));
    value("{\"mode\":0}");                                        // no data: as it was, the button decides
    CHECK(sport(a));
    action_exec[TAXI_ACT_SPORT](plugin, p);
    CHECK(!sport(a));
    value("{\"mode\":1}");
    CHECK(sport(a));
    action_exec[TAXI_ACT_SPORT_LINK](plugin, p);                  // link off: the car's mode does nothing
    value("{\"mode\":4}");
    CHECK(sport(a));
    action_exec[TAXI_ACT_SPORT_LINK](plugin, p);                  // on again: the mode of now, no second registration
    CHECK(!sport(a) && registered == 1);
    // v1.9.0: 할증 자동 (on from the start); the time of day is whatever it is here, so only 시외 is looked at
    CHECK(positions == 1 && logged("position: registered"));
    poll(a);
    value("{\"GPSPosition\":{\"latitude\":37.5663,\"longitude\":126.9779}}", position);
    action_exec[TAXI_ACT_RESET](plugin, p);                       // the ride was ended: 4,800 won and off it goes
    poll(a);
    CHECK(logged("reset, ride on") && logged("position: there, on the map") && logged("auto: the ride's city is set"));
    CHECK(image_of[TAXI_MODEL_BTN_RIDE] == TAXI_IMG_BTN_RIDE_STOP && image_of[TAXI_MODEL_BTN_OUT] == TAXI_IMG_BTN_OUT_OFF);
    value("{\"GPSPosition\":{\"latitude\":37.2636,\"longitude\":127.0286}}", position);
    drive(a, 9000);
    CHECK(image_of[TAXI_MODEL_BTN_OUT] == TAXI_IMG_BTN_OUT_OFF);
    drive(a, 1500);
    CHECK(image_of[TAXI_MODEL_BTN_OUT] == TAXI_IMG_BTN_OUT_ON && logged("auto: out of the city the ride began in: on"));
    CHECK(!strstr(all, "37.2") && !strstr(all, "37.5") && !strstr(all, "127.0"));   // never a position in the log
    action_exec[TAXI_ACT_DISCOUNT](plugin, p);
    CHECK(image_of[TAXI_MODEL_BTN_DISCOUNT] == TAXI_IMG_BTN_DISCOUNT_ON && image_of[TAXI_MODEL_FARE0 + 1] == TAXI_IMG_FARE_NORMAL + 2);
    action_exec[TAXI_ACT_AUTO](plugin, p);                        // off, kept in the settings folder
    CHECK(!access(TAXI_DATA_DIR "/surcharge_auto_off", F_OK) && logged("automatic surcharges off"));
    value("{\"GPSPosition\":{\"latitude\":37.5663,\"longitude\":126.9779}}", position);
    drive(a, 200);
    CHECK(image_of[TAXI_MODEL_BTN_OUT] == TAXI_IMG_BTN_OUT_ON);
    action_exec[TAXI_ACT_AUTO](plugin, p);                        // on again: decided anew at once
    drive(a, 200);
    CHECK(image_of[TAXI_MODEL_BTN_OUT] == TAXI_IMG_BTN_OUT_OFF && positions == 1 && access(TAXI_DATA_DIR "/surcharge_auto_off", F_OK));
    destroy_app(a);
    value("{\"mode\":4}");                                        // the HMI may still call after the plugin's end
    if (fails) return 1;
    puts("test_taxi_cds: OK");
    return 0;
}
