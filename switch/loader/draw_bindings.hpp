#pragma once
#include <cstdint>
#include <deko3d.h>
#include <vector>

// Resolve the slot layout once. Addresses, dynamic offsets and sampler
// indices still come from the current draw. Never retain a descriptor pointer.
namespace openbonk {
struct StageBindings {
    struct Constant {
        uint8_t set, slot;
        int8_t dynamic;
        uint32_t index;
    };
    struct Texture {
        uint8_t slot, imageSet, samplerSet;
        uint32_t image, sampler;
    };
    std::vector<Constant> constants;
    std::vector<Texture> textures;
    uint32_t constantSets = 0, textureSets = 0;
    bool ready = false;

    template <class Layout, class Meta> void prepare(const Layout &layout, const Meta &meta) {
        if (!meta.images.empty() || !meta.ssbos.empty() || meta.bindless)
            return;
        auto valid = [&](auto ref) {
            if (ref.set >= 8 || ref.set >= layout.sets.size())
                return false;
            const auto &bindings = layout.sets[ref.set].bindings;
            return ref.binding < bindings.size() && bindings[ref.binding].valid &&
                   ref.element < bindings[ref.binding].count;
        };
        for (const auto &u : meta.ubos) {
            auto r = u.ref;
            if (!valid(r) || u.slot >= 16)
                return;
            const auto &set = layout.sets[r.set];
            const auto &b = set.bindings[r.binding];
            int dyn = b.dynamic < 0 ? -1 : b.dynamic + r.element;
            if (dyn >= 16 || b.buffer + r.element >= set.buffers)
                return;
            constantSets |= 1u << r.set;
            constants.push_back({r.set, u.slot, int8_t(dyn), b.buffer + r.element});
        }
        for (const auto &t : meta.textures) {
            auto i = t.image, s = t.sampler;
            if (t.slot >= 32 || !valid(i) || (s.set != 255 && !valid(s)))
                return;
            auto img = layout.sets[i.set].bindings[i.binding].image + i.element;
            auto sampler = s.set == 255 ? 0u : layout.sets[s.set].bindings[s.binding].sampler + s.element;
            textureSets |= 1u << i.set;
            if (s.set != 255)
                textureSets |= 1u << s.set;
            textures.push_back({t.slot, i.set, s.set, img, sampler});
        }
        ready = true;
    }

    template <class Sets>
    void bind(DkCmdBuf cmd, DkStage stage, const Sets *sets, uint32_t fallback, DkBufExtents *buffers,
              DkResHandle *handles, unsigned &uboBinds, bool &texBind, uint32_t dirty) const {
        if (dirty & constantSets) {
            for (auto c : constants) {
                const auto &src = sets[c.set];
                if (!src.set || c.index >= src.set->buffers.size())
                    continue;
                auto e = src.set->buffers[c.index];
                if (c.dynamic >= 0)
                    e.addr += src.dynamicOffsets[c.dynamic];
                if (e.size > DK_UNIFORM_BUF_MAX_SIZE)
                    e.size = DK_UNIFORM_BUF_MAX_SIZE;
                auto &prev = buffers[c.slot];
                if (prev.addr == e.addr && prev.size == e.size)
                    continue;
                dkCmdBufBindUniformBuffer(cmd, stage, c.slot, e.addr, e.size);
                prev = e;
                ++uboBinds;
            }
        }
        if (!(dirty & textureSets))
            return;
        unsigned first = 32, end = 0;
        for (auto t : textures) {
            const auto *img = sets[t.imageSet].set;
            const auto *sam = t.samplerSet == 255 ? nullptr : sets[t.samplerSet].set;
            auto slot =
                !sam ? 0u : (t.sampler < sam->samplerSlots.size() ? sam->samplerSlots[t.sampler] : fallback);
            auto value = dkMakeTextureHandle(img ? img->imageFirst + t.image : 0, slot);
            if (handles[t.slot] == value)
                continue;
            handles[t.slot] = value;
            if (first > t.slot)
                first = t.slot;
            if (end <= t.slot)
                end = t.slot + 1;
        }
        if (first < end) {
            dkCmdBufBindTextures(cmd, stage, first, handles + first, end - first);
            texBind = true;
        }
    }
};
} // namespace openbonk
