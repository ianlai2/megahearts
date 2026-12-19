#pragma once
#include "Engine.h"
#include "HostText.h"
#include "Filters.h" // pw::TailSleep
#include "Motion.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <vector>

// A stereo rack with 21 independently stateful units. No storage is grown by process().
struct Rack final : Engine
{
    static constexpr float pi = 3.14159265359f;
    static float clip(float v) { return std::clamp(v, 0.f, 1.f); }
    static float gainDb(float db) { return std::exp2(db * 0.1660964047f); }
    static float hz(float position) { return 30.f * std::exp2(position * 9.228819f); }
    static float coeff(float freq, float sr) { return std::tan(pi * std::min(freq / sr, .46f)); }
    static float follow(float old, float in, float up, float down)
    { return old + (in > old ? up : down) * (in - old); }

    struct Pair
    {
        float l=0, r=0;
        Pair operator+(Pair other) const { return {l + other.l, r + other.r}; }
        Pair operator-(Pair other) const { return {l - other.l, r - other.r}; }
        Pair operator*(float f) const { return {l*f, r*f}; }
        float peak() const { return std::max(std::abs(l), std::abs(r)); }
        Pair safe() const { return {std::clamp(l,-16.f,16.f),std::clamp(r,-16.f,16.f)}; }
    };
    static Pair blend(Pair a, Pair b, float f) { return a + (b - a) * f; }

    // Integrator states retain their physical meaning when cutoff is automated.
    struct Filter
    {
        Pair ic1, ic2, lp, bp, hp;
        void tick(Pair x, float g, float k=1.414213562f)
        {
            hp = (x - ic1*(g+k) - ic2)*(1.f/(1.f+g*(g+k)));
            bp = ic1 + hp*g;
            lp = ic2 + bp*g;
            ic1 = bp*2.f - ic1;
            ic2 = lp*2.f - ic2;
        }
        Pair allpass(Pair x, float g)
        {
            tick(x,g);
            return x - bp*2.828427124f;
        }
    };
    // Crossover path in double precision (float left -110 dBFS residuals on
    // low-frequency material; double reaches the reference's noise floor).
    struct PairD
    {
        double l=0, r=0;
        PairD() = default;
        PairD(double a,double b):l(a),r(b) {}
        explicit PairD(Pair p):l(p.l),r(p.r) {}
        Pair f() const { return {float(l),float(r)}; }
        PairD operator+(PairD o) const { return {l+o.l,r+o.r}; }
        PairD operator-(PairD o) const { return {l-o.l,r-o.r}; }
        PairD operator*(double k) const { return {l*k,r*k}; }
    };
    struct FilterD
    {
        PairD ic1, ic2, lp, bp, hp;
        void tick(PairD x, double g, double k=1.4142135623730951)
        {
            hp = (x - ic1*(g+k) - ic2)*(1./(1.+g*(g+k)));
            bp = ic1 + hp*g;
            lp = ic2 + bp*g;
            ic1 = bp*2. - ic1;
            ic2 = lp*2. - ic2;
        }
        PairD allpass(PairD x, double g)
        {
            tick(x,g);
            return x - bp*2.8284271247461903;
        }
    };
    struct Split
    {
        FilterD first, second, align[5], reference;
        double g=0;
        PairD cut(PairD& residual)
        {
            auto all = first.allpass(residual, g);
            second.tick(first.lp,g);
            residual = all - second.lp;
            return second.lp;
        }
    };

    enum Type { empty, saturate, fold, crush, lowPass, highPass, bandPass, notch,
                peakEq, tilt, compressor, gate, transient, width, autopan, tremolo,
                chorus, flanger, phaser, echo, pingPong, haas, comb, limiter,
                disperse, ringMod, tapeStop };
    struct Unit
    {
        int mode=empty, head=0, filled=0, counter=0;
        float sr=48000, a=0,b=0,mix=1, g=0,k=1, rate=0, phase=0, env=0, slow=0,
              aux=0, time=0, att=0,rel=0, delay=0;
        Filter f[12];
        Pair held;
        std::vector<Pair> mem;

        void reset(int next)
        {
            head=filled=counter=0;
            phase=env=slow=aux=delay=0;
            held={};
            for (auto& filter:f) filter={};
            mode=next;
        }
        void prepare(float sampleRate)
        {
            sr=sampleRate;
            mem.resize(static_cast<size_t>(std::ceil(sr*1.25f))+8);
            reset(empty);
        }
        Pair read(float samples) const
        {
            samples=std::clamp(samples,1.f,float(mem.size()-2));
            const auto d=int(samples);
            if (filled<d) return {};
            int i=head-d;
            if(i<0) i+=int(mem.size());
            auto prev=i>0?i-1:int(mem.size()-1);
            return blend(mem[i],filled>d?mem[prev]:Pair{},samples-d);
        }
        void write(Pair x)
        {
            mem[head]=x.safe();
            if (++head >= int(mem.size())) head=0;
            if (filled < int(mem.size())) ++filled;
        }
        void configure(int type, float amount, float tone, float wet)
        {
            if (type!=mode) reset(type);
            a=amount; b=tone; mix=wet;
            if (!mode) return;
            switch(mode)
            {
                case saturate: g=1.f+24.f*a*a; k=2.f*b-1.f; aux=std::tanh(k); break;
                case fold: g=1.f+16.f*a*a; k=1.f+5.f*b; break;
                case crush: g=std::exp2(15.f-14.f*a); break;
                case lowPass: case highPass: case bandPass: case notch: case disperse:
                    g=coeff(hz(a),sr); k=2.f-1.88f*b; break;
                case peakEq: case tilt: g=coeff(hz(a),sr); k=gainDb((b-.5f)*30.f); break;
                case compressor: case gate: case transient: case limiter:
                    att=1.f-std::exp(-1.f/(.001f*sr));
                    rel=1.f-std::exp(-1.f/((.012f+.55f*b*b)*sr));
                    g=gainDb(mode==gate ? -80.f+75.f*a : -42.f*a);
                    k=1.f-1.f/(1.f+19.f*b*b); break;
                case autopan: case tremolo: case chorus: case flanger: case phaser:
                    rate=(.05f+15.f*a*a)/sr; break;
                case echo: case pingPong: time=(.012f+1.2f*a*a)*sr; break;
                case haas: time=(.0001f+.038f*a)*sr; break;
                case comb: time=sr/(40.f*std::exp2(a*6.f)); break;
                case ringMod: rate=std::min(.44f,hz(a)/sr); break;
                case tapeStop: time=(.025f+1.1f*a*a)*sr; break;
                default: break;
            }
        }
        float sine()
        {
            phase+=rate;
            if (phase>=1.f) phase-=1.f;
            return std::sin(2.f*pi*phase);
        }
        Pair tick(Pair x)
        {
            if (!mode) return x;
            Pair y=x;
            switch(mode)
            {
                case saturate:
                    y={std::tanh(g*x.l+k)-aux,std::tanh(g*x.r+k)-aux};
                    y=y*(1.f/(1.f+1.5f*a)); break;
                case fold:
                {
                    auto wave=[&](float s){return std::sin(k*std::tanh(g*s/k));};
                    y={wave(x.l),wave(x.r)}; break;
                }
                case crush:
                    if (--counter<=0) {
                        counter=1+int(48.f*b*b);
                        held={std::round(x.l*g)/g,std::round(x.r*g)/g};
                    }
                    y=held; break;
                case lowPass: case highPass: case bandPass: case notch:
                    f[0].tick(x,g,k);
                    if(mode==lowPass) y=f[0].lp;
                    if(mode==highPass) y=f[0].hp;
                    if(mode==bandPass) y=f[0].bp*k;
                    if(mode==notch) y=x-f[0].bp*k;
                    break;
                case peakEq: case tilt:
                    f[0].tick(x,g,mode==tilt?2.f:1.f);
                    y=mode==peakEq? x+f[0].bp*(k-1.f) : f[0].lp*(1.f/k)+f[0].hp*k+f[0].bp*2.f;
                    break;
                case compressor: case gate: case transient: case limiter:
                {
                    env=follow(env,x.peak(),mode==limiter?1.f:att,rel);
                    if (mode==gate) {
                        aux=follow(aux,clip((env/g-.8f)*5.f),att,rel);
                        y=x*aux;
                    } else if(mode==transient) {
                        slow=follow(slow,x.peak(),att*.04f,rel);
                        y=x*(1.f+(a*2.f-1.f)*clip((env-slow)/(env+.0001f)));
                    } else if (env>g) {
                        y=x*(mode==limiter?g/env:std::pow(g/env,k));
                    }
                    break;
                }
                case width:
                {
                    float mid=(x.l+x.r)*.5f, side=(x.l-x.r)*a;
                    y={(mid+side)*std::min(1.f,2.f-2.f*b),(mid-side)*std::min(1.f,2.f*b)};
                    break;
                }
                case autopan:
                {
                    auto pan=sine()*b;
                    y={x.l*(1.f-std::max(0.f,pan)),x.r*(1.f+std::min(0.f,pan))}; break;
                }
                case tremolo: y=x*(1.f-.5f*b*(1.f+sine())); break;
                case chorus: case flanger:
                {
                    const float wobble=sine();
                    const float base=mode==chorus?.016f:.0018f;
                    const auto left=read(base*sr*(1.f+.8f*b*wobble));
                    const auto right=read(base*sr*(1.f-.8f*b*wobble));
                    Pair tapped{left.l,right.r};
                    write(x+tapped*(mode==flanger?.6f:0.f));
                    y=blend(x,tapped,.5f); break;
                }
                case phaser:
                {
                    auto v=coeff(700.f*std::exp2(2.7f*b*sine()),sr);
                    for (int n=0;n<4;++n) y=f[n].allpass(y,v);
                    y=blend(x,y,.5f); break;
                }
                case echo: case pingPong: case haas: case comb:
                {
                    if (delay<=0) delay=time;
                    delay+=(time-delay)*std::min(1.f,100.f/sr);
                    auto tap=read(delay);
                    if (mode==haas) {
                        write(x);
                        y={x.l+(tap.l-x.l)*clip(1.f-2.f*b),x.r+(tap.r-x.r)*clip(2.f*b-1.f)};
                    } else if (mode==pingPong) {
                        write({.5f*(x.l+x.r)+tap.r*b*.85f,tap.l*b*.85f});
                        y=x+tap*.6f;
                    } else {
                        write(x+tap*(mode==comb?(b-.5f)*1.8f:b*.85f));
                        y=x+tap*.6f;
                    }
                    break;
                }
                case disperse:
                    for (auto& section:f) {
                        section.tick(y,g,k);
                        y=y-section.bp*(2.f*k);
                    }
                    break;
                case ringMod: y=x*((1.f-b)+b*sine()); break;
                case tapeStop:
                    write(x);
                    if (b>.5f) {
                        phase=clip(phase+1.f/time);
                        delay+=phase;
                        y=read(delay+1.f)*(1.f-phase*phase);
                        held=y;
                        aux=1.f;
                    } else {
                        phase=delay=0.f;
                        aux=std::max(0.f,aux-200.f/sr);
                        y=blend(x,held,aux);
                    }
                    break;
                default: break;
            }
            return blend(x,y.safe(),mix);
        }
    };

    using Motion=pw::Motion;
    using Ramp=pw::Ramp;

    // One lane: three effect slots, then gain and pan. Host controls mirror the
    // reference lane parameters; the rest is hidden internal state.
    struct Lane
    {
        // Host controls (normalised values, see HostText.h).
        int gainId=-1, panId=-1, mixId=-1, postId=-1, muteId=-1, soloId=-1;
        // Hidden: status = lane enabled (Off/On). link = Divide band Post (same as
        // postId) or Relay "parallel with next lane". order = slot order.
        // param[0..8] = slot Amount/Color/Mix, param[9..11] = gain/pan/mix ids.
        int status=-1, link=-1, order=-1, type[3]{}, param[12]{};
        bool on=true, muted=false, soloed=false, parallel=false, reverse=false;
        Unit unit[3];
        float mod[12]{}, value[9]{};
        Motion gain, pan, mix, post;
        // weight = share of this lane in the output (mute and solo fade it over one
        // segment). dry = dry share of the group this lane starts (Relay).
        Ramp left, right, wet, send, weight, dry;
        Pair effects(Pair x,int i)
        {
            Pair y=x;
            if (reverse) for (int j=2;j>=0;--j) y=unit[j].tick(y);
            else for (auto& u:unit) y=u.tick(y);
            const float m=wet.at(i);
            return m>=1.f ? y : blend(x,y,m);
        }
        Pair tick(Pair x,int i)
        {
            const Pair y=effects(x,i);
            return {y.l*left.at(i),y.r*right.at(i)};
        }
    } lanes[7];

    struct Lfo
    {
        hosttext::Lfo id{};
        float cursor=0,random=0,previous=0,next=0;
        bool high=false;
        unsigned seed=3977;
        float stepRandom()
        {
            seed=1664525u*seed+1013904223u;
            return float(seed>>8)*(1.f/8388608.f)-1.f;
        }
        void restart() { cursor=0; previous=next; next=stepRandom(); }
        float tick(const Rack& rack,float beats,float dt,float level)
        {
            static constexpr float noteBeats[]={1.f,2.f/3.f,.5f,1.f/3.f,.25f,1.f/6.f,.125f};
            const bool sync=hosttext::index(rack.p(id.sync),2)==1;
            const float speed=sync ? beats/(std::max(1.f,rack.p(id.numerator))*noteBeats[hosttext::index(rack.p(id.denominator),7)])
                                   : float(hosttext::lfoHz(rack.p(id.rate)));
            const bool over=level>=rack.p(id.threshold);
            if (over && !high && hosttext::index(rack.p(id.retrigger),3)>0) restart();
            high=over;
            float pos=cursor+(rack.p(id.phase)-.5f);
            pos-=std::floor(pos);
            float v=0;
            switch (hosttext::index(rack.p(id.shape),6)) {
                case 0: v=std::sin(pos*2.f*pi); break;
                case 1: v=1.f-std::abs(4.f*pos-2.f); break;
                case 2: v=pos<.5f?1.f:-1.f; break;
                case 3: v=2.f*pos-1.f; break;
                case 4: { float t=pos*pos*(3.f-2.f*pos); v=previous+(next-previous)*t; break; }
                default: v=next; break;
            }
            cursor+=dt*speed;
            if (cursor>=1.f) { cursor-=std::floor(cursor); previous=next; next=stepRandom(); }
            return v*rack.p(id.depth);
        }
    } lfo[2];

    struct Detector
    {
        hosttext::Env id{};
        bool high=false, rising=false;
        float value=0,follower=0,att=0,dec=0,rel=0,sus=0,thresh=0,depth=1;
        int mode=0;
        void configure(const Rack& rack)
        {
            auto coef=[&](int i){
                const double ms=hosttext::envMs(rack.p(i));
                return ms<=0 ? 1.f : float(1.-std::exp(-1000./(double(rack.sr)*ms)));
            };
            att=coef(id.attack);dec=coef(id.decay);rel=coef(id.release);
            sus=rack.p(id.sustain); thresh=rack.p(id.threshold);
            depth=3.f*rack.p(id.depth);
            mode=hosttext::index(rack.p(id.mode),3);
        }
        void tick(Pair in)
        {
            const float level=mode==1 ? std::sqrt(.5f*(in.l*in.l+in.r*in.r)) : in.peak();
            follower=follow(follower,level,att,rel);
            if(!high && level>=thresh && thresh>0) high=rising=true;
            if(high && level<thresh*.8f) high=rising=false;
            if (!high) value-=rel*value;
            else if (rising) {
                value+=att*(1.5f-value);
                if(value>=1.f) {value=1.f;rising=false;}
            } else value+=dec*(sus-value);
        }
    } detector[2];

    struct Route { int source, target, dest, depth; } routes[12];
    Split split[4];
    bool bands;
    int master, trim, blendId, reduce, crossover[4]{}, macro[8], sumMode=-1, outputMode=-1, slot0=-1, slot37=-1;
    int active[5]{}, count=0;
    float sr=48000.f, inputLevel=1.f;
    Motion masterMotion, blendMotion, splitMotion[4];
    Ramp outputLevel, masterMix;
    pw::RampT<double> cutoff[4];
    // Sample rate for the editor visual; written in prepare(), read relaxed from paint().
    std::atomic<float> viewRate{48000.f};
    bool solo=false, bandSolo=false, preSolo=false, firstUpdate=true, average=false, protection=false, silent=false, auxOn=false;
    int cursor=0; // sample position in the host block, for the aux outputs

    // Our lane index for reference lane k (1-based). Divide: lanes 1..5 are the
    // bands, reference lane 6 is Pre FX (our 0) and lane 7 is Post FX (our 6).
    int laneIndex(int k) const { return bands ? (k<=5 ? k : k==6 ? 0 : 6) : k-1; }

    explicit Rack(bool multiband):bands(multiband)
    {
        using namespace hosttext;
        juce::StringArray names;
        if (bands) names={"Pre FX","Band 1","Band 2","Band 3","Band 4","Band 5","Post FX"};
        else for(int n=1;n<=7;++n) names.add("Lane "+S(n));
        const S main=bands?"Crossover":"Routing";
        auto addLane=[&](int k){
            auto& lane=lanes[laneIndex(k)];
            const S g=names[laneIndex(k)], h="Lane "+S(k)+" > ";
            lane.gainId=raw(*this,g,"Gain",h+"Gain",gainUnity,gainText,{},parseGain);
            lane.panId=raw(*this,g,"Pan",h+"Pan",.5f,panText,{},parsePan);
            lane.mixId=raw(*this,g,"Mix",h+"Mix",1.f,percentText,"%");
            lane.postId=raw(*this,g,"Post",h+"Post",1.f,percentText,"%");
            lane.muteId=flag(*this,g,"Mute",h+"Mute","false","true");
            lane.soloId=flag(*this,g,"Solo",h+"Solo","false","true");
            lane.param[9]=lane.gainId; lane.param[10]=lane.panId; lane.param[11]=lane.mixId;
            if (bands) lane.link=lane.postId;
        };
        auto addMacros=[&]{ for (int i=0;i<8;++i) macro[i]=raw(*this,"Macros","Macro "+S(i+1),"Macro "+S(i+1),0.f,macroText,"%"); };
        auto addModulators=[&]{
            lfo[0].id=addLfo(*this,1); lfo[1].id=addLfo(*this,2);
            detector[0].id=addEnv(*this,1); detector[1].id=addEnv(*this,2);
            raw(*this,"MIDI","Mod Wheel","MIDI > Mod Wheel",0.f,percentText,"%");
            raw(*this,"MIDI","Pitch Wheel","MIDI > Pitch Wheel",.5f,bipolarText,{},parseScaled(200.,.5));
            addUnused(*this,1,9);
        };
        auto addPitch=[&]{
            pick(*this,"Pitch","Lowest Note","PITCH > Lowest Note",noteNames(false),12);
            pick(*this,"Pitch","Highest Note","PITCH > Highest Note",noteNames(false),60);
            raw(*this,"Pitch","Sensitivity","PITCH > Sensitivity",.5f,percentText,"%");
            pick(*this,"Pitch","Root","PITCH > Root",noteNames(true),45);
            raw(*this,"Pitch","Threshold","PITCH > Threshold",0.0031622776f,thresholdText,{},parseThreshold);
            addUnused(*this,10,12);
        };
        auto addBypass=[&]{
            auto& c=at(flag(*this,main,"Bypass","Bypass","Off","On"));
            c.bypass=true;
            c.normText=[](double v,int){ return S(v>.5 ? "On" : "Off"); };
        };
        auto addWheels=[&]{
            raw(*this,"MIDI","Pitch wheel","Pitch Wheel",.5f,bipolarText,{},parseScaled(200.,.5));
            raw(*this,"MIDI","Mod wheel","Mod Wheel",0.f,percentText,"%");
        };
        auto addMain=[&]{
            master=raw(*this,main,"Main Gain","Main Gain",gainUnity,gainText,{},parseGain);
            blendId=raw(*this,main,"Main Mix","Main Mix",1.f,percentText,"%");
        };
        // Host parameter order of the references.
        if (bands) {
            static constexpr float init[4]={169.f,250.f,3000.f,4040.f};
            for (int i=0;i<4;++i) {
                crossover[i]=add(main,"Split "+S(i+1),60,12000,init[i],0.f);
                auto& c=at(crossover[i]);
                c.hostName="Split "+S(i+1)+" Frequency";
                c.fromText=[](const S& t){ return float(parseHzValue(t)); };
                c.toNorm=[](float hz){ return float(std::log(double(hz)/60.)/std::log(200.)); };
                c.fromNorm=[](float t){ return float(splitHz(double(t))); };
                c.normText=[this,i](double t,int){ return hzText(splitHz(double(shownSplit(i,float(t))))); };
                c.toText=[this,i](float hz,int){ return hzText(splitHz(double(shownSplit(i,splitNorm(hz))))); };
            }
            for (int k=1;k<=7;++k) addLane(k);
            addMacros(); addModulators(); addBypass();
            outputMode=pick(*this,main,"Output Mode","Output Mode",{"Main","Main + Aux","Aux Only"},0);
            addPitch(); addWheels();
            slot0=addSlots(*this,1,36); addMain(); slot37=addSlots(*this,37,64);
        } else {
            addBypass();
            for (int k=1;k<=4;++k) addLane(k);
            addMacros(); addModulators(); addPitch();
            for (int k=5;k<=7;++k) addLane(k);
            addWheels();
            slot0=addSlots(*this,1,36); addMain(); slot37=addSlots(*this,37,64);
        }

        // Hidden internal state: routing, band set, slot effects, matrix.
        if (!bands) {
            for (int n=0;n<6;++n)
                lanes[n].link=hidden(*this,choice(main,S(n+1)+" into "+S(n+2),{"Series","Parallel"}));
            sumMode=hidden(*this,choice(main,"Parallel sum",{"Average","Add"},1));
        }
        trim=hidden(*this,add(main,"Input",-30,18,0,.1f,"dB"));
        reduce=hidden(*this,choice(main,"Ceiling",{"Off","Soft limit"}));
        auto percent=[&](S group,S label,float init=100.f) {
            return hidden(*this,add(group,label,0,100,init,.1f,"%"));
        };
        for(int n=0;n<7;++n)
        {
            auto& lane=lanes[n];
            const S group=names[n];
            // Reference default band set: bands 2, 3 and 4 (splits 2 and 3).
            const bool enabled=!(bands && (n==1 || n==5));
            lane.status=hidden(*this,choice(group,"Enabled",{"Off","On"},enabled?1:0));
            for(int j=0;j<3;++j) {
                const S slot=S::charToString("ABC"[j])+S(" ");
                lane.type[j]=hidden(*this,choice(group,slot+"Effect",{
                    "Off","Saturate","Fold","Crush","Low pass","High pass","Band pass","Notch",
                    "Bell","Tilt","Compress","Gate","Transient","Stereo","Auto pan","Tremolo",
                    "Chorus","Flanger","Phaser","Delay","Ping pong","Haas","Comb","Limiter",
                    "Disperse","Ring mod","Tape stop"}));
                lane.param[j*3]=percent(group,slot+"Amount",50);
                lane.param[j*3+1]=percent(group,slot+"Color",50);
                lane.param[j*3+2]=percent(group,slot+"Mix");
            }
            lane.order=hidden(*this,choice(group,"Order",{"A B C","C B A"}));
        }
        for (auto& lane:lanes) {
            lane.gain.block(at(lane.gainId).initial); lane.pan.block(at(lane.panId).initial);
            lane.mix.block(at(lane.mixId).initial);   lane.post.block(at(lane.postId).initial);
        }
        masterMotion.block(at(master).initial); blendMotion.block(at(blendId).initial);
        juce::StringArray sources{"Off","Macro 1","Macro 2","Macro 3","Macro 4","Macro 5","Macro 6","Macro 7","Macro 8",
                                  "LFO 1","LFO 2","Env 1","Env 2","Follow 1","Follow 2"};
        for (int i=1;i<=64;++i) sources.add("Slot "+S(i));
        for (int i=0;i<12;++i) {
            auto& r=routes[i];
            S tab="Matrix "+S(i/3+1), label=S(i+1)+" ";
            r.source=hidden(*this,choice(tab,label+"Source",sources));
            r.target=hidden(*this,choice(tab,label+"Lane",names));
            r.dest=hidden(*this,choice(tab,label+"Target",{"A Amount","A Color","A Mix","B Amount","B Color",
                "B Mix","C Amount","C Color","C Mix","Gain","Pan","Mix"}));
            r.depth=hidden(*this,add(tab,label+"Depth",-100,100,0,.1f,"%"));
        }
    }

    int slotControl(int i) const { return i<36 ? slot0+i : slot37+(i-36); }

    // Multipass keeps adjacent active split points at least 0.014 apart in the
    // normalised domain. The split being changed yields: it is clamped against
    // the current effective values of its active neighbours, which stay put
    // (measured: split 2 at 100% with split 3 at 3 kHz settles at 2785.5 Hz and
    // split 3 still reads 3.00 kHz; split 3 at 0% reads 269 Hz; null -148 dBFS).
    // Split s is active when band s+1 and a higher enabled band are enabled.
    static constexpr float splitGap=.014f;
    static float splitNorm(float hz) { return float(std::log(double(hz)/60.)/std::log(200.)); }
    bool bandOn(int b) const { return p(lanes[b].status)>.5f; }
    // Written by whichever thread sets a split, read by the audio and paint threads.
    struct Shared
    {
        std::atomic<float> v;
        Shared(float x):v(x) {}
        operator float() const { return v.load(std::memory_order_relaxed); }
        Shared& operator=(float x) { v.store(x,std::memory_order_relaxed); return *this; }
        Shared& operator=(const Shared& o) { return *this=float(o); }
    };
    Shared effNorm[4]{-1.f,-1.f,-1.f,-1.f}, ownNorm[4]{-2.f,-2.f,-2.f,-2.f}, askedNorm[4]{-2.f,-2.f,-2.f,-2.f};
    float neighbourBound(int s,bool upper) const
    {
        int list[5], n=0;
        for (int b=1;b<=5;++b) if (bandOn(b)) list[n++]=b;
        int at=-1;
        for (int i=0;i<n-1;++i) if (list[i]==s+1) at=i;
        if (at<0) return upper ? 1e9f : -1e9f;
        auto eff=[&](int k){ return effNorm[k]>=0.f ? float(effNorm[k]) : splitNorm(p(crossover[k])); };
        if (!upper) return at>0 ? eff(list[at-1]-1)+splitGap : -1e9f;
        return at<n-2 ? eff(list[at+1]-1)-splitGap : 1e9f;
    }
    float effectiveSplit(int s,float own) const
    {
        if (!bands) return own;
        return std::max(neighbourBound(s,false),std::min(own,neighbourBound(s,true)));
    }
    // Value to show for a knob position: the current position shows the value in
    // use (a stopped split stays put when its neighbour moves away, as measured);
    // any other position shows where the split would stop.
    float shownSplit(int s,float own) const
    {
        const bool current=std::abs(own-ownNorm[s])<=1e-6f || std::abs(own-askedNorm[s])<=1e-6f;
        return effNorm[s]>=0.f && current ? float(effNorm[s]) : effectiveSplit(s,own);
    }
    // Takes all four splits as stored, then stops any that are too close.
    void loadSplits()
    {
        for (int s=0;s<4;++s) {
            effNorm[s]=ownNorm[s]=splitNorm(p(crossover[s]));
            askedNorm[s]=-2.f;
        }
        for (int s=0;s<4;++s) effNorm[s]=effectiveSplit(s,ownNorm[s]);
    }
    // The clamp happens when a split is set (host or editor), in that order. The
    // reference moves the stored value too, so a saved project restores to the
    // stopped position and the host reads it back.
    struct SplitWatch final : juce::AudioProcessorParameter::Listener, juce::AsyncUpdater
    {
        Rack* rack=nullptr; int s=0;
        ~SplitWatch() override { cancelPendingUpdate(); }
        void parameterValueChanged(int,float norm) override
        {
            if (rack->restoring || rack->effNorm[0]<0.f) return;
            // Hosts send a value twice (controller, then audio queue). A repeat of
            // a request that was already stopped must not stop somewhere else.
            const bool repeat=std::abs(norm-rack->askedNorm[s])<=1e-6f;
            const float used=repeat ? float(rack->effNorm[s]) : rack->effectiveSplit(s,norm);
            rack->effNorm[s]=rack->ownNorm[s]=used;
            if (std::abs(used-norm)<=1e-6f) { if (!writing) rack->askedNorm[s]=-2.f; return; }
            rack->askedNorm[s]=norm;
            writing=true;
            store();
            writing=false;
            rack->effNorm[s]=rack->ownNorm[s]=used;
            triggerAsyncUpdate(); // the wrapper hides the nested change from the host
        }
        void store() { rack->at(rack->crossover[s]).parameter->setValueNotifyingHost(rack->effNorm[s]); }
        void handleAsyncUpdate() override { const float asked=rack->askedNorm[s]; writing=true; store(); writing=false; rack->askedNorm[s]=asked; }
        void parameterGestureChanged(int,bool) override {}
        std::atomic<bool> writing{false};
    } splitWatch[4];
    // Called by the processor around a state load. Saved splits are already apart,
    // so they are taken as they are, in any order; the ramps start at the loaded
    // values, as in the reference.
    std::atomic<bool> restoring{false};
    void stateLoading() { restoring=true; }
    void stateLoaded()
    {
        restoring=false;
        if (bands) loadSplits();
        jumpPending.store(true);
    }
    std::atomic<bool> jumpPending{false};
    bool watching=false;
    // Effective crossover frequency of split s (0-based), for DSP and visuals.
    float splitFrequency(int s) const { return float(hosttext::splitHz(double(effNorm[s]<0.f ? effectiveSplit(s,splitNorm(p(crossover[s]))) : effNorm[s]))); }

    void prepare(double rate,int) override
    {
        sr=float(rate);
        viewRate.store(sr,std::memory_order_relaxed);
        if (bands && !watching) {
            // Parameters outlive nothing here: the processor destroys them first,
            // so the listeners are never removed explicitly.
            for (int i=0;i<4;++i) if (auto* param=at(crossover[i]).parameter) {
                splitWatch[i].rack=this; splitWatch[i].s=i; param->addListener(&splitWatch[i]); watching=true;
            }
            for (int i=0;i<4;++i) splitMotion[i].block(splitNorm(at(crossover[i]).initial));
            loadSplits();
        }
        for(auto& lane:lanes) for(auto& u:lane.unit) u.prepare(sr);
        clearAudio();
    }
    // Forgets all audio but keeps the control motion. Real-time safe.
    bool reset() override { clearAudio(); return true; }
    // A bypassed host block: the controls keep moving, without audio.
    void bypassedBlock() override { beginBlock(); }
    void clearAudio()
    {
        firstUpdate=true;
        snapNext=true;
        sleep.reset();
        count=0;
        for(auto& s:split) s={};
        for(auto& lane:lanes) for(auto& u:lane.unit) u.reset(u.mode);
        for(int i=0;i<2;++i) {
            auto& d=detector[i];
            d.value=d.follower=0.f;
            d.rising=d.high=false;
            lfo[i].seed=981u+107u*unsigned(i);
            lfo[i].cursor=0; lfo[i].high=false;
            lfo[i].previous=lfo[i].stepRandom(); lfo[i].next=lfo[i].stepRandom();
        }
    }

    float level=0;
    void update(float beats,int block)
    {
        const float dt=float(block)/sr;
        const float c=firstUpdate?1.f:1.f-std::exp(-dt*350.f);
        inputLevel+=c*(gainDb(p(trim))-inputLevel);
        protection=p(reduce)>.5f;
        average=!bands && p(sumMode)<.5f;
        silent=bands && hosttext::index(p(outputMode),3)==2;
        auxOn=bands && hosttext::index(p(outputMode),3)>0;
        float sources[15+64]{};
        for(int i=0;i<8;++i) sources[i+1]=p(macro[i]);
        for(int i=0;i<2;++i) {
            auto& d=detector[i];
            sources[9+i]=lfo[i].tick(*this,beats,dt,level);
            sources[11+i]=d.value*d.depth;
            sources[13+i]=clip(d.follower*d.depth);
        }
        for(int i=0;i<64;++i) sources[15+i]=p(slotControl(i));
        for(auto& lane:lanes) for(float& v:lane.mod) v=0;
        for(auto& r:routes) {
            int src=int(p(r.source));
            if(src) lanes[int(p(r.target))].mod[int(p(r.dest))]+=sources[src]*p(r.depth)*.01f;
        }
        solo=bandSolo=false;
        preSolo=bands && p(lanes[0].soloId)>.5f;
        int newCount=0;
        bool changed=false;
        for(int n=0;n<7;++n)
        {
            auto& lane=lanes[n];
            const bool on=p(lane.status)>.5f;
            const bool band=bands && n>0 && n<6;
            if(on!=lane.on) {
                if (band) changed=true;
                for(auto& u:lane.unit) u.reset(empty);
            }
            lane.on=on;
            lane.muted=p(lane.muteId)>.5f;
            lane.soloed=on && p(lane.soloId)>.5f;
            if (lane.soloed) { solo=true; if (band) bandSolo=true; }
            if (band && on) active[newCount++]=n;
            lane.parallel=!bands && n<6 && p(lane.link)>.5f;
            if(!on) continue;
            lane.reverse=p(lane.order)>.5f;
            for(int j=0;j<9;++j) {
                const float v=clip(p(lane.param[j])*.01f+lane.mod[j]);
                lane.value[j]= c>=1.f ? v : lane.value[j]+c*(v-lane.value[j]);
            }
            for(int j=0;j<3;++j) {
                float* v=lane.value+3*j;
                lane.unit[j].configure(int(p(lane.type[j])),v[0],v[1],v[2]);
            }
        }
        count=newCount;
        bandsChanged|=changed;
        firstUpdate=false;
    }
    bool bandsChanged=false, snapNext=true;

    // Called once per host block: new targets for the controls that ramp.
    void beginBlock()
    {
        if (jumpPending.exchange(false)) {
            for (auto& lane:lanes) lane.gain.known=lane.pan.known=lane.mix.known=lane.post.known=false;
            masterMotion.known=blendMotion.known=false;
            for (auto& m:splitMotion) m.known=false;
            snapNext=true;
        }
        for (auto& lane:lanes) {
            lane.gain.block(p(lane.gainId)); lane.pan.block(p(lane.panId));
            lane.mix.block(p(lane.mixId));   lane.post.block(p(lane.postId));
        }
        masterMotion.block(p(master)); blendMotion.block(p(blendId));
        if (bands) { for (int i=0;i<4;++i) splitMotion[i].block(effNorm[i]); }
    }
    // Coefficients for the segment that ends at sample j of an n-sample host
    // block; update() has run for its start.
    void beginSegment(int j,int n,int length)
    {
        const bool snap=snapNext;
        snapNext=false;
        const float main=masterMotion.at(j,n);
        outputLevel.to(hosttext::gainCoef(main)*hosttext::panCoef(.5f).left,length,snap);
        masterMix.to(blendMotion.at(j,n),length,snap);
        for (auto& lane:lanes) {
            const float gain=hosttext::gainCoef(clip(lane.gain.at(j,n)+lane.mod[9]));
            const auto pan=hosttext::panCoef(clip(lane.pan.at(j,n)+.5f*lane.mod[10]));
            lane.left.to(gain*pan.left,length,snap);
            lane.right.to(gain*pan.right,length,snap);
            lane.wet.to(clip(lane.mix.at(j,n)+lane.mod[11]),length,snap);
            lane.send.to(clip(lane.post.at(j,n)),length,snap);
        }
        if (bands) {
            for (int b=0;b<7;++b) {
                const auto& lane=lanes[b];
                const bool band=b>0 && b<6;
                lanes[b].weight.to(lane.muted || (band && bandSolo && !lane.soloed) ? 0.f : 1.f,length,snap);
            }
            for (int i=0;i<count-1;++i) {
                const int s=active[i]-1;
                if (bandsChanged) split[i]={};
                // Single-precision log map, as measured on the reference (the exact
                // map leaves up to -117 dBFS at high splits, this one -138).
                static const float low=std::log(60.f), high=std::log(12000.f);
                const double cut=std::exp(splitMotion[s].at(j,n)*(high-low)+low);
                cutoff[i].to(std::tan(3.14159265358979323846*std::min(cut/double(sr),.46)),length,snap||bandsChanged);
            }
            bandsChanged=false;
        } else groupWeights(length,snap);
    }
    // Snap Heap-style lane shares. A disabled lane passes dry. Muted lanes and,
    // under solo, non-soloed lanes are excluded: a single excluded lane passes
    // dry, an excluded member of a parallel group drops out of the sum, and a
    // parallel group with every member excluded passes dry. Measured quirk of the
    // reference, reproduced here: once a parallel group whose FIRST lane is
    // excluded has produced output from another member, every later fully
    // excluded parallel group outputs silence instead of dry (27 cases, see
    // Rack-QA.md).
    void groupWeights(int length,bool snap)
    {
        bool silenceExcludedGroups=false;
        for (int i=0;i<7;) {
            const int first=i;
            int members=0, included=0, passing=0;
            bool next;
            do {
                const auto& lane=lanes[i++];
                next=lane.parallel;
                ++members;
                if (!lane.on) { ++passing; ++included; }
                else if (!excluded(lane)) ++included;
            } while (next && i<7);
            const float share=average&&included>1 ? 1.f/float(included) : 1.f;
            float dry=float(passing)*share;
            if (included==0) dry = members>1 && silenceExcludedGroups ? 0.f : 1.f;
            else if (members>1 && excluded(lanes[first])) silenceExcludedGroups=true;
            lanes[first].dry.to(dry,length,snap);
            for (int k=first;k<i;++k) lanes[k].weight.to(lanes[k].on && !excluded(lanes[k]) ? share : 0.f,length,snap);
            for (int k=first+1;k<i;++k) lanes[k].dry.to(0.f,length,snap);
        }
    }
    bool excluded(const Lane& lane) const { return lane.on && (lane.muted || (solo && !lane.soloed)); }

    // Multipass-style: Pre FX, crossover into the enabled bands, Post FX sends.
    // A disabled Pre or Post lane is a plain pass-through: its gain, pan, effects
    // and mute have no influence (measured), but Pre solo still applies.
    Pair multiband(Pair x,int n)
    {
        auto& pre=lanes[0];
        auto& post=lanes[6];
        const Pair preOut = pre.on ? pre.tick(x,n)*pre.weight.at(n) : x;
        PairD residual(preOut), parts[5]{}, dry(x);
        for(int i=0;i<count-1;++i) {
            auto& s=split[i];
            s.g=cutoff[i].at(n);
            // Later cuts introduce phase rotation. Apply the same all-pass to
            // earlier leaves and the global dry leg, keeping the sum flat.
            for(int j=0;j<i;++j) parts[j]=s.align[j].allpass(parts[j],s.g);
            dry=s.reference.allpass(dry,s.g);
            parts[i]=s.cut(residual);
        }
        if (count>0) parts[count-1]=residual;
        const float mix=masterMix.at(n), level=outputLevel.at(n);
        PairD sends{}, direct{};
        for(int i=0;i<count;++i) {
            auto& lane=lanes[active[i]];
            // Muted lanes keep running so their effects hold no stale audio.
            const PairD y(lane.tick(parts[i].f(),n)*lane.weight.at(n));
            // Aux output k is band k after its gain, pan, mute and solo, before
            // Post and the main controls (measured on Multipass).
            if (auxOn) {
                const Pair tap=y.f();
                if (auto* out=auxOut[size_t(2*active[i]-2)]) out[cursor]=tap.l;
                if (auto* out=auxOut[size_t(2*active[i]-1)]) out[cursor]=tap.r;
            }
            const double send=lane.send.at(n);
            sends=sends+y*send;
            direct=direct+y*(1.-send);
        }
        // Pre solo replaces the wet part, also in Aux Only. The dry part keeps the
        // crossover's phase, and the bands still feed the aux outputs (measured).
        if (preSolo && !bandSolo) return (dry*(1.-double(mix))+PairD(preOut)*(double(mix)*double(level))).f();
        const PairD wet=(post.on ? PairD(post.tick(sends.f(),n)*post.weight.at(n)) : sends)+direct;
        const double m=mix, gm=silent ? 0. : double(mix)*double(level); // Aux Only keeps the dry part
        return (dry*(1.-m)+wet*gm).f();
    }
    // Snap Heap-style: lanes in series; adjacent parallel links form groups that
    // are summed with the shares from groupWeights().
    Pair series(Pair x,int n)
    {
        Pair y=x;
        for (int i=0;i<7;) {
            const float dry=lanes[i].dry.at(n);
            Pair sum=dry==0.f ? Pair{} : y*dry;
            bool next;
            do {
                auto& lane=lanes[i++];
                next=lane.parallel;
                if (!lane.on) continue;
                const Pair out=lane.tick(y,n);
                if (lane.weight.active()) sum=sum+out*lane.weight.at(n);
            } while(next && i<7);
            y=sum;
        }
        const float mix=masterMix.at(n);
        return x*(1.f-mix)+y*(mix*outputLevel.at(n));
    }
    void process(juce::AudioBuffer<float>& audio,juce::MidiBuffer&,double bpm) override
    {
        juce::ScopedNoDenormals guard;
        const float beats=float(std::clamp(bpm,1.0,999.0)/60.0);
        for(auto& d:detector) d.configure(*this);
        float* l=audio.getWritePointer(0);
        float* r=audio.getWritePointer(1);
        // ceil(N/64) equal segments per host block, with the references' tail
        // sleep: exact zeros once input and output stay below 2^-20.
        const int total=audio.getNumSamples();
        beginBlock();
        pw::segments(total,[&](int sub,int len) {
            const float inPeak=pw::TailSleep::peak(audio,sub,len);
            const bool asleep=sleep.skip(audio,sub,len);
            for(int start=sub;start<sub+len;start+=16) {
                const int end=std::min(start+16,sub+len);
                update(beats,end-start);
                if (start==sub) beginSegment(sub+len,total,len);
                if (asleep) continue;
                for(int i=start;i<end;++i) {
                    Pair in{l[i]*inputLevel,r[i]*inputLevel};
                    level=in.peak();
                    for(auto& d:detector) d.tick(in);
                    cursor=i;
                    auto out=bands?multiband(in,i-sub):series(in,i-sub);
                    if(protection) out={std::tanh(out.l),std::tanh(out.r)};
                    l[i]=out.l;
                    r[i]=out.r;
                }
            }
            if (asleep) return;
            float loudest=inPeak; // an aux output that still rings keeps the rack awake
            if (auxOn) for (auto* out:auxOut) if (out) for (int i=sub;i<sub+len;++i) loudest=std::max(loudest,std::abs(out[i]));
            if (sleep.after(loudest,audio,sub,len)) clearTails();
        });
    }
    pw::TailSleep sleep;
    void clearTails()
    {
        for(auto& s:split) { const double g=s.g; s={}; s.g=g; }
        for(auto& lane:lanes) for(auto& u:lane.unit) u.reset(u.mode);
    }
};
