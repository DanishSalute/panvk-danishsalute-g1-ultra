// LD_PRELOAD library that logs a driver's requests to the Mali kernel driver, to compare two drivers.
// usage: LD_PRELOAD=./ioctllog.so ./swaptest <driver .so> 1 1     Output goes to stderr. Each request is logged once per content.
#include <dlfcn.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <errno.h>
#include <unistd.h>
#include <time.h>
static void hex(const char *t, const void *p, unsigned n) { const uint32_t *w = p; fprintf(stderr, " %s", t); for (unsigned i = 0; i < n / 4 && i < 32; i++) fprintf(stderr, " %x", w[i]); }
// Command rings: remember their memory flags and where the CPU sees them, then show their content at the first kick.
static struct { uint64_t va; void *cpu; size_t len; int gpu; } map[4096]; static int nmap, kbase_fd = -2;
void *mmap(void *a, size_t len, int prot, int fl, int fd, off_t off) {
  static void *(*real)(void *, size_t, int, int, int, off_t); if (!real) real = dlsym(RTLD_NEXT, "mmap");
  void *r = real(a, len, prot, fl, fd, off); if (fd >= 0 && getenv("ALL")) fprintf(stderr, "ALL mmap len %zx prot %x flags %x off %llx fixed %d\n", len, prot, fl, (long long)off, a != 0); if (fd >= 0 && r != MAP_FAILED && nmap < 4096) { map[nmap].va = off; map[nmap].cpu = r; map[nmap].gpu = fd == kbase_fd && (prot & PROT_READ); map[nmap++].len = len; } return r;
}
void *mmap64(void *a, size_t len, int prot, int fl, int fd, off64_t off) { return mmap(a, len, prot, fl, fd, off); }
int ioctl(int fd, int req, ...) {
  static int (*real)(int, int, ...); if (!real) real = dlsym(RTLD_NEXT, "ioctl");
  va_list v; va_start(v, req); void *a = va_arg(v, void *); va_end(v);
  if (_IOC_TYPE(req) != 0x80) return real(fd, req, a); // 0x80 is kbase
  kbase_fd = fd;
  unsigned n = _IOC_SIZE(req), nr = _IOC_NR(req); char in[256] = {0}; if (a && n && n <= 256) memcpy(in, a, n);
  if (nr == 37) { uint64_t va = *(uint64_t *)in; static uint64_t seen[8]; static int ns; int old = 0; for (int i = 0; i < ns; i++) old |= seen[i] == va;
    if (!old && ns < 8) { seen[ns++] = va; int found = 0; for (int i = nmap - 1; i >= 0 && !found; i--) { uint64_t base = map[i].va, b2 = (uint64_t)map[i].cpu; uint64_t k = va >= base && va < base + map[i].len ? base : va >= b2 && va < b2 + map[i].len ? b2 : 0; if (k) { found = 1; uint64_t *q = (uint64_t *)((char *)map[i].cpu + (va - k)); fprintf(stderr, "RING %llx:", (long long)va); for (int j = 0; j < 44; j++) fprintf(stderr, " %llx", (long long)q[j]); fprintf(stderr, "\n"); for (int j = 0; j < 19; j++) if ((q[j] >> 56) == 1 && (q[j + 1] >> 56) == 2) { uint64_t s = q[j] & 0xffffffffffffull, l = q[j + 1] & 0xffff; if (l < 16) continue; for (int m = nmap - 1; m >= 0; m--) { uint64_t b3 = map[m].va, b4 = (uint64_t)map[m].cpu, k2 = s >= b3 && s < b3 + map[m].len ? b3 : s >= b4 && s < b4 + map[m].len ? b4 : 0; if (k2) { uint64_t *z = (uint64_t *)((char *)map[m].cpu + (s - k2)); fprintf(stderr, "STREAM %llx:", (long long)s); for (unsigned x = 0; x < l / 8; x++) fprintf(stderr, " %llx", (long long)z[x]); fprintf(stderr, "\n"); break; } } } } } if (!found) fprintf(stderr, "RING %llx: no CPU mapping seen\n", (long long)va); } }
  // SNAP=1: just before the first queue start, print every non-zero word of all GPU memory the CPU has mapped
  if (nr == 37 && getenv("SNAP")) { static int k; if (++k == atoi(getenv("SNAP"))) for (int i = 0; i < nmap; i++) { if (!map[i].gpu) continue; if (map[i].len > (4 << 20)) { fprintf(stderr, "SNAP %llx len %zx skipped\n", (long long)map[i].va, map[i].len); continue; } uint64_t base = (uint64_t)map[i].cpu < (1ull << 43) ? (uint64_t)map[i].cpu : map[i].va; const uint32_t *w = map[i].cpu; fprintf(stderr, "SNAP map %llx len %zx\n", (long long)base, map[i].len); for (size_t x = 0; x < map[i].len / 4; x++) if (w[x]) fprintf(stderr, "SNAP %llx %x\n", (long long)(base + x * 4), w[x]); } }
  if (nr == 16) { hex("SYNC", in, n); fprintf(stderr, "\n"); }
  if (nr == 37) { static int once; for (int i = 0; i < nmap && once < 9; i++) if (map[i].len == 3 * 4096) { uint64_t *i1 = (uint64_t *)((char *)map[i].cpu + 4096), *o1 = (uint64_t *)((char *)map[i].cpu + 8192); once++; fprintf(stderr, "PAGES input %llx %llx output %llx %llx\n", (long long)i1[0], (long long)i1[1], (long long)o1[0], (long long)o1[1]); } }
  if (nr == 37 && getenv("RINGALL") && atoi(getenv("RINGALL")) == 3) { for (int i = 0; i < nmap; i++) if (map[i].gpu && map[i].len == 3 * 4096) *(volatile uint32_t *)map[i].cpu = 1; __asm__ volatile("dsb sy"); }
  int r = real(fd, req, a), e = errno; static int c[256];
  if (nr == 5) { hex("ALLOC in", in, n); hex("| out", a, n); fprintf(stderr, "\n"); }
  int cs = nr >= 36 && nr != 5 && nr != 6 && nr != 7; // command stream requests
  if (cs && c[nr]++ < 12) { fprintf(stderr, "kbase %u size %u ret %d", nr, n, r); hex("in", in, n); if (_IOC_DIR(req) & _IOC_READ) hex("| out", a, n); fprintf(stderr, "\n"); }
  // TIMES=1: when each queue is started through the kernel, and the three completion counters at that moment
  if (nr == 37 && getenv("TIMES")) { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); static double t0; double now = ts.tv_sec * 1e6 + ts.tv_nsec / 1e3; if (!t0) t0 = now; volatile uint64_t *c0 = 0; for (int i = 0; i < nmap; i++) if ((uint64_t)map[i].cpu == 0x5ffffa0000ull) c0 = map[i].cpu; int qn = (0x5ffffe1000ull - *(uint64_t *)in) / 0x13000; fprintf(stderr, "TIMES %10.0f us start queue %d, counters %llu %llu %llu\n", now - t0, qn, c0 ? (unsigned long long)c0[0] : 0, c0 ? (unsigned long long)c0[8] : 0, c0 ? (unsigned long long)c0[16] : 0); }
  // AGAIN=<n>: after the third queue start, append the first job of queue AGAINQ (default 1) to its ring n more times, 256 bytes apart, restart it, show the counter
  if (nr == 37 && getenv("AGAIN")) { static int k; if (++k == 3) { usleep(50000); int aq = getenv("AGAINQ") ? atoi(getenv("AGAINQ")) : 1; uint64_t rva = 0x5ffffe1000ull - aq * 0x13000ull; char *ring = 0, *io = 0; int nio = 0; volatile uint64_t *cell = 0;
    for (int i = 0; i < nmap; i++) { uint64_t b = (uint64_t)map[i].cpu; if (b == rva) ring = map[i].cpu; if (map[i].gpu && map[i].len == 3 * 4096 && ++nio == aq + 1) io = map[i].cpu; if (b == 0x5ffffa0000ull) cell = (uint64_t *)((char *)map[i].cpu + 64 * aq); }
    if (ring && io && cell) { uint64_t ins = 0xc0; for (int n2 = 0; n2 < atoi(getenv("AGAIN")); n2++) { memcpy(ring + ins, ring, 0xc0); for (int x = 0; x < 0xc0; x += 64) __asm__ volatile("dc cvac, %0" : : "r"(ring + ins + x)); __asm__ volatile("dsb sy"); ins += 0xc0; *(volatile uint64_t *)(io + 4096) = ins; __asm__ volatile("dsb sy"); uint64_t va = rva; int kr = 0, how = getenv("BELL") ? atoi(getenv("BELL")) : 0; /* 0 kernel start, 1 doorbell, 2 both, 3 start queue 0 then doorbell */ uint64_t va0 = 0x5ffffe1000ull; if (how == 0 || how == 2) kr = real(fd, req, &va); if (how == 3) kr = real(fd, req, &va0); if (how) { *(volatile uint32_t *)io = 1; __asm__ volatile("dsb sy"); } usleep(50000); __asm__ volatile("dc civac, %0" : : "r"(cell)); __asm__ volatile("dsb sy"); fprintf(stderr, "AGAIN queue %d, %d: kick %d counter %llu insert %llx extract %llx\n", aq, n2, kr, (unsigned long long)*cell, (unsigned long long)ins, (unsigned long long)*(volatile uint64_t *)(io + 8192)); } }
    else fprintf(stderr, "AGAIN: mappings not found\n"); } }
  // RINGALL=<mode>: ring all three doorbells. 1 after the third start, 2 after every start, 3 before the first start, 4 after the third for 2 ms
  if (nr == 37 && getenv("RINGALL")) { static int k; k++; int md = atoi(getenv("RINGALL")); if ((md == 1 && k == 3) || (md == 2) || (md == 4 && k == 3)) for (int rep = 0; rep < (md == 4 ? 200 : 1); rep++) { for (int i = 0; i < nmap; i++) if (map[i].gpu && map[i].len == 3 * 4096) *(volatile uint32_t *)map[i].cpu = 1; __asm__ volatile("dsb sy"); if (md == 4) usleep(10); } }
  // PEEK=<ms>: after the third queue start, wait, then show the completion counters and how far each queue got
  if (nr == 37 && getenv("PEEK")) { static int k; if (++k == 3) { usleep(1000 * atoi(getenv("PEEK")));
    for (int i = 0; i < nmap; i++) { uint64_t b3 = map[i].va, b4 = (uint64_t)map[i].cpu, s = 0x5ffffa0000ull; if ((s >= b4 && s < b4 + map[i].len) || (s >= b3 && s < b3 + map[i].len)) { char *q = (char *)map[i].cpu + (s - (s >= b4 && s < b4 + map[i].len ? b4 : b3)); for (int x = 0; x < 192; x += 64) __asm__ volatile("dc civac, %0" : : "r"(q + x)); __asm__ volatile("dsb sy"); fprintf(stderr, "PEEK counters %llu %llu %llu\n", *(unsigned long long *)q, *(unsigned long long *)(q + 64), *(unsigned long long *)(q + 128)); break; } }
    for (int i = 0; i < nmap; i++) if (map[i].len == 3 * 4096) { uint32_t *o = (uint32_t *)((char *)map[i].cpu + 8192), *n2 = (uint32_t *)((char *)map[i].cpu + 4096); fprintf(stderr, "PEEK queue insert %x extract %x active %x\n", n2[0], o[0], o[2]); } } }
  if (getenv("ALL")) { fprintf(stderr, "ALL %u size %u ret %d", nr, n, r); hex("in", in, n > 64 ? 64 : n); if (_IOC_DIR(req) & _IOC_READ) hex("| out", a, n > 64 ? 64 : n); fprintf(stderr, "\n"); }
  errno = e; return r;
}
