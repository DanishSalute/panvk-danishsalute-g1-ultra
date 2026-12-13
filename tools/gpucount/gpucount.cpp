// Logs Mali hardware counters for the whole GPU, so it works with any driver.
// usage: gpucount <ms per sample> <samples> [first counter index] [how many] > out.csv     (columns: seconds since boot, dt, counters)
// Build: put this file in libGPUCounters' examples folder as api_example.cpp, then build with the NDK.
#include <hwcpipe/counter_database.hpp>
#include <hwcpipe/gpu.hpp>
#include <hwcpipe/sampler.hpp>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <ctime>
#include <unistd.h>
#include <vector>
static double now() { timespec t; clock_gettime(CLOCK_BOOTTIME, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
int main(int argc, char **argv) {
    errno = 0; int ms = argc > 1 ? atoi(argv[1]) : 500, n = argc > 2 ? atoi(argv[2]) : 10;
    int first = argc > 3 ? atoi(argv[3]) : 0, count = argc > 4 ? atoi(argv[4]) : 100000, idx = 0;
    hwcpipe::gpu gpu(0);
    if (!gpu) { fprintf(stderr, "no Mali GPU\n"); return 1; }
    hwcpipe::counter_database db; hwcpipe::counter_metadata meta;
    hwcpipe::sampler_config config(gpu);
    std::vector<hwcpipe_counter> used;
    for (hwcpipe_counter c : db.counters_for_gpu(gpu)) {
        int i = idx++;
        // On the Find X9 the kernel refuses these with EPERM, and one refused counter fails the whole set.
        if (count == 100000 && ((i >= 60 && i <= 126) || i == 321)) continue;
        if (i >= first && i < first + count && !config.add_counter(c)) used.push_back(c);
    }
    hwcpipe::sampler<> sampler(config);
    if (auto ec = sampler.start_sampling()) { fprintf(stderr, "start: %s, errno %s\n", ec.message().c_str(), strerror(errno)); return 1; }
    printf("time;dt");
    for (auto c : used) { (void)db.describe_counter(c, meta); printf(";%s [%s]", meta.name, meta.units); }
    printf("\n");
    (void)sampler.sample_now();
    double last = now();
    for (int i = 0; i < n; i++) {
        usleep(ms * 1000);
        if (auto ec = sampler.sample_now()) { fprintf(stderr, "sample: %s\n", ec.message().c_str()); return 1; }
        double t = now();
        printf("%.3f;%.4f", t, t - last); last = t;
        for (auto c : used) {
            hwcpipe::counter_sample s;
            if (sampler.get_counter_value(c, s)) printf(";");
            else if (s.type == hwcpipe::counter_sample::type::uint64) printf(";%llu", (unsigned long long)s.value.uint64);
            else printf(";%.3f", s.value.float64);
        }
        printf("\n"); fflush(stdout);
    }
    (void)sampler.stop_sampling();
}
