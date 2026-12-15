/* Host test of panvk_bc_bc1_astc_enc.h: BC1 -> ASTC 4x4 LDR.
 *
 * Every block is decoded by Mesa's ASTC decoder (texcompress_astc.cpp),
 * as fp16 (how the GPU decodes ASTC UNORM without decode_mode) and as
 * sRGB unorm8, and compared with the BC1 decode of Mesa's reference
 * (texcompress_s3tc_tmp.h, dxt135_decode_imageblock, copied below).
 * Fails when a block decodes as an error block or a class that should be
 * exact is more than LIMIT of 255 off.
 */
#include <stdio.h>
#include <string.h>
#include "c_subset.h"
#include "panvk_bc_bc1_astc_enc.h"

int astc_dec(const uint8_t *blk, int srgb, int unorm8, uint16_t *out);
float astc_half(uint16_t h);

#define LIMIT 1.75f

/* Mesa's BC1 reference (dxt_type 0 = RGB, 1 = RGBA). */
#define EXP5TO8R(c) ((((c) >> 8) & 0xf8) | (((c) >> 13) & 0x7))
#define EXP6TO8G(c) ((((c) >> 3) & 0xfc) | (((c) >> 9) & 0x3))
#define EXP5TO8B(c) ((((c) << 3) & 0xf8) | (((c) >> 2) & 0x7))
static void
bc1_ref(uint c0, uint c1, uint bits, int p, int rgba, int *o)
{
   int code = (bits >> (2 * p)) & 3;
   o[3] = 255;
   if (code == 0) { o[0] = EXP5TO8R(c0); o[1] = EXP6TO8G(c0); o[2] = EXP5TO8B(c0); }
   if (code == 1) { o[0] = EXP5TO8R(c1); o[1] = EXP6TO8G(c1); o[2] = EXP5TO8B(c1); }
   if (code == 2) {
      if (c0 > c1) {
         o[0] = (EXP5TO8R(c0) * 2 + EXP5TO8R(c1)) / 3; o[1] = (EXP6TO8G(c0) * 2 + EXP6TO8G(c1)) / 3;
         o[2] = (EXP5TO8B(c0) * 2 + EXP5TO8B(c1)) / 3;
      } else {
         o[0] = (EXP5TO8R(c0) + EXP5TO8R(c1)) / 2; o[1] = (EXP6TO8G(c0) + EXP6TO8G(c1)) / 2;
         o[2] = (EXP5TO8B(c0) + EXP5TO8B(c1)) / 2;
      }
   }
   if (code == 3) {
      if (c0 > c1) {
         o[0] = (EXP5TO8R(c0) + EXP5TO8R(c1) * 2) / 3; o[1] = (EXP6TO8G(c0) + EXP6TO8G(c1) * 2) / 3;
         o[2] = (EXP5TO8B(c0) + EXP5TO8B(c1) * 2) / 3;
      } else {
         o[0] = o[1] = o[2] = 0;
         if (rgba) o[3] = 0;
      }
   }
}

/* The exact BC1 palette (thirds and half without rounding), of 255. */
static void
bc1_exact(uint c0, uint c1, uint bits, int p, int rgba, float *o)
{
   int code = (bits >> (2 * p)) & 3;
   float a[3] = {EXP5TO8R(c0), EXP6TO8G(c0), EXP5TO8B(c0)}, b[3] = {EXP5TO8R(c1), EXP6TO8G(c1), EXP5TO8B(c1)};
   o[3] = 255;
   for (int c = 0; c < 3; c++) {
      if (code == 0) o[c] = a[c];
      if (code == 1) o[c] = b[c];
      if (code == 2) o[c] = c0 > c1 ? (2 * a[c] + b[c]) / 3 : (a[c] + b[c]) / 2;
      if (code == 3) o[c] = c0 > c1 ? (a[c] + 2 * b[c]) / 3 : 0;
   }
   if (code == 3 && c0 <= c1 && rgba) o[3] = 0;
}

static uint32_t rng = 12345;
static uint32_t rnd(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }

enum { C4, C3, C3A, C3K, NCLASS };
static const char *cname[NCLASS] = {"4-colour", "3-colour", "3-colour + transparent", "3-colour + black (lossy)"};
static long n[NCLASS], errblk;
static float worst[NCLASS], worst_srgb[NCLASS], worst_mesa[NCLASS];
static double sq[NCLASS];
static long texels[NCLASS];

static int
check(uint c0, uint c1, uint bits, int rgba, int verbose)
{
   b1a_in[0] = c0 | (c1 << 16);
   b1a_in[1] = bits;
   b1a_rgba = rgba;
   b1a_encode_block();
   uint8_t blk[16];
   memcpy(blk, b1a_blk, 16);

   int cls;
   uint i3 = bits & (bits >> 1) & 0x55555555u;
   if (c0 > c1) cls = C4;
   else if (!i3) cls = C3;
   else cls = rgba ? C3A : C3K;
   n[cls]++;

   uint16_t f[64], s[64];
   if (astc_dec(blk, 0, 0, f) != 0 || astc_dec(blk, 1, 1, s) != 0) {
      if (errblk++ < 5)
         printf("decode error: c0 %04x c1 %04x bits %08x rgba %d\n", c0, c1, bits, rgba);
      return 1;
   }
   int bad = 0;
   for (int p = 0; p < 16; p++) {
      int ref[4];
      float ex[4];
      bc1_ref(c0, c1, bits, p, rgba, ref);
      bc1_exact(c0, c1, bits, p, rgba, ex);
      /* Transparent texels: only alpha counts (the colour is not black). */
      int transparent = rgba && ref[3] == 0;
      for (int c = 0; c < 4; c++) {
         if (transparent && c < 3)
            continue;
         if (!rgba && c == 3)
            continue;
         float v = astc_half(f[4 * p + c]) * 255.0f;
         float e = fabsf(v - ex[c]);
         float es = fabsf((float)s[4 * p + c] - ex[c]);
         float em = fabsf(v - ref[c]);
         if (em > worst_mesa[cls]) worst_mesa[cls] = em;
         if (e > worst[cls]) worst[cls] = e;
         if (es > worst_srgb[cls]) worst_srgb[cls] = es;
         sq[cls] += e * e;
         texels[cls]++;
         if (cls != C3K && (e > LIMIT || es > LIMIT)) {
            if (bad++ == 0 && verbose)
               printf("  c0 %04x c1 %04x bits %08x rgba %d texel %d ch %d: want %d, fp16 %.2f, srgb8 %d\n",
                      c0, c1, bits, rgba, p, c, ref[c], v, s[4 * p + c]);
         }
      }
   }
   return bad != 0;
}

int
main(int argc, char **argv)
{
   long N = argc > 1 ? atol(argv[1]) : 2000000;
   long fails = 0;

   /* vktest bc.bc1_decode: red to blue, the 4 indices by column. */
   uint col = 0;
   for (int p = 0; p < 16; p++) {
      static const int idx_of_col[4] = {0, 2, 3, 1};
      col |= (uint)idx_of_col[p & 3] << (2 * p);
   }
   fails += check(0xf800, 0x001f, col, 0, 1);
   fails += check(0xf800, 0x001f, col, 1, 1);
   b1a_in[0] = 0xf800 | (0x001fu << 16); b1a_in[1] = col; b1a_rgba = 0; b1a_encode_block();
   { uint16_t f[64]; astc_dec((uint8_t *)b1a_blk, 0, 0, f);
     printf("vktest block, row 0:");
     for (int p = 0; p < 4; p++)
        printf(" (%.1f %.1f %.1f)", astc_half(f[4 * p]) * 255, astc_half(f[4 * p + 1]) * 255, astc_half(f[4 * p + 2]) * 255);
     printf("\n"); }

   /* Edge cases: equal endpoints, extremes, every index pattern of one texel. */
   uint ends[] = {0x0000, 0xffff, 0xf800, 0x07e0, 0x001f, 0x8410, 0x0001, 0xfffe};
   for (int a = 0; a < 8; a++)
      for (int b = 0; b < 8; b++)
         for (int i = 0; i < 4; i++)
            for (int rgba = 0; rgba < 2; rgba++) {
               uint bits = 0;
               for (int p = 0; p < 16; p++) bits |= (uint)((i + p) & 3) << (2 * p);
               fails += check(ends[a], ends[b], bits, rgba, 1);
               fails += check(ends[a], ends[b], i * 0x55555555u, rgba, 1);
            }

   for (long k = 0; k < N; k++) {
      uint c0 = rnd() & 0xffff, c1 = rnd() & 0xffff, bits = rnd();
      if (getenv("NEAR")) {
         /* Real encoders: endpoints of similar colour, a few levels apart. */
         int d = atoi(getenv("NEAR"));
         int r = (c0 >> 11) + (int)(rnd() % (2 * d + 1)) - d, g = ((c0 >> 5) & 63) + (int)(rnd() % (4 * d + 1)) - 2 * d,
             b = (c0 & 31) + (int)(rnd() % (2 * d + 1)) - d;
         c1 = (clamp(r, 0, 31) << 11) | (clamp(g, 0, 63) << 5) | clamp(b, 0, 31);
      }
      /* Half of the blocks without index 3 in 3-colour mode, as encoders do. */
      if ((k & 1) && c0 <= c1)
         bits &= ~((bits & (bits >> 1) & 0x55555555u) << 1);
      fails += check(c0, c1, bits, (int)(k >> 1) & 1, fails < 5);
   }

   for (int c = 0; c < NCLASS; c++) {
      double mse = texels[c] ? sq[c] / texels[c] : 0;
      printf("%-26s %8ld blocks, worst %.2f (sRGB %.1f, against Mesa's rounded palette %.2f) of 255, PSNR %.1f dB\n", cname[c], n[c], worst[c],
             worst_srgb[c], worst_mesa[c], mse > 0 ? 10 * log10(255.0 * 255.0 / mse) : 99.0);
   }
   printf("error blocks %ld, blocks over %.1f in exact classes %ld\n", errblk, LIMIT, fails - errblk);
   printf(fails ? "FAIL\n" : "OK\n");
   return fails != 0;
}
