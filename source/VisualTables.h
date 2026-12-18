#pragma once
// Visuals for Imprint (id 1), Prism (id 4) and Fold (id 7).
// Paint-thread rules: read parameters only through Engine::p() (atomics),
// wavetable banks only through Tables::importedBank() (immutable snapshot)
// or the immutable built banks, and Imprint's file state only under its
// gate. Never touch audio buffers or DSP scratch state from here.
namespace pwvis {
namespace tableview {
using S = juce::String;
constexpr int mid = juce::Justification::centred;
constexpr int right = juce::Justification::centredRight;
constexpr int left = juce::Justification::centredLeft;
const S sep { "  /  " };

// The knob's own text for a plain value. Mirrors Editor.h Panel::display()
// so the visual and the knob can never disagree. Switch to the shared
// controlText() once mh-build-lead exposes it.
inline S valueText(const Engine::Control& c, float v) {
    if (c.toText) return c.toText(v, 64);
    if (!c.options.isEmpty()) return c.options[juce::jlimit(0, c.options.size()-1, int(v))];
    S val(v, c.step>=1 ? 0 : c.step>=.1f || std::abs(v)>=100 ? 1 : std::abs(v)<1 ? 3 : 2);
    return val + (c.unit.isEmpty() ? S() : " "+c.unit);
}
inline S knobText(const Engine& e, int k) { return valueText(e.controls[size_t(k)], e.p(k)); }

// Stroke the curve, then close it down to the baseline and fill (mutates p).
inline void trace(juce::Graphics& g, juce::Path& p, juce::Colour colour, float baseline, float width=2.f) {
    g.setColour(colour);
    g.strokePath(p, juce::PathStrokeType(width, juce::PathStrokeType::curved));
    p.lineTo(498.f, baseline);
    p.lineTo(44.f, baseline);
    p.closeSubPath();
    g.setGradientFill(juce::ColourGradient(colour.withAlpha(.23f), 0, 40, colour.withAlpha(.025f), 0, 166, false));
    g.fillPath(p);
}

inline bool silent(const tablefx::Frame& f) {
    for (float v : f.wave) if (std::abs(v) > 1e-7f) return false;
    return true;
}

inline bool hasWav(const Convolver& c) {
    // Short lock shared with the IR worker; the audio thread only try-locks it.
    const juce::SpinLock::ScopedLockType lock(c.gate);
    return c.user != nullptr;
}

inline void imprint(juce::Graphics& g, const Convolver& c, juce::Colour ac, int page) {
    auto value = [&](int i) { return c.p(i); };
    const int model = int(value(c.model));
    const bool wav = hasWav(c);
    // Source 0 is "File / Unity": the loaded WAV, else a unity impulse.
    const S source = model==0 ? S(wav ? "Custom WAV" : "Unity") : knobText(c, c.model);
    if (page==0) {
        label(g, "CONVOLUTION PATH", 18, 9, 240, 18, white, 13, left, true);
        const float wet = std::clamp(value(c.wet)*.01f, 0.f, 1.f), fb = value(c.fb);
        const auto dryInk = white.withAlpha(.2f+.55f*(1-wet));
        const auto wetInk = ac.withAlpha(.32f+.68f*wet);
        label(g, valueText(c.controls[size_t(c.wet)], 100-value(c.wet))+" DRY", 285, 34, 160, 16,
              white.withAlpha(.5f+.4f*(1-wet)), 12, mid);
        label(g, knobText(c, c.wet)+" WET", 544, 9, 178, 18, ac, 13, right, true);
        line(g, 32, 103, 32, 55, dryInk);
        line(g, 32, 55, 683, 55, dryInk);
        line(g, 683, 55, 683, 103, dryInk);
        line(g, 18, 103, 683, 103, wetInk, 1.7f);
        line(g, 683, 103, 722, 103, white, 1.7f);
        dot(g, 32, 103, 3, white);
        dot(g, 683, 103, 6, white);
        dot(g, 683, 103, 3, bg);
        auto arrow = [&](float x, float y, float dir, juce::Colour ink) {
            line(g, x-dir*5, y-4, x, y, ink, 1.5f);
            line(g, x-dir*5, y+4, x, y, ink, 1.5f);
        };
        arrow(721, 103, 1, white);
        arrow(657, 55, 1, dryInk);
        const auto loop = ac.withAlpha(.3f+.7f*std::abs(fb)*.01f);
        line(g, 505, 103, 505, 168, loop, 1.5f);
        line(g, 505, 168, 55, 168, loop, 1.5f);
        line(g, 55, 168, 55, 103, loop, 1.5f);
        arrow(162, 168, -1, loop);
        dot(g, 55, 103, 2.5f, loop);
        dot(g, 505, 103, 2.5f, loop);
        g.setColour(bg); g.fillRect(183, 156, 195, 24);
        label(g, "FEEDBACK   "+knobText(c, c.fb), 183, 156, 195, 24, fb==0 ? muted : ac, 13, mid, true);
        auto stage = [&](int x, const S& title, const S& v) {
            g.setColour(bg); g.fillRoundedRectangle(float(x), 77, 123, 52, 6);
            g.setColour(wetInk.withMultipliedAlpha(.075f)); g.fillRoundedRectangle(float(x), 77, 123, 52, 6);
            g.setColour(wetInk.withMultipliedAlpha(.5f)); g.drawRoundedRectangle(float(x), 77, 123, 52, 6, 1);
            label(g, title, x, 82, 123, 16, muted, 12, mid, true);
            label(g, v, x+4, 99, 115, 24, white, 16, mid, true);
            arrow(float(x)-7, 103, 1, wetInk);
        };
        stage(80, "PRE-DELAY", value(c.sync)>.5f ? knobText(c, c.steps)+" x 1/"+knobText(c, c.denom) : knobText(c, c.delay));
        stage(228, "IMPULSE", source);
        stage(375, "TONE", knobText(c, c.tone));
        stage(524, "OUTPUT", knobText(c, c.trim));
        return;
    }
    // With no WAV and source 0 the processor installs a unity impulse and
    // ignores the window, so the window is drawn inactive.
    const bool unity = model==0 && !wav;
    const float start = value(c.start)*.01f, end = std::max(start, value(c.end)*.01f);
    const float rise = value(c.fadeIn)*.01f, fall = value(c.fadeOut)*.01f;
    const bool rev = value(c.reverse)>.5f;
    label(g, "SOURCE WINDOW", 18, 9, 178, 18, white, 13, left, true);
    label(g, source+sep+(rev ? "Reverse" : "Forward"), 211, 9, 287, 18, ac, 13, right, true);
    const auto ink = unity ? muted.withAlpha(.45f) : ac;
    float x0 = 44+454*start, x1 = 44+454*end;
    for (int i=0; i<=4; ++i) {
        int x = 44+454*i/4;
        line(g, float(x), 42, float(x), 165, grid);
        label(g, S(i*25)+"%", x-22, 173, 44, 17, muted, 12, mid);
    }
    for (int i=0; i<3; ++i) line(g, 44, 43+61.f*i, 498, 43+61.f*i, grid);
    juce::Path envelope;
    envelope.startNewSubPath(x0, 165);
    for (int i=0; i<=454; ++i) {
        float t = i/454.f;
        float a = (rise>0 ? std::min(1.f, t/rise) : 1.f)*(fall>0 ? std::min(1.f, (1-t)/fall) : 1.f);
        envelope.lineTo(x0+t*(x1-x0), 165-122*a);
    }
    envelope.lineTo(x1, 165);
    g.setColour(ink.withAlpha(unity ? .08f : .18f)); g.fillPath(envelope);
    g.setColour(ink); g.strokePath(envelope, juce::PathStrokeType(2));
    for (float x : {x0, x1}) { line(g, x, 42, x, 165, ink); dot(g, x, 42, 3, ink); }
    if (unity) {
        g.setColour(bg.withAlpha(.85f)); g.fillRoundedRectangle(111, 89, 320, 30, 5);
        label(g, "No WAV loaded: unity impulse, window unused", 111, 89, 320, 30, white, 13, mid);
    }
    line(g, 526, 15, 526, 187, grid);
    auto row = [&](int y, const S& name, int key) {
        label(g, name, 546, y, 80, 20, muted);
        label(g, knobText(c, key), 627, y, 95, 20, white, 14, right, true);
    };
    row(14, "Start", c.start); row(49, "End", c.end); row(84, "Fade in", c.fadeIn);
    row(119, "Fade out", c.fadeOut); row(154, "Stretch", c.stretch);
}

// The selected bank as a stack of frames, the active interpolated frame in front.
inline void bankView(juce::Graphics& g, const tablefx::Bank& bank, float scan, bool shape,
                     juce::Colour ac, const S& frameText) {
    line(g, 526, 15, 526, 187, grid);
    label(g, "FRAME", 545, 9, 82, 18, white, 13, left, true);
    label(g, frameText, 620, 9, 102, 18, ac, 13, right, true);
    const size_t last = bank.size()-1;
    // f selects the bank position (0..1), place the position in the stack.
    auto drawFrame = [&](float f, float place, bool selected) {
        float pos = f*float(last);
        auto& a = bank[size_t(pos)];
        auto& b = bank[std::min(size_t(pos)+1, last)];
        const float frac = pos-std::floor(pos);
        juce::Path p;
        for (int i=0; i<=144; ++i) {
            float x = 546+i+30*place, z;
            if (shape) {
                float j = i*(tablefx::N-1)/144.f;
                z = tablefx::mix(a.point(j), b.point(j), frac);
            } else {
                // Harmonics 1..49, interpolated between bins.
                float h = 1+i/3.f; int k = int(h); float t = h-k;
                auto mag = [&](const tablefx::Frame& fr) {
                    return tablefx::mix(std::abs(fr.bins[size_t(k)]), std::abs(fr.bins[size_t(k)+1]), t);
                };
                z = tablefx::mix(mag(a), mag(b), frac);
            }
            float y = 149-79*place-(shape ? 21*std::clamp(z, -1.f, 1.f) : 33*std::clamp(z, 0.f, 1.f)-10);
            if (i==0) p.startNewSubPath(x, y); else p.lineTo(x, y);
        }
        g.setColour(selected ? ac : muted.withAlpha(.32f));
        g.strokePath(p, juce::PathStrokeType(selected ? 2.f : 1.f));
    };
    // Up to 13 background frames; a short bank shows each of its frames once.
    const int count = int(std::min<size_t>(13, bank.size()));
    if (count>1)
        for (int i=0; i<count; ++i) drawFrame(i/float(count-1), i/float(count-1), false);
    drawFrame(scan, count>1 ? scan : 0.f, true);
    line(g, 546, 183, 721, 183, grid, 2);
    line(g, 546, 183, 546+175*scan, 183, ac, 2);
    dot(g, 546+175*scan, 183, 3.5f, ac);
}

inline void curves(juce::Graphics& g, const tablefx::Tables& e, bool shape, juce::Colour ac) {
    const int key = int(e.p(e.table));
    // Hold one immutable snapshot across both plots, including any concurrent file change.
    const auto snapshot = e.importedBank();
    const bool useFile = key==0 && bool(snapshot) && !snapshot->empty();
    const auto& bank = useFile ? *snapshot : e.built[key%3];
    const S name = useFile ? S("Custom WAV") : key==0 ? S(shape ? "Silk" : "Vowels") : knobText(e, e.table);
    const int frame = shape ? static_cast<const ShaperTable&>(e).frame : static_cast<const FilterTable&>(e).frame;
    const float scan = std::clamp((e.p(frame)-1)/255.f, 0.f, 1.f);
    bankView(g, bank, scan, shape, ac, knobText(e, frame)+" / "+S(juce::roundToInt(e.controls[size_t(frame)].hi)));
    const float pos = scan*float(bank.size()-1), frac = pos-std::floor(pos);
    auto& a = bank[size_t(pos)];
    auto& b = bank[std::min(size_t(pos)+1, bank.size()-1)];
    const bool quiet = silent(a) && silent(b);
    const int wetKey = shape ? static_cast<const ShaperTable&>(e).wet : static_cast<const FilterTable&>(e).wet;
    const float mixAmount = std::clamp(e.p(wetKey)*.01f, 0.f, 1.f);
    const S mixNote = mixAmount<1 ? sep+"Mix "+knobText(e, wetKey) : S();
    auto title = [&](const S& heading, const S& detail) {
        label(g, heading, 18, 9, 175, 18, white, 13, left, true);
        label(g, name+sep+detail+mixNote, 196, 9, 302, 18, ac, 13, right, true);
    };
    auto tick = [&](float x, const S& s) {
        line(g, x, 40, x, 166, grid);
        label(g, s, juce::roundToInt(x)-20, 173, 40, 17, muted, 12, mid);
    };
    auto level = [&](float y, const S& s) {
        line(g, 44, y, 498, y, grid);
        label(g, s, 4, juce::roundToInt(y)-9, 32, 18, muted, 12, right);
    };
    auto quietNote = [&] {
        if (!quiet) return;
        g.setColour(bg.withAlpha(.85f)); g.fillRoundedRectangle(181, 56, 180, 26, 5);
        label(g, "Silent table frame", 181, 56, 180, 26, white, 13, mid);
    };
    juce::Path p;
    if (shape) {
        const auto& sh = static_cast<const ShaperTable&>(e);
        const int mode = int(e.p(sh.edge));
        title("TRANSFER CURVE", knobText(e, sh.edge)+sep+knobText(e, sh.drive));
        const float gain = juce::Decibels::decibelsToGain(e.p(sh.drive)), off = e.p(sh.bias)*.01f;
        const float shift = e.p(sh.phase)/360.f, blur = e.p(sh.smooth)*tablefx::N*.005f;
        for (int i=0; i<=4; ++i) tick(44+113.5f*i, S(.5f*i-1.f, 1));
        level(42, "+1"); level(103, "0"); level(164, "-1");
        line(g, 44, 164, 498, 42, muted.withAlpha(.45f));
        // Same lookup as ShaperTable::processSlice, input -1..1 across the plot.
        // Output gain scales only the wet path, then DryWetMixer blends linearly:
        // out = (1-mix)*x + mix*gain*z. Static curve, before the DC filter.
        const float outGain = juce::Decibels::decibelsToGain(e.p(sh.trim));
        const bool plain = mixAmount>=1 && std::abs(outGain-1)<1e-4f;
        bool beyond = false;
        juce::Path blend;
        for (int i=0; i<=908; ++i) {
            const float x = i/454.f-1;
            float u = .5f*(1+off+gain*x);
            if (mode==0) u = std::clamp(u, 0.f, 1.f);
            if (mode==2) u -= std::floor(u);
            if (mode==1) u = 1-std::abs(1-(u-2*std::floor(.5f*u)));
            u += shift;
            if (u>1 || u<0) u -= std::floor(u);
            float j = std::clamp(u, 0.f, 1.f)*(tablefx::N-1);
            float z = std::clamp(tablefx::mix(a.lookup(j, blur), b.lookup(j, blur), frac), -1.f, 1.f);
            float m = (1-mixAmount)*x+mixAmount*outGain*z;
            beyond = beyond || std::abs(m)>1.001f;
            m = std::clamp(m, -1.f, 1.f);
            if (i==0) { p.startNewSubPath(44, 103-61*z); blend.startNewSubPath(44, 103-61*m); }
            else { p.lineTo(44+.5f*i, 103-61*z); blend.lineTo(44+.5f*i, 103-61*m); }
        }
        if (!plain) {
            // Device output in accent; the table curve stays visible as a thin line.
            g.setColour(white.withAlpha(.55f));
            g.strokePath(p, juce::PathStrokeType(1.2f));
            trace(g, blend, ac, 103);
        } else trace(g, p, ac, 103);
        S note = std::abs(outGain-1)<1e-4f ? S() : "Includes Output "+knobText(e, sh.trim);
        if (beyond) note += S(note.isEmpty() ? "" : ", ")+"levels beyond 1.0 cut off";
        label(g, note, 50, 44, 340, 16, muted, 12, left);
        quietNote();
        return;
    }
    const auto& ft = static_cast<const FilterTable&>(e);
    const int mode = int(e.p(ft.mode));
    const float fc = e.p(ft.cutoff), amount = e.p(ft.resonance)*.01f;
    const S hz = knobText(e, ft.cutoff);
    if (mode==3) {
        // Same tap positions as FilterTable::design() at 48 kHz; peak-normalised.
        title("RAW TAPS AT 48 kHz", hz);
        tick(44, "-256"); tick(271, "0"); tick(498, "256");
        level(42, "+1"); level(103, "0"); level(164, "-1");
        float taps[513] {}, peak = .00001f;
        for (int j=0; j<=512; ++j) {
            float x = (j-256)*tablefx::N*fc/(24*48000.f);
            if (std::abs(x)>=tablefx::N*.5f) continue;
            if (x<0) x += tablefx::N;
            x = std::min(x, float(tablefx::N-1));
            taps[j] = tablefx::mix(a.point(x), b.point(x), frac);
            peak = std::max(peak, std::abs(taps[j]));
        }
        for (int j=0; j<=512; ++j) {
            float y = 103-61*taps[j]/peak;
            if (!j) p.startNewSubPath(44, y); else p.lineTo(44+454.f*j/512, y);
        }
        trace(g, p, ac, 103);
        quietNote();
        return;
    }
    // Same magnitude law as FilterTable::design(): harmonic h = f * 24 / cutoff.
    title("TARGET MAGNITUDE (dB)", knobText(e, ft.mode)+sep+hz);
    auto axis = [](float f) { return 44+454*std::log(f/20.f)/std::log(1025.f); };
    for (int f : {20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000})
        tick(axis(float(f)), f<1000 ? S(f) : S(f/1000)+"k");
    for (int d : {10, 0, -10, -20, -30, -40, -50}) level(61.f-2*d, d==10 ? S("+10") : S(d));
    auto ordinate = [&](float f) {
        float h = f*24/fc;
        auto sample = [&](const tablefx::Frame& fr) {
            if (h>=tablefx::N/2) return 0.f;
            int k = int(h);
            return std::abs(fr.bins[size_t(k)]+(h-k)*(fr.bins[size_t(k)+1]-fr.bins[size_t(k)]));
        };
        float mag = tablefx::mix(sample(a), sample(b), frac);
        float v = std::clamp(std::pow(std::max(.006f, 1.65f*mag), amount), .001f, 3.f);
        return std::min(166.f, 61-40*std::log10(v));
    };
    p.startNewSubPath(44, ordinate(20));
    for (int i=1; i<=908; ++i) p.lineTo(44+.5f*i, ordinate(20*std::pow(1025.f, i/908.f)));
    trace(g, p, ac, 166);
    line(g, axis(fc), 39, axis(fc), 166, white.withAlpha(.6f));
    dot(g, axis(fc), ordinate(fc), 4, white);
    quietNote();
}
} // namespace tableview

inline void tables(juce::Graphics& g, int id, const Engine& e, juce::Colour accent, int page) {
    if (id==1) tableview::imprint(g, static_cast<const Convolver&>(e), accent, page);
    if (id==4 || id==7) tableview::curves(g, static_cast<const tablefx::Tables&>(e), id==7, accent);
}
} // namespace pwvis
