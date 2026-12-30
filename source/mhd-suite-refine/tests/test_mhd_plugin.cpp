// The whole plugin with a pretended HMI: with MHD Map Logging Mode on, no button and no start sends anything to the car.
#include "../src/mhd_maps.cpp"
#include <stdlib.h>
int g_started; std::string g_mode, g_reply;
static int bad;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); bad = 1; } } while (0)
static bmw::PluginApp* app;
static void event(unsigned state, unsigned kind, unsigned value) {
    bmw::Parcel p; p.writeUInt32(value);
    CHECK(app->on.count(std::make_pair(state, kind)));
    bmw::PluginApp::Handler h = app->on[std::make_pair(state, kind)];
    h.m_exec(h.m_obj, p);
}
static void press(unsigned action) { event(action, 0u, 0u); }
static void timers() {   // every timer now set rings once
    std::vector<std::pair<unsigned, bmw::Parcel> > due; due.swap(app->posted);
    for (size_t i = 0; i < due.size(); ++i) { unsigned key = 0; due[i].second.readUInt32(key); app->invokeDataUpdate(key, due[i].second); }
}
static void start() {
    static bmw::IDispatcher d; static bmw::Bundle b;
    if (app) { app->onFinalize(); delete app; }
    app = pluginAppInfo.create(d, "MhdMaps", b, b);
    app->onInit();
}
static void savedMap(bool there) {
    unlink(kLastMapFile);
    if (there) { FILE* f = fopen(kLastMapFile, "w"); fputs("2\n", f); fclose(f); }
}
static const unsigned kAsk[] = {21, 22, 23, 24, 30, 31, 50, 52, 52};
int main() {
    if (system("rm -rf " MHD_DATA_DIR " && mkdir -p " MHD_DATA_DIR)) return 1;
    unlink(MHD_LOGGING_FILE);
    savedMap(true); start(); event(100, 1, 1);
    CHECK(app->image[84] == 56431 && app->image[85] == 56433 && app->image[86] == 56435 && app->image[87] == 56002 && app->image[81] == 56002);
    g_reply = "Accepted by DME: Map 3\n"; press(23);
    CHECK(g_started == 1 && g_mode == "--map 3"); timers(); timers();
    CHECK(app->image[72] == 56113);

    press(55);
    CHECK(mhd_logging_on(MHD_LOGGING_FILE) && app->image[84] == 56432 && app->image[87] == 56437 && app->image[81] == 56438);
    for (size_t i = 0; i < sizeof kAsk / sizeof *kAsk; ++i) { press(kAsk[i]); timers(); }
    CHECK(g_started == 1 && app->image[72] == 56113 && app->text[100] == "MHD Map Logging Mode is on");
    press(48);   // no stick here: its message takes the guide's rows until the page is opened again
    CHECK(app->image[87] == 56002 && app->text[93] != "");
    event(101, 11, 1); CHECK(app->image[87] == 56437 && app->text[93] == "");
    event(101, 11, 0);

    savedMap(false); start();   // a restart with the mode on, and no saved map
    CHECK(app->image[84] == 56432 && app->image[87] == 56437 && app->image[81] == 56002);   // the menu's preview has no line
    event(100, 11, 1); CHECK(app->image[81] == 56002);
    event(100, 1, 1); CHECK(app->image[81] == 56438);
    for (int i = 0; i < 10; ++i) timers();
    CHECK(g_started == 1);
    press(55);   // off: the base map is asked for after all
    CHECK(!mhd_logging_on(MHD_LOGGING_FILE) && app->image[84] == 56431 && app->image[87] == 56002 && app->image[81] == 56002);
    CHECK(g_started == 2 && g_mode == "--map 1");
    press(55); for (int i = 0; i < 10; ++i) timers();
    CHECK(g_started == 2 && app->image[84] == 56432);   // its retry stays quiet
    press(55); CHECK(g_started == 3);

    savedMap(true); start(); event(100, 1, 1); CHECK(g_started == 3);
    g_reply = ""; press(30); CHECK(g_started == 4 && g_mode == "--flap 1");
    press(55); timers(); timers(); press(31); CHECK(g_started == 4 && app->image[84] == 56432);   // ticked while one was running
    press(55); press(31); CHECK(g_started == 5);
    app->onFinalize(); delete app;
    if (!bad) printf("plugin with the logging mode: ok\n");
    return bad;
}
