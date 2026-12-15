// Mesa's ASTC decoder (src/util/texcompress_astc.cpp) as the reference for test_bc1astc.
#include "util/texcompress_astc.cpp"

extern "C" int
astc_dec(const uint8_t *blk, int srgb, int unorm8, uint16_t *out)
{
   Decoder d(4, 4, 1, srgb != 0, unorm8 != 0);
   return (int)d.decode(blk, out);
}

extern "C" float
astc_half(uint16_t h)
{
   return _mesa_half_to_float(h);
}

/* Stubs: the test only calls Decoder::decode and _mesa_half_to_float. */
#include "util/u_cpu_detect.h"
extern "C" { struct _util_cpu_caps_state_t _util_cpu_caps_state; void _util_cpu_detect_once(void) {} }
extern "C" const struct util_format_description *util_format_description(enum pipe_format) { return NULL; }
extern "C" uint16_t _mesa_float_to_half_rtz_slow(float) { abort(); }
