#pragma once

namespace pwvis {
inline void rack(juce::Graphics& g, int id, const Engine& e, juce::Colour accent, int page)
{
    using Str = juce::String;
    constexpr auto centre = juce::Justification::centred;
    constexpr auto right = juce::Justification::centredRight;
    // Only control indices are read from Rack. The filter state and the audio
    // thread's smoothed values, active list and modulation are never inspected.
    const auto& r = static_cast<const Rack&>(e);
    const bool bands = id == 5;
    int mode[7]{}, active[5]{}, count = 0, effects[7]{}, slots[7][3]{};
    bool solo = false;
    for (int n = 0; n < 7; ++n) {
        const auto& l = r.lanes[n];
        mode[n] = int(e.p(l.status));
        solo |= mode[n] == 3;
        if (bands && n > 0 && n < 6 && mode[n]) active[count++] = n;
        for (int j = 0; j < 3; ++j) {
            slots[n][j] = int(e.p(l.type[j]));
            effects[n] += slots[n][j] != 0;
        }
    }
    auto selected = [=](int n) { return page == n+1 || page == 8+n/2; };
    auto enabled = [&](int n) {
        if (bands && (n == 0 || n == 6)) return mode[n] != 0;
        return mode[n] != 0 && (!solo || mode[n] == 3) && (!bands || mode[n] != 2);
    };
    auto state = [&](int n) -> Str {
        if (mode[n] == 0) return "OFF";
        // Relay solo excludes a muted lane too; only Divide keeps MUTE.
        if (!enabled(n)) return mode[n] == 2 && (bands || !solo) ? "MUTE" : "EXCL";
        if (mode[n] == 2) return "DRY";
        if (mode[n] == 3) return "SOLO";
        return "ON";
    };
    // Rack treats gain at or below -89.99 dB as silence.
    auto db = [](float v) { return v <= -89.99f ? Str("-inf dB") : (v > 0 ? Str("+") : Str()) + Str(v,1) + " dB"; };
    if (bands) {
        // Each leaf is its LR4 low-pass multiplied by every preceding
        // high-pass. Matched all-pass sections have unity magnitude.
        constexpr float pi = 3.14159265359f, left = 32.f, width = 676.f;
        float last = 59, cuts[4]{}, warped[4]{};
        for (int i = 0; i+1 < count; ++i) {
            last = std::clamp(e.p(r.crossover[active[i]-1]), last+1.f, 12000.f-(count-2-i));
            cuts[i] = last;
            warped[i] = std::tan(pi*last/48000.f);
        }
        auto xAt = [=](float hz) { return left + width * std::log10(hz/20.f) / 3.f; };
        label(g,"LR4  /  48 kHz MODEL",18,9,153,18,white,13.f,juce::Justification::centredLeft,true);
        for (int i = 0; i+1 < count; ++i) {
            int x = 184+i*137;
            label(g,"S"+Str(active[i]),x,9,26,18,muted,12.f);
            label(g,Str(juce::roundToInt(cuts[i]))+" Hz",x+27,9,96,18,accent,14.f,juce::Justification::centredLeft,true);
        }
        if (count < 2)
            label(g, count ? "FULL RANGE" : "ALL BANDS OFF",185,9,170,18,accent,13.f);
        for (int hz : {20,50,100,200,500,1000,2000,5000,10000,20000}) {
            float x = xAt(float(hz));
            line(g,x,39,x,132,grid);
            label(g,hz < 1000 ? Str(hz) : Str(hz/1000)+"k",juce::roundToInt(x)-22,134,44,18,muted,12.f,centre);
        }
        for (float y : {42.f,86.f,130.f}) line(g,left,y,left+width,y,grid);
        juce::Path curves[5];
        for (int s = 0; s <= 338; ++s) {
            const float x = left+2.f*s;
            const float w = std::tan(pi*20.f/48000.f * std::pow(1000.f,float(s)/338.f));
            float rest = 1.f;
            for (int i = 0; i < count; ++i) {
                float magnitude = rest;
                if (i+1 < count) {
                    float a = w / warped[i];
                    magnitude = rest / (1.f + a*a*a*a);
                    rest -= magnitude;
                }
                float y = 130.f - 88.f*magnitude;
                if (s == 0) curves[i].startNewSubPath(x,y);
                else curves[i].lineTo(x,y);
            }
        }
        for (int i = 0; i < count; ++i) {
            int n = active[i];
            auto c = !enabled(n) ? muted.withAlpha(.45f) : selected(n) ? white
                      : accent.interpolatedWith(white, float(n-1)*.14f);
            juce::Path fill(curves[i]);
            fill.lineTo(left+width,130.f);
            fill.lineTo(left,130.f);
            fill.closeSubPath();
            g.setGradientFill(juce::ColourGradient(c.withMultipliedAlpha(.24f),0.f,42.f,
                                                   c.withMultipliedAlpha(.025f),0.f,130.f,false));
            g.fillPath(fill);
            g.setColour(c);
            g.strokePath(curves[i],juce::PathStrokeType(selected(n) ? 2.6f : 1.8f));
            int a = int(i ? xAt(cuts[i-1]) : left);
            int b = int(i+1 < count ? xAt(cuts[i]) : left+width);
            if (b-a > 42) label(g,"B"+Str(n),a,60,b-a,20,c,14.f,centre,true);
        }
        for (int i = 0; i+1 < count; ++i) {
            float x = xAt(cuts[i]);
            line(g,x,35,x,130,accent.withAlpha(.45f));
            dot(g,x,36,3,accent);
        }
    } else {
        // A run of parallel links shares one input and one summing junction.
        int ends[7]{}, groups = 0;
        for (int n = 0; n < 7; ++n)
            if (n == 6 || e.p(r.lanes[n].link) < .5f) ends[groups++] = n+1;
        label(g,"SIGNAL FLOW",18,9,113,18,white,13.f,juce::Justification::centredLeft,true);
        label(g,Str(groups)+(groups == 1 ? " STAGE" : " STAGES"),139,9,83,18,accent,13.f);
        label(g,e.p(r.sumMode) > .5f ? "PARALLEL  /  ADD" : "PARALLEL  /  AVERAGE",226,9,166,18,muted,12.f);
        label(g,"IN   "+db(e.p(r.trim)),400,9,100,18,muted,12.f,right);
        label(g,"OUT   "+db(e.p(r.master)),506,9,112,18,muted,12.f,right);
        label(g,"MIX   "+Str(juce::roundToInt(e.p(r.blendId)))+"%",625,9,96,18,accent,12.f,right);
        const juce::Colour wire = accent.withAlpha(.7f);
        constexpr float mid = 94.f;
        dot(g,18,mid,3.5f,accent);
        dot(g,722,mid,3.5f,accent);
        int start = 0;
        for (int stage = 0; stage < groups; ++stage) {
            int end = ends[stage], size = end-start;
            float dx = 696.f/groups;
            float x = 26.f + dx*stage;
            float h = std::min(98.f,122.f/size);
            int w = int(dx)-24;
            int bx = juce::roundToInt(x)+12;
            line(g,x-8,mid,x,mid,wire,1.5f);
            if (stage == groups-1) line(g,x+dx-8,mid,x+dx,mid,wire,1.5f);
            if (size > 1) {
                float range = (size-1)*h*.5f;
                line(g,x,mid-range,x,mid+range,wire);
                line(g,x+dx-8,mid-range,x+dx-8,mid+range,wire);
                dot(g,x,mid,2.5f,accent);
                dot(g,x+dx-8,mid,2.5f,accent);
            }
            for (int n = start; n < end; ++n) {
                auto& l = r.lanes[n];
                bool on = enabled(n), focus = selected(n);
                auto c = on ? accent : muted.withAlpha(.6f);
                auto ink = focus ? white : c;
                float cy = mid + (n-start-(size-1)*.5f)*h;
                int y = juce::roundToInt(cy-h*.5f)+2, height = int(h)-4;
                line(g,x,cy,float(bx),cy,on ? wire : grid,1.5f);
                line(g,float(bx+w),cy,x+dx-8,cy,on ? wire : grid,1.5f);
                g.setColour(c.withMultipliedAlpha(focus ? .17f : .065f));
                g.fillRoundedRectangle(float(bx),float(y),float(w),float(height),4.f);
                g.setColour(ink.withMultipliedAlpha(focus ? 1.f : .52f));
                g.drawRoundedRectangle(float(bx)+.5f,float(y)+.5f,float(w-1),float(height-1),4.f,1.f);
                const bool reverse = e.p(l.order) > .5f;
                if (size == 1) {
                    label(g,"L"+Str(n+1),bx,y+4,w,19,ink,14.f,centre,true);
                    for (int j = 0; j < 3; ++j) {
                        int k = reverse ? 2-j : j;
                        auto effect = slots[n][k];
                        auto title = effect ? e.controls[size_t(l.type[k])].options[effect]
                                            : Str::charToString("ABC"[k]) + "  -";
                        label(g,title,bx+2,y+24+16*j,w-4,16,on && effect ? white : muted,12.f,centre);
                    }
                    int barW = std::min(w-18,96);
                    float a = float(bx+(w-barW)/2);
                    line(g,a,y+81.f,a+barW,y+81.f,grid,3.f);
                    if (on && mode[n] != 2) line(g,a,y+81.f,a+barW*e.p(l.param[11])*.01f,y+81.f,c,3.f);
                } else {
                    Str title = "L"+Str(n+1)+"    "+state(n);
                    if (w >= 240) {
                        label(g,title,bx,y,67,height,ink,12.f,centre,true);
                        for (int j = 0; j < 3; ++j) {
                            int k = reverse ? 2-j : j;
                            int num = slots[n][k];
                            auto name = num ? e.controls[size_t(l.type[k])].options[num]
                                            : Str::charToString("ABC"[k]) + "  -";
                            int span = (w-70)/3;
                            label(g,name,bx+68+j*span,y,span,height,on && num ? white : muted,12.f,centre);
                        }
                    } else {
                        if (height > 32) {
                            label(g,title,bx,y,w,height/2,ink,12.f,centre,true);
                            label(g,Str(effects[n])+" FX",bx,y+height/2,w,height/2,muted,12.f,centre);
                        } else label(g,title,bx,y,w,height,ink,12.f,centre,true);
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
        label(g,name+"   "+state(n),x,161,100,16,focus ? white : c,12.f,centre,true);
        Str info = db(e.p(r.lanes[n].param[9]));
        if (!enabled(n) || mode[n] == 2) info = Str(effects[n])+" FX";
        else if (bands && n > 0 && n < 6 && e.p(r.lanes[n].link) < 100.f)
            info = "Post "+Str(e.p(r.lanes[n].link),1)+"%";
        label(g,info,x,177,100,16,muted,12.f,centre);
        const auto& lane = r.lanes[n];
        if (effects[n]) {
            bool reverse = e.p(lane.order) > .5f;
            for (int j = 0; j < 3; ++j) {
                int k = reverse ? 2-j : j;
                float a = float(x+12+26*j);
                line(g,a,195,a+23,195,grid,2.f);
                if (slots[n][k]) line(g,a,195,a+.23f*e.p(lane.param[3*k+2]),195,c,2.f);
            }
        }
    }
}
} // namespace pwvis

