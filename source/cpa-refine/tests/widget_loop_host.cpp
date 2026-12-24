// tests/test_widget_loop.py: src/widget.h's loop on a computer. Linked with -Wl,--wrap: the cluster's address becomes 127.0.0.1,
// /dev/shmem and the settings folder go to $WL_DIR, dlsym gives a fake libscreen that logs what the cluster's window does.
#define PIP_HOST 1
#define KOMBI_HOST 1
#define CPA_VERSION "host"
#include <arpa/inet.h>
#include <dlfcn.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <map>
#include <string>

static void *fakeOpen(const char *, int) { return (void *)1; }
static void *fakeSym(void *, const char *name);
#define dlopen fakeOpen
#define dlsym fakeSym
#include "widget.h"

static void ev(const char *s) {
  std::string p = std::string(getenv("WL_DIR")) + "/events";
  FILE *f = fopen(p.c_str(), "a");
  timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  fprintf(f, "%.3f %s\n", t.tv_sec + t.tv_nsec / 1e9, s);
  fclose(f);
}
static std::string moved(const char *p) {
  std::string s = p, d = getenv("WL_DIR");
  for (const char *pre : { "/dev/shmem", "/var/opt/hmi/data/rw/carplaymenu" })
    if (s.compare(0, strlen(pre), pre) == 0)
      return d + s.substr(strlen(pre));
  return s;
}
extern "C" {
int __real_open(const char *, int, ...);
int __wrap_open(const char *p, int fl, ...) {
  int l = fl & 3;  // QNX's flags: 0x100 creat, 0x200 trunc, 0x8 append
  if (fl & 0x100) l |= O_CREAT;
  if (fl & 0x200) l |= O_TRUNC;
  if (fl & 0x8) l |= O_APPEND;
  return __real_open(moved(p).c_str(), l, 0644);
}
int __real_unlink(const char *);
int __wrap_unlink(const char *p) { return __real_unlink(moved(p).c_str()); }
int __real_rename(const char *, const char *);
int __wrap_rename(const char *a, const char *b) { return __real_rename(moved(a).c_str(), moved(b).c_str()); }
int __real_connect(int, const sockaddr *, socklen_t);
int __wrap_connect(int f, const sockaddr *a, socklen_t l) {
  sockaddr_in s = *(const sockaddr_in *)a;
  s.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  return __real_connect(f, (sockaddr *)&s, l);
}
ssize_t __wrap_sendto(int, const void *, size_t n, int, const sockaddr *, socklen_t) { return (ssize_t)n; }
int cpw_cover_load(const char *, unsigned char *) { return 0; }
int cpw_png_load(const char *, unsigned char *, int, int) { return 0; }  // 1.4.0_Test: the built-in pictures
}

static std::map<int, std::pair<int, int>> prop;
static void *shownOn;
alignas(8) static unsigned char pixels[800 * 480 * 4];
static int ctxNew(void **c, int) { *c = (void *)10; return 0; }
static int ctxGone(void *) { return 0; }
static int ctxIv(void *, int, int *v) { *v = 2; return 0; }
static int ctxPv(void *, int, void **d) { d[0] = (void *)20; d[1] = (void *)21; return 0; }
static int dispIv(void *, int, int *v) { v[0] = 800; v[1] = 480; return 0; }
static int winNew(void **w, void *) { *w = (void *)30; prop.clear(); ev("window"); return 0; }
static int winGone(void *) { ev("window gone"); return 0; }
static int winBuf(void *, int) { return 0; }
static int winSet(void *, int p, const int *v) {
  bool two = p == pip::kScBufferSize || p == pip::kScSize || p == pip::kScSourceSize || p == pip::kScPosition;
  prop[p] = { v[0], two ? v[1] : 0 };
  return 0;
}
static int winSetPv(void *, int, void **v) { shownOn = *v; return 0; }
static int winSetCv(void *, int, int, const char *) { return 0; }
static int winGet(void *, int p, int *v) {
  if (p == pip::kScRenderCount) { *v = 2; return 0; }
  v[0] = prop[p].first;
  if (p == pip::kScBufferSize || p == pip::kScSize || p == pip::kScSourceSize || p == pip::kScPosition)
    v[1] = prop[p].second;
  return 0;
}
static int winGetPv(void *, int p, void **v) {
  if (p == pip::kScDisplay) *v = shownOn;
  else v[0] = v[1] = (void *)40;
  return 0;
}
static int bufGet(void *, int p, int *v) {
  if (p == pip::kScStride) *v = 3200;
  else if (p == pip::kScFormat) *v = pip::kScRgba8888;
  else v[0] = 800, v[1] = 480;
  return 0;
}
static int bufGetPv(void *, int, void **v) { *v = pixels; return 0; }
static int post(void *, void *, int, const int *, int) { ev("post"); return 0; }
static int flush(void *, int) { return 0; }
static void *fakeSym(void *, const char *n) {
  static const std::map<std::string, void *> m = {
    { "environ", (void *)&environ }, { "clock_gettime", (void *)::clock_gettime },
    { "screen_create_context", (void *)ctxNew }, { "screen_destroy_context", (void *)ctxGone },
    { "screen_get_context_property_iv", (void *)ctxIv }, { "screen_get_context_property_pv", (void *)ctxPv },
    { "screen_get_display_property_iv", (void *)dispIv }, { "screen_create_window", (void *)winNew },
    { "screen_destroy_window", (void *)winGone }, { "screen_create_window_buffers", (void *)winBuf },
    { "screen_set_window_property_iv", (void *)winSet }, { "screen_set_window_property_pv", (void *)winSetPv },
    { "screen_set_window_property_cv", (void *)winSetCv }, { "screen_get_window_property_iv", (void *)winGet },
    { "screen_get_window_property_pv", (void *)winGetPv }, { "screen_get_buffer_property_iv", (void *)bufGet },
    { "screen_get_buffer_property_pv", (void *)bufGetPv }, { "screen_post_window", (void *)post },
    { "screen_flush_context", (void *)flush } };
  auto i = m.find(n);
  return i == m.end() ? 0 : i->second;
}
int cpwHostSpawn(const char *path, char *const *argv, char *const *envp) {  // only written down
  std::string s = path;
  for (; *argv; argv++) s += std::string(" ") + *argv;
  for (; *envp; envp++) s += std::string("\n") + *envp;
  FILE *f = fopen((std::string(getenv("WL_DIR")) + "/spawned").c_str(), "a");
  fprintf(f, "%s\n", s.c_str());
  fclose(f);
  return 7;
}
int main(int argc, char **) {
  cpwl::g_clock = (int (*)(int, cpwl::Ts *))(void *)+[](int c, timespec *t) { return clock_gettime(c == 2 ? CLOCK_MONOTONIC : CLOCK_REALTIME, t); };
  cpwl::run(argc > 1);  // an argument: safe mode
}
