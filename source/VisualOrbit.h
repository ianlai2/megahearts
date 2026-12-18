#pragma once

namespace pwvis
{
inline void orbit(juce::Graphics& g, int, const Engine& e, juce::Colour accent, int page)
{
    using S = juce::String;
    constexpr int right = juce::Justification::centredRight;
    constexpr int centre = juce::Justification::centred;
    // Only constructor-assigned control indices are read from the instrument.
    const auto& o = static_cast<const Orbit&>(e);
    auto p = [&](int index) { return e.p(index); };
    auto opt = [&](int index) { return e.controls[size_t(index)].options[int(p(index))]; };
    auto pct = [](float f) { return S(100.f*f, 1) + "%"; };
    auto timeText = [](float ms) { return ms < 1000 ? S(ms,ms < 10 ? 1 : 0)+" ms" : S(ms*.001f,2)+" s"; };
    auto title = [&](int x,int w,S name,S detail) {
        label(g,name,x,9,w/2,18,white,13.f,juce::Justification::centredLeft,true);
        label(g,detail,x+w/2,9,w-w/2,18,accent,13.f,right);
    };
    auto foot = [&](int x,int w,S l,S r) {
        label(g,l,x,172,w/2,20,muted,12.f);
        label(g,r,x+w/2,172,w-w/2,20,muted,12.f,right);
    };
    auto graph = [&](int x,int w) {
        for(int k=0;k<=8;++k) {
            float a=x+w*k/8.f;
            line(g,a,39,a,163,grid);
        }
        for(int k=0;k<=4;++k) line(g,float(x),39.f+31*k,float(x+w),39.f+31*k,k==2?muted.withAlpha(.32f):grid);
    };
    auto trace = [&](int x,int w,auto value,juce::Colour ink,float stroke=1.8f) {
        juce::Path path;
        for(int k=0;k<=2*w;++k) {
            float y=101-60*Orbit::clip(value(float(k)/(2*w)),-1.f,1.f);
            if(!k) path.startNewSubPath(float(x),y);
            else path.lineTo(x+k*.5f,y);
        }
        g.setColour(ink.withMultipliedAlpha(.11f));
        g.strokePath(path,juce::PathStrokeType(stroke+4,juce::PathStrokeType::curved));
        g.setColour(ink);
        g.strokePath(path,juce::PathStrokeType(stroke,juce::PathStrokeType::curved));
    };
    auto envelope = [&](int x,int idx,S name) {
        const float a=p(idx), d=p(idx+1), s=p(idx+2), r=p(idx+3);
        title(x,338,name,"Sustain  "+pct(s));
        graph(x,338);
        // Include a 250 ms sustain interval for the note-off preview.
        const float scale=338/(a+d+r+250);
        float xs[]={float(x),x+a*scale,x+(a+d)*scale,x+338-r*scale,float(x+338)};
        float ys[]={161,41,161-120*s,161-120*s,161};
        juce::Path path;
        path.startNewSubPath(xs[0],ys[0]);
        for(int j=1;j<5;++j) path.lineTo(xs[j],ys[j]);
        g.setColour(accent);
        g.strokePath(path,juce::PathStrokeType(1.9f,juce::PathStrokeType::curved));
        path.closeSubPath();
        g.setGradientFill(juce::ColourGradient(accent.withAlpha(.32f),0,41,accent.withAlpha(.025f),0,161,false));
        g.fillPath(path);
        for(int j=1;j<4;++j) {
            line(g,xs[j],ys[j],xs[j],162,accent.withAlpha(.35f));
            dot(g,xs[j],ys[j],3,white);
        }
        foot(x,338,"A   "+timeText(a),"R   "+timeText(r));
        label(g,"D   "+timeText(d),x+109,172,120,20,muted,12.f,centre);
    };
    auto region = [&](int x,int w,int k) {
        const int b=o.sample;
        float start=p(b+1), stop=std::min(1.f,start+p(b+2));
        const bool table=k>=0 && p(k)==6;
        const bool grains=k>=0 && p(k)==10;
        if(table) { start=0; stop=1; }
        title(x,w,table?"FRAME POSITION":grains?"GRAIN POSITION":"SAMPLE REGION",
              table?opt(b+10)+" samples":grains?timeText(p(b+4)):opt(b+3));
        graph(x,w);
        float lo=x+w*start,hi=x+w*stop;
        g.setColour(accent.withAlpha(.16f));
        g.fillRect(lo,39.f,std::max(1.f,hi-lo),124.f);
        line(g,lo,39,lo,163,accent,2);
        line(g,hi,39,hi,163,accent,2);
        if(table || grains) {
            float mid=x+w*Orbit::clip(start+(table?1.f:p(b+2))*p(k+2));
            if(grains) {
                float reach=w*p(b+6);
                line(g,std::max(float(x),mid-reach),101,std::min(float(x+w),mid+reach),101,accent,5);
            }
            line(g,mid,39,mid,163,white,2);
            dot(g,mid,101,4,white);
            label(g,table?"Frame   "+pct(p(k+2)):"Spray   "+pct(p(b+6)),x,45,w,20,white,13,centre);
        } else label(g,"Root   MIDI "+S(int(p(b))),x,55,w,20,white,13,centre);
        foot(x,w,pct(start),pct(stop));
    };
    if(page<=2 && page>=0) {
        const int b=o.osc[page], type=int(p(b));
        const float shape=p(b+2);
        const float f=Orbit::hz(60+p(o.voice+4)+.01f*p(o.wheels)*p(o.voice+5)+p(b+4)+p(b+5)*.01f)*p(b+6)+p(b+7);
        if(type==6 || type>=9) region(18,442,b);
        else {
            title(18,442,"GEN "+S(page+1)+"   /   "+opt(b).toUpperCase(),type?"Shape   "+pct(shape):S());
            graph(18,442);
            if(type>=1 && type<=5) {
                const int n=int(p(b+8));
                const float detune=p(b+9);
                auto wave=[&](float ratio, juce::Colour ink,float weight) {
                    trace(18,442,[&](float t) {
                        return .94f*Orbit::shapeWave(type,Orbit::frac(2*t*ratio),.002f,shape);
                    },ink,weight);
                };
                for(int j=0;j<n && n>1;++j)
                    wave(std::exp2((2.f*j/(n-1)-1)*detune/1200),accent.withAlpha(.34f),1);
                wave(1,accent,2);
                foot(18,442,"Base at MIDI 60   "+S(f,2)+" Hz",S(n)+"x unison   /   "+S(detune,1)+" ct");
            } else if(type==7 || type==8) {
                // Fixed example noise, independent of the instrument's random generator.
                uint32_t seed=27;
                float v=0,prev=0,target=0;
                const float c=std::exp2(-shape*8);
                trace(18,442,[&](float t) {
                    seed^=seed<<13; seed^=seed>>17; seed^=seed<<5;
                    float rnd=float(seed>>8)/8388608.f-1;
                    if(type==7) {v+=c*(rnd-v);return .65f*v*std::sqrt((2-c)/c);}
                    const float phase=Orbit::frac(t*13);
                    if(phase<13.f/884) {prev=target;target=rnd;}
                    float u=shape>0?Orbit::clip(phase/shape):1;
                    return prev+(target-prev)*u*u*(3-2*u);
                },accent,1.35f);
                foot(18,442,"Example sequence",type==7?"Noise colour":"Step smoothing");
            } else label(g,"Select a source to enable this generator",18,65,442,24,muted,14,centre);
        }
        line(g,479,15,479,187,grid);
        title(498,224,"ROUTING","Output");
        for(int i=0;i<3;++i) {
            int idx=o.osc[i], y=51+49*i;
            auto ink=i==page?accent:p(idx)>0?white:muted;
            label(g,S(i+1)+"   "+opt(idx),498,y-10,91,20,ink,13);
            label(g,opt(idx+3),640,y-10,82,20,ink,13,right);
            line(g,591,float(y),640,float(y),ink.withAlpha(.55f));
            dot(g,640,float(y),2.5f,ink);
            line(g,498,y+16.f,722,y+16.f,grid,2);
            if(p(idx)>0) line(g,498,y+16.f,498+112*p(idx+1),y+16.f,ink,2);
        }
    } else if(page==4) {
        envelope(18,o.env,"AMPLITUDE");
        envelope(384,o.env+4,"MODULATION");
    } else if(page==5) {
        const int b=o.voice;
        title(18,338,"VOICE LIMIT",S(int(p(b)))+" / "+S(Orbit::poly));
        for(int i=0;i<Orbit::poly;++i) {
            g.setColour(i<p(b)?accent:grid);
            g.fillRoundedRectangle(18.f+21.3f*(i%16),37.f+14*(i/16),18.f,11.f,2.f);
        }
        const float vel=p(b+6);
        line(g,18,161,356,161,grid);
        line(g,18,161-56*(1-vel),356,105,accent,2);
        foot(18,338,"Velocity  0","127");
        envelope(384,o.env,"AMPLITUDE");
    } else if(page==6) {
        region(18,338,-1);
        int n=int(p(o.sample+5));
        title(384,338,"GRAIN OVERLAP",timeText(p(o.sample+4)));
        graph(384,338);
        for(int j=0;j<n;++j)
            trace(384,338,[&](float t) {return -1.f+.96f*(1-std::cos(Orbit::tau*Orbit::clip(t*(2-1.f/n)-float(j)/n)));},
                  j==0?accent:white.withAlpha(.48f),j==0?2.f:1.2f);
        foot(384,338,S(n)+"x density","Interval   "+timeText(p(o.sample+4)/n));
    } else if(page>=7 && page<=9) {
        const int b=o.lane[page-7],filter=int(p(b)),drive=int(p(b+4));
        const float cutoff=p(b+1), q=p(b+2), boost=juce::Decibels::decibelsToGain(p(b+5)), bias=p(b+6);
        title(18,338,"FILTER   /   "+opt(b).toUpperCase(),S(cutoff,0)+" Hz");
        graph(18,338);
        // Small-signal SVF response at MIDI 60, using a 48 kHz reference.
        const float fc=std::tan(Orbit::tau*.5f*cutoff/48000);
        trace(18,338,[&](float t){
            if(!filter || filter==5) return 0.f;
            float r=std::tan(Orbit::tau*.5f*20*std::exp2(t*std::log2(1000.f))/48000)/fc;
            float a=1-r*r, c=r/q;
            float num=(filter==2 || filter==7)?r*r:filter==3?r:filter==4?std::abs(a):1.f;
            return (filter>=6?2.f:1.f)*20*std::log10(std::max(.00001f,num/std::sqrt(a*a+c*c)))/36;
        },filter?accent:muted);
        if(filter) {
            float x=18+338*std::log10(cutoff/20)/3;
            line(g,x,39,x,163,white.withAlpha(.45f));
        }
        foot(18,338,"20 Hz   /   +/-36 dB","20 kHz");
        title(384,338,"DRIVE   /   "+opt(b+4).toUpperCase(),S(p(b+5),1)+" dB");
        graph(384,338);
        line(g,384,131,722,71,muted.withAlpha(.6f));
        trace(384,338,[&](float t){ return .5f*Orbit::drive(2*t-1,drive,boost,bias); },drive?accent:muted);
        foot(384,338,opt(b+7),"Send   "+opt(b+10));
    } else if(page==10) {
        for(int j=0;j<2;++j) {
            int x=18+366*j, b=o.lfo+j*4, wave=int(p(b));
            float phase=p(b+3);
            title(x,338,"LFO "+S(j+1)+"   /   "+opt(b).toUpperCase(),p(b+2)>0?opt(b+2):S(p(b+1),2)+" Hz");
            graph(x,338);
            trace(x,338,[&](float t) {
                float u=Orbit::frac(t*(wave==4?8:2)+phase);
                constexpr float levels[]={.6f,-.3f,.4f,-.9f,.8f,-.55f,.1f,-.21f};
                if(wave==4) return levels[std::min(7,int(t*8))];
                return .94f*Orbit::shapeWave(wave+1,u,0,.5f);
            },j?white:accent);
            foot(x,338,wave==4?"Example sequence":"2 cycles",wave==4?S():"Phase   "+pct(phase));
        }
    } else if(page==15) {
        title(18,704,"LANE MIXER","Gain   /   Send");
        for(int i=0;i<3;++i) {
            int y=57+49*i, idx=o.lane[i];
            bool solo=p(o.switches+2*i+1)>0, mute=p(o.switches+2*i)>0 || opt(idx+10)=="Mute";
            auto ink=mute?muted:accent;
            label(g,"LANE "+S(i+1),18,y-10,74,20,white);
            label(g,mute?"MUTED":solo?"SOLO":"ON",100,y-10,66,20,ink);
            float db=p(idx+9);
            line(g,176,float(y),531,float(y),grid,6);
            line(g,176,float(y),176+(db+96)*355/106,float(y),ink,5);
            line(g,498,y-8.f,498,y+8.f,white);
            label(g,S(db,1)+" dB",540,y-10,72,20,ink,13,right);
            label(g,opt(idx+10),625,y-10,97,20,white,13,right);
        }
    } else if(page==11 || (page>=16 && page<24)) {
        const bool macros=page==11;
        const int offset=macros?0:8*(page-16);
        int routes[8]={};
        for(int i=0;i<Orbit::routes;++i) {
            int source=int(p(o.matrix+3*i))-(macros?10:18+offset);
            if(source>=0 && source<8) ++routes[source];
        }
        title(18,704,macros?"MACROS":"AUTOMATION SLOTS","Assigned routes");
        for(int i=0;i<8;++i) {
            float f=.01f*p((macros?o.macro:o.automation+offset)+i);
            int x=18+i*89;
            label(g,S(macros?"M":"Slot ")+S(i+1+offset),x,34,81,18,white,13,centre);
            g.setColour(grid);
            g.fillRect(x+21,61,39,77);
            g.setColour(accent.withAlpha(.6f));
            g.fillRect(x+21.f,138-77*f,39.f,77*f);
            line(g,x+21.f,138-77*f,x+60.f,138-77*f,accent,2);
            label(g,pct(f),x,144,81,18,accent,13,centre);
            label(g,S(routes[i])+(routes[i]==1?" route":" routes"),x,171,81,18,muted,12,centre);
        }
    } else if(page==3 || (page>=12 && page<=14)) {
        bool cross=page==3;
        int first=cross?0:4*(page-12);
        title(18,704,cross?"CROSS MODULATION":"MODULATION MATRIX","Signed depth");
        for(int j=0;j<(cross?3:4);++j) {
            int b=cross?o.xmod+4*j:o.matrix+(first+j)*3;
            int y=cross?61+51*j:55+38*j;
            float depth=p(b+2);
            auto ink=p(b)>0?accent:muted;
            label(g,S(first+j+1),18,y-11,30,22,muted);
            label(g,opt(b),55,y-11,90,22,ink,14);
            line(g,148,float(y),198,float(y),ink);
            line(g,193,y-4.f,198,float(y),ink);
            line(g,193,y+4.f,198,float(y),ink);
            label(g,cross?"Gen "+S(j+1)+"   /   "+opt(b+1):opt(b+1),218,y-11,151,22,white,14);
            line(g,381,float(y),645,float(y),grid,5);
            line(g,513,y-8.f,513,y+8.f,muted);
            line(g,513,float(y),513+132*depth,float(y),ink,4);
            dot(g,513+132*depth,float(y),3,ink);
            label(g,pct(depth),649,y-11,73,22,ink,13,right);
        }
    }
}
}

