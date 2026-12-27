// R8.1 listening groups A-F (included after strings_diagnostics_r81.inc).
struct Script81 {
    std::string file, group, description;
    double seconds;
    int config;
    std::function<void(Voice&)> setup;
    std::function<void(double, Voice&)> control;
};

Sequence seqOf(std::initializer_list<SeqNote> l) { Sequence s; s.notes = l; return s; }

void listeningR81() {
    const double rate = 48000.;
    const double G2 = 98., A2 = 110., B2 = 123.47, C3 = 130.813, D3 = 146.83, E3 = 164.81, F3 = 174.61, Fs3 = 185.,
                 G3 = 196., A3 = 220., B3 = 246.94, Cs4 = 277.18, D4 = 293.66, E4 = 329.63, Fs4 = 369.99, C2 = 65.406,
                 D2 = 73.416;
    auto play = [](const Sequence& s) {
        return [s](double t, Voice& v) { double hz; bool g; s.at(t, hz, g); v.input.pitchHz = hz; v.input.gate = g; };
    };
    auto nothing = [](Voice&) {};
    std::vector<Script81> sc;

    // ---- Group A: intonation without vibrato
    Sequence pa = seqOf({{G2, 3., .4}, {E3, 3., .4}, {B3, 3., .4}, {Fs4, 3., .5},
                         {D3, .45, 0}, {E3, .45, 0}, {Fs3, .45, 0}, {G3, .45, 0}, {A3, .45, 0}, {B3, .45, 0}, {Cs4, .45, 0},
                         {D4, .45, 0}, {Cs4, .45, 0}, {B3, .45, 0}, {A3, .45, 0}, {G3, .45, 0}, {Fs3, .45, 0}, {E3, .45, 0},
                         {D3, .8, .4}, {D3, 1., 0}, {A3, 1., 0}, {Fs4, 1., 0}, {D3, 1.4, .3}});
    const char* paText = "Long notes G2, E3, B3, F#4 (3 s, separately bowed); legato D major scale D3-D4-D3 (0.45 s per note); "
                         "legato leaps D3-A3-F#4-D3. No vibrato. Humanization 50 %.";
    sc.push_back({"A1_R8_reference.wav", "A", paText, pa.total() + 2.5, kR8Ref, nothing, play(pa)});
    const double ihs[] = {0., .25, .5, 1.};
    const char* an[] = {"A2_precise.wav", "A3_subtle_intonation.wav", "A4_normal_intonation.wav", "A5_exaggerated_intonation.wav"};
    for (int i = 0; i < 4; ++i) {
        double ih = ihs[i];
        sc.push_back({an[i], "A", std::string(paText) + " Intonation humanization " + std::to_string((int)(ih * 100)) + " %.",
                      pa.total() + 2.5, kCombined, [ih](Voice& v) { v.input.intonation = ih; }, play(pa)});
    }

    // ---- Group B: vibrato
    Sequence pb = seqOf({{E3, 4., 0}, {Fs3, .6, 0}, {G3, .6, 0}, {A3, .6, 0}, {B3, 3., .4}, {D4, 3., .3}, {G2, 2.5, .5}});
    const char* pbText = "E3 held 4 s, legato F#3 G3 A3 (0.6 s) into B3 3 s; D4 3 s; G2 2.5 s.";
    sc.push_back({"B1_senza_vibrato.wav", "B", std::string(pbText) + " Full physical performance, vibrato depth 0.", pb.total() + 2.5,
                  kCombined, nothing, play(pb)});
    sc.push_back({"B2_regular_vibrato.wav", "B", std::string(pbText) + " Mechanically regular vibrato: Continuous mode, +-12.5 c "
                  "(25 c peak-to-peak), 5.2 Hz, variability 0, Humanization 0.", pb.total() + 2.5, kCombined,
                  [](Voice& v) { v.input.vibratoDepth = 12.5; v.input.vibratoContinuous = true; v.input.vibratoVariability = 0.;
                                 v.input.humanization = 0.; }, play(pb)});
    sc.push_back({"B3_natural_vibrato.wav", "B", std::string(pbText) + " Restrained automatic vibrato: +-12.5 c, 5.2 Hz, delay 250 ms, "
                  "development 350 ms, variability 30 %, Humanization 50 %.", pb.total() + 2.5, kCombined,
                  [](Voice& v) { v.input.vibratoDepth = 12.5; }, play(pb)});
    Sequence pb4 = seqOf({{E3, 6., .5}, {B3, 6., .5}, {G2, 6., .5}});
    sc.push_back({"B4_vibrato_development.wav", "B", "E3, B3, G2: 6 s notes. Automatic vibrato +-15 c, 5.2 Hz, delay 400 ms, "
                  "development 800 ms, variability 40 %.", pb4.total() + 2.5, kCombined,
                  [](Voice& v) { v.input.vibratoDepth = 15.; v.input.vibratoDelay = .4; v.input.vibratoDevelopment = .8;
                                 v.input.vibratoVariability = .4; }, play(pb4)});
    Sequence pb5;
    { const int st[] = {0, 2, 4, 5, 7, 9, 11, 12, 11, 9, 7, 5, 4, 2, 0};
      for (int k : st) pb5.notes.push_back({D3 * std::pow(2., k / 12.), .7, 0.});
      pb5.notes.back().gap = .4; }
    sc.push_back({"B5_vibrato_legato.wav", "B", "Legato D major scale D3-D4-D3, 0.7 s per note, gate held; automatic vibrato "
                  "+-12.5 c (continues through slurs, eases during finger changes and shifts).", pb5.total() + 2.5, kCombined,
                  [](Voice& v) { v.input.vibratoDepth = 12.5; }, play(pb5)});
    sc.push_back({"B6_vibrato_range.wav", "B", "E3 held 30 s, Continuous vibrato: depth one-sided 3 -> 200 cents (exponential "
                  "over 28 s), rate 5.2 -> 6.5 Hz.", 32., kCombined, [](Voice& v) { v.input.vibratoContinuous = true; },
                  [=](double t, Voice& v) {
                      v.input.pitchHz = E3;
                      v.input.gate = t < 30.;
                      double u = std::min(1., t / 28.);
                      v.input.vibratoDepth = 3. * std::pow(200. / 3., u);
                      v.input.vibratoRate = 5.2 + 1.3 * u;
                  }});
    sc.push_back({"B7_vibrato_to_stillness.wav", "B", "G3, finite bow, 20 s: Continuous vibrato +-12.5 c until 4 s, then depth -> 0 "
                  "linearly by 16 s; bow and body stay active.", 23., kCombined,
                  [](Voice& v) { v.input.vibratoContinuous = true; v.input.finiteBow = true; },
                  [=](double t, Voice& v) {
                      v.input.pitchHz = G3;
                      v.input.gate = t < 20.;
                      v.input.vibratoDepth = t < 4. ? 12.5 : t < 16. ? 12.5 * (16. - t) / 12. : 0.;
                  }});

    // ---- Group C: legato and fingering
    Sequence c1 = seqOf({{D3, .45, 0}, {E3, .45, 0}, {F3, .45, 0}, {G3, .45, 0}, {A3, .45, 0}, {G3, .45, 0}, {F3, .45, 0},
                         {E3, .45, 0}, {D3, .8, .4}, {E3, .8, 0}, {B3, .8, 0}, {E4, .8, 0}, {A3, 1.2, .4}});
    const char* c1Text = "D3-E3-F3-G3-A3-G3-F3-E3-D3 (0.45 s, legato), then E3-B3-E4-A3 (0.8 s, legato shifts).";
    sc.push_back({"C1_R8_legato.wav", "C", std::string(c1Text) + " Original R8.", c1.total() + 2., kR8Ref, nothing, play(c1)});
    Sequence c2;
    for (int r = 0; r < 3; ++r) { c2.notes.push_back({G2, .6, 0}); c2.notes.push_back({A2, .6, 0}); c2.notes.push_back({B2, .6, 0}); c2.notes.push_back({C3, .9, .4}); }
    sc.push_back({"C2_finger_placement.wav", "C", "G2 (open) A2 B2 C3: ascending finger placements, gate held, three times.",
                  c2.total() + 2., kCombined, nothing, play(c2)});
    Sequence c3;
    for (int r = 0; r < 3; ++r) {
        c3.notes.push_back({A2, .1, 0}); c3.notes.push_back({B2, .1, 0});
        c3.notes.push_back({C3, .7, 0}); c3.notes.push_back({B2, .6, 0}); c3.notes.push_back({A2, .6, 0}); c3.notes.push_back({G2, .9, .4});
    }
    sc.push_back({"C3_finger_lifting.wav", "C", "C3 B2 A2 G2: descending finger releases onto prepared fingers (each phrase starts "
                  "with a quick A2-B2 preparation), three times.", c3.total() + 2., kCombined, nothing, play(c3)});
    Sequence c4;
    for (int r = 0; r < 8; ++r) { c4.notes.push_back({E3, .3, 0}); c4.notes.push_back({F3, .3, 0}); }
    c4.notes.back().gap = .4;
    for (int r = 0; r < 8; ++r) { c4.notes.push_back({G2, .3, 0}); c4.notes.push_back({A2, .3, 0}); }
    c4.notes.back().gap = .4;
    for (int r = 0; r < 8; ++r) { c4.notes.push_back({D3, .3, 0}); c4.notes.push_back({E3, .3, 0}); }
    c4.notes.back().gap = .4;
    sc.push_back({"C4_alternating.wav", "C", "Alternating E3-F3, G2-A2 (open string), D3-E3: 0.3 s per note, gate held per group.",
                  c4.total() + 2., kCombined, nothing, play(c4)});
    Sequence c5 = seqOf({{E3, .9, 0}, {B3, .9, 0}, {E3, .9, 0}, {E4, .9, 0}, {A3, .9, 0}, {Fs4, .9, 0}, {D3, 1.2, .4}});
    const char* c5Text = "E3-B3-E3-E4-A3-F#4-D3, 0.9 s per note, legato: large shifts.";
    sc.push_back({"C5_clean_shifts.wav", "C", std::string(c5Text) + " Portamento 0 (clean shifts).", c5.total() + 2., kCombined,
                  [](Voice& v) { v.input.portamento = 0.; }, play(c5)});
    sc.push_back({"C6_portamento.wav", "C", std::string(c5Text) + " Portamento 80 % (expressive slides).", c5.total() + 2., kCombined,
                  [](Voice& v) { v.input.portamento = .8; }, play(c5)});
    sc.push_back({"C7_glissando.wav", "C", "Supplied continuous pitch, gate held, Automatic interpretation: D3 -> D4 exponential "
                  "over 3 s, hold 0.5 s, D4 -> G2 over 2 s, then a 4 s microtonal S-curve (+-50 c) and 3 s of a +-20 c 0.7 Hz LFO.",
                  14., kCombined, nothing, [=](double t, Voice& v) {
                      double hz;
                      if (t < 3.) hz = D3 * std::pow(2., t / 3.);
                      else if (t < 3.5) hz = D4;
                      else if (t < 5.5) hz = D4 * std::pow(G2 / D4, (t - 3.5) / 2.);
                      else if (t < 9.5) hz = G2 * std::pow(2., 50. * std::sin(kPi * (t - 5.5) / 2.) / 1200.);
                      else hz = G2 * std::pow(2., 20. * std::sin(2. * kPi * .7 * (t - 9.5)) / 1200.);
                      v.input.pitchHz = hz;
                      v.input.gate = t < 12.5;
                  }});
    Sequence c8;
    for (int h = 8; h <= 16; ++h) c8.notes.push_back({C3 * h / 8., .55, 0});
    for (int h = 15; h >= 8; --h) c8.notes.push_back({C3 * h / 8., .55, h == 8 ? .4 : 0.});
    { const int hs[] = {8, 10, 12, 14, 16, 14, 12, 10, 8};
      for (int h : hs) c8.notes.push_back({C3 * h / 8., .45, 0});
      c8.notes.back().gap = .4; }
    sc.push_back({"C8_otonal_legato.wav", "C", "Harmonics 8..16 over C3 (exact ratios h/8 x 130.81 Hz), legato up and down "
                  "(0.55 s), then 8-10-12-14-16-14-12-10-8 (0.45 s).", c8.total() + 2., kCombined, nothing, play(c8)});
    Sequence c9 = seqOf({{G2, .6, 0}, {A2, .6, 0}, {B2, .6, 0}, {C3, .6, 0}, {E3, .9, 0}, {B3, .9, 0}, {E4, .9, 0}, {A3, 1.2, .5}});
    double half = c9.total() + 1.;
    sc.push_back({"C9_two_hand_coordination.wav", "C", "G2-A2-B2-C3-E3-B3-E4-A3 legato, played twice: first WITHOUT coordinated "
                  "bow adjustments, then (after 1 s) WITH them (force/speed eased during finger changes and shifts).",
                  2. * half + 2., kCombined, nothing, [=](double t, Voice& v) {
                      double u = t < half ? t : t - half;
                      v.performer.tuning.handCoordination = t >= half;
                      double hz; bool g; c9.at(u, hz, g);
                      v.input.pitchHz = hz; v.input.gate = g && u < c9.total();
                  }});

    // ---- Group D: attacks
    Sequence da;
    for (int r = 0; r < 2; ++r) { const double p[] = {C2, G2, D3, A3, D4}; for (double hz : p) da.notes.push_back({hz, 1.8, .6}); }
    const char* daText = "Separate attacks C2 G2 D3 A3 D4, twice (1.2 s notes, 0.6 s gaps), Humanization 50 %.";
    sc.push_back({"D1_R8_attacks.wav", "D", std::string(daText) + " Original R8 attack.", da.total() + 2., kR8Ref, nothing, play(da)});
    sc.push_back({"D2_revised_attacks.wav", "D", std::string(daText) + " R8.1 attack (force held until stick-slip is established, "
                  "then withdrawn smoothly).", da.total() + 2., kCombined, nothing, play(da)});
    sc.push_back({"D3_soft_attacks.wav", "D", std::string(daText) + " Gentle entrances: Attack character 0.1, Bow Force -0.15.",
                  da.total() + 2., kCombined, [](Voice& v) { v.performer.tuning.attackCharacter = .1; v.input.force.intervention = -.15; },
                  play(da)});
    sc.push_back({"D4_rosin_attacks.wav", "D", "D3 notes 1.3 s every 1.8 s: Rosin {30, 50, 80 %} x Attack character {0.48, 0.75, 1.0} "
                  "(R7 attacks 4-9 accelerations).", 16.5, kCombined, nothing, [=](double t, Voice& v) {
                      int i = std::min(8, (int)(t / 1.8));
                      const double ro[] = {.3, .5, .8}, ch[] = {.48, .75, 1.};
                      v.construction.rosin = ro[i / 3];
                      v.performer.tuning.attackCharacter = ch[i % 3];
                      v.input.pitchHz = D3;
                      v.input.gate = std::fmod(t, 1.8) < 1.3 && t < 16.2;
                  }});
    Sequence d5;
    { const double p[] = {C2, D2, G2}; for (double hz : p) for (int r = 0; r < 4; ++r) d5.notes.push_back({hz, 1.4, .4}); }
    sc.push_back({"D5_low_register.wav", "D", "Repeated low attacks: C2 x4, D2 x4, G2 x4 (1.0 s notes, 0.4 s gaps).", d5.total() + 2.,
                  kCombined, nothing, play(d5)});
    sc.push_back({"D6_attack_character.wav", "D", "12 attacks alternating D3/G2, Attack character 0 -> 1 in equal steps (1.1 s "
                  "notes, 0.5 s gaps).", 12 * 1.6 + 1.5, kCombined, nothing, [=](double t, Voice& v) {
                      int i = std::min(11, (int)(t / 1.6));
                      v.performer.tuning.attackCharacter = i / 11.;
                      v.input.pitchHz = i % 2 ? G2 : D3;
                      v.input.gate = std::fmod(t, 1.6) < 1.1 && t < 19.2;
                  }});

    // ---- Group E: adaptive performance
    Sequence se = seqOf({{D3, .8, 0}, {E3, .8, 0}, {F3, 1.6, .3}, {G2, 1.5, .3}, {C2, 1.6, .3}, {Fs3, .8, 0}, {G3, .8, 0},
                         {A3, 1.6, .3}, {D3, 2.5, .4}});
    auto disturbed = [=](double t, Voice& v) {
        double hz; bool g; se.at(std::fmod(t, se.total()), hz, g);
        v.input.pitchHz = hz; v.input.gate = g && t < 2. * se.total();
        // controlled execution errors the musician does not intend: a slow wander of bow force
        v.performer.tuning.disturbance = std::exp2(.9 * std::sin(2. * kPi * t / 4.3) * std::sin(2. * kPi * t / 11.));
    };
    const char* seText = "Phrase D3-E3-F3 / G2 / C2 / F#3-G3-A3 / D3, twice, with a controlled bow-force execution error "
                         "(x0.54 .. x1.87, slow, unintended), Humanization 50 %.";
    sc.push_back({"E1_adaptation_off.wav", "E", std::string(seText) + " Adaptation 0.", 2. * se.total() + 2., kCombined,
                  [](Voice& v) { v.input.adaptation = 0.; }, disturbed});
    sc.push_back({"E2_adaptation_restrained.wav", "E", std::string(seText) + " Adaptation 35 % (default).", 2. * se.total() + 2.,
                  kCombined, [](Voice& v) { v.input.adaptation = .35; }, disturbed});
    sc.push_back({"E3_adaptation_high.wav", "E", std::string(seText) + " Adaptation 100 %.", 2. * se.total() + 2., kCombined,
                  [](Voice& v) { v.input.adaptation = 1.; }, disturbed});
    auto transform = [=](double extreme) {
        return [=](double t, Voice& v) {
            double hz; bool g; se.at(std::fmod(t, se.total()), hz, g);
            v.input.pitchHz = hz; v.input.gate = g && t < 2. * se.total();
            double u = std::min(1., t / (1.6 * se.total()));
            u = u * u * (3. - 2. * u);
            v.construction.stiffness = .5 + u * (extreme ? .5 : .4);
            v.construction.damping = .5 - u * (extreme ? .48 : .35);
            v.construction.bodySize = .5 - u * (extreme ? .45 : .3);
            v.construction.coupling = .3 + u * (extreme ? .7 : .5);
            if (extreme) { v.construction.rosin = .5 + .5 * u; v.construction.bowWidth = .5 + .5 * u; }
        };
    };
    const char* teText = "Same phrase twice while the instrument is gradually transformed (stiffness 0.5->0.9, damping 0.5->0.15, "
                         "body size 0.5->0.2, coupling 0.3->0.8).";
    sc.push_back({"E4_transformation_uncompensated.wav", "E", std::string(teText) + " Adaptation 50 %, Execution only.",
                  2. * se.total() + 2., kCombined, [](Voice& v) { v.input.adaptation = .5; }, transform(0.)});
    sc.push_back({"E5_transformation_compensated.wav", "E", std::string(teText) + " Adaptation 50 %, Include instrument changes.",
                  2. * se.total() + 2., kCombined, [](Voice& v) { v.input.adaptation = .5; v.input.adaptInstrument = true; },
                  transform(0.)});
    sc.push_back({"E6_limits_of_control.wav", "E", "Same phrase twice; transformation beyond control (stiffness -> 1, damping -> 0.02, "
                  "body size -> 0.05, coupling -> 1, Rosin -> 100 %, width -> 16 mm). Adaptation 100 %, Include instrument changes.",
                  2. * se.total() + 2., kCombined, [](Voice& v) { v.input.adaptation = 1.; v.input.adaptInstrument = true; },
                  transform(1.)});

    // ---- Group F: complete musical evaluation (original study)
    Sequence sf = seqOf({{G2, 3.2, .4},                                                     // soft exposed entrance
                         {E3, .5, 0}, {Fs3, .5, 0}, {G3, .5, 0}, {A3, .5, 0}, {B3, 2.6, .3}, // legato into a long note
                         {D3, .35, .1}, {D3, .35, .1}, {D3, .35, .1}, {D3, .6, .2},         // repeated notes
                         {D3, .8, 0}, {D4, 1.3, 0}, {G2, 1.6, .3},                          // leaps and register change
                         {C3, .55, 0}, {C3 * 9 / 8., .55, 0}, {C3 * 10 / 8., .55, 0}, {C3 * 11 / 8., .55, 0},   // otonal collection
                         {C3 * 12 / 8., .55, 0}, {C3 * 14 / 8., .55, 0}, {C3 * 2., .9, 0}, {C3 * 14 / 8., .5, 0},
                         {C3 * 12 / 8., .5, 0}, {C3 * 10 / 8., 1.2, .3},
                         {E3, 5., 0},                                                       // exposed sustained note
                         {F3, .4, 0}, {E3, .4, 0}, {164.81 * std::pow(2., -1. / 12.), .4, 0}, {E3, .9, .3},  // small intervals
                         {A2, 1.2, 0}, {Fs4, 1.6, .3},                                       // large interval
                         {C3, 4., 0}});                                                      // final note, natural release
    const char* sfText = "Original study (~38 s): soft G2 entrance; legato E3-F#3-G3-A3 into B3; repeated D3; leaps D3-D4-G2; otonal "
                         "collection over C3 (8/8, 9/8, 10/8, 11/8, 12/8, 14/8, 16/8, 14/8, 12/8, 10/8); exposed E3 (5 s); small "
                         "intervals E3-F3-E3-Eb3-E3; A2-F#4 leap; final C3 with natural release.";
    sc.push_back({"F1_R8_reference.wav", "F", std::string(sfText) + " R8.", sf.total() + 3., kR8Ref, nothing, play(sf)});
    sc.push_back({"F2_R81_no_vibrato.wav", "F", std::string(sfText) + " R8.1 defaults, no vibrato.", sf.total() + 3., kCombined,
                  nothing, play(sf)});
    sc.push_back({"F3_R81_natural.wav", "F", std::string(sfText) + " Full restrained performance: automatic vibrato +-12.5 c, 5.2 Hz, "
                  "variability 30 %.", sf.total() + 3., kCombined, [](Voice& v) { v.input.vibratoDepth = 12.5; }, play(sf)});
    sc.push_back({"F4_R81_exaggerated.wav", "F", std::string(sfText) + " Humanization 100 %, Intonation 100 %, vibrato +-30 c 6 Hz, "
                  "variability 100 %.", sf.total() + 3., kCombined,
                  [](Voice& v) { v.input.humanization = 1.; v.input.intonation = 1.; v.input.vibratoDepth = 30.;
                                 v.input.vibratoRate = 6.; v.input.vibratoVariability = 1.; }, play(sf)});
    sc.push_back({"F5_R81_transformed.wav", "F", std::string(sfText) + " As F3, while the instrument moves from acoustic to "
                  "experimental (12-26 s: stiffness 0.97, damping 0.12, body size 0.12, resonance 0.95, Rosin 100 %, coupling 90 %) "
                  "and back (26-36 s).", sf.total() + 3., kCombined, [](Voice& v) { v.input.vibratoDepth = 12.5; },
                  [=](double t, Voice& v) {
                      double hz; bool g; sf.at(t, hz, g); v.input.pitchHz = hz; v.input.gate = g;
                      double u = t < 12. ? 0. : t < 26. ? (t - 12.) / 14. : t < 36. ? 1. - (t - 26.) / 10. : 0.;
                      u = u * u * (3. - 2. * u);
                      v.construction.stiffness = .5 + .47 * u; v.construction.damping = .5 - .38 * u;
                      v.construction.bodySize = .5 - .38 * u; v.construction.bodyResonance = .5 + .45 * u;
                      v.construction.rosin = .5 + .5 * u; v.construction.coupling = .3 + .6 * u;
                  }});

    // ---- render
    const std::string dir = outDir + "/listening81";
    std::vector<std::vector<float>> audio(sc.size());
    parallelFor((int)sc.size(), [&](int i) {
        Voice v(rate, 0, sc[i].config);
        sc[i].setup(v);
        long n = (long)(rate * sc[i].seconds);
        audio[i].resize(n);
        for (long k = 0; k < n; ++k) { sc[i].control(k / rate, v); audio[i][k] = v.step(); }
    });
    // common gain per group: 20 V full scale unless a file in the group would clip
    std::map<std::string, double> fullScale;
    for (size_t i = 0; i < sc.size(); ++i) {
        double p = peak(audio[i].data(), audio[i].size());
        double& fs = fullScale[sc[i].group];
        fs = std::max(fs, p > 19. ? 5. * std::ceil(p / 19. * 20. / 5.) : 20.);
    }
    FILE* f = openCsv("listening81_files.csv", "group,file,engine,seconds,peak_v,rms_v,full_scale_v,clipped_samples,description");
    FILE* md = std::fopen((dir + "/TRAJECTORIES.md").c_str(), "w");
    std::fprintf(md, "# Strings R8.1 listening groups: rendering settings and trajectories\n\nMono, 48 kHz, 24-bit PCM, rendered "
                     "offline with the same DSP as the Rack module (R8 references use the frozen R8 engine in tests/reference). "
                     "No reverberation, normalisation or effects. Unless stated otherwise: construction defaults, Humanization "
                     "50 %%, Intonation humanization 50 %%, Adaptation 35 %% (Execution only), Portamento 15 %%, Automatic pitch "
                     "interpretation, vibrato depth 0, finite bow off, Attack character 0.6. All random generators start from "
                     "their fixed default seeds (reproducible with `make strings-audit STRINGS_SECTIONS=listening81`).\n\n");
    std::fprintf(md, "Full scale per group (common within each group so files compare at equal gain):\n\n");
    for (auto& kv : fullScale) std::fprintf(md, "- Group %s: %.0f V%s\n", kv.first.c_str(), kv.second,
                                             kv.second > 20. ? " (reduced from 20 V to avoid clipping)" : "");
    std::fprintf(md, "\n| File | Engine | Peak V | RMS V | Trajectory and settings |\n|---|---|---|---|---|\n");
    for (size_t i = 0; i < sc.size(); ++i) {
        double fs = fullScale[sc[i].group];
        writeWav(dir + "/" + sc[i].file, audio[i], rate, fs);
        int clipped = 0;
        for (float x : audio[i]) if (std::fabs(x) >= fs) ++clipped;
        double p = peak(audio[i].data(), audio[i].size()), r = rms(audio[i].data(), audio[i].size());
        std::fprintf(f, "%s,%s,%s,%.1f,%.3f,%.3f,%.0f,%d,\"%s\"\n", sc[i].group.c_str(), sc[i].file.c_str(),
                     sc[i].config == kR8Ref ? "R8" : "R8.1", sc[i].seconds, p, r, fs, clipped, sc[i].description.c_str());
        std::fprintf(md, "| `%s` | %s | %.2f | %.2f | %s |\n", sc[i].file.c_str(), sc[i].config == kR8Ref ? "R8" : "R8.1", p, r,
                     sc[i].description.c_str());
    }
    std::fclose(f);
    std::fclose(md);
    std::printf("listening R8.1: %d files\n", (int)sc.size());
}
