#pragma once

namespace pwvis {
// Set by EditorSlots.h, which draws Enable, Mute and Solo over the key strip.
inline bool laneButtons = false;
inline void rack(juce::Graphics& g, int id, const Engine& e, juce::Colour accent, int page)
{
    using Str = juce::String;
    constexpr auto centre = juce::Justification::centred;
    constexpr auto right = juce::Justification::centredRight;
    // Only control values (Engine::p atomics), constructor-time indices and the
    // atomic viewRate are read from Rack. Filter state, smoothed values, the
    // audio thread's active list and modulation are never inspected.
    const auto& r = static_cast<const Rack&>(e);
    const bool bands = id == 5;
    // Lane state as Rack::update() derives it: Enabled (hidden), Mute and Solo.
    #if defined(PW_RACK_MODEL) && PW_RACK_MODEL
    constexpr int maxSlots = Rack::maxSlots;
#else
    constexpr int maxSlots = 3;
#endif
    // Loaded effects per lane in playing order: name, Mix control, not bypassed.
    struct Fx { Str name; int mix = -1; bool on = true; } fx[7][maxSlots];
    int active[5]{}, count = 0, effects[7]{};
    bool on[7]{}, mute[7]{}, soloed[7]{}, solo = false, bandSolo = false;
    for (int n = 0; n < 7; ++n) {
        const auto& l = r.lanes[n];
        const bool band = bands && n > 0 && n < 6;
        on[n] = e.p(l.status) > .5f;
        mute[n] = e.p(l.muteId) > .5f;
        soloed[n] = on[n] && e.p(l.soloId) > .5f;
        solo |= soloed[n];
        bandSolo |= band && soloed[n];
        if (band && on[n]) active[count++] = n;
        auto load = [&](int type, int mix, bool active_) {
            if (const int kind = int(e.p(type))) fx[n][effects[n]++] = {e.controls[size_t(type)].options[kind], mix, active_};
        };
#if defined(PW_RACK_MODEL) && PW_RACK_MODEL
        for (int j = 0; j < r.slotCount(n); ++j)
            load(r.slotIds[n][j].type, r.slotIds[n][j].mix, e.p(r.slotIds[n][j].on) > .5f);
#else
        const bool reverse = e.p(l.order) > .5f;
        for (int j = 0; j < 3; ++j) { const int k = reverse ? 2-j : j; load(l.type[k], l.param[3*k+2], true); }
#endif
    }
    // Divide: a soloed Pre FX with no soloed band outputs Pre FX alone.
    const bool preOnly = bands && soloed[0] && !bandSolo;
    // The editor's page list: every control group in creation order, without the
    // groups Panel::rackHidesGroup() leaves out (EditorSlots.h). Keep both in step.
    juce::StringArray groups;
    for (const auto& c : e.controls) {
#if defined(PW_RACK_MODEL) && PW_RACK_MODEL
        if (c.group == "Routes" || c.group.startsWith("Matrix ")) continue;
#endif
        groups.addIfNotAlreadyThere(c.group);
    }
    const Str shown = groups[page];
    auto laneName = [&](int n) -> Str {
        if (!bands) return "Lane "+Str(n+1);
        return n == 0 ? Str("Pre FX") : n == 6 ? Str("Post FX") : "Band "+Str(n);
    };
    auto selected = [&](int n) { return shown == laneName(n); };
    // enabled = the lane processes its input. Divide drops a lane that is not
    // enabled (Pre FX: silence when muted); Relay passes its input on dry.
    auto enabled = [&](int n) {
        if (!on[n] || mute[n]) return false;
        if (!bands) return !solo || soloed[n];
        if (n == 0) return true;
        if (preOnly || mute[0]) return false; // muted Pre FX feeds the bands silence
        return n == 6 || !bandSolo || soloed[n];
    };
    auto state = [&](int n) -> Str {
        if (!on[n]) return "OFF";
        if (mute[n]) return "MUTE";
        if (!enabled(n)) return "EXCL";
        if (soloed[n]) return "SOLO";
        return "ON";
    };
    auto text = [&](int k) { return controlText(e, k); };
    if (bands) {
        // Each leaf is its LR4 low-pass multiplied by every preceding
        // high-pass. Matched all-pass sections have unity magnitude.
        // Rack::coeff() uses the bilinear warp tan(pi*f/fs) at the host rate.
        constexpr float pi = 3.14159265359f, left = 52.f, width = 656.f, top = 42.f, base = 130.f;
        constexpr int steps = 328; // 2 px per column
        float rate = r.viewRate.load(std::memory_order_relaxed);
        if (!(rate >= 8000.f)) rate = 48000.f;
        // Rack::splitFrequency() is the DSP's own effective split (neighbour
        // limits applied), so curves and labels cannot drift from the audio.
        float cuts[4]{}, warped[4]{};
        for (int i = 0; i+1 < count; ++i) {
            cuts[i] = r.splitFrequency(active[i]-1);
            warped[i] = std::tan(pi*std::min(cuts[i]/rate, .46f));
        }
        auto xAt = [=](float hz) { return left + width * std::log10(hz/20.f) / 3.f; };
        label(g,"LR4  /  "+Str(rate*.001f,1)+" kHz",18,9,153,18,white,13.f,juce::Justification::centredLeft,true);
        for (int i = 0; i+1 < count; ++i) {
            int x = 184+i*137;
            label(g,"S"+Str(active[i]),x,9,26,18,muted,12.f);
            // The Split knob text already shows the effective frequency.
            label(g,text(r.crossover[active[i]-1]),x+27,9,96,18,accent,14.f,
                  juce::Justification::centredLeft,true);
        }
        if (count < 2)
            label(g, count ? "FULL RANGE" : "ALL BANDS OFF",185,9,170,18,accent,13.f);
        for (int hz : {20,50,100,200,500,1000,2000,5000,10000,20000}) {
            float x = xAt(float(hz));
            line(g,x,39,x,base+2,grid);
            label(g,hz < 1000 ? Str(hz) : Str(hz/1000)+"k",juce::roundToInt(x)-22,134,44,18,muted,12.f,centre);
        }
        // Linear magnitude axis: unity, half (-6.02 dB, the LR4 crossing) and zero.
        const float levels[3] = {top, (top+base)*.5f, base};
        const char* names[3] = {"0 dB", "-6 dB", "-inf"};
        for (int k = 0; k < 3; ++k) {
            line(g,left,levels[k],left+width,levels[k],grid);
            label(g,names[k],2,juce::roundToInt(levels[k])-8,left-6,16,muted,12.f,right);
        }
        float mag[5][steps+1];
        juce::Path curves[5];
        const float nyquist = .4999f*rate;
        for (int s = 0; s <= steps; ++s) {
            const float x = left+2.f*s;
            const float hz = std::min(nyquist, 20.f * std::pow(1000.f,float(s)/steps));
            const float w = std::tan(pi*hz/rate);
            float rest = 1.f;
            for (int i = 0; i < count; ++i) {
                float magnitude = rest;
                if (i+1 < count) {
                    float a = w / warped[i];
                    magnitude = rest / (1.f + a*a*a*a);
                    rest -= magnitude;
                }
                mag[i][s] = magnitude;
                float y = base - (base-top)*magnitude;
                if (s == 0) curves[i].startNewSubPath(x,y);
                else curves[i].lineTo(x,y);
            }
        }
        auto colourOf = [&](int i) {
            int n = active[i];
            return !enabled(n) ? muted.withAlpha(.45f) : selected(n) ? white
                   : accent.interpolatedWith(white, float(n-1)*.14f);
        };
        for (int i = 0; i < count; ++i) {
            auto c = colourOf(i);
            juce::Path fill(curves[i]);
            fill.lineTo(left+width,base);
            fill.lineTo(left,base);
            fill.closeSubPath();
            g.setGradientFill(juce::ColourGradient(c.withMultipliedAlpha(.24f),0.f,top,
                                                   c.withMultipliedAlpha(.025f),0.f,base,false));
            g.fillPath(fill);
        }
        // The selected band is stroked last so other bands never cover it.
        for (int pass = 0; pass < 2; ++pass)
            for (int i = 0; i < count; ++i) {
                const bool focus = selected(active[i]);
                if (focus != (pass == 1)) continue;
                g.setColour(colourOf(i));
                g.strokePath(curves[i],juce::PathStrokeType(focus ? 2.6f : 1.8f));
            }
        for (int i = 0; i+1 < count; ++i) {
            float x = xAt(cuts[i]);
            line(g,x,35,x,base,accent.withAlpha(.45f));
            dot(g,x,36,3,accent);
        }
        // Band names sit in the middle of each band, inside the fill under its
        // own curve or just above a low peak, and only where no other curve,
        // split marker or name crosses the 26x18 box.
        juce::Rectangle<float> placed[5];
        int used = 0;
        for (int i = 0; i < count; ++i) {
            const float a = i ? xAt(cuts[i-1]) : left, b = i+1 < count ? xAt(cuts[i]) : left+width;
            const float cx = std::clamp((a+b)*.5f, left+15.f, left+width-15.f);
            const int c0 = std::clamp(int((cx-13.f-left)*.5f), 0, steps), c1 = std::clamp(int((cx+13.f-left)*.5f)+1, 0, steps);
            auto yOf = [&](int band, int s) { return base - (base-top)*mag[band][s]; };
            float lowest = top, highest = base;
            for (int s = c0; s <= c1; ++s) {
                lowest = std::max(lowest, yOf(i,s));
                highest = std::min(highest, yOf(i,s));
            }
            auto clear = [&](juce::Rectangle<float> box) {
                if (box.getY() < 29.f || box.getBottom() > base-1.f) return false;
                for (int j = 0; j < count; ++j)
                    for (int s = c0; s <= c1; ++s) {
                        const float y = yOf(j,s);
                        if (y > box.getY()-2.f && y < box.getBottom()+2.f) return false;
                    }
                for (int j = 0; j+1 < count; ++j) {
                    const float x = xAt(cuts[j]);
                    if (x > box.getX()-2.f && x < box.getRight()+2.f) return false;
                }
                for (int k = 0; k < used; ++k)
                    if (placed[k].expanded(2.f).intersects(box)) return false;
                return true;
            };
            juce::Rectangle<float> below(cx-13.f, lowest+4.f, 26.f, 18.f), above(cx-13.f, highest-21.f, 26.f, 18.f);
            juce::Rectangle<float> box;
            if (clear(below)) box = below;
            else if (clear(above)) box = above;
            else continue;
            placed[used++] = box;
            label(g,"B"+Str(active[i]),int(box.getX())-4,int(box.getY()),34,18,colourOf(i),14.f,centre,true);
        }
    } else {
        // A run of parallel links shares one input and one summing junction.
        int ends[7]{}, groups = 0;
        for (int n = 0; n < 7; ++n)
            if (n == 6 || e.p(r.lanes[n].link) < .5f) ends[groups++] = n+1;
        label(g,"SIGNAL FLOW",18,9,113,18,white,13.f,juce::Justification::centredLeft,true);
        label(g,Str(groups)+(groups == 1 ? " STAGE" : " STAGES"),139,9,83,18,accent,13.f);
        // The sum setting applies only inside parallel groups.
        label(g,"PARALLEL SUM:  "+text(r.sumMode).toUpperCase(),226,9,170,18,muted,12.f);
        label(g,"IN   "+text(r.trim),400,9,100,18,muted,12.f,right);
        label(g,"OUT   "+text(r.master),506,9,112,18,muted,12.f,right);
        label(g,"MIX   "+text(r.blendId),625,9,96,18,accent,12.f,right);
        const juce::Colour wire = accent.withAlpha(.7f);
        constexpr float mid = 91.f;   // stacked lanes end above the link chips (y 149)
        dot(g,18,mid,3.5f,accent);
        dot(g,722,mid,3.5f,accent);
        int start = 0;
        for (int stage = 0; stage < groups; ++stage) {
            int end = ends[stage], size = end-start;
            // Rack::series feeds every lane the stage input; a lane that is
            // off, muted or excluded by solo passes it on dry, so every wire
            // carries signal. Dim boxes mark the dry lanes.
            float dx = 696.f/groups;
            float x = 26.f + dx*stage;
            float h = std::min(98.f,116.f/size);
            int w = int(dx)-24;
            int bx = juce::roundToInt(x)+12;
            line(g,x-8,mid,x,mid,wire,1.5f);
            if (stage == groups-1) line(g,x+dx-8,mid,x+dx,mid,wire,1.5f);
            if (size > 1) {
                float range = (size-1)*h*.5f;
                line(g,x,mid-range,x,mid+range,wire);
                line(g,x+dx-8,mid-range,x+dx-8,mid+range,wire);
                // The rack's own input and output dots already mark the ends.
                if (stage > 0) dot(g,x,mid,2.5f,accent);
                if (stage < groups-1) dot(g,x+dx-8,mid,2.5f,accent);
            }
            for (int n = start; n < end; ++n) {
                auto& l = r.lanes[n];
                const bool wet = enabled(n), focus = selected(n);
                auto c = wet ? accent : muted.withAlpha(.6f);
                auto ink = focus ? white : c;
                float cy = mid + (n-start-(size-1)*.5f)*h;
                int y = juce::roundToInt(cy-h*.5f)+2, height = int(h)-4;
                const float font = height >= 16 ? 12.f : 11.f;
                line(g,x,cy,float(bx),cy,wire,1.5f);
                line(g,float(bx+w),cy,x+dx-8,cy,wire,1.5f);
                g.setColour(c.withMultipliedAlpha(focus ? .17f : .065f));
                g.fillRoundedRectangle(float(bx),float(y),float(w),float(height),4.f);
                g.setColour(ink.withMultipliedAlpha(focus ? 1.f : .52f));
                g.drawRoundedRectangle(float(bx)+.5f,float(y)+.5f,float(w-1),float(height-1),4.f,1.f);
                // Three rows fit; a longer chain ends with how many more there are.
                auto row = [&](int j) -> Str {
                    if (j == 2 && effects[n] > 3) return "+"+Str(effects[n]-2)+" more";
                    return j < effects[n] ? fx[n][j].name : Str("-");
                };
                auto lit = [&](int j) { return wet && j < effects[n] && fx[n][j].on; };
                if (size == 1) {
                    const Str now = state(n);
                    label(g,now == "ON" ? "L"+Str(n+1) : "L"+Str(n+1)+"  "+now,bx+2,y+4,w-4,19,ink,
                          now == "ON" ? 14.f : 13.f,centre,true);
                    for (int j = 0; j < 3; ++j)
                        label(g,row(j),bx+2,y+24+16*j,w-4,16,lit(j) ? white : muted,12.f,centre);
                    int barW = std::min(w-18,96);
                    float a = float(bx+(w-barW)/2);
                    line(g,a,y+81.f,a+barW,y+81.f,grid,3.f);
                    if (wet) line(g,a,y+81.f,a+barW*e.p(l.mixId),y+81.f,c,3.f);
                } else {
                    Str title = "L"+Str(n+1)+"    "+state(n);
                    if (w >= 240) {
                        label(g,title,bx+10,y,76,height,ink,font,juce::Justification::centredLeft,true);
                        int span = (w-90)/3;
                        for (int j = 0; j < 3; ++j)
                            label(g,row(j),bx+86+j*span,y,span,height,lit(j) ? white : muted,font,centre);
                    } else {
                        if (height > 32) {
                            label(g,title,bx,y,w,height/2,ink,12.f,centre,true);
                            label(g,Str(effects[n])+" FX",bx,y+height/2,w,height/2,muted,12.f,centre);
                        } else label(g,title,bx,y,w,height,ink,font,centre,true);
                    }
                }
            }
            start = end;
        }
    }
    line(g,18,157,722,157,grid);
    // Keep a fixed seven-column key even when adjacent splits are only 1 Hz apart.
    for (int n = 0; n < 7; ++n) {
        int x = 20+100*n;
        bool focus = selected(n);
        auto c = enabled(n) ? accent : muted;
        if (focus) line(g,float(x+3),157,float(x+97),157,accent,2.f);
        if (n != 0) line(g,float(x),165,float(x),193,grid);
        Str name = bands ? (n == 0 ? Str("PRE") : n == 6 ? Str("POST") : "B"+Str(n))
                         : "L"+Str(n+1);
        if (laneButtons) label(g,name,x+3,164,32,16,focus ? white : c,12.f,centre,true);
        else label(g,name+"   "+state(n),x,161,100,16,focus ? white : c,12.f,centre,true);
        const auto& lane = r.lanes[n];
        // Gain, then pan when off centre, both as the knobs print them.
        Str info = text(lane.gainId);
        if (e.p(lane.panId) != .5f) info << "  " << text(lane.panId);
        if (!enabled(n)) info = (laneButtons ? state(n)+"  " : Str())+Str(effects[n])+" FX";
        else if (bands && n > 0 && n < 6 && e.p(lane.postId) < 1.f)
            info = "Post "+text(lane.postId);
        label(g,info,x+2,178,96,16,muted,info.length() > 12 ? 11.f : 12.f,centre);
        // One bar per loaded effect, filled to its Mix.
        for (int j = 0; j < effects[n]; ++j) {
            const float w = 76.f/float(std::max(3,effects[n])), a = float(x+12)+w*float(j);
            line(g,a,195,a+w-3.f,195,grid,2.f);
            line(g,a,195,a+(w-3.f)*.01f*e.p(fx[n][j].mix),195,fx[n][j].on ? c : muted,2.f);
        }
    }
}
} // namespace pwvis
