#pragma once
// Bowed Strings display. STRING: the four strings, fingers and bow contact as simulated. ADV: settings.
// RANGE: how far every control reaches. Drawing uses only the published snapshot and parameters.

#include <cstdio>

struct StringsDisplay : rack::widget::OpaqueWidget {
    Strings* module = nullptr;
    int tab = 0;    // 0 STRING, 1 ADV, 2 RANGE
    int page = 0;
    // ADV pages: up to four rows; a row is a switch (click to step) or a slider (drag, or right-click to type).
    struct Row { int param; bool toggle; const char* label; };
    static constexpr int kPageCount = 10, kRows = 4;
    static const char* pageName(int p) {
        static const char* names[kPageCount] = {"Bow and ear", "Bow inputs", "Strings", "Custom tuning", "Left hand", "Vibrato",
                                                "Bow CV", "Player and range CV", "Instrument CV", "Body"};
        return names[p];
    }
    static Row rowAt(int p, int r) {
        typedef Strings S;
        static const Row none = {-1, false, ""};
        static const Row rows[kPageCount][kRows] = {
            {{S::BOW_MODE_PARAM, true, "Bow length"}, {S::BOW_WIDTH_PARAM, false, ""}, {S::ADAPT_PARAM, false, ""}, {S::ADAPT_INSTRUMENT_PARAM, true, "Adapt to"}},
            {{S::FORCE_MODE_PARAM, true, "Force input"}, {S::VELOCITY_MODE_PARAM, true, "Velocity input"},
             {S::POSITION_MODE_PARAM, true, "Position input"}, {S::INCLINATION_MODE_PARAM, true, "Inclination input"}},
            {{S::STRING_PARAM, true, "String"}, {S::TUNING_PARAM, true, "Tuning"}, {S::SYMPATHETIC_PARAM, false, ""}, {S::BRIDGE_CURVE_PARAM, false, ""}},
            {{S::TUNE_PARAM + 3, false, ""}, {S::TUNE_PARAM + 2, false, ""}, {S::TUNE_PARAM + 1, false, ""}, {S::TUNE_PARAM + 0, false, ""}},
            {{S::PITCH_MODE_PARAM, true, "Pitch interpretation"}, {S::INTONATION_PARAM, false, ""}, {S::FINGER_PARAM, false, ""}, {S::PORTAMENTO_PARAM, false, ""}},
            {{S::VIB_MODE_PARAM, true, "Vibrato mode"}, {S::VIB_DELAY_PARAM, false, ""}, {S::VIB_DEVELOPMENT_PARAM, false, ""}, {S::VIB_VARIABILITY_PARAM, false, ""}},
            {{S::FORCE_ATTEN_PARAM, false, ""}, {S::VELOCITY_ATTEN_PARAM, false, ""}, {S::POSITION_ATTEN_PARAM, false, ""}, {S::INCLINATION_ATTEN_PARAM, false, ""}},
            {{S::HUMANIZE_ATTEN_PARAM, false, ""}, {S::VIB_DEPTH_ATTEN_PARAM, false, ""}, {S::VIB_RATE_ATTEN_PARAM, false, ""}, {S::RANGE_ATTEN_PARAM, false, ""}},
            {{S::STIFFNESS_ATTEN_PARAM, false, ""}, {S::DAMPING_ATTEN_PARAM, false, ""}, {S::SIZE_ATTEN_PARAM, false, ""}, {S::RESONANCE_ATTEN_PARAM, false, ""}},
            {{S::COUPLING_PARAM, false, ""}, {S::ROSIN_ATTEN_PARAM, false, ""}, none, none}};
        return rows[p][r];
    }    std::array<rack::ui::Slider*, kPageCount * kRows> sliders{};
    rack::ui::Tooltip* tooltip = nullptr;
    StringsSnapshot shown;
    std::array<float, 4> level{};

    static constexpr float kTabs = 22.f, kPages = 20.f, kRow = 19.f;
    static constexpr float kGroupY = kTabs + 2.f, kGroupH = 14.f, kListY = kGroupY + kGroupH + 2.f, kListRow = 8.6f;

    void configure(Strings* owner) {
        module = owner;
        if (!module) return;
        for (int p = 0; p < kPageCount; ++p)
            for (int r = 0; r < kRows; ++r) {
                const Row row = rowAt(p, r);
                if (row.param < 0 || row.toggle) continue;
                auto* s = new rack::ui::Slider;
                s->box.pos = rack::math::Vec(2.f, kTabs + kPages + r * kRow);
                s->box.size = rack::math::Vec(box.size.x - 4.f, kRow - 1.f);
                s->quantity = module->getParamQuantity(row.param);
                s->hide();
                sliders[p * kRows + r] = s;
                addChild(s);
            }
    }
    ~StringsDisplay() override { if (tooltip) tooltip->requestDelete(); }

    void step() override {
        for (int i = 0; i < kPageCount * kRows; ++i)
            if (sliders[i]) sliders[i]->setVisible(tab == 1 && i / kRows == page);
        if (module) {
            const StringsSnapshot& s = module->snapshots.read();
            if (s.valid) shown = s;
        }
        OpaqueWidget::step();
    }

    // RANGE page: performance parameters on the left, instrument parameters on the right.
    static int rangedAt(float x, float y, float w) {
        const int r = (int)std::floor((y - kListY) / kListRow), left = strings::kPerformanceCount;
        if (r < 0) return -1;
        if (x < w * .5f) return r < left ? r : -1;
        return r < strings::kRangedCount - left ? left + r : -1;
    }
    void cycle(int param) {
        auto* q = module->getParamQuantity(param);
        const float before = q->getValue(), after = before >= q->getMaxValue() ? q->getMinValue() : before + 1.f;
        q->setValue(after);
        auto* h = new rack::history::ParamChange;
        h->name = "change " + q->getLabel();
        h->moduleId = module->id;
        h->paramId = param;
        h->oldValue = before;
        h->newValue = after;
        APP->history->push(h);
    }

    void onButton(const ButtonEvent& e) override {
        const float w = box.size.x, h = box.size.y;
        if (e.button == GLFW_MOUSE_BUTTON_LEFT && e.action == GLFW_PRESS && e.pos.x >= 0.f && e.pos.x < w) {
            if (e.pos.y < kTabs) { tab = rack::clamp((int)(3.f * e.pos.x / w), 0, 2); e.consume(this); return; }
            if (module && tab == 1) {
                if (e.pos.y < kTabs + kPages) {
                    if (e.pos.x < w * .25f) page = (page + kPageCount - 1) % kPageCount;
                    else if (e.pos.x >= w * .75f) page = (page + 1) % kPageCount;
                    e.consume(this);
                    return;
                }
                if (e.pos.y >= h - kRow) {
                    if (e.pos.x >= w * .7f)
                        for (int r = 0; r < kRows; ++r)
                            if (rowAt(page, r).param >= 0) module->getParamQuantity(rowAt(page, r).param)->reset();
                    e.consume(this);
                    return;
                }
                const int r = (int)((e.pos.y - kTabs - kPages) / kRow);
                if (r >= 0 && r < kRows && rowAt(page, r).param >= 0 && rowAt(page, r).toggle) {
                    cycle(rowAt(page, r).param);
                    e.consume(this);
                    return;
                }
            }
            if (module && tab == 2) {
                if (e.pos.y >= h - 13.f) {
                    if (e.pos.x >= w * .45f) {
                        module->getParamQuantity(Strings::PERFORMANCE_RANGE_PARAM)->reset();
                        module->getParamQuantity(Strings::INSTRUMENT_RANGE_PARAM)->reset();
                        for (int p = 0; p < strings::kRangedCount; ++p) module->getParamQuantity(Strings::OVERRIDE_PARAM + p)->reset();
                    }
                }
                else if (e.pos.y >= kGroupY && e.pos.y < kGroupY + kGroupH)
                    cycle(e.pos.x < w * .5f ? Strings::PERFORMANCE_RANGE_PARAM : Strings::INSTRUMENT_RANGE_PARAM);
                else {
                    const int p = rangedAt(e.pos.x, e.pos.y, w);
                    if (p >= 0) cycle(Strings::OVERRIDE_PARAM + p);
                }
                e.consume(this);
                return;
            }
        }
        OpaqueWidget::onButton(e);
    }

    void onEnter(const EnterEvent& e) override {
        OpaqueWidget::onEnter(e);
        tooltip = new rack::ui::Tooltip;
        tooltip->text = "STRING, ADV, RANGE";
        APP->scene->addChild(tooltip);
    }
    void onLeave(const LeaveEvent& e) override {
        if (tooltip) { tooltip->requestDelete(); tooltip = nullptr; }
        OpaqueWidget::onLeave(e);
    }
    void onHover(const HoverEvent& e) override {
        if (tooltip) {
            static const char* help[kPageCount] = {
                "Click a row to step it. Finite bow: the hair is 62 cm long and the bow turns by itself.\n"
                "Adaptation: how strongly the musician corrects its own bowing and intonation by ear, towards the technique you ask for.\n"
                "Execution only leaves instrument changes alone; Include instrument changes also compensates them.",
                "Modulate adds the voltage to the knob. Replace hands the parameter over: 1 V = 1 N, 1 V = 0.1 m/s,\n"
                "position 0 V mid-string and +2 V per halving of the bridge distance, inclination 0 V C, 1 V G, 2 V D, 3 V A string.",
                "String: Auto chooses like a cellist; C, G, D, A keep every note on that string (below its open pitch the string\n"
                "is lengthened beyond the nut, so the requested pitch is still exact). Tuning changes string tension.\n"
                "Sympathetic strings: left damps the unplayed strings, middle is natural, right lets them ring.\n"
                "Bridge curve: flattens the bridge so the bow can hold more strings at once.",
                "Used when Tuning is Custom. Right-click to type a note (D3+14), a frequency (147.2) or cents from standard (-14 c).",
                "Automatic plays V/OCT like a cellist; Direct follows V/OCT exactly (only deliberate vibrato is added).\n"
                "An open string is used only for its own pitch (within 1 cent).\n"
                "Intonation: how exactly the fingers land (x Humanization). Portamento: audible travel in legato shifts.",
                "Automatic develops vibrato after the delay on stopped notes; Continuous keeps it at the requested depth.",
                "Modulate: +-5 V at 100% = the knob's full travel. Replace: the amount scales the absolute voltage.",
                "10 V at 100% = the knob's full travel. Range: 0 V CLASS, 5 V CONT, 10 V ELEC; a cable replaces the switch.",
                "10 V at 100% = the knob's full travel.",
                "Body coupling: mobility of the bridge, what the body and the other strings feel. Rosin CV: 10 V at 100% = full travel."};            const float w = box.size.x;
            if (e.pos.y < kTabs)
                tooltip->text = "STRING: the four strings, fingers and bow as simulated.\nADV: ten pages of settings.\nRANGE: how far each control reaches.";
            else if (tab == 1) tooltip->text = e.pos.y < kTabs + kPages ? "Click < or > to change page." : help[page];
            else if (tab == 2) {
                tooltip->text = "The panel switch (or its CV) sets the range for everything that inherits.\n"
                                "Click a group or a parameter to fix it at CLASS, CONT or ELEC. A parameter overrides its group.";
                const int p = rangedAt(e.pos.x, e.pos.y, w);
                if (module && p >= 0 && e.pos.y < box.size.y - 13.f) {
                    const float r = module->effectiveRange(p);
                    tooltip->text = std::string(strings::rangeSpec(p).name) + ", " + Strings::rangeText(r) + ": " +
                                    strings::describe(p, strings::rangeLow(p, r)) + "  to  " + strings::describe(p, strings::rangeHigh(p, r));
                }
            }
            else tooltip->text = "Nut left, bridge right; A string on top. Dot: stopping finger (at the nut: open string).\n"
                                 "Red: bow contact, height = force on that string. Curves: string motion, to one scale.\n"
                                 "Right: the hair across the bridge curve. slips/period is counted in the friction model\n"
                                 "(1 = ordinary tone; more towards the bridge as the tone splits into partials).";
        }
        OpaqueWidget::onHover(e);
    }

    static void text(NVGcontext* vg, float x, float y, float size, const char* value) {
        nvgFontSize(vg, size);
        nvgText(vg, x, y, value, nullptr);
    }
    static void line(NVGcontext* vg, float x1, float y1, float x2, float y2, float width) {
        nvgBeginPath(vg);
        nvgMoveTo(vg, x1, y1);
        nvgLineTo(vg, x2, y2);
        nvgStrokeWidth(vg, width);
        nvgStroke(vg);
    }
    static void dot(NVGcontext* vg, float x, float y, float r) { nvgBeginPath(vg); nvgCircle(vg, x, y, r); nvgFill(vg); }
    static const char* noteName(float hz, char* buf, size_t n) {
        static const char* names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
        if (!(hz > 0.f)) { std::snprintf(buf, n, "-"); return buf; }
        const double midi = 69. + 12. * std::log2(hz / 440.);
        const int m = (int)std::lround(midi);
        std::snprintf(buf, n, "%s%d %+dc", names[((m % 12) + 12) % 12], m / 12 - 1, (int)std::lround((midi - m) * 100.));
        return buf;
    }

    void drawString(NVGcontext* vg) {
        const StringsSnapshot& s = shown;
        const float w = box.size.x, h = box.size.y;
        const NVGcolor ink = nvgRGB(25, 30, 35), red = nvgRGB(190, 45, 50), grey = nvgRGB(160, 160, 150), teal = nvgRGB(40, 110, 118);
        char buf[112], note[32];
        nvgFillColor(vg, ink);
        nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
        const float ref = s.intendedHz > 0.f ? s.intendedHz : s.pitchHz;
        const float off = s.intendedHz > 0.f && s.pitchHz > 0.f ? 1200.f * std::log2(s.pitchHz / s.intendedHz) : 0.f;
        if (std::fabs(off) >= .5f) std::snprintf(buf, sizeof buf, "%s  %.2f Hz  play %+.1fc%s", noteName(ref, note, sizeof note), ref, off, s.pitchClamped ? " (limit)" : "");
        else std::snprintf(buf, sizeof buf, "%s  %.2f Hz%s", noteName(ref, note, sizeof note), ref, s.pitchClamped ? " (limit)" : "");
        text(vg, 4.f, kTabs + 8.f, 9.5f, buf);
        nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
        if (s.bowOnString) std::snprintf(buf, sizeof buf, "slips/period %.1f", s.slipsPerPeriod);
        else std::snprintf(buf, sizeof buf, s.gate ? "bow landing" : "bow lifted");
        text(vg, w - 4.f, kTabs + 8.f, 9.5f, buf);

        // The strings, highest on top. One amplitude scale, so sympathetic motion is seen as it is.
        const float x0 = 16.f, x1 = w - 46.f, top = kTabs + 23.f, gap = (h - top - 22.f) / 3.f;
        float peak = 1e-7f;
        for (int i = 0; i < 4; ++i)
            for (float v : s.shape[i]) peak = std::max(peak, std::fabs(v));
        level[0] = std::max(level[0] * .97f, peak);
        const float k = .44f * gap / std::max(level[0], 1e-7f);
        static const char* names[] = {"C", "G", "D", "A"};
        for (int i = 0; i < 4; ++i) {
            const float y = top + (3 - i) * gap;
            const bool played = i == s.string, bowed = s.force[i] > 1e-3f;
            nvgFillColor(vg, played ? ink : grey);
            nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
            text(vg, 7.f, y, played ? 10.f : 8.5f, names[i]);
            // physical length: open strings use the whole line, a stopped string the part to the finger
            const float openHz = module ? (float)module->construction.openHz[i] : 100.f;
            const float ratio = s.open[i] || s.hz[i] <= 0.f ? 1.f : rack::clamp(openHz / s.hz[i], .03f, 1.f);
            const float xf = x1 - (x1 - x0) * ratio;
            nvgStrokeColor(vg, grey);
            line(vg, x0, y, x1, y, .6f);
            nvgStrokeColor(vg, bowed ? ink : teal);
            nvgBeginPath(vg);
            for (int j = 0; j < StringsSnapshot::kPoints; ++j) {
                const float x = x1 - (x1 - xf) * j / float(StringsSnapshot::kPoints - 1), yy = y - s.shape[i][j] * k;
                if (j == 0) nvgMoveTo(vg, x, yy); else nvgLineTo(vg, x, yy);
            }
            nvgStrokeWidth(vg, bowed ? 1.3f : .9f);
            nvgStroke(vg);
            nvgFillColor(vg, played ? ink : grey);
            dot(vg, xf, y, s.open[i] ? 1.6f : 2.6f);
            if (bowed) {
                const float bx = x1 - (x1 - x0) * rack::clamp(s.distance[i] / .69f, 0.f, 1.f), fh = 2.f + 8.f * std::sqrt(std::min(s.force[i], 10.f) / 10.f);
                nvgStrokeColor(vg, red);
                line(vg, bx, y - fh, bx, y + fh, 2.4f);
            }
        }
        nvgStrokeColor(vg, ink);
        line(vg, x1 + 1.f, top - 5.f, x1 + 1.f, top + 3.f * gap + 5.f, 1.6f);

        // The bow across the bridge curve (looking from the bridge): string dots and the line of hair.
        const float cx = w - 22.f, cy = top + 1.75f * gap, R = 17.f, step = .3455f;
        for (int i = 0; i < 4; ++i) {
            const float th = (i - 1.5f) * step;
            nvgFillColor(vg, s.force[i] > 1e-3f ? red : grey);
            dot(vg, cx + R * std::sin(th), cy - R * std::cos(th), s.force[i] > 1e-3f ? 2.3f : 1.7f);
        }
        const float th = (rack::clamp(s.inclination, -1.f, 4.f) - 1.5f) * step, lift = s.bowOnString ? 2.4f : 7.f;
        const float px = cx + (R + lift) * std::sin(th), py = cy - (R + lift) * std::cos(th), hx = 13.f * std::cos(th), hy = 13.f * std::sin(th);
        nvgStrokeColor(vg, s.bowOnString ? red : grey);
        line(vg, px - hx, py - hy, px + hx, py + hy, 1.6f);
        const float arrow = rack::clamp(s.velocity / .4f, -1.f, 1.f) * 13.f;
        if (std::fabs(arrow) > .6f) {
            const float ay = top + 3.f * gap + 1.f;
            nvgStrokeColor(vg, red);
            nvgFillColor(vg, red);
            line(vg, cx, ay, cx + arrow, ay, 1.4f);
            const float d = arrow > 0.f ? 1.f : -1.f;
            nvgBeginPath(vg);
            nvgMoveTo(vg, cx + arrow + 3.f * d, ay);
            nvgLineTo(vg, cx + arrow - 1.5f * d, ay - 2.6f);
            nvgLineTo(vg, cx + arrow - 1.5f * d, ay + 2.6f);
            nvgClosePath(vg);
            nvgFill(vg);
        }

        nvgFillColor(vg, ink);
        nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
        std::snprintf(buf, sizeof buf, "F %.2f N%s  v %+.3f%s  %.0f mm%s (beta %.3f)%s", s.totalForce, s.replaced[0] ? "*" : "", s.velocity, s.replaced[1] ? "*" : "",
                      1000.f * s.distance[s.string], s.replaced[2] ? "*" : "", s.beta, s.distanceLimited ? " limit" : "");
        text(vg, 4.f, h - 7.f, 8.f, buf);
        nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
        text(vg, w - 4.f, h - 7.f, 8.f, Strings::rangeText(s.range).c_str());
        if (s.finiteBow) {
            const float tx0 = x0, tx1 = x1, ty = h - 15.f, tx = tx0 + (tx1 - tx0) * (s.bowLength > 0.f ? s.travel / s.bowLength : .5f);
            nvgStrokeColor(vg, grey);
            line(vg, tx0, ty, tx1, ty, 1.2f);
            nvgStrokeColor(vg, red);
            line(vg, tx, ty - 3.f, tx, ty + 3.f, 1.8f);
        }
    }

    void drawAdvanced(NVGcontext* vg) {
        const float w = box.size.x, h = box.size.y;
        nvgBeginPath(vg);
        nvgRect(vg, 0.f, kTabs, w, kPages);
        nvgFillColor(vg, nvgRGB(113, 143, 143));
        nvgFill(vg);
        nvgFillColor(vg, nvgRGB(255, 255, 255));
        nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
        char title[64];
        std::snprintf(title, sizeof title, "%s  (%d/%d)", pageName(page), page + 1, kPageCount);
        text(vg, w * .5f, kTabs + kPages * .5f, 9.5f, title);
        text(vg, w * .08f, kTabs + kPages * .5f, 11.f, "<");
        text(vg, w * .92f, kTabs + kPages * .5f, 11.f, ">");
        for (int r = 0; module && r < kRows; ++r) {
            const Row row = rowAt(page, r);
            if (row.param < 0 || !row.toggle) continue;
            const float y = kTabs + kPages + r * kRow;
            nvgBeginPath(vg);
            nvgRect(vg, 2.f, y, w - 4.f, kRow - 1.f);
            nvgFillColor(vg, nvgRGB(236, 233, 220));
            nvgFill(vg);
            nvgFillColor(vg, nvgRGB(25, 30, 35));
            nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
            text(vg, 6.f, y + kRow * .5f, 9.5f, row.label);
            nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
            text(vg, w - 8.f, y + kRow * .5f, 9.5f, (module->getParamQuantity(row.param)->getDisplayValueString() + "  >").c_str());
        }
        static const char* foot[kPageCount] = {"Infinite, 8 mm, 35%, Execution only", "Modulate for all", "Auto, Standard, natural, real curve", "Cents from standard; type D3+14",
                                               "Automatic, x1, 50%, clean", "Automatic, 250 ms, 350 ms, 30%", "100% = full knob travel at 5 V", "100% = full knob travel at 10 V",
                                               "100% = full knob travel at 10 V", "x1 mobility, 100%"};        nvgFillColor(vg, nvgRGB(25, 30, 35));
        nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
        text(vg, 5.f, h - 9.f, 8.5f, foot[page]);
        nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
        text(vg, w - 5.f, h - 9.f, 10.f, "RESET");
    }

    void drawRanges(NVGcontext* vg) {
        const float w = box.size.x, h = box.size.y, half = w * .5f;
        const NVGcolor ink = nvgRGB(25, 30, 35), grey = nvgRGB(150, 150, 142), red = nvgRGB(190, 45, 50);
        const char* heads[] = {"PERFORMANCE", "INSTRUMENT"};
        for (int g = 0; g < 2; ++g) {
            const int param = g ? Strings::INSTRUMENT_RANGE_PARAM : Strings::PERFORMANCE_RANGE_PARAM;
            const int fixed = module ? module->overrideOf(param) : -1;
            nvgBeginPath(vg);
            nvgRect(vg, g * half + 1.5f, kGroupY, half - 3.f, kGroupH - 1.f);
            nvgFillColor(vg, fixed >= 0 ? nvgRGB(236, 214, 205) : nvgRGB(222, 228, 224));
            nvgFill(vg);
            nvgFillColor(vg, ink);
            nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
            text(vg, g * half + 4.f, kGroupY + kGroupH * .47f, 8.f, heads[g]);
            nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
            nvgFillColor(vg, fixed >= 0 ? red : ink);
            const std::string value = fixed >= 0 ? Strings::rangeName((float)fixed) : module ? "= " + Strings::rangeText(module->shownMaster.load()) : "inherit";
            text(vg, (g + 1) * half - 4.f, kGroupY + kGroupH * .47f, 8.f, value.c_str());
        }
        static const char* brief[strings::kRangedCount] = {"Force", "Velocity", "Position", "Inclination", "Humanization", "Vibrato depth", "Vibrato rate",
                                                           "Hair width", "Intonation", "Portamento", "Stiffness", "Damping", "Body size", "Resonance", "Rosin",
                                                           "Coupling", "Sympathetic", "Bridge curve"};
        for (int p = 0; module && p < strings::kRangedCount; ++p) {
            const int g = p < strings::kPerformanceCount ? 0 : 1, r = g ? p - strings::kPerformanceCount : p;
            const float y = kListY + (r + .5f) * kListRow;
            const int fixed = module->overrideOf(Strings::OVERRIDE_PARAM + p);
            nvgFillColor(vg, ink);
            nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
            text(vg, g * half + 5.f, y, 7.8f, brief[p]);
            nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
            nvgFillColor(vg, fixed >= 0 ? red : grey);
            text(vg, (g + 1) * half - 5.f, y, 7.8f, fixed >= 0 ? Strings::rangeName((float)fixed) : Strings::rangeText(module->effectiveRange(p)).c_str());
        }
        nvgStrokeColor(vg, nvgRGB(200, 198, 186));
        line(vg, half, kGroupY, half, h - 14.f, .8f);
        nvgFillColor(vg, ink);
        nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
        text(vg, 5.f, h - 6.5f, 7.8f, "grey inherits, red is fixed");
        nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
        text(vg, w - 5.f, h - 6.5f, 8.8f, "ALL TO INHERIT");
    }

    void draw(const DrawArgs& args) override {
        NVGcontext* vg = args.vg;
        nvgSave(vg);
        nvgScissor(vg, 0.f, 0.f, box.size.x, box.size.y);
        nvgBeginPath(vg);
        nvgRect(vg, 0.f, 0.f, box.size.x, box.size.y);
        nvgFillColor(vg, nvgRGB(251, 248, 236));
        nvgFill(vg);
        nvgFontFaceId(vg, APP->window->uiFont->handle);
        const char* names[] = {"STRING", "ADV", "RANGE"};
        nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
        for (int i = 0; i < 3; ++i) {
            const float x = box.size.x * i / 3.f;
            nvgBeginPath(vg);
            nvgRect(vg, x, 0.f, box.size.x / 3.f, kTabs);
            nvgFillColor(vg, tab == i ? nvgRGB(40, 78, 85) : nvgRGB(222, 222, 211));
            nvgFill(vg);
            nvgFillColor(vg, tab == i ? nvgRGB(255, 255, 255) : nvgRGB(25, 30, 35));
            text(vg, x + box.size.x / 6.f, kTabs * .5f, 10.f, names[i]);
        }
        if (tab == 1) drawAdvanced(vg);
        else if (tab == 2) drawRanges(vg);
        else if (module) drawString(vg);
        else {
            nvgFillColor(vg, nvgRGB(25, 30, 35));
            text(vg, box.size.x * .5f, box.size.y * .55f, 11.f, "bowed cello, four strings");
        }
        nvgRestore(vg);
        OpaqueWidget::draw(args);
    }
};
