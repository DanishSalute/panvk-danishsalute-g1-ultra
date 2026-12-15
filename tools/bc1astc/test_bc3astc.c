/* BC3 -> ASTC 4x4 (panvk_bc_bc3_astc_enc.h) against today's BC3 -> ETC2 RGBA8 transcoder (panvk_bc_etc2.comp mode 3).
 * Both are compared with the exact BC3 decode (xc_new_dec), colour and alpha separately. ASTC blocks are decoded by
 * Mesa's ASTC decoder (fp16, as the GPU decodes UNORM), ETC2/EAC by the reference decoders of the bc-host harness.
 * usage: test_bc3astc [blocks per set] */
#include <stdio.h>
#include <string.h>
#include "c_subset.h"
#include "panvk_bc_bc1_astc_enc.h"
#include "panvk_bc_bc3_astc_enc.h"
#include "etc_ref.h"
#include "pics.h"

int astc_dec(const uint8_t *blk, int srgb, int unorm8, uint16_t *out);
float astc_half(uint16_t h);
void xc_new(uint mode, const uint *w, uint opts, uint *out);
void xc_new_dec(uint mode, const uint *w, int rgb[16][3], int ch[16][2], bool tr[16]);

enum { SETS = 6 };
static const char *set_name[SETS] = {"random", "pic0 smooth alpha", "pic2 smooth alpha", "pic3 smooth alpha",
                                     "pic0 opaque", "pic0 cutout"};

static void
make_block(int set, int i, uint w[4])
{
   if (set == 0) {
      for (int k = 0; k < 4; k++) w[k] = rnd32();
      return;
   }
   int kind = set == 2 ? 2 : set == 3 ? 3 : 0;
   int bx = i % 256, by = i / 256, rgb[16][3], v[16];
   for (int p = 0; p < 16; p++) {
      int x = bx * 4 + (p & 3), y = by * 4 + (p >> 2);
      for (int c = 0; c < 3; c++) rgb[p][c] = pic(kind, x, y, c);
      v[p] = pic(kind, x, y, 3);
      if (set == 4) v[p] = 255;
      if (set == 5) v[p] = v[p] > 128 ? 255 : 0;
   }
   uint c0, c1, a0, a1;
   bc1_enc(rgb, &c0, &c1);
   if (set == 4 || set == 5) {
      /* Exact 2-level alpha: a0 = 255, a1 = 0, codes 0 / 1. */
      uint64_t bits = 255;
      for (int p = 0; p < 16; p++) bits |= (uint64_t)(v[p] ? 0 : 1) << (16 + 3 * p);
      a0 = (uint)bits; a1 = (uint)(bits >> 32);
   } else {
      bc4_enc(v, &a0, &a1);
   }
   w[0] = a0; w[1] = a1; w[2] = c0; w[3] = c1;
}

int
main(int argc, char **argv)
{
   int N = argc > 1 ? atoi(argv[1]) : 65536;
   int errblk = 0;
   printf("%-20s | %-26s | %-26s | ASTC blocks\n", "set", "ETC2: colour / alpha dB", "ASTC: colour / alpha dB");
   for (int set = 0; set < SETS; set++) {
      double sc[2] = {0, 0}, sa[2] = {0, 0}, nc = 0, na = 0;
      int wc[2] = {0, 0}, wa[2] = {0, 0}, dual = 0;
      for (int i = 0; i < N; i++) {
         uint w[4];
         make_block(set, i, w);
         int rgb[16][3], ch[16][2];
         bool tr[16];
         xc_new_dec(3, w, rgb, ch, tr);

         /* ETC2 RGBA8: o[0..1] EAC alpha, o[2..3] ETC2 colour. */
         uint o[4] = {0};
         xc_new(3, w, 0x30000, o);
         int d[16][3], m, av[16];
         bool dt[16];
         ref_rgb(o[2], o[3], false, d, dt, &m);
         ref_eac(o[0], o[1], 0, av);

         /* ASTC */
         memcpy(b3a_in, w, sizeof(b3a_in));
         b3a_encode_block();
         dual += (b1a_blk[0] & 0x400u) != 0;
         uint16_t f[64];
         if (astc_dec((const uint8_t *)b1a_blk, 0, 0, f) != 0) { errblk++; continue; }

         for (int p = 0; p < 16; p++) {
            for (int c = 0; c < 3; c++) {
               int e0 = abs(d[p][c] - rgb[p][c]);
               float e1 = fabsf(astc_half(f[4 * p + c]) * 255.0f - rgb[p][c]);
               sc[0] += e0 * e0; sc[1] += e1 * e1;
               if (e0 > wc[0]) wc[0] = e0;
               if (e1 > wc[1]) wc[1] = (int)(e1 + 0.5f);
            }
            int e0 = abs(av[p] - ch[p][0]);
            float e1 = fabsf(astc_half(f[4 * p + 3]) * 255.0f - ch[p][0]);
            sa[0] += e0 * e0; sa[1] += e1 * e1;
            if (e0 > wa[0]) wa[0] = e0;
            if (e1 > wa[1]) wa[1] = (int)(e1 + 0.5f);
         }
         nc += 48; na += 16;
      }
#define DB(s, n) ((s) > 0 ? 10 * log10(255.0 * 255.0 / ((s) / (n))) : 99.0)
      printf("%-20s | %5.1f (max %3d) / %5.1f (max %3d) | %5.1f (max %3d) / %5.1f (max %3d) | %d%% dual plane\n", set_name[set],
             DB(sc[0], nc), wc[0], DB(sa[0], na), wa[0], DB(sc[1], nc), wc[1], DB(sa[1], na), wa[1], 100 * dual / N);
   }
   printf("ASTC error blocks: %d\n", errblk);
   return errblk != 0;
}
