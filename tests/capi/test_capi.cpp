/// @file test_capi.cpp
/// @brief cat-af's C ABI battery: its capacities, its counts and exports, its build, that an entry
/// and its readers are its chain bit for bit, a canceller made from numbers, the loop's setters
/// and events against its own, and every entry run from the configuration it ships. The machinery
/// is catenae's, and its requirements are catenae's C ABI's, here over cat-af's manifest.
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <limits>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "cat_af/canceller.h"
#include "cat_af_c.h"
#include "catenae/chain.h"
#include "catenae/config.h"
#include "echo.h"
#include "feedback.h"

namespace {

#define CAT_AF_C_TEST_STRINGIFY2(x) #x
#define CAT_AF_C_TEST_STRINGIFY(x) CAT_AF_C_TEST_STRINGIFY2(x)

    /// Storage of `size` bytes at `align`.
    class storage {
      public:
        storage(std::size_t size, std::size_t align)
        : m_bytes(size + align) {
            auto at = reinterpret_cast<std::uintptr_t>(m_bytes.data());
            at      = (at + align - 1) / align * align;
            m_at    = m_bytes.data() + (at - reinterpret_cast<std::uintptr_t>(m_bytes.data()));
        }

        void* get() noexcept {
            return m_at;
        }

      private:
        std::vector<unsigned char> m_bytes;
        unsigned char*             m_at = nullptr;
    };

    /// The thread flushing subnormals as the build states, and as it was again when the scope ends.
    struct flushing_as_built {
        int was = cat_af_c_set_flush_to_zero(CATENAE_FLUSH_TO_ZERO ? 1 : 0);

        flushing_as_built()                                    = default;
        flushing_as_built(const flushing_as_built&)            = delete;
        flushing_as_built& operator=(const flushing_as_built&) = delete;

        ~flushing_as_built() {
            static_cast<void>(cat_af_c_set_flush_to_zero(was));
        }
    };

    /// An entry's configuration, state and workspace, sized by its layout.
    struct entry_memory {
        catenae_c_layout         l{};
        std::unique_ptr<storage> configuration;
        std::unique_ptr<storage> state;
        std::unique_ptr<storage> workspace;

        explicit entry_memory(void (*layout)(catenae_c_layout*)) {
            layout(&l);
            configuration = std::make_unique<storage>(l.configuration_size, l.configuration_align);
            state         = std::make_unique<storage>(l.state_size, l.state_align);
            workspace     = std::make_unique<storage>(l.workspace_size, l.workspace_align);
        }

        void* c() noexcept {
            return configuration->get();
        }

        void* s() noexcept {
            return state->get();
        }

        void* w() noexcept {
            return workspace->get();
        }
    };

    /// Noise in [-scale, scale), from a sequence of its own.
    template <std::size_t N>
    void fill(std::array<float, N>& values, std::uint32_t& seed, float scale) {
        for (float& v : values) {
            seed = seed * 1664525u + 1013904223u;
            v    = scale * (static_cast<float>(seed >> 8) / 8388608.0f - 1.0f);
        }
    }

    // @relation(CAT-CAPI-002, scope=function)
    TEST(capi, EveryEntryFitsItsManifestCapacities) {
        // The capacities are static_asserts where the definitions compile, on every leg that builds
        // them; here each is read back through its layout, and is whole 64-byte lines.
        catenae_c_layout l{};
#define CAT_AF_C_TEST_CHAIN(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap, walign, share) \
    cat_af_c_##name##_layout(&l);                                                                                      \
    EXPECT_LE(l.configuration_size, std::size_t{ccap}) << #name;                                                       \
    EXPECT_LE(l.configuration_align, std::size_t{calign}) << #name;                                                    \
    EXPECT_LE(l.state_size, std::size_t{scap}) << #name;                                                               \
    EXPECT_LE(l.state_align, std::size_t{salign}) << #name;                                                            \
    EXPECT_LE(l.workspace_size, std::size_t{wcap}) << #name;                                                           \
    EXPECT_LE(l.workspace_align, std::size_t{walign}) << #name;                                                        \
    EXPECT_EQ(l.report_size, 0u) << #name;                                                                             \
    EXPECT_TRUE((ccap) % 64 == 0 && (scap) % 64 == 0 && (wcap) % 64 == 0) << #name;
        CAT_AF_C_MANIFEST(CAT_AF_C_TEST_CHAIN, CATENAE_C_SKIP, CATENAE_C_SKIP, CATENAE_C_SKIP, CATENAE_C_SKIP,
                          CATENAE_C_SKIP, CATENAE_C_SKIP, CATENAE_C_SKIP, CATENAE_C_SKIP, CATENAE_C_SKIP,
                          CATENAE_C_SKIP, CATENAE_C_SKIP)
#undef CAT_AF_C_TEST_CHAIN
    }

    /// The manifest's names for every function it exports, and the library's five.
    std::vector<std::string> manifest_names() {
        std::vector<std::string> v = {"cat_af_c_build", "cat_af_c_entries", "cat_af_c_functions", "cat_af_c_manifest",
                                      "cat_af_c_set_flush_to_zero"};
#define CAT_AF_C_NAMES_CHAIN(name, ...)                                                                                \
    for (const char* f : {"_layout", "_configuration_copy", "_init", "_outputs_for", "_process"}) {                    \
        v.push_back(std::string("cat_af_c_" #name) + f);                                                               \
    }
#define CAT_AF_C_NAMES_MAKER(name, maker, params, args) v.push_back("cat_af_c_" #name "_" #maker);
#define CAT_AF_C_NAMES_SETTER(name, parameter, value_type) v.push_back("cat_af_c_" #name "_set_" #parameter);
#define CAT_AF_C_NAMES_READER(name, reader, value_type, count) v.push_back("cat_af_c_" #name "_" #reader);
#define CAT_AF_C_NAMES_EVENT(name, event) v.push_back("cat_af_c_" #name "_" #event);
        CAT_AF_C_MANIFEST(CAT_AF_C_NAMES_CHAIN, CATENAE_C_SKIP, CAT_AF_C_NAMES_MAKER, CATENAE_C_SKIP,
                          CAT_AF_C_NAMES_SETTER, CAT_AF_C_NAMES_READER, CATENAE_C_SKIP, CATENAE_C_SKIP, CATENAE_C_SKIP,
                          CATENAE_C_SKIP, CATENAE_C_SKIP, CAT_AF_C_NAMES_EVENT)
#undef CAT_AF_C_NAMES_CHAIN
#undef CAT_AF_C_NAMES_MAKER
#undef CAT_AF_C_NAMES_SETTER
#undef CAT_AF_C_NAMES_READER
#undef CAT_AF_C_NAMES_EVENT
        std::sort(v.begin(), v.end());
        return v;
    }

    // @relation(CAT-CAPI-003, scope=function)
    TEST(capi, TheCountsAreTheManifests) {
        const std::vector<std::string> names = manifest_names();
        EXPECT_EQ(cat_af_c_functions(), names.size());
        EXPECT_TRUE(std::adjacent_find(names.begin(), names.end()) == names.end()) << "a name twice";
        std::istringstream lines(cat_af_c_manifest());
        std::string        line;
        std::size_t        entries = 0;
        std::size_t        events  = 0;
        std::size_t        rows    = 0;
        while (std::getline(lines, line)) {
            ++rows;
            entries += line.rfind("chain ", 0) == 0 ? 1u : 0u;
            events += line.rfind("event feedback ", 0) == 0 ? 1u : 0u;
        }
        EXPECT_EQ(cat_af_c_entries(), entries);
        EXPECT_EQ(events, 3u); // begin_soundcheck, end_soundcheck and clear
        EXPECT_GT(rows, entries);
    }

    // @relation(CAT-CAPI-003, scope=function)
    TEST(capi, TheExportListIsTheManifests) {
        // capi/exports.txt, the list capi.TheSharedTargetExportsTheManifest holds the library to.
        std::ifstream            file(CAT_AF_C_EXPORTS_FILE);
        std::vector<std::string> listed;
        std::string              line;
        while (std::getline(file, line)) {
            if (!line.empty() && line[0] != '#') {
                listed.push_back(line);
            }
        }
        ASSERT_FALSE(listed.empty()) << CAT_AF_C_EXPORTS_FILE;
        EXPECT_TRUE(std::is_sorted(listed.begin(), listed.end()));
        EXPECT_EQ(listed, manifest_names());
    }

    // @relation(CAT-CAPI-004, scope=function)
    TEST(capi, TheBuildNamesTheLibraryAndCatenaesVersionAndLevel) {
        const std::string build = cat_af_c_build();
        EXPECT_EQ(build.rfind("cat-af on catenae ", 0), 0u) << build;
        EXPECT_NE(build.find(CAT_AF_C_TEST_STRINGIFY(CATENAE_CONFIGURATION)), std::string::npos) << build;
        EXPECT_NE(build.find(CATENAE_FLUSH_TO_ZERO ? " ftz=1" : " ftz=0"), std::string::npos) << build;
    }

    // Numerical test only. A weak first reference used to produce an unsafe burst on the send.
    // @relation(CAF-CANCELLER-067, scope=function)
    TEST(capi, TheEchoSendStaysInRangeAfterAWeakFirstReference) {
        const flushing_as_built flushing;
        entry_memory            m(cat_af_c_echo_path_layout);
        const auto&             l = m.l;
        ASSERT_EQ(cat_af_c_echo_path_configuration_copy(m.c(), l.configuration_size), CATENAE_C_OK);
        for (const float sign : {-1.0f, 1.0f}) {
            for (int exponent = -24; exponent <= -8; ++exponent) {
                ASSERT_EQ(cat_af_c_echo_path_init(m.c(), l.configuration_size, m.s(), l.state_size), CATENAE_C_OK);
                std::vector<float> in(2 * 2048, 0.0f);
                in[0]                   = std::ldexp(sign, exponent);
                in[1]                   = 0.1f;
                in[2 * 256]             = 0.1f;
                in[2 * 160 + 1]         = 0.5f * in[0];
                in[2 * (256 + 160) + 1] = 0.05f;
                std::vector<float> send(2048);
                std::size_t        written = 0;
                ASSERT_EQ(cat_af_c_echo_path_process(m.c(), l.configuration_size, m.s(), l.state_size, m.w(),
                                                     l.workspace_size, in.data(), in.size(), send.data(), send.size(),
                                                     &written),
                          CATENAE_C_OK);
                ASSERT_EQ(written, send.size());
                for (const float y : send) {
                    ASSERT_LE(std::abs(y), 1.0f) << "exponent " << exponent;
                }
            }
        }
    }

    // The call's echo path at 16 kHz, through the C ABI and directly: the far end noise and the
    // microphone its echo, half as loud and 40 frames late, with a talker of its own; the same send
    // every call, and the same readings and estimate of the path after.
    //
    // @relation(CAT-CAPI-006, scope=function)
    TEST(capi, AnEntryIsItsChainBitForBit) {
        const flushing_as_built flushing;
        entry_memory            m(cat_af_c_echo_path_layout);
        const auto&             l = m.l;
        ASSERT_EQ(cat_af_c_echo_path_configuration_copy(m.c(), l.configuration_size), CATENAE_C_OK);
        ASSERT_EQ(cat_af_c_echo_path_init(m.c(), l.configuration_size, m.s(), l.state_size), CATENAE_C_OK);
        const auto chain = example::echo_path;
        auto       mem   = std::make_unique<catenae::memory_of<example::echo_path_t>>();
        chain.reset(mem->state);
        // Calls of 64 frames against a hop of 256: a call writes what outputs_for says, the chain the same.
        std::uint32_t          seed = 7;
        std::array<float, 104> far{}; // 40 frames of the last call and this call's 64
        std::size_t            total = 0;
        for (int call = 0; call < 64; ++call) {
            std::copy(far.end() - 40, far.end(), far.begin());
            std::array<float, 64> now{};
            fill(now, seed, 0.25f);
            std::copy(now.begin(), now.end(), far.begin() + 40);
            std::array<float, 64> talker{};
            fill(talker, seed, call >= 40 ? 0.05f : 0.0f);
            std::array<float, 2 * 64> in{};
            for (std::size_t i = 0; i < 64; ++i) {
                in[2 * i]     = now[i];
                in[2 * i + 1] = 0.5f * far[i] + talker[i];
            }
            std::size_t frames = 0;
            ASSERT_EQ(cat_af_c_echo_path_outputs_for(m.c(), l.configuration_size, m.s(), l.state_size, 64, &frames),
                      CATENAE_C_OK);
            std::vector<float> via_c(frames);
            std::vector<float> direct(frames);
            std::size_t        written = 0;
            ASSERT_EQ(cat_af_c_echo_path_process(m.c(), l.configuration_size, m.s(), l.state_size, m.w(),
                                                 l.workspace_size, in.data(), in.size(), via_c.data(), via_c.size(),
                                                 &written),
                      CATENAE_C_OK);
            ASSERT_EQ(chain.process(*mem, catenae::span<const float>(in), catenae::span<float>(direct)), written);
            // A call before the first hop writes nothing, and an empty vector's data() may be null,
            // which memcmp may not take even for no bytes.
            if (written != 0) {
                ASSERT_EQ(std::memcmp(via_c.data(), direct.data(), written * sizeof(float)), 0) << call;
            }
            total += written;
        }
        EXPECT_GE(total, std::size_t{64 * 64 - 256}); // all but a hop's frames are out
        // The readers: the canceller's and the suppressor's readings, and the path's 1024 taps.
        const auto&          canceller_state = example::echo_path_t::stage_state<0>(mem->state);
        const auto           c               = example::echo_canceller_16k::reading(canceller_state).microphones[0];
        const auto           s = example::echo_suppressor::reading(example::echo_path_t::stage_state<1>(mem->state));
        std::array<float, 5> canceller{};
        std::array<float, 4> suppressor{};
        ASSERT_EQ(cat_af_c_echo_path_canceller(m.c(), l.configuration_size, m.s(), l.state_size, canceller.data(),
                                               canceller.size()),
                  CATENAE_C_OK);
        ASSERT_EQ(cat_af_c_echo_path_suppressor(m.c(), l.configuration_size, m.s(), l.state_size, suppressor.data(),
                                                suppressor.size()),
                  CATENAE_C_OK);
        EXPECT_EQ(std::memcmp(&canceller[0], &c.explained, sizeof(float)), 0);
        EXPECT_EQ(std::memcmp(&canceller[1], &c.uncertainty, sizeof(float)), 0);
        EXPECT_EQ(canceller[2], c.latched ? 1.0f : 0.0f);
        EXPECT_EQ(canceller[4], 16.0f); // 64 calls of 64 frames, 16 hops of 256
        EXPECT_EQ(std::memcmp(&suppressor[0], &s.microphones[0].explained, sizeof(float)), 0);
        EXPECT_EQ(std::memcmp(&suppressor[1], &s.microphones[0].guard, sizeof(float)), 0);
        std::vector<float> path(1024);
        ASSERT_EQ(cat_af_c_echo_path_path(m.c(), l.configuration_size, m.s(), l.state_size, path.data(), path.size()),
                  CATENAE_C_OK);
        std::vector<float>                     direct_path(1024);
        example::echo_canceller_16k::workspace ws{};
        example::echo_canceller_16k::path(canceller_state, ws, 0, 0, catenae::span<float>(direct_path));
        EXPECT_EQ(std::memcmp(path.data(), direct_path.data(), path.size() * sizeof(float)), 0);
        // The echo is 40 frames late at half the level: the estimate's largest tap is there.
        const auto largest =
            std::max_element(path.begin(), path.end(), [](float a, float b) { return std::fabs(a) < std::fabs(b); });
        EXPECT_EQ(largest - path.begin(), 40);
    }

    // A canceller made from numbers is the canceller its spec makes, bit for bit, and numbers the
    // designer refuses are its status and change nothing.
    //
    // @relation(CAT-CAPI-006, CAT-CAPI-007, scope=function)
    TEST(capi, ACancellerMadeFromNumbersIsItsStage) {
        const flushing_as_built flushing;
        entry_memory            m(cat_af_c_naive_layout);
        const auto&             l = m.l;
        ASSERT_EQ(cat_af_c_naive_configuration_copy(m.c(), l.configuration_size), CATENAE_C_OK);
        std::vector<unsigned char> before(l.configuration_size);
        std::memcpy(before.data(), m.c(), before.size());
        EXPECT_EQ(cat_af_c_naive_make(m.c(), l.configuration_size, 0.01, 1, std::numeric_limits<double>::quiet_NaN()),
                  CATENAE_C_INVALID_ARGUMENT);
        EXPECT_EQ(cat_af_c_naive_make(m.c(), l.configuration_size - 1, 0.01, 1, 4.0), CATENAE_C_WRONG_SIZE);
        EXPECT_EQ(std::memcmp(before.data(), m.c(), before.size()), 0);
        ASSERT_EQ(cat_af_c_naive_make(m.c(), l.configuration_size, 0.02, 1, 4.0), CATENAE_C_OK);
        ASSERT_EQ(cat_af_c_naive_init(m.c(), l.configuration_size, m.s(), l.state_size), CATENAE_C_OK);
        using naive_t   = cat_af::canceller<float, 1, 1, 64, 4, cat_af::nlms>;
        const auto spec = naive_t::spec_type::feedback(48000.0f, 64)
                              .with_ipc_step_scaling(true)
                              .with_transient_freeze_ratio(4.0f)
                              .with_relative_regularization(0.02f);
        const auto made = naive_t::from_spec(spec);
        ASSERT_TRUE(made);
        const auto chain   = catenae::chain(*made);
        using chain_t      = decltype(chain);
        auto          mem  = std::make_unique<catenae::memory_of<chain_t>>();
        std::uint32_t seed = 5;
        chain.reset(mem->state);
        for (int call = 0; call < 64; ++call) {
            std::array<float, 64> reference{};
            std::array<float, 64> near{};
            fill(reference, seed, 0.25f);
            fill(near, seed, 0.01f);
            std::array<float, 2 * 64> in{};
            for (std::size_t i = 0; i < 64; ++i) {
                in[2 * i]     = reference[i];
                in[2 * i + 1] = (i >= 3 ? 0.5f * reference[i - 3] : 0.0f) + near[i];
            }
            std::array<float, 3 * 64> via_c{};
            std::array<float, 3 * 64> direct{};
            std::size_t               written = 0;
            ASSERT_EQ(cat_af_c_naive_process(m.c(), l.configuration_size, m.s(), l.state_size, m.w(), l.workspace_size,
                                             in.data(), in.size(), via_c.data(), via_c.size(), &written),
                      CATENAE_C_OK);
            ASSERT_EQ(written, via_c.size());
            ASSERT_EQ(chain.process(*mem, catenae::span<const float>(in), catenae::span<float>(direct)), 64u);
            ASSERT_EQ(std::memcmp(via_c.data(), direct.data(), sizeof via_c), 0) << call;
        }
        float ipc = 0.0f;
        ASSERT_EQ(cat_af_c_naive_ipc(m.c(), l.configuration_size, m.s(), l.state_size, &ipc, 1), CATENAE_C_OK);
        const float direct_ipc = naive_t::reading(chain_t::stage_state<0>(mem->state)).microphones[0].ipc;
        EXPECT_EQ(std::memcmp(&ipc, &direct_ipc, sizeof ipc), 0);
    }

    /// The loop's guard reading as the C ABI's `guard` reader writes it, from the chain's own state.
    std::array<float, 13> guard_of(const catenae::state_of<example::feedback_canceller>& st) {
        const auto            r = example::feedback_canceller::reading(st);
        const auto&           g = r.microphones[0].guard;
        std::array<float, 13> out{};
        out[0]  = static_cast<float>(g.mode);
        out[1]  = g.gain_db;
        out[2]  = g.level_db;
        out[3]  = static_cast<float>(g.strikes);
        out[4]  = static_cast<float>(g.trips);
        out[5]  = static_cast<float>(g.ducks);
        out[6]  = static_cast<float>(g.rearms);
        out[7]  = g.uncertainty;
        out[8]  = g.shadow;
        out[9]  = static_cast<float>(g.soundcheck.hops);
        out[10] = g.soundcheck.d_db;
        out[11] = g.soundcheck.a_db;
        out[12] = r.soundchecking ? 1.0f : 0.0f;
        return out;
    }

    // The feedback example's loop, through the C ABI and directly: a microphone of white noise, its
    // gain set, a soundcheck begun after 50 calls and ended after 300, its thresholds written back;
    // then a tone rising 0.5 dB a hop, which the guard strikes at, and the guard cleared after 500.
    // The same feed every call, and after each event the same guard reading, which shows it acted.
    //
    // @relation(CAT-CAPI-007, CAT-CAPI-012, scope=function)
    TEST(capi, AnEventIsItsStagesEventBitForBit) {
        const flushing_as_built flushing;
        entry_memory            m(cat_af_c_feedback_layout);
        const auto&             l = m.l;
        void*                   c = m.c();
        void*                   s = m.s();
        ASSERT_EQ(cat_af_c_feedback_configuration_copy(c, l.configuration_size), CATENAE_C_OK);
        ASSERT_EQ(cat_af_c_feedback_set_gain(c, l.configuration_size, 0.25f), CATENAE_C_OK);
        ASSERT_EQ(cat_af_c_feedback_init(c, l.configuration_size, s, l.state_size), CATENAE_C_OK);
        using loop_t = example::loop_t;
        auto chain   = example::feedback;
        chain.stage<loop_t>().forward().set_design(example::forward_at(0.25f).design());
        auto mem = std::make_unique<catenae::memory_of<example::feedback_t>>();
        chain.reset(mem->state);
        auto& canceller    = chain.stage<loop_t>().canceller();
        auto  direct_state = [&]() -> auto& { return loop_t::canceller_state(chain.stage_state<loop_t>(mem->state)); };
        // The C ABI's reading, which must be the chain's, bit for bit.
        const auto read = [&]() {
            std::array<float, 13> via_c{};
            EXPECT_EQ(cat_af_c_feedback_guard(c, l.configuration_size, s, l.state_size, via_c.data(), via_c.size()),
                      CATENAE_C_OK);
            const std::array<float, 13> direct = guard_of(direct_state());
            EXPECT_EQ(std::memcmp(via_c.data(), direct.data(), sizeof via_c), 0);
            return via_c;
        };
        std::uint32_t seed = 11;
        for (int call = 0; call < 600; ++call) {
            if (call == 50) {
                ASSERT_EQ(read()[12], 0.0f);
                ASSERT_EQ(cat_af_c_feedback_begin_soundcheck(c, l.configuration_size, s, l.state_size), CATENAE_C_OK);
                canceller.begin_soundcheck(direct_state());
                EXPECT_EQ(read()[12], 1.0f); // a soundcheck samples
            }
            if (call == 300) {
                ASSERT_EQ(read()[9], 0.0f);
                ASSERT_EQ(cat_af_c_feedback_end_soundcheck(c, l.configuration_size, s, l.state_size), CATENAE_C_OK);
                canceller.end_soundcheck(direct_state());
                const auto ended = read();
                EXPECT_EQ(ended[12], 0.0f); // ended: its statistics in the reading
                EXPECT_GT(ended[9], 0.0f);
                ASSERT_EQ(cat_af_c_feedback_set_d_threshold(c, l.configuration_size, ended[10]), CATENAE_C_OK);
                ASSERT_EQ(cat_af_c_feedback_set_a_threshold(c, l.configuration_size, ended[11]), CATENAE_C_OK);
                canceller.set_design(
                    canceller.design().with_guard(canceller.design().guard().with_thresholds(0, ended[10], ended[11])));
            }
            if (call == 500) {
                EXPECT_GT(read()[3], 0.0f); // the tone struck
                ASSERT_EQ(cat_af_c_feedback_clear(c, l.configuration_size, s, l.state_size), CATENAE_C_OK);
                canceller.clear(direct_state());
                const auto cleared = read();
                EXPECT_EQ(cleared[3], 0.0f); // no strike
                EXPECT_EQ(cleared[2], 0.0f); // a level of 0 dB
            }
            std::array<float, 64> in{};
            fill(in, seed, 0.5f);
            if (call >= 300) {
                for (std::size_t i = 0; i < in.size(); ++i) {
                    const double n    = static_cast<double>(call * 64) + static_cast<double>(i);
                    const double rise = std::fmin(0.9, 0.001 * std::pow(10.0, 0.025 * (n / 64.0 - 300.0)));
                    in[i]             = 0.01f * in[i] + static_cast<float>(rise * std::sin(0.130899693899574718 * n));
                }
            }
            std::array<float, 64> via_c{};
            std::array<float, 64> direct{};
            std::size_t           written = 0;
            ASSERT_EQ(cat_af_c_feedback_process(c, l.configuration_size, s, l.state_size, m.w(), l.workspace_size,
                                                in.data(), in.size(), via_c.data(), via_c.size(), &written),
                      CATENAE_C_OK);
            ASSERT_EQ(written, via_c.size());
            chain.process(*mem, in, direct);
            ASSERT_EQ(std::memcmp(via_c.data(), direct.data(), sizeof via_c), 0) << call;
        }
        static_cast<void>(read());
        // A configuration or a state that is not the entry's is a status, as at _init.
        EXPECT_EQ(cat_af_c_feedback_clear(c, l.configuration_size - 1, s, l.state_size), CATENAE_C_WRONG_SIZE);
        EXPECT_EQ(cat_af_c_feedback_clear(c, l.configuration_size, s, l.state_size - 1), CATENAE_C_WRONG_SIZE);
        EXPECT_EQ(cat_af_c_feedback_clear(c, l.configuration_size, nullptr, l.state_size), CATENAE_C_NULL);
        EXPECT_EQ(cat_af_c_feedback_clear(nullptr, l.configuration_size, s, l.state_size), CATENAE_C_NULL);
    }

    /// An entry's configuration and state, kept for its readers once it has run.
    struct held_entry {
        catenae_c_layout         l{};
        std::unique_ptr<storage> configuration;
        std::unique_ptr<storage> state;
    };

    struct chain_entry {
        void (*layout)(catenae_c_layout*);
        catenae_c_status (*copy)(void*, std::size_t);
        catenae_c_status (*init)(const void*, std::size_t, void*, std::size_t);
        catenae_c_status (*outputs_for)(const void*, std::size_t, const void*, std::size_t, std::size_t, std::size_t*);
        catenae_c_status (*process)(const void*, std::size_t, void*, std::size_t, void*, std::size_t, const float*,
                                    std::size_t, float*, std::size_t, std::size_t*);
    };

    /// A chain entry from the configuration it ships, in sixteen calls of 64 frames.
    template <std::size_t InValues, std::size_t OutValues>
    void run_chain(const char* name, const chain_entry& e, held_entry& held) {
        SCOPED_TRACE(name);
        e.layout(&held.l);
        const catenae_c_layout& l = held.l;
        held.configuration        = std::make_unique<storage>(l.configuration_size, l.configuration_align);
        held.state                = std::make_unique<storage>(l.state_size, l.state_align);
        storage workspace(l.workspace_size, l.workspace_align);
        void*   c = held.configuration->get();
        void*   s = held.state->get();
        ASSERT_EQ(e.copy(c, l.configuration_size), CATENAE_C_OK);
        ASSERT_EQ(e.init(c, l.configuration_size, s, l.state_size), CATENAE_C_OK);
        std::uint32_t                    seed = 3;
        std::array<float, 64 * InValues> in{};
        for (int call = 0; call < 16; ++call) {
            fill(in, seed, 0.25f);
            std::size_t frames = 0;
            ASSERT_EQ(e.outputs_for(c, l.configuration_size, s, l.state_size, 64, &frames), CATENAE_C_OK) << call;
            std::vector<float> out(frames * OutValues);
            std::size_t        written = 0;
            ASSERT_EQ(e.process(c, l.configuration_size, s, l.state_size, workspace.get(), l.workspace_size, in.data(),
                                in.size(), out.data(), out.size(), &written),
                      CATENAE_C_OK)
                << call;
            ASSERT_EQ(written, out.size()) << call;
            ASSERT_TRUE(std::all_of(out.begin(), out.end(), [](float v) { return std::isfinite(v); })) << call;
        }
    }

    // @relation(CAT-CAPI-006, scope=function)
    TEST(capi, EveryEntryRunsFromTheConfigurationItShips) {
        // Every row of the manifest: each chain in sixteen calls of 64 frames, each writing exactly
        // the values its outputs_for promised, all finite; then each reader, none of its values NaN.
        // The notebooks run every entry too, on one host; this runs them wherever the battery runs,
        // the thread flushing subnormals as the build states.
        const flushing_as_built           flushing;
        std::map<std::string, held_entry> held;
#define CAT_AF_C_TEST_RUN_CHAIN(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap, walign,    \
                                share)                                                                                 \
    run_chain<in_vpf, out_vpf>(#name,                                                                                  \
                               chain_entry{cat_af_c_##name##_layout, cat_af_c_##name##_configuration_copy,             \
                                           cat_af_c_##name##_init, cat_af_c_##name##_outputs_for,                      \
                                           cat_af_c_##name##_process},                                                 \
                               held[#name]);
#define CAT_AF_C_TEST_COUNT(...) ++rows;
#define CAT_AF_C_TEST_READ(name, reader, value_type, count)                                                            \
    {                                                                                                                  \
        const auto              found = held.find(#name);                                                              \
        std::vector<value_type> values(count);                                                                         \
        if (found == held.end() || !found->second.configuration || !found->second.state) {                             \
            ADD_FAILURE() << #name "_" #reader " reads an entry that did not run";                                     \
        }                                                                                                              \
        else {                                                                                                         \
            const held_entry& e = found->second;                                                                       \
            EXPECT_EQ(cat_af_c_##name##_##reader(e.configuration->get(), e.l.configuration_size, e.state->get(),       \
                                                 e.l.state_size, values.data(), count),                                \
                      CATENAE_C_OK)                                                                                    \
                << #name "_" #reader;                                                                                  \
            EXPECT_TRUE(std::none_of(values.begin(), values.end(), [](value_type v) { return std::isnan(v); }))        \
                << #name "_" #reader;                                                                                  \
        }                                                                                                              \
    }
        CAT_AF_C_MANIFEST(CAT_AF_C_TEST_RUN_CHAIN, CATENAE_C_SKIP, CATENAE_C_SKIP, CATENAE_C_SKIP, CATENAE_C_SKIP,
                          CATENAE_C_SKIP, CATENAE_C_SKIP, CATENAE_C_SKIP, CATENAE_C_SKIP, CATENAE_C_SKIP,
                          CATENAE_C_SKIP, CATENAE_C_SKIP)
        std::size_t rows = 0;
        CAT_AF_C_MANIFEST(CAT_AF_C_TEST_COUNT, CATENAE_C_SKIP, CATENAE_C_SKIP, CATENAE_C_SKIP, CATENAE_C_SKIP,
                          CATENAE_C_SKIP, CATENAE_C_SKIP, CATENAE_C_SKIP, CATENAE_C_SKIP, CATENAE_C_SKIP,
                          CATENAE_C_SKIP, CATENAE_C_SKIP)
        EXPECT_EQ(held.size(), rows); // each entry's name its own
        CAT_AF_C_MANIFEST(CATENAE_C_SKIP, CATENAE_C_SKIP, CATENAE_C_SKIP, CATENAE_C_SKIP, CATENAE_C_SKIP,
                          CAT_AF_C_TEST_READ, CATENAE_C_SKIP, CATENAE_C_SKIP, CATENAE_C_SKIP, CATENAE_C_SKIP,
                          CATENAE_C_SKIP, CATENAE_C_SKIP)
#undef CAT_AF_C_TEST_RUN_CHAIN
#undef CAT_AF_C_TEST_COUNT
#undef CAT_AF_C_TEST_READ
    }

} // namespace
