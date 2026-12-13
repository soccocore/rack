#pragma once

#include "plugin.hpp"
#include <atomic>

template <typename Module>
struct DensityKnob : rack::RoundSmallBlackKnob {
    void draw(const DrawArgs& args) override {
        nvgSave(args.vg);
        nvgTranslate(args.vg, box.size.x / 2.f, box.size.y / 2.f);
        nvgScale(args.vg, .85f, .85f);
        nvgTranslate(args.vg, -box.size.x / 2.f, -box.size.y / 2.f);
        RoundSmallBlackKnob::draw(args);
        if (module && static_cast<Module*>(module)->densityCvActive.load(std::memory_order_relaxed)) {
            nvgBeginPath(args.vg);
            nvgCircle(args.vg, box.size.x / 2.f, box.size.y / 2.f, box.size.x / 2.f);
            nvgFillColor(args.vg, nvgRGBA(0, 0, 0, 165));
            nvgFill(args.vg);
        }
        nvgRestore(args.vg);
    }
};
