// Representative listening and score material for Motive. Compiles against any source tree that
// provides the R5c/R6 Engine API (build it once with -I<R5c src> and once with -I<R6 src> to make
// matched-seed comparisons). Writes a text listing, SVG score sheets and 48 kHz mono WAV files.
#include "motive.hpp"
#include "motive_engraving.hpp"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace motive;
using namespace motive::engraving;

namespace {

std::string root;

std::string path(const std::string& name) { return root + "/" + name; }

std::string ratio(const RationalBeat& r) {
    std::ostringstream s;
    s << r.numerator();
    if (r.denominator() != 1) s << '/' << r.denominator();
    return s.str();
}

std::string harmonic(int mode, int degree) {
    const int k = mode + degree;
    const int octave = k >= 0 ? k / 8 : -((-k + 7) / 8);
    std::ostringstream s;
    s << 'h' << 8 + k - 8 * octave;
    if (octave > 0) s << std::string(octave, '\'');
    if (octave < 0) s << std::string(-octave, ',');
    return s.str();
}

struct Wav {
    std::vector<float> samples;
    void silence(double seconds) { samples.resize(samples.size() + std::size_t(seconds * 48000.), 0.f); }
    void write(const std::string& name) const {
        std::ofstream f(path(name), std::ios::binary);
        const std::uint32_t data = std::uint32_t(samples.size() * 2), rate = 48000, bytes = rate * 2;
        const std::uint16_t pcm = 1, channels = 1, align = 2, bits = 16;
        const std::uint32_t chunk = 36 + data, fmt = 16;
        f.write("RIFF", 4); f.write((const char*)&chunk, 4); f.write("WAVEfmt ", 8);
        f.write((const char*)&fmt, 4); f.write((const char*)&pcm, 2); f.write((const char*)&channels, 2);
        f.write((const char*)&rate, 4); f.write((const char*)&bytes, 4); f.write((const char*)&align, 2);
        f.write((const char*)&bits, 2); f.write("data", 4); f.write((const char*)&data, 4);
        for (float x : samples) {
            const std::int16_t v = std::int16_t(std::max(-1.f, std::min(1.f, x)) * 32000.f);
            f.write((const char*)&v, 2);
        }
    }
};

struct Voice {
    double phase = 0., env = 0.;
    float sample(double pitch, bool gate, double level) {
        const double frequency = 261.6256 * std::pow(2., pitch);
        phase += frequency / 48000.;
        phase -= std::floor(phase);
        const double target = gate ? level : 0.;
        env += (target - env) * (gate ? .0052 : .00052);
        double wave = 0., weight = 1.;
        for (int n = 1; n <= 6; ++n, weight *= .72)
            wave += weight * std::sin(2. * M_PI * n * phase) / n;
        return float(.32 * env * wave);
    }
};

// Plays the engine's current performance exactly as the Rack module would (GATE, PITCH, DYN, VEL).
void play(Engine& engine, Wav& wav, double variation, double bpm) {
    engine.start(variation, bpm);
    Voice voice;
    double velocity = engine.velocity;
    for (int guard = 0; guard < 48000 * 60; ++guard) {
        if (engine.noteOn) velocity = engine.velocity;
        const double level = (.18 + .82 * velocity / 10.) * std::max(.35, std::min(1.6, engine.dynamics / 5.));
        wav.samples.push_back(voice.sample(engine.pitch, engine.gate, level));
        if (!engine.playing && guard > 10) break;
        engine.advance(bpm, 48000.);
    }
    for (int i = 0; i < 48000 / 4; ++i) wav.samples.push_back(voice.sample(engine.pitch, false, 0.));
}

// The pitch succession alone: equal durations, equal loudness, no articulation.
void isochronous(const Score& s, Wav& wav) {
    Voice voice;
    for (int i = 0; i < s.count; ++i) {
        const double pitch = modePitch(s.mode, s.events[i].degree);
        for (int k = 0; k < 13200; ++k) wav.samples.push_back(voice.sample(pitch, k < 11000, .8));
    }
    wav.silence(.4);
}

const char* emphasisName(Emphasis e) {
    switch (e) {
    case Emphasis::Light: return "light";
    case Emphasis::Accent: return ">";
    case Emphasis::Strong: return ">>";
    case Emphasis::Marcato: return "^";
    case Emphasis::Withdrawal: return "(w)";
    default: return "";
    }
}

const char* articulationName(Articulation a) {
    switch (a) {
    case Articulation::Rearticulated: return "reart";
    case Articulation::Portato: return "portato";
    case Articulation::Staccato: return "stacc";
    default: return "legato";
    }
}

void listing(std::ostream& out, const Score& s) {
    out << "  attacks " << s.count << ", written events " << s.written.count << ", mode " << s.mode
        << ", length " << s.length << " beats\n";
    out << "  pitches:   ";
    for (int i = 0; i < s.count; ++i) out << harmonic(s.mode, s.events[i].degree) << ' ';
    out << "\n  degrees:   ";
    for (int i = 0; i < s.count; ++i) out << s.events[i].degree << ' ';
    out << "\n  intervals: ";
    for (int i = 1; i < s.count; ++i) out << s.events[i].degree - s.events[i - 1].degree << ' ';
    out << "\n  rhythm:    ";
    for (int i = 0; i < s.written.count; ++i) {
        const auto& w = s.written.events[i];
        if (w.kind == WrittenEventKind::Rest) out << "r" << ratio(w.duration) << ' ';
        else out << ratio(w.duration) << ' ';
        if (i + 1 < s.written.count && s.written.events[i + 1].gesture != w.gesture &&
            s.written.events[i + 1].kind == WrittenEventKind::Note)
            out << "| ";
    }
    out << "\n  onsets:    ";
    for (int i = 0; i < s.count; ++i)
        out << ratio(s.written.events[s.written.attackToWritten[i]].onset) << ' ';
    out << "\n  marks:     ";
    for (int i = 0; i < s.count; ++i) {
        const char* e = emphasisName(s.expression.accents[i].emphasis);
        out << (*e ? e : ".") << '/' << articulationName(s.interpretation.events[i].articulation) << ' ';
    }
    out << "\n  skeleton:  ";
    for (int k = 0; k < s.plan.skeletonCount; ++k)
        out << s.plan.skeleton[k].attack << ':' << harmonic(s.mode, s.events[s.plan.skeleton[k].attack].degree)
            << '(' << int(s.plan.skeleton[k].function) << ") ";
    out << "\n";
}

void primitives(std::ostream& f, const Layout& l) {
    for (const auto& p : l.primitives) {
        const char* color = "#191e23";
        if (p.shape == Shape::Line)
            f << "<line x1=\"" << p.x1 << "\" y1=\"" << p.y1 << "\" x2=\"" << p.x2 << "\" y2=\"" << p.y2
              << "\" stroke=\"" << color << "\" stroke-width=\"" << p.width << "\"/>\n";
        else if (p.shape == Shape::Curve)
            f << "<path d=\"M " << p.x1 << " " << p.y1 << " C " << p.c1x << " " << p.c1y << " "
              << p.c2x << " " << p.c2y << " " << p.x2 << " " << p.y2
              << "\" fill=\"none\" stroke=\"" << color << "\" stroke-width=\"" << p.width << "\"/>\n";
        else if (p.shape == Shape::Ellipse) {
            f << "<ellipse cx=\"" << p.x1 << "\" cy=\"" << p.y1 << "\" rx=\"" << p.x2 << "\" ry=\"" << p.y2 << "\"";
            if (p.noteGlyph >= 0) f << " transform=\"rotate(-17.1887 " << p.x1 << " " << p.y1 << ")\"";
            f << " fill=\"" << (p.filled ? color : "none") << "\" stroke=\"" << (p.filled ? "none" : color)
              << "\" stroke-width=\"" << p.width << "\"/>\n";
        }
        else
            f << "<text x=\"" << p.x1 << "\" y=\"" << p.y1 << "\" dominant-baseline=\"central\""
              << " text-anchor=\"middle\" font-family=\"sans-serif\" font-size=\"" << p.width
              << "\" fill=\"" << color << "\">" << p.text << "</text>\n";
    }
}

struct Panel { std::string title; Score score; };

void sheet(const std::string& name, const std::vector<Panel>& panels) {
    const float w = 284.5f, h = 177.6f, caption = 14.f, ph = h + caption;
    std::ofstream f(path(name));
    f << "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"" << w * 3 << "\" height=\"" << ph * panels.size() * 3
      << "\" viewBox=\"0 0 " << w << " " << ph * panels.size() << "\">\n<rect width=\"100%\" height=\"100%\" fill=\"white\"/>\n";
    for (std::size_t k = 0; k < panels.size(); ++k) {
        const float top = k * ph;
        f << "<text x=\"4\" y=\"" << top + 10.f << "\" font-family=\"sans-serif\" font-size=\"7\" fill=\"#284e55\">"
          << panels[k].title << "</text>\n<g transform=\"translate(0 " << top + caption << ")\">\n"
          << "<rect width=\"" << w << "\" height=\"" << h << "\" fill=\"#fbf8ec\" stroke=\"#c9c4b0\" stroke-width=\".4\"/>\n";
        primitives(f, layout(panels[k].score, w, h));
        f << "</g>\n";
    }
    f << "</svg>\n";
}

struct Case {
    const char* name;
    double length, density, complexity;
    int range, mode;
    double attachment, space;
};

const Case kCases[] = {
    {"01-default", 4., 0., 0., 8, 0, .6, .3},
    {"02-lyrical-sparse", 6., -5., -5., 10, 2, .6, .5},
    {"03-dense-simple", 4., 8., -8., 6, 0, 1., 0.},
    {"04-dense-complex", 4., 8., 8., 16, 4, .3, .3},
    {"05-sparse-complex", 8., -4., 9., 20, 6, .2, .6},
    {"06-complex-attached", 4., 2., 9., 12, 3, 1., .2},
    {"07-long-moderate", 12., 0., 2., 14, 5, .6, .3},
    {"08-minimum-density", 4., -10., 0., 8, 0, .6, .3},
    {"09-narrow-range", 4., 3., 0., 2, 1, .6, .3},
    {"10-wide-angular", 6., 0., 10., 32, 7, .4, .4},
    {"11-simple-short", 2., -2., -10., 5, 0, .8, .2},
    {"12-spacious", 8., 0., -2., 10, 3, .6, 1.},
};

}

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: motive-examples <existing output directory> [seeds=3]\n");
        return 2;
    }
    root = argv[1];
    const int seeds = argc > 2 ? std::atoi(argv[2]) : 3;
    std::ofstream text(path("examples.txt"));
    std::unique_ptr<Engine> engine(new Engine(1));
    for (const Case& c : kCases) {
        std::vector<Panel> panels;
        Wav performed, pitches;
        for (int seed = 1; seed <= seeds; ++seed) {
            Settings s;
            s.length = c.length; s.density = c.density; s.complexity = c.complexity;
            s.range = c.range; s.mode = c.mode;
            s.character.metricAttachment = c.attachment; s.character.space = c.space;
            engine.reset(new Engine(std::uint32_t(seed) * 2654435761u + 0x9E3779B9u));
            engine->reset(s);
            engine->commit(engine->base);
            text << c.name << " seed " << seed << " (L " << c.length << ", D " << c.density << ", C " << c.complexity
                 << ", R " << c.range << ", attach " << c.attachment << ", space " << c.space << ")\n";
            listing(text, engine->base);
            text << "\n";
            std::ostringstream title;
            title << c.name << " seed " << seed;
            panels.push_back({title.str(), engine->base});
            play(*engine, performed, 0., 96.);
            performed.silence(.5);
            isochronous(engine->base, pitches);
        }
        sheet(std::string(c.name) + ".svg", panels);
        performed.write(std::string(c.name) + ".wav");
        pitches.write(std::string(c.name) + "-pitch-only.wav");
    }
    // Variation families: one committed base per case family, performed across the Variation range.
    const double voltages[] = {-10., -5., 0., 5., 9., 10.};
    const int familyCases[] = {0, 3, 4, 6};
    for (int index : familyCases) {
        const Case& c = kCases[index];
        Settings s;
        s.length = c.length; s.density = c.density; s.complexity = c.complexity;
        s.range = c.range; s.mode = c.mode;
        s.character.metricAttachment = c.attachment; s.character.space = c.space;
        engine.reset(new Engine(4242u * 2654435761u + 0x9E3779B9u));
        engine->reset(s);
        engine->commit(engine->base);
        std::vector<Panel> panels;
        Wav wav;
        text << "family " << c.name << "\n";
        for (double v : voltages) {
            const double amount = (v + 10.) / 20.;
            play(*engine, wav, amount, 96.);
            wav.silence(.6);
            std::ostringstream title;
            title << c.name << " variation " << v << " V";
            panels.push_back({title.str(), engine->performance});
            text << " variation " << v << " V\n";
            listing(text, engine->performance);
        }
        text << "\n";
        sheet(std::string("family-") + c.name + ".svg", panels);
        wav.write(std::string("family-") + c.name + ".wav");
    }
    return 0;
}
