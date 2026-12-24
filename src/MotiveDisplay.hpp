#pragma once

#include "motive_engraving.hpp"

#include <cstdio>
#include <limits>
#include <utility>
#include <vector>

struct MotiveDisplay : rack::widget::OpaqueWidget {
    MotiveSnapshot* snapshot = nullptr;
    MotiveScreen screen = MotiveScreen::Compose;
    std::uint64_t screenRevision = 0;
    rack::ui::Tooltip* tooltip = nullptr;
    Motive* module = nullptr;
    int advancedPage = 0;
    std::array<rack::ui::Slider*, 20> sliders{};

    static int parameter(int page, int row) {
        if (page == 3)
            return row == 0 ? Motive::METRIC_ATTACHMENT_PARAM : Motive::SPACE_PARAM;
        return Motive::GATE_SEPARATION_PARAM + page * 6 + row;
    }

    void configureAdvanced(Motive* owner) {
        module = owner;
        if (!module) return;
        for (int page = 0; page < 4; ++page) {
            const int rows = page == 3 ? 2 : 6;
            for (int row = 0; row < rows; ++row) {
                auto* slider = new rack::ui::Slider;
                slider->box.pos = rack::math::Vec(2.f, 44.f + row * 19.f);
                slider->box.size = rack::math::Vec(box.size.x - 4.f, 18.f);
                slider->quantity = module->getParamQuantity(parameter(page, row));
                slider->hide();
                sliders[page * 6 + row] = slider;
                addChild(slider);
            }
        }
    }

    static const char* presetName(int page, int preset) {
        static const char* instrument[] = {"Modular Fast", "Modular General", "Modular Slow",
                                           "MIDI Velocity", "MIDI Continuous"};
        static const char* character[] = {"Balanced", "Lyrical", "Restrained", "Assertive",
                                          "Detached", "Mercurial"};
        return page == 0 ? instrument[preset] : character[preset];
    }

    static float presetValue(int page, int preset, int row) {
        static const float instrument[][6] = {
            {.75f, 5.f, 0.f, 70.f, 1.f, 1.f}, {1.f, 10.f, 0.f, 70.f, 1.f, 1.f},
            {1.5f, 40.f, 0.f, 70.f, 1.f, 1.f}, {.85f, 3.f, 1.f, 72.f, 1.1f, 1.f},
            {.75f, 3.f, 1.f, 70.f, .7f, 1.f}
        };
        static const float character[][6] = {
            {.6f, 1.f, 1.f, 1.f, .75f, 1.f}, {.9f, .65f, .7f, .7f, .9f, 1.f},
            {.65f, .45f, .5f, .5f, .9f, .8f}, {.45f, 1.5f, 1.5f, 1.4f, .7f, 1.3f},
            {.2f, 1.f, 1.2f, 1.2f, .75f, 1.f}, {.45f, 1.35f, 1.3f, 1.8f, .35f, 1.3f}
        };
        return page == 0 ? instrument[preset][row] : character[preset][row];
    }

    int currentPreset() const {
        if (!module || advancedPage == 1 || advancedPage == 3) return -1;
        int count = advancedPage == 0 ? 5 : 6;
        for (int preset = 0; preset < count; ++preset) {
            bool matches = true;
            const int rows = advancedPage == 3 ? 2 : 6;
            for (int row = 0; row < rows; ++row)
                matches &= std::abs(module->getParamQuantity(parameter(advancedPage, row))->getValue() -
                                    presetValue(advancedPage, preset, row)) < 1e-4f;
            if (matches) return preset;
        }
        return -1;
    }

    void applyPreset(int preset) {
        if (!module) return;
        for (int row = 0; row < 6; ++row)
            module->getParamQuantity(parameter(advancedPage, row))->setValue(
                presetValue(advancedPage, preset, row));
    }

    struct LayoutNote {
        double onset, span;
        int degree, group;
    };
    std::vector<LayoutNote> layoutNotes;
    motive::ExpressionPlan layoutExpression;
    motive::PerformancePlan layoutInterpretation;
    motive::MotivePlan layoutPlan;
    motive::WrittenTimeline layoutWritten;
    rack::math::Vec layoutSize;
    double layoutLength = 0.;
    int layoutMode = -1;
    bool layoutStraight = false;
    motive::engraving::Layout engraving;

    ~MotiveDisplay() override {
        if (tooltip)
            tooltip->requestDelete();
    }

    const motive::Score& score() const {
        if (screen == MotiveScreen::Compose)
            return snapshot->preview;
        if (screen == MotiveScreen::Base)
            return snapshot->base;
        return snapshot->performance;
    }

    void step() override {
        if (snapshot && screenRevision != snapshot->screenRevision) {
            screen = snapshot->suggestedScreen;
            screenRevision = snapshot->screenRevision;
        }
        for (int i = 0; i < int(sliders.size()); ++i)
            if (sliders[i])
                sliders[i]->setVisible(screen == MotiveScreen::Advanced && i / 6 == advancedPage);
        OpaqueWidget::step();
    }

    void onButton(const ButtonEvent& e) override {
        if (e.button == GLFW_MOUSE_BUTTON_LEFT && e.action == GLFW_PRESS &&
            e.pos.y >= 0.f && e.pos.y < 24.f && e.pos.x >= 0.f && e.pos.x < box.size.x) {
            const MotiveScreen screens[] = {MotiveScreen::Compose, MotiveScreen::Play,
                                            MotiveScreen::Base, MotiveScreen::Advanced};
            screen = screens[std::min(3, int(e.pos.x / (box.size.x / 4.f)))];
            e.consume(this);
            return;
        }
        if (screen == MotiveScreen::Advanced && e.button == GLFW_MOUSE_BUTTON_LEFT &&
            e.action == GLFW_PRESS && e.pos.x >= 0.f && e.pos.x < box.size.x) {
            if (e.pos.y >= 24.f && e.pos.y < 44.f) {
                advancedPage = std::min(3, int(e.pos.x / (box.size.x / 4.f)));
                e.consume(this);
                return;
            }
            if (module && e.pos.y >= box.size.y - 19.f && e.pos.y < box.size.y) {
                if (e.pos.x >= box.size.x * .75f) {
                    for (int row = 0; row < (advancedPage == 3 ? 2 : 6); ++row)
                        module->getParamQuantity(parameter(advancedPage, row))->reset();
                }
                else if (advancedPage != 1) {
                    int count = advancedPage == 0 ? 5 : 6;
                    applyPreset((currentPreset() + 1) % count);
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
        tooltip->text = "Click NEXT, PLAY or CURRENT to select a score; ADV opens settings.\n"
                        "Knob changes select NEXT; COMMIT selects PLAY.\n"
                        "Hover a note for its exact timing.";
        APP->scene->addChild(tooltip);
    }

    void onLeave(const LeaveEvent& e) override {
        if (tooltip) {
            tooltip->requestDelete();
            tooltip = nullptr;
        }
        OpaqueWidget::onLeave(e);
    }

    void ensureLayout(const motive::Score& s) {
        bool straight = s.settings.complexity < -3.;
        bool unchanged = layoutLength == s.length && layoutMode == s.mode &&
                         layoutStraight == straight && layoutWritten == s.written && layoutPlan == s.plan &&
                         layoutExpression == s.expression && layoutInterpretation == s.interpretation &&
                         layoutSize.x == box.size.x && layoutSize.y == box.size.y &&
                         layoutNotes.size() == std::size_t(s.count);
        for (int i = 0; unchanged && i < s.count; ++i) {
            const auto& a = layoutNotes[i];
            const auto& b = s.events[i];
            unchanged = a.onset == b.onset && a.span == b.span &&
                        a.degree == b.degree && a.group == b.group;
        }
        if (unchanged)
            return;
        motive::engraving::Layout next = motive::engraving::layout(s, box.size.x, box.size.y);
        layoutNotes.clear();
        layoutNotes.reserve(s.count);
        for (int i = 0; i < s.count; ++i)
            layoutNotes.push_back({s.events[i].onset, s.events[i].span, s.events[i].degree, s.events[i].group});
        layoutLength = s.length;
        layoutMode = s.mode;
        layoutStraight = straight;
        layoutWritten = s.written;
        layoutPlan = s.plan;
        layoutExpression = s.expression;
        layoutInterpretation = s.interpretation;
        layoutSize = box.size;
        engraving = std::move(next);
    }

    int highlightedGlyph() const {
        if (!snapshot || screen != MotiveScreen::Play || !snapshot->playing || !snapshot->gate)
            return -1;
        return engraving.activeGlyph(snapshot->activeEvent, snapshot->scorePosition);
    }

    void onHover(const HoverEvent& e) override {
        if (tooltip && e.pos.y < 24.f) {
            tooltip->text = "NEXT: upcoming motive, previewed and edited by the knobs.\n"
                            "PLAY: actual performance and playhead.\n"
                            "CURRENT: committed motive played and varied, before Variation.\n"
                            "ADV: instrument, expression and character settings.\n"
                            "COMMIT makes NEXT current and composes a new NEXT.\n"
                            "Knob changes select NEXT; COMMIT selects PLAY.";
        }
        else if (tooltip && screen == MotiveScreen::Advanced) {
            tooltip->text = "Drag a slider to change its value. Double-click to reset it.\n"
                            "Click the preset name to cycle presets, or RESET to reset the page.";
        }
        else if (tooltip && snapshot && score().count > 0) {
            ensureLayout(score());
            int nearest = -1;
            float distance = std::numeric_limits<float>::max();
            for (int i = 0; i < int(engraving.glyphs.size()); ++i) {
                const auto& glyph = engraving.glyphs[i];
                float dx = e.pos.x - glyph.x, dy = e.pos.y - glyph.y;
                float d = dx * dx + dy * dy;
                if (d < distance) { distance = d; nearest = i; }
            }
            if (nearest < 0) {
                tooltip->text = "No notation symbols are available for this score.";
                OpaqueWidget::onHover(e);
                return;
            }
            const auto& s = score();
            const auto& glyph = engraving.glyphs[nearest];
            const char* proportional = glyph.proportional ?
                "\nDrawn proportionally: this exact duration has no conventional spelling." : "";
            char text[400];
            if (glyph.rest) {
                const auto& rest = s.written.events[glyph.written];
                std::snprintf(text, sizeof(text), "Rest: onset %d/%d beats; duration %d/%d beats%s",
                              rest.onset.numerator(), rest.onset.denominator(),
                              rest.duration.numerator(), rest.duration.denominator(), proportional);
                tooltip->text = text;
                OpaqueWidget::onHover(e);
                return;
            }
            const auto& note = s.events[glyph.event];
            int harmonic = 8 + (s.mode + note.degree -
                8 * motive::notation::octaveOf(s.mode + note.degree));
            int octave = motive::notation::octaveOf(s.mode + note.degree);
            if (glyph.written >= 0) {
                const auto& written = s.written.events[glyph.written];
                std::snprintf(text, sizeof(text),
                              "Note %d: onset %d/%d beats; written duration %d/%d beats\n"
                              "Interval to next attack/end %.6g beats; harmonic %d, octave %+d%s",
                              glyph.event + 1, written.onset.numerator(), written.onset.denominator(),
                              written.duration.numerator(), written.duration.denominator(),
                              note.span, harmonic, octave, proportional);
            }
            else {
                std::snprintf(text, sizeof(text),
                              "Note %d: onset %.6g beats; written duration %.6g beats\n"
                              "Interval to next attack/end %.6g beats; harmonic %d, octave %+d%s",
                              glyph.event + 1, note.onset, note.duration, note.span, harmonic, octave,
                              proportional);
            }
            tooltip->text = text;
        }
        OpaqueWidget::onHover(e);
    }

    static void line(NVGcontext* vg, float x1, float y1, float x2, float y2, float width = 1.f) {
        nvgBeginPath(vg);
        nvgMoveTo(vg, x1, y1);
        nvgLineTo(vg, x2, y2);
        nvgStrokeWidth(vg, width);
        nvgStroke(vg);
    }

    static void text(NVGcontext* vg, float x, float y, float size, const char* value) {
        nvgFontSize(vg, size);
        nvgText(vg, x, y, value, nullptr);
    }

    void drawEngraving(NVGcontext* vg) {
        int highlighted = highlightedGlyph();
        nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
        for (const auto& p : engraving.primitives) {
            bool active = p.noteGlyph >= 0 && p.noteGlyph == highlighted;
            if (active) {
                nvgFillColor(vg, nvgRGB(190, 45, 50));
                nvgStrokeColor(vg, nvgRGB(190, 45, 50));
            }
            if (p.shape == motive::engraving::Shape::Text)
                text(vg, p.x1, p.y1, p.width, p.text.c_str());
            else {
                nvgBeginPath(vg);
                if (p.shape == motive::engraving::Shape::Ellipse) {
                    nvgSave(vg);
                    nvgTranslate(vg, p.x1, p.y1);
                    if (p.noteGlyph >= 0) nvgRotate(vg, -.3f);
                    nvgEllipse(vg, 0.f, 0.f, p.x2, p.y2);
                    if (p.filled) nvgFill(vg);
                    else { nvgStrokeWidth(vg, p.width); nvgStroke(vg); }
                    nvgRestore(vg);
                }
                else {
                    nvgMoveTo(vg, p.x1, p.y1);
                    if (p.shape == motive::engraving::Shape::Curve)
                        nvgBezierTo(vg, p.c1x, p.c1y, p.c2x, p.c2y, p.x2, p.y2);
                    else
                        nvgLineTo(vg, p.x2, p.y2);
                    nvgStrokeWidth(vg, p.width);
                    nvgStroke(vg);
                }
            }
            if (active) {
                nvgFillColor(vg, nvgRGB(25, 30, 35));
                nvgStrokeColor(vg, nvgRGB(25, 30, 35));
            }
        }
        nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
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
        const char* names[] = {"NEXT", "PLAY", "CURRENT", "ADV"};
        const MotiveScreen screens[] = {MotiveScreen::Compose, MotiveScreen::Play,
                                        MotiveScreen::Base, MotiveScreen::Advanced};
        nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
        for (int i = 0; i < 4; ++i) {
            float x = box.size.x * i / 4.f;
            nvgBeginPath(vg);
            nvgRect(vg, x, 0.f, box.size.x / 4.f, 24.f);
            bool selected = screen == screens[i];
            nvgFillColor(vg, selected ? nvgRGB(40, 78, 85) : nvgRGB(222, 222, 211));
            nvgFill(vg);
            nvgFillColor(vg, selected ? nvgRGB(255, 255, 255) : nvgRGB(25, 30, 35));
            text(vg, x + box.size.x / 8.f, 12.f, 10.f, names[i]);
        }
        if (screen == MotiveScreen::Advanced) {
            const char* pages[] = {"Instrument", "Expression", "Character", "Rhythm"};
            for (int i = 0; i < 4; ++i) {
                float x = box.size.x * i / 4.f;
                nvgBeginPath(vg);
                nvgRect(vg, x, 24.f, box.size.x / 4.f, 20.f);
                nvgFillColor(vg, i == advancedPage ? nvgRGB(113, 143, 143) : nvgRGB(222, 222, 211));
                nvgFill(vg);
                nvgFillColor(vg, nvgRGB(25, 30, 35));
                text(vg, x + box.size.x / 8.f, 34.f, 9.f, pages[i]);
            }
            nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
            nvgFillColor(vg, nvgRGB(25, 30, 35));
            int preset = currentPreset();
            char label[80];
            std::snprintf(label, sizeof(label), "Preset: %s  >",
                          advancedPage == 1 ? "Expression" : advancedPage == 3 ? "Rhythm" :
                          preset < 0 ? "Custom" :
                          presetName(advancedPage, preset));
            text(vg, 5.f, box.size.y - 9.f, 10.f, label);
            nvgTextAlign(vg, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
            text(vg, box.size.x - 5.f, box.size.y - 9.f, 10.f, "RESET");
            nvgRestore(vg);
            OpaqueWidget::draw(args);
            return;
        }
        nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
        nvgFillColor(vg, nvgRGB(25, 30, 35));
        nvgStrokeColor(vg, nvgRGB(25, 30, 35));
        if (!snapshot || score().count == 0) {
            text(vg, 12.f, 44.f, 12.f, screen == MotiveScreen::Compose ? "Preparing preview..." : "Commit a motive");
            nvgRestore(vg);
            return;
        }
        const auto& s = score();
        ensureLayout(s);
        char heading[120];
        std::snprintf(heading, sizeof(heading), "%s", motive::engraving::heading(s).c_str());
        if (engraving.unrenderable) {
            const std::size_t used = std::strlen(heading);
            std::snprintf(heading + used, sizeof(heading) - used, " \xC2\xB7 %d proportional",
                          engraving.unrenderable);
        }
        text(vg, 10.f, 36.f, 10.f, heading);
        if (screen == MotiveScreen::Play && snapshot->playing) {
            int system = engraving.systemAt(snapshot->position);
            const auto& sys = engraving.systems[system];
            float x = engraving.xAt(snapshot->position, system);
            nvgStrokeColor(vg, nvgRGBA(205, 45, 50, 165));
            line(vg, x, sys.rowTop, x, sys.rowBottom, .12f * engraving.metrics.spatium);
            nvgStrokeColor(vg, nvgRGB(25, 30, 35));
        }
        drawEngraving(vg);
        nvgRestore(vg);
        OpaqueWidget::draw(args);
    }
};
