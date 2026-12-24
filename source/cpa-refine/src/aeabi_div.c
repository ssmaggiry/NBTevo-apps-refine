/* CPA Refine 1.3.2_Test: the ARM EABI integer division helpers clang calls for a division by a variable. QNX's libc.so.3 on the head
   unit does not export them (NEXTHUD's note, and 1.1.0's songDiv), so libcpprobe.so carries its own, hidden. Shift-subtract, no
   division instruction (ARMv7-A without the idiv extension). Built with -fno-builtin so nothing here calls itself. */
typedef unsigned u32;
typedef unsigned long long u64;

static u32 udiv32(u32 n, u32 d, u32 *rem) {
  if (!d) {
    *rem = n;
    return 0;
  }
  u32 q = 0, r = 0;
  for (int i = 31; i >= 0; i--) {
    r = (r << 1) | ((n >> i) & 1u);
    if (r >= d) {
      r -= d;
      q |= 1u << i;
    }
  }
  *rem = r;
  return q;
}
__attribute__((visibility("hidden"))) u32 __aeabi_uidiv(u32 n, u32 d) {
  u32 r;
  return udiv32(n, d, &r);
}
/* quotient in r0, remainder in r1: a 64-bit return value travels in r0:r1 (AAPCS) */
__attribute__((visibility("hidden"))) u64 __aeabi_uidivmod(u32 n, u32 d) {
  u32 r, q = udiv32(n, d, &r);
  return (u64)q | ((u64)r << 32);
}
__attribute__((visibility("hidden"))) int __aeabi_idiv(int n, int d) {
  u32 r, un = n < 0 ? 0u - (u32)n : (u32)n, ud = d < 0 ? 0u - (u32)d : (u32)d;
  u32 q = udiv32(un, ud, &r);
  return (n < 0) != (d < 0) ? (int)(0u - q) : (int)q;
}
__attribute__((visibility("hidden"))) u64 __aeabi_idivmod(int n, int d) {
  u32 r, un = n < 0 ? 0u - (u32)n : (u32)n, ud = d < 0 ? 0u - (u32)d : (u32)d;
  u32 q = udiv32(un, ud, &r);
  int qs = (n < 0) != (d < 0) ? (int)(0u - q) : (int)q, rs = n < 0 ? (int)(0u - r) : (int)r;
  return (u64)(u32)qs | ((u64)(u32)rs << 32);
}
