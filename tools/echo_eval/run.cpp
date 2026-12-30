// Offline only. Interleaved render and mic float32 in, mono send out.
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "protected_echo.h"

template <std::size_t H>
int run(echo_eval::protection how) {
    static echo_eval::processor<H> p(how);
    std::array<float, 2 * H>       in{};
    std::array<float, H>           out{};
    for (;;) {
        const auto n = std::fread(in.data(), sizeof(float), 2 * H, stdin);
        if (!n)
            break;
        if (n % 2 != 0)
            return 2;
        std::fill(in.begin() + n, in.end(), 0.f);
        p.process(in, out);
        if (std::fwrite(out.data(), sizeof(float), n / 2, stdout) != n / 2)
            return 3;
    }
    const auto& e = p.counters();
    auto        c = p.reading().microphones[0];
    std::fprintf(stderr, "%u,%u,%u,%u,%u,%.9g,%.9g,%.9g,%u,%u,%u,%u,%.9g\n", e.invalid_input, e.model_faults,
                 e.send_faults, e.dry_hops, e.projections, double(e.main_peak), double(e.shadow_peak),
                 double(e.send_peak), unsigned(c.latched), c.rescues, e.tap_projections, e.nonfinite,
                 double(e.raw_send_peak));
    return std::ferror(stdin) || std::fflush(stdout) != 0;
}
int main(int argc, char** argv) {
    using echo_eval::protection;
    if (argc < 2 || argc > 3)
        return 2;
    auto p = protection::detect;
    if (argc == 3) {
        if (!std::strcmp(argv[2], "detect"))
            p = protection::detect;
        else if (!std::strcmp(argv[2], "project"))
            p = protection::project;
        else if (!std::strcmp(argv[2], "combined"))
            p = protection::combined;
        else
            return 2;
    }
    if (!std::strcmp(argv[1], "128"))
        return run<128>(p);
    if (!std::strcmp(argv[1], "256"))
        return run<256>(p);
    return 2;
}
