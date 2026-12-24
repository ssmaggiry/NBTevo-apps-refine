/* CPA Refine 1.3.2_Test: the HUD widget's album cover: the JPEG / PNG the iPhone sent (rghook.c keeps it in
   /dev/shmem/carplaymenu-cover.img) decoded by stb_image (src/third_party, public domain) and made CPW_COVER x CPW_COVER RGB by
   averaging (the middle square of a picture that is not square). Built into libcpprobe.so (the widget's loop, src/widget.h), with
   src/fsinc for the few libc declarations stb needs: no stdio, no SIMD, no thread locals, no floating point (no HDR / linear). */
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STBI_NO_SIMD
#define STBI_NO_THREAD_LOCALS
#define STBI_NO_FAILURE_STRINGS
#define STBI_ASSERT(x) ((void)0)
#define STBI_MAX_DIMENSIONS 4096
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#include "third_party/stb_image.h"

#ifndef CPW_COVER
#define CPW_COVER 80
#endif
#define MAX_FILE (1024 * 1024)

int open(const char *, int, ...);
long read(int, void *, unsigned long);
int close(int);

/* 1 = out (CPW_COVER x CPW_COVER x 3) filled from the picture file */
__attribute__((visibility("hidden"))) int cpw_cover_load(const char *path, unsigned char *out) {
  int fd = open(path, 0 /* O_RDONLY */);
  if (fd < 0)
    return 0;
  unsigned char *buf = (unsigned char *)malloc(MAX_FILE);
  if (!buf) {
    close(fd);
    return 0;
  }
  long n = 0;
  for (;;) {
    long r = read(fd, buf + n, MAX_FILE - n);
    if (r <= 0)
      break;
    n += r;
    if (n >= MAX_FILE)
      break;
  }
  close(fd);
  int w = 0, h = 0, ch = 0;
  unsigned char *px = n > 0 ? stbi_load_from_memory(buf, (int)n, &w, &h, &ch, 3) : 0;
  free(buf);
  if (!px)
    return 0;
  if (w < 1 || h < 1) {
    stbi_image_free(px);
    return 0;
  }
  int side = w < h ? w : h, ox = (w - side) / 2, oy = (h - side) / 2;
  for (int y = 0; y < CPW_COVER; y++) {
    int y0 = oy + y * side / CPW_COVER, y1 = oy + (y + 1) * side / CPW_COVER;
    if (y1 <= y0)
      y1 = y0 + 1;
    for (int x = 0; x < CPW_COVER; x++) {
      int x0 = ox + x * side / CPW_COVER, x1 = ox + (x + 1) * side / CPW_COVER;
      if (x1 <= x0)
        x1 = x0 + 1;
      unsigned s[3] = {0, 0, 0}, k = 0;
      for (int yy = y0; yy < y1; yy++)
        for (int xx = x0; xx < x1; xx++) {
          const unsigned char *q = px + ((size_t)yy * (size_t)w + (size_t)xx) * 3;
          s[0] += q[0];
          s[1] += q[1];
          s[2] += q[2];
          k++;
        }
      for (int c = 0; c < 3; c++)
        out[(y * CPW_COVER + x) * 3 + c] = (unsigned char)(s[c] / k);
    }
  }
  stbi_image_free(px);
  return 1;
}

/* 1.4.0_Test: the RPM screen's two pictures (plugin/gauge_bar.png, gauge_fill.png): out (w x h x 4 RGBA) from a PNG of exactly that
   size; 0 (out untouched) for anything else, so the built-in pictures stay. */
__attribute__((visibility("hidden"))) int cpw_png_load(const char *path, unsigned char *out, int ww, int hh) {
  int fd = open(path, 0 /* O_RDONLY */);
  if (fd < 0)
    return 0;
  unsigned char *buf = (unsigned char *)malloc(MAX_FILE);
  if (!buf) {
    close(fd);
    return 0;
  }
  long n = 0;
  for (;;) {
    long r = read(fd, buf + n, MAX_FILE - n);
    if (r <= 0)
      break;
    n += r;
    if (n >= MAX_FILE)
      break;
  }
  close(fd);
  int w = 0, h = 0, ch = 0;
  unsigned char *px = n > 0 ? stbi_load_from_memory(buf, (int)n, &w, &h, &ch, 4) : 0;
  free(buf);
  if (!px)
    return 0;
  int ok = w == ww && h == hh;
  if (ok)
    for (size_t i = 0; i < (size_t)ww * (size_t)hh * 4; i++)
      out[i] = px[i];
  stbi_image_free(px);
  return ok;
}
