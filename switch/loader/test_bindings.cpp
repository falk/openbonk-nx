// Run on the host with libnx's deko3d header. Capture the calls instead of
// linking a device driver, and check what the GPU would have bound.
#include "draw_bindings.hpp"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <random>

static DkBufExtents gpuBuffers[16];
static DkResHandle gpuTextures[32];
static unsigned writes;
void dkCmdBufBindUniformBuffers(DkCmdBuf, DkStage, uint32_t first, const DkBufExtents *p, uint32_t n) {
    assert(first + n <= 16);
    std::copy_n(p, n, gpuBuffers + first);
    ++writes;
}
void dkCmdBufBindTextures(DkCmdBuf, DkStage, uint32_t first, const DkResHandle *p, uint32_t n) {
    assert(first + n <= 32);
    std::copy_n(p, n, gpuTextures + first);
    ++writes;
}
struct Binding {
    bool valid = true;
    unsigned count = 1, buffer = 0, image = 0, sampler = 0;
    int dynamic = -1;
};
struct Layout {
    struct Set {
        std::vector<Binding> bindings;
        unsigned buffers;
    };
    std::vector<Set> sets;
};
struct Ref {
    uint8_t set, binding, element;
};
struct Meta {
    struct Constant {
        uint8_t slot;
        Ref ref;
    };
    struct Texture {
        uint8_t slot;
        Ref image, sampler;
    };
    std::vector<Constant> ubos, ssbos, images;
    std::vector<Texture> textures;
    bool bindless = false;
};
struct Set {
    std::vector<DkBufExtents> buffers;
    std::vector<uint16_t> samplerSlots;
    unsigned imageFirst;
};
struct Bound {
    Set *set;
    unsigned dynamicOffsets[16];
};

int main() {
    Layout layout{{{{{true, 2, 0, 0, 0, 3}}, 2}, {{{true, 3, 0, 5, 0, -1}}, 0}}};
    Meta m;
    m.ubos = {{1, {0, 0, 0}}, {15, {0, 0, 1}}};
    m.textures = {{0, {1, 0, 1}, {1, 0, 0}}, {7, {1, 0, 0}, {255, 0, 0}}, {31, {1, 0, 2}, {1, 0, 2}}};
    openbonk::StageBindings plan;
    plan.prepare(layout, m);
    assert(plan.ready);
    Set a{{{256, 256}, {4096, 131072}}, {}, 0}, b{{}, {4, 5}, 10};
    Bound sets[2] = {{&a, {}}, {&b, {}}};
    DkBufExtents buffers[16]{};
    DkResHandle handles[32]{};
    handles[6] = gpuTextures[6] = 123;
    std::mt19937 gen(23);
    for (int i = 0; i < 10000; ++i) {
        unsigned dirty = i == 0 ? 3 : gen() % 4;
        if (dirty & 1) {
            sets[0].dynamicOffsets[3] = 256 * (gen() % 64);
            sets[0].dynamicOffsets[4] = 256 * (gen() % 64);
        }
        if (dirty & 2) {
            b.imageFirst = gen() % 1000;
            b.samplerSlots[0] = gen() % 128;
        }
        unsigned ubos = 0;
        bool tex = false;
        plan.bind(nullptr, DkStage_Vertex, sets, 9, buffers, handles, ubos, tex, dirty);
        assert(gpuBuffers[1].addr == 256 + sets[0].dynamicOffsets[3]);
        assert(gpuBuffers[15].addr == 4096 + sets[0].dynamicOffsets[4]);
        assert(gpuBuffers[15].size == DK_UNIFORM_BUF_MAX_SIZE);
        assert(gpuTextures[0] == dkMakeTextureHandle(b.imageFirst + 6, b.samplerSlots[0]));
        assert(gpuTextures[6] == 123);
        assert(gpuTextures[7] == dkMakeTextureHandle(b.imageFirst + 5, 0));
        assert(gpuTextures[31] == dkMakeTextureHandle(b.imageFirst + 7, 9));
        writes = 0;
        plan.bind(nullptr, DkStage_Vertex, sets, 9, buffers, handles, ubos, tex, 3);
        assert(writes == 0);
    }
    openbonk::StageBindings fallback;
    m.ssbos = m.ubos;
    fallback.prepare(layout, m);
    assert(!fallback.ready);
    std::puts("10000 binding changes and repeated draws passed");
}
