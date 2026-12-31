// Offline only. Interleaved render and mic float32 in, mono send out.
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "protected_echo.h"

template <std::size_t H, bool Selective = false, bool Adaptive = false>
int run(echo_eval::protection how, echo_eval::onset mode, bool drain) {
    static echo_eval::processor<H, Selective, Adaptive> p(how, mode);
    std::array<float, 2 * H>                            in{};
    std::array<float, H>                                out{};
    std::size_t                                         tail = 0;
    for (;;) {
        const auto bytes = std::fread(in.data(), 1, sizeof(float) * 2 * H, stdin);
        if (bytes % (2 * sizeof(float)) != 0)
            return 2;
        const auto n = bytes / sizeof(float);
        if (!n)
            break;

        std::fill(in.begin() + n, in.end(), 0.f);
        p.process(in, out);
        tail             = n / 2;
        const auto count = drain ? H : tail;
        if (std::fwrite(out.data(), sizeof(float), count, stdout) != count)
            return 3;
    }
    if (drain && tail != 0) {
        in.fill(0);
        p.process(in, out);
        if (std::fwrite(out.data(), sizeof(float), tail, stdout) != tail)
            return 3;
    }
    const auto& e = p.counters();
    auto        c = p.reading().microphones[0];
    std::fprintf(stderr, "%u,%u,%u,%u,%u,%.9g,%.9g,%.9g,%u,%u,%u,%u,%.9g,%u,%u\n", e.invalid_input, e.model_faults,
                 e.send_faults, e.dry_hops, e.projections, double(e.main_peak), double(e.shadow_peak),
                 double(e.send_peak), unsigned(c.latched), c.rescues, e.tap_projections, e.nonfinite,
                 double(e.raw_send_peak), e.local_hops, e.release_hops);
    return std::ferror(stdin) || std::fflush(stdout) != 0;
}


template <std::size_t H>
int dispatch(echo_eval::protection p, const char* name, bool drain) {
    using echo_eval::onset;
    if (!std::strcmp(name, "adaptive"))
        return run<H, true, true>(p, onset::protect, drain);
    if (!std::strcmp(name, "selective"))
        return run<H, true>(p, onset::protect, drain);
    if (!std::strcmp(name, "protect"))
        return run<H>(p, onset::protect, drain);
    if (!std::strcmp(name, "release"))
        return run<H>(p, onset::release, drain);
    if (!std::strcmp(name, "original"))
        return run<H>(p, onset::original, drain);
    return 2;
}


int main(int argc, char** argv) {
    using echo_eval::protection;
    const bool drain = argc > 1 && std::strcmp(argv[argc - 1], "--drain") == 0;
    if (drain)
        --argc;
    if (argc < 2 || argc > 4)
        return 2;
    auto p = protection::detect;
    if (argc >= 3) {
        if (!std::strcmp(argv[2], "detect"))
            p = protection::detect;
        else if (!std::strcmp(argv[2], "combined"))
            p = protection::combined;
        else
            return 2;
    }
    const char* mode = argc == 4 ? argv[3] : "protect";
    if (!std::strcmp(argv[1], "128"))
        return dispatch<128>(p, mode, drain);
    if (!std::strcmp(argv[1], "256"))
        return dispatch<256>(p, mode, drain);
    return 2;
}
