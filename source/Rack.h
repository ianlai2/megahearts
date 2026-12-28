#pragma once
#include "Engine.h"
#include "HostText.h"
#include "Filters.h" // pw::TailSleep
#include "Motion.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <memory>
#include <mutex>
#include <vector>

// Free modulation routes, modulator ranges and slot lists are available: the
// editor's rack pages (EditorSlots.h, EditorModulation.h) depend on this.
#define PW_RACK_MODEL 1

// A stereo rack with up to 56 independently stateful effect units. No storage is grown by process().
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
        Pair* mem=nullptr; // lent by the rack; null until a type that needs it is chosen
        int size=0;
        float value[3]{};  // smoothed Amount, Color, Mix: they move with the unit
        unsigned serial=0; // a new serial means a new slot: start clean
        bool fresh=true;
        static bool needsMemory(int type)
        { return (type>=chorus && type<=comb && type!=phaser) || type==tapeStop; }

        void reset(int next)
        {
            head=filled=counter=0;
            phase=env=slow=aux=delay=0;
            held={};
            for (auto& filter:f) filter={};
            mode=next;
        }
        void prepare(float sampleRate) { sr=sampleRate; reset(empty); fresh=true; }
        Pair read(float samples) const
        {
            if (!mem) return {};
            samples=std::clamp(samples,1.f,float(size-2));
            const auto d=int(samples);
            if (filled<d) return {};
            int i=head-d;
            if(i<0) i+=size;
            auto prev=i>0?i-1:size-1;
            return blend(mem[i],filled>d?mem[prev]:Pair{},samples-d);
        }
        void write(Pair x)
        {
            if (!mem) return;
            mem[head]=x.safe();
            if (++head >= size) head=0;
            if (filled < size) ++filled;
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
        // postId) or Relay "parallel with next lane".
        int status=-1, link=-1, param[12]{}; // param[9..11] = gain/pan/mix ids
        bool on=true, muted=false, soloed=false, parallel=false;
        Unit* chain[8]{}; // units of the used slots, in order
        int used=0;
        Motion gain, pan, mix, post;
        // weight = share of this lane in the output (mute and solo fade it over one
        // segment). dry = dry share of the group this lane starts (Relay).
        Ramp left, right, wet, send, weight, dry;
        Pair effects(Pair x,int i)
        {
            Pair y=x;
            for (int j=0;j<used;++j) y=chain[j]->tick(y);
            const float m=wet.at(i);
            return m>=1.f ? y : blend(x,y,m);
        }
        Pair tick(Pair x,int i)
        {
            const Pair y=effects(x,i);
            return {y.l*left.at(i),y.r*right.at(i)};
        }
    } lanes[7];

    // Modulator trigger modes (our own behaviour, not measured). Auto follows the
    // host's Retrigger setting.
    enum Trigger { triggerAuto, triggerNever, triggerAlways, triggerLegato };
    enum Range { unipolar, bipolar, inverted };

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
        float quiet=0; // seconds below the threshold
        // -1..1, before Depth and Range.
        float tick(const Rack& rack,int trigger,float beats,float dt,float level)
        {
            static constexpr float noteBeats[]={1.f,2.f/3.f,.5f,1.f/3.f,.25f,1.f/6.f,.125f};
            const bool sync=hosttext::index(rack.p(id.sync),2)==1;
            const float speed=sync ? beats/(std::max(1.f,rack.p(id.numerator))*noteBeats[hosttext::index(rack.p(id.denominator),7)])
                                   : float(hosttext::lfoHz(rack.moved(id.rate)));
            const bool over=level>=rack.moved(id.threshold);
            if (over && !high) {
                const bool go = trigger==triggerAuto ? hosttext::index(rack.p(id.retrigger),3)>0
                              : trigger==triggerAlways || (trigger==triggerLegato && quiet>=.1f);
                if (go) restart();
            }
            quiet=over ? 0.f : quiet+dt;
            high=over;
            float pos=cursor+(rack.moved(id.phase)-.5f);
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
            return v;
        }
    } lfo[2];

    struct Detector
    {
        hosttext::Env id{};
        bool high=false, rising=false, started=false;
        int trigger=0, below=0, hold=0;
        float value=0,follower=0,att=0,dec=0,rel=0,sus=0,thresh=0,depth=1;
        int mode=0;
        void configure(const Rack& rack)
        {
            auto coef=[&](int i){
                const double ms=hosttext::envMs(rack.moved(i));
                return ms<=0 ? 1.f : float(1.-std::exp(-1000./(double(rack.sr)*ms)));
            };
            hold=int(.02f*rack.sr);
            att=coef(id.attack);dec=coef(id.decay);rel=coef(id.release);
            sus=rack.moved(id.sustain); thresh=rack.moved(id.threshold);
            depth=3.f*rack.moved(id.depth);
            mode=hosttext::index(rack.p(id.mode),3);
        }
        void tick(Pair in)
        {
            const float level=mode==1 ? std::sqrt(.5f*(in.l*in.l+in.r*in.r)) : in.peak();
            follower=follow(follower,level,att,rel);
            if(!high && level>=thresh && thresh>0) {
                high=true;
                // Legato: back to sustain while the release still sounds.
                rising=trigger!=triggerLegato || value<.01f;
                if (trigger==triggerAlways) value=0.f;
                started=true;
            }
            // Never: the first trigger starts the envelope, which then holds. The
            // gate of the modes other than Auto bridges the gaps within a waveform.
            below=level<thresh*.8f ? below+1 : 0;
            if(high && below>(trigger==triggerAuto?0:hold) && !(trigger==triggerNever && started)) high=rising=false;
            if (!high) value-=rel*value;
            else if (rising) {
                value+=att*(1.5f-value);
                if(value>=1.f) {value=1.f;rising=false;}
            } else value+=dec*(sus-value);
        }
    } detector[2];

    Split split[4];
    bool bands;
    int master, trim, blendId, reduce, crossover[4]{}, macro[8], sumMode=-1, outputMode=-1, slot0=-1, slot37=-1;
    int active[5]{}, count=0;
    float sr=48000.f, inputLevel=1.f;
    Motion masterMotion, blendMotion, splitMotion[4];
    Ramp outputLevel, masterMix;
    pw::RampT<double> cutoff[4], dryCutoff[4]; // the dry leg's phase filter has its own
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
            for(int i=0;i<maxSlots;++i) {
                auto& s=slotIds[n][i];
                const S slot="Slot "+S(i+1)+" ";
                s.type=hidden(*this,choice(group,slot+"Effect",effectNames()));
                s.on=hidden(*this,choice(group,slot+"On",{"Off","On"},1));
                s.amount=percent(group,slot+"Amount",50);
                s.color=percent(group,slot+"Color",50);
                s.mix=percent(group,slot+"Mix");
                s.group=hidden(*this,add(group,slot+"Group",0,float(maxGroups),0,1));
                at(s.group).group="Routes"; // not a knob: the editor hides this group
                // Short labels; the IDs above stay "Slot_n_...".
                const char* words[]={"Effect ","On ","Amount ","Color ","Mix "};
                const int ids[]={s.type,s.on,s.amount,s.color,s.mix};
                for (int k=0;k<5;++k) at(ids[k]).label=words[k]+S(i+1);
            }
        }
        for (auto& lane:lanes) {
            lane.gain.block(at(lane.gainId).initial); lane.pan.block(at(lane.panId).initial);
            lane.mix.block(at(lane.mixId).initial);   lane.post.block(at(lane.postId).initial);
        }
        masterMotion.block(at(master).initial); blendMotion.block(at(blendId).initial);
        juce::StringArray sources{"Off","Macro 1","Macro 2","Macro 3","Macro 4","Macro 5","Macro 6","Macro 7","Macro 8",
                                  "LFO 1","LFO 2","Env 1","Env 2","Follow 1","Follow 2"};
        for (int i=1;i<=64;++i) sources.add("Slot "+S(i));
        sourceNames=sources;
        for (int id=1;id<=maxGroups;++id) groupFolded[id]=hidden(*this,choice("Routes","Group "+S(id)+" Folded",{"Off","On"}));
        for (int i=0;i<2;++i) {
            lfoRange[i]=hidden(*this,choice("LFO "+S(i+1),"Range",{"Unipolar","Bipolar","Inverted"},bipolar));
            lfoTrigger[i]=hidden(*this,choice("LFO "+S(i+1),"Trigger",{"Auto","Never","Always","Legato"}));
            envRange[i]=hidden(*this,choice("ENV "+S(i+1),"Range",{"Unipolar","Bipolar","Inverted"},unipolar));
            envTrigger[i]=hidden(*this,choice("ENV "+S(i+1),"Trigger",{"Auto","Never","Always","Legato"}));
        }
        for (int i=0;i<maxRoutes;++i) {
            auto& r=routeIds[i];
            const S g="Routes", q=S(i+1)+" ";
            r.target=hidden(*this,add(g,q+"Target",-1,255,-1,1)); // place in targets, -1 = unused
            r.source=hidden(*this,choice(g,q+"Source",sources));
            r.on=hidden(*this,choice(g,q+"On",{"Off","On"},1));
            r.amount=hidden(*this,add(g,q+"Amount",-100,100,0,.01f,"%"));
            r.curve=hidden(*this,add(g,q+"Curve",-100,100,0,1,"%"));
            r.lo=hidden(*this,add(g,q+"Low",0,100,0,1,"%"));
            r.hi=hidden(*this,add(g,q+"High",0,100,100,1,"%"));
        }
        addLegacy(names,sources);
        buildTargets();
        for (int u=0;u<unitCount;++u) unitOf[u/maxSlots][u%maxSlots].store(u);
    }

    static juce::StringArray effectNames()
    {
        return {"Off","Saturate","Fold","Crush","Low pass","High pass","Band pass","Notch",
                "Bell","Tilt","Compress","Gate","Transient","Stereo","Auto pan","Tremolo",
                "Chorus","Flanger","Phaser","Delay","Ping pong","Haas","Comb","Limiter",
                "Disperse","Ring mod","Tape stop"};
    }

    // ---- Slots (M4), routes (M2) and modulator modes (M3) ----
    // All edits come from the message thread. Everything is stored in hidden
    // controls, so undo, A/B, patches and host recall need no extra code. While an
    // edit or a state load is in progress the audio thread keeps its last
    // consistent copy (Frame).
    static constexpr int maxSlots=8, maxRoutes=64, unitCount=7*maxSlots;
    struct SlotIds { int type,on,amount,color,mix,group; } slotIds[7][maxSlots]{};
    struct RouteIds { int on,source,target,amount,curve,lo,hi; } routeIds[maxRoutes]{};
    juce::StringArray sourceNames;
    int lfoRange[2]{}, envRange[2]{}, lfoTrigger[2]{}, envTrigger[2]{};
    static constexpr int sourceCount=15+64;
    std::atomic<float> now[sourceCount]{};
    // Value of a source after its depth and range, for the editor.
    float sourceNow(int source) const
    { return source>0 && source<sourceCount ? now[source].load(std::memory_order_relaxed) : 0.f; }

    // Modulation targets. A route stores the place in this list, so saved projects
    // survive changes to the control list: only ever APPEND to it.
    static constexpr int laneTargets=0, slotTargets=28, mainTargets=slotTargets+unitCount*3,
                         lfoTargets=mainTargets+3, envTargets=lfoTargets+8, splitTargets=envTargets+12,
                         targetCount=splitTargets+4;
    static_assert(targetCount<=256);
    int targets[targetCount]{};
    std::vector<int> targetOf; // control index -> place, -1 = cannot be modulated
    static int slotTarget(int lane,int slot,int which) { return slotTargets+(lane*maxSlots+slot)*3+which; }
    void buildTargets()
    {
        std::fill(std::begin(targets),std::end(targets),-1);
        for (int n=0;n<7;++n) {
            int* t=targets+laneTargets+4*n;
            t[0]=lanes[n].gainId; t[1]=lanes[n].panId; t[2]=lanes[n].mixId;
            if (bands && n>0 && n<6) t[3]=lanes[n].postId; // Post does nothing elsewhere
            for (int i=0;i<maxSlots;++i) {
                targets[slotTarget(n,i,0)]=slotIds[n][i].amount;
                targets[slotTarget(n,i,1)]=slotIds[n][i].color;
                targets[slotTarget(n,i,2)]=slotIds[n][i].mix;
            }
        }
        targets[mainTargets]=master; targets[mainTargets+1]=blendId; targets[mainTargets+2]=trim;
        for (int i=0;i<2;++i) {
            const auto& l=lfo[i].id;
            const auto& d=detector[i].id;
            const int a[]={l.rate,l.phase,l.depth,l.threshold}, b[]={d.attack,d.decay,d.sustain,d.release,d.depth,d.threshold};
            std::copy(std::begin(a),std::end(a),targets+lfoTargets+4*i);
            std::copy(std::begin(b),std::end(b),targets+envTargets+6*i);
        }
        if (bands) for (int i=0;i<4;++i) targets[splitTargets+i]=crossover[i];
        targetOf.assign(controls.size(),-1);
        for (int i=0;i<targetCount;++i) if (targets[i]>=0) targetOf[size_t(targets[i])]=i;
    }
    bool canModulate(int control) const
    { return control>=0 && control<int(targetOf.size()) && targetOf[size_t(control)]>=0; }

    int routeTarget(int route) const
    {
        const int t=int(std::lround(p(routeIds[route].target)));
        return t>=0 && t<targetCount && targets[t]>=0 ? t : -1;
    }
    int routeControl(int route) const
    {
        const int t=route>=0 && route<maxRoutes ? routeTarget(route) : -1;
        return t<0 ? -1 : targets[t];
    }
    int slotCount(int lane) const
    {
        int n=0;
        while (n<maxSlots && p(slotIds[lane][n].type)>.5f) ++n;
        return n;
    }

    // Returns the existing route for the same pair (amount unchanged), -1 when full.
    int addRoute(int source,int control,float amount)
    {
        if (source<=0 || source>=sourceCount || !canModulate(control)) return -1;
        int spare=-1;
        for (int r=0;r<maxRoutes;++r) {
            const int t=routeControl(r);
            if (t==control && int(p(routeIds[r].source))==source) return r;
            if (t<0 && spare<0) spare=r;
        }
        if (spare<0) return -1;
        const Edit guard(*this);
        const auto& r=routeIds[spare];
        write(r.source,float(source)); write(r.on,1); write(r.amount,amount);
        write(r.curve,0); write(r.lo,0); write(r.hi,100);
        write(r.target,float(targetOf[size_t(control)]));
        return spare;
    }
    void removeRoute(int route)
    {
        if (route<0 || route>=maxRoutes) return;
        const Edit guard(*this);
        const auto& r=routeIds[route];
        for (int k:{r.target,r.source,r.on,r.amount,r.curve,r.lo,r.hi}) write(k,at(k).initial);
    }

    bool insertSlot(int lane,int pos,int type)
    {
        if (!goodLane(lane) || type<=empty || type>tapeStop) return false;
        auto list=items(lane);
        if (int(list.size())>=maxSlots || pos<0 || pos>int(list.size())) return false;
        list.insert(list.begin()+pos,Item{{float(type),1.f,50.f,50.f,100.f},-1,-1});
        settleGroup(list,pos);
        commit({{lane,list}});
        return true;
    }
    bool removeSlot(int lane,int pos)
    {
        if (!goodLane(lane)) return false;
        auto list=items(lane);
        if (pos<0 || pos>=int(list.size())) return false;
        list.erase(list.begin()+pos);
        commit({{lane,list}});
        return true;
    }
    // `to` is the insert position before the source is removed. A moved slot keeps
    // its routes and its running audio; a copy starts clean and without routes.
    bool moveSlot(int fromLane,int from,int toLane,int to,bool copy)
    {
        if (!goodLane(fromLane) || !goodLane(toLane)) return false;
        auto a=items(fromLane);
        if (from<0 || from>=int(a.size())) return false;
        Item item=a[size_t(from)];
        if (copy) item.unit=item.place=-1;
        if (fromLane==toLane) {
            if (to<0 || to>int(a.size()) || (copy && int(a.size())>=maxSlots)) return false;
            if (!copy) { a.erase(a.begin()+from); if (to>from) --to; }
            a.insert(a.begin()+to,item);
            settleGroup(a,to);
            commit({{fromLane,a}});
            return true;
        }
        auto b=items(toLane);
        if (to<0 || to>int(b.size()) || int(b.size())>=maxSlots) return false;
        if (!copy) a.erase(a.begin()+from);
        b.insert(b.begin()+to,item);
        settleGroup(b,to);
        commit({{fromLane,a},{toLane,b}});
        return true;
    }

    // ---- Slot groups: a named, foldable run of neighbouring slots. They change nothing in
    // the sound. Each slot stores its group's number (0 = none) in a hidden control, so
    // undo and patches need no extra code; the names are text and go through extraState().
    struct SlotGroup { int id=0, first=0, count=0; bool minimised=false; juce::String name; };
    static constexpr int maxGroups=unitCount;
    int groupFolded[maxGroups+1]{};
    std::vector<SlotGroup> groups(int lane) const
    {
        std::vector<SlotGroup> out;
        if (!goodLane(lane)) return out;
        const int n=slotCount(lane);
        for (int i=0;i<n;++i) {
            const int id=groupOf(lane,i);
            if (id==0) continue;
            if (!out.empty() && out.back().id==id && out.back().first+out.back().count==i) { ++out.back().count; continue; }
            out.push_back({id,i,1,p(groupFolded[id])>.5f,groupName(id)});
        }
        return out;
    }
    int groupAt(int lane,int slot) const
    {
        const auto g=groups(lane);
        for (int i=0;i<int(g.size());++i) if (slot>=g[size_t(i)].first && slot<g[size_t(i)].first+g[size_t(i)].count) return i;
        return -1;
    }
    // Refused when a slot of the range is already in a group: groups do not nest.
    bool makeGroup(int lane,int first,int count,const juce::String& name)
    {
        if (!goodLane(lane) || first<0 || count<1 || first+count>slotCount(lane)) return false;
        for (int i=first;i<first+count;++i) if (groupOf(lane,i)) return false;
        const int id=freeGroup();
        if (!id) return false;
        const Edit guard(*this);
        setGroupName(id,name);
        write(groupFolded[id],0);
        for (int i=first;i<first+count;++i) write(slotIds[lane][i].group,float(id));
        return true;
    }
    bool ungroup(int lane,int group)
    {
        SlotGroup g;
        if (!findGroup(lane,group,g)) return false;
        const Edit guard(*this);
        for (int i=g.first;i<g.first+g.count;++i) write(slotIds[lane][i].group,0);
        return true;
    }
    bool removeGroup(int lane,int group)
    {
        SlotGroup g;
        if (!findGroup(lane,group,g)) return false;
        auto list=items(lane);
        list.erase(list.begin()+g.first,list.begin()+g.first+g.count);
        commit({{lane,list}});
        return true;
    }
    bool renameGroup(int lane,int group,const juce::String& name)
    {
        SlotGroup g;
        if (!findGroup(lane,group,g)) return false;
        setGroupName(g.id,name);
        return true;
    }
    bool minimiseGroup(int lane,int group,bool on)
    {
        SlotGroup g;
        if (!findGroup(lane,group,g)) return false;
        write(groupFolded[g.id],on?1.f:0.f);
        return true;
    }
    // `to` is the insert position before the source is removed, as in moveSlot().
    bool moveGroup(int fromLane,int group,int toLane,int to,bool copy)
    {
        SlotGroup g;
        if (!goodLane(toLane) || !findGroup(fromLane,group,g)) return false;
        auto a=items(fromLane);
        Items part(a.begin()+g.first,a.begin()+g.first+g.count);
        const bool same=fromLane==toLane;
        auto b=same ? a : items(toLane);
        if (to<0 || to>int(b.size()) || (same && to>g.first && to<g.first+g.count)) return false;
        if (to>0 && to<int(b.size()) && b[size_t(to)].group && b[size_t(to)].group==b[size_t(to-1)].group) return false;
        if ((!same || copy) && int(b.size())+g.count>maxSlots) return false;
        int id=g.id;
        if (copy) {
            id=freeGroup();
            if (!id) return false;
            for (auto& item:part) { item.unit=item.place=-1; item.group=id; }
        } else {
            auto& source=same ? b : a;
            source.erase(source.begin()+g.first,source.begin()+g.first+g.count);
            if (same && to>g.first) to-=g.count;
        }
        b.insert(b.begin()+to,part.begin(),part.end());
        const Edit guard(*this);
        if (copy) { setGroupName(id,g.name); write(groupFolded[id],g.minimised?1.f:0.f); }
        if (same || copy) commit({{toLane,b}});
        else commit({{fromLane,a},{toLane,b}});
        return true;
    }
    // Saved with the plugin state. Not marked `override` so that this file also compiles
    // with an Engine that has no such hooks yet.
    juce::ValueTree extraState() const
    {
        juce::ValueTree out("EXTRA");
        for (int n=0;n<7;++n) for (const auto& g:groups(n))
            out.appendChild(juce::ValueTree("GROUP",{{"id",g.id},{"name",g.name}}),nullptr);
        return out.getNumChildren() ? out : juce::ValueTree();
    }
    void loadExtraState(const juce::ValueTree& tree)
    {
        const juce::ScopedLock lock(nameLock);
        for (auto& name:groupNames) name.clear();
        for (const auto& child:tree) {
            const int id=child["id"];
            if (child.hasType("GROUP") && id>0 && id<=maxGroups) groupNames[id]=child["name"].toString().substring(0,64);
        }
    }
    juce::String groupNames[maxGroups+1];
    juce::CriticalSection nameLock; // the host may save from another thread
    juce::String groupName(int id) const { const juce::ScopedLock lock(nameLock); return groupNames[id]; }
    void setGroupName(int id,const juce::String& name) { const juce::ScopedLock lock(nameLock); groupNames[id]=name.trim().substring(0,64); }
    int groupOf(int lane,int slot) const { return std::clamp(int(std::lround(p(slotIds[lane][slot].group))),0,maxGroups); }
    bool findGroup(int lane,int group,SlotGroup& out) const
    {
        const auto g=groups(lane);
        if (group<0 || group>=int(g.size())) return false;
        out=g[size_t(group)];
        return true;
    }
    int freeGroup() const
    {
        bool used[maxGroups+1]{};
        for (int n=0;n<7;++n) for (int i=0;i<slotCount(n);++i) used[groupOf(n,i)]=true;
        for (int id=1;id<=maxGroups;++id) if (!used[id]) return id;
        return 0;
    }
    // A slot put between two members joins their group. At the edge of a group it stays
    // a member only if it was one.
    template<class List> static void settleGroup(List& list,int at)
    {
        const int before=at>0 ? list[size_t(at-1)].group : 0, after=at+1<int(list.size()) ? list[size_t(at+1)].group : 0;
        auto& own=list[size_t(at)].group;
        if (before && before==after) own=before;
        else if (own!=before && own!=after) own=0;
    }

    // Keeps the audio thread on its last copy while the controls are inconsistent.
    std::atomic<int> editing{0};
    std::atomic<unsigned> revision{0};
    struct Edit
    {
        Rack& rack;
        explicit Edit(Rack& r):rack(r) { r.editing.fetch_add(1); r.revision.fetch_add(1); }
        ~Edit() { rack.revision.fetch_add(1); rack.editing.fetch_sub(1); }
    };
    static bool goodLane(int lane) { return lane>=0 && lane<7; }
    void write(int control,float plain)
    {
        auto* q=at(control).parameter;
        const float norm=q->convertTo0to1(plain);
        if (std::abs(q->getValue()-norm)>1e-7f) q->setValueNotifyingHost(norm);
    }
    // place = lane*maxSlots+slot before the edit, -1 = new. unit = DSP unit, -1 = new.
    struct Item { float v[5]; int unit, place, group=0; };
    using Items=std::vector<Item>;
    std::atomic<int> unitOf[7][maxSlots]{};
    std::atomic<unsigned> serialOf[unitCount]{};
    Items items(int lane) const
    {
        Items out;
        const int n=slotCount(lane);
        for (int i=0;i<n;++i) {
            const auto& s=slotIds[lane][i];
            out.push_back(Item{{p(s.type),p(s.on),p(s.amount),p(s.color),p(s.mix)},unitOf[lane][i].load(),lane*maxSlots+i,groupOf(lane,i)});
        }
        return out;
    }
    void commit(std::vector<std::pair<int,Items>> edits)
    {
        const Edit guard(*this);
        // Units that no item keeps are free for new items and for the empty slots.
        std::vector<int> pool;
        for (auto& e:edits) for (int i=0;i<maxSlots;++i) pool.push_back(unitOf[e.first][i].load());
        for (auto& e:edits) for (auto& item:e.second) if (item.unit>=0) pool.erase(std::find(pool.begin(),pool.end(),item.unit));
        int moved[unitCount];
        for (int i=0;i<unitCount;++i) moved[i]=i;
        for (auto& e:edits) for (int i=0;i<maxSlots;++i) moved[e.first*maxSlots+i]=-1;
        for (auto& e:edits) for (int i=0;i<maxSlots;++i) {
            const auto& s=slotIds[e.first][i];
            const bool used=i<int(e.second.size());
            Item item=used ? e.second[size_t(i)] : Item{{0.f,1.f,50.f,50.f,100.f},-1,-1};
            if (item.unit<0) {
                item.unit=pool.back(); pool.pop_back();
                serialOf[item.unit].fetch_add(1);
            }
            if (item.place>=0) moved[item.place]=e.first*maxSlots+i;
            unitOf[e.first][i].store(item.unit);
            if (used) provide(item.unit,int(item.v[0]));
            const int ids[]={s.type,s.on,s.amount,s.color,s.mix};
            for (int k=0;k<5;++k) write(ids[k],item.v[k]);
            write(s.group,float(item.group));
        }
        for (int r=0;r<maxRoutes;++r) {
            const int t=routeTarget(r);
            if (t<slotTargets || t>=mainTargets) continue;
            const int place=(t-slotTargets)/3, which=(t-slotTargets)%3;
            if (moved[place]==place) continue;
            if (moved[place]<0) removeRoute(r);
            else write(routeIds[r].target,float(slotTargets+moved[place]*3+which));
        }
    }

    // Delay memory, allocated outside the audio thread and only for units that use it.
    std::unique_ptr<Pair[]> memory[unitCount];
    std::atomic<Pair*> memoryOf[unitCount]{};
    std::atomic<int> memorySize{0};
    std::recursive_mutex memoryLock;
    void provide(int unit,int type)
    {
        if (!Unit::needsMemory(type) || memoryOf[unit].load()) return;
        const std::lock_guard<std::recursive_mutex> guard(memoryLock);
        const int size=memorySize.load();
        if (size<=0 || memoryOf[unit].load()) return;
        memory[unit]=std::make_unique<Pair[]>(size_t(size));
        memoryOf[unit].store(memory[unit].get(),std::memory_order_release);
    }
    void provideAll()
    {
        for (int n=0;n<7;++n) for (int i=0;i<maxSlots;++i) provide(unitOf[n][i].load(),int(p(slotIds[n][i].type)));
    }
    // An effect type can also be changed directly, for example by a mapped
    // automation slot, so its memory is fetched here too.
    struct TypeWatch final : juce::AudioProcessorParameter::Listener, juce::AsyncUpdater
    {
        Rack* rack=nullptr; int lane=0, slot=0;
        ~TypeWatch() override { cancelPendingUpdate(); }
        void parameterValueChanged(int,float norm) override
        {
            const int type=int(std::lround(norm*float(tapeStop)));
            if (!Unit::needsMemory(type)) return;
            if (juce::MessageManager::existsAndIsCurrentThread()) rack->provide(rack->unitOf[lane][slot].load(),type);
            else triggerAsyncUpdate();
        }
        void handleAsyncUpdate() override { rack->provideAll(); }
        void parameterGestureChanged(int,bool) override {}
    } typeWatch[7][maxSlots];

    // ---- Old patches: three slots A/B/C with an order per lane and a 12-row matrix.
    struct Legacy { int type[3], param[9], order; } legacy[7]{};
    struct LegacyRoute { int source, lane, dest, depth; } legacyRoutes[12]{};
    void addLegacy(const juce::StringArray& names,const juce::StringArray& sources)
    {
        using namespace hosttext;
        const size_t first=controls.size();
        for (int n=0;n<7;++n) {
            auto& l=legacy[n];
            for (int j=0;j<3;++j) {
                const S slot=S::charToString("ABC"[j])+S(" ");
                l.type[j]=hidden(*this,choice(names[n],slot+"Effect",effectNames()));
                l.param[j*3]=hidden(*this,add(names[n],slot+"Amount",0,100,50,.1f,"%"));
                l.param[j*3+1]=hidden(*this,add(names[n],slot+"Color",0,100,50,.1f,"%"));
                l.param[j*3+2]=hidden(*this,add(names[n],slot+"Mix",0,100,100,.1f,"%"));
            }
            l.order=hidden(*this,choice(names[n],"Order",{"A B C","C B A"}));
        }
        for (int i=0;i<12;++i) {
            auto& r=legacyRoutes[i];
            const S tab="Matrix "+S(i/3+1), label=S(i+1)+" ";
            r.source=hidden(*this,choice(tab,label+"Source",sources));
            r.lane=hidden(*this,choice(tab,label+"Lane",names));
            r.dest=hidden(*this,choice(tab,label+"Target",{"A Amount","A Color","A Mix","B Amount","B Color",
                "B Mix","C Amount","C Color","C Mix","Gain","Pan","Mix"}));
            r.depth=hidden(*this,add(tab,label+"Depth",-100,100,0,.1f,"%"));
        }
        // The IDs keep the old groups; the editor hides every "Matrix ..." group.
        for (size_t k=first;k<controls.size();++k) controls[k].group="Matrix legacy";
    }
    // Moves an old patch into the slot lists and routes, then clears the old controls.
    void convertLegacy()
    {
        bool any=false;
        for (auto& l:legacy) for (int t:l.type) any|=p(t)>.5f;
        for (auto& r:legacyRoutes) any|=p(r.source)>.5f;
        if (!any) return;
        int place[7][3];
        for (int n=0;n<7;++n) {
            auto& l=legacy[n];
            auto list=items(n);
            const size_t had=list.size();
            const bool reverse=p(l.order)>.5f;
            for (int k=0;k<3;++k) {
                const int j=reverse?2-k:k;
                place[n][j]=-1;
                if (p(l.type[j])<.5f || int(list.size())>=maxSlots) continue;
                place[n][j]=int(list.size());
                list.push_back(Item{{p(l.type[j]),1.f,p(l.param[j*3]),p(l.param[j*3+1]),p(l.param[j*3+2])},-1,-1});
            }
            if (list.size()>had) commit({{n,list}});
        }
        for (auto& r:legacyRoutes) {
            const int source=int(p(r.source)), n=int(p(r.lane)), dest=int(p(r.dest));
            float depth=p(r.depth);
            int control=-1;
            if (dest<9) {
                const int i=place[n][dest/3];
                if (i>=0) { const auto& s=slotIds[n][i]; const int ids[]={s.amount,s.color,s.mix}; control=ids[dest%3]; }
            } else control=lanes[n].param[dest];
            if (dest==10) depth*=.5f; // the old matrix moved Pan by half the depth
            if (source<=0 || control<0 || depth==0.f) continue;
            const int known=addRoute(source,control,0.f);
            if (known>=0) write(routeIds[known].amount,juce::jlimit(-100.f,100.f,p(routeIds[known].amount)+depth));
        }
        const Edit guard(*this);
        for (auto& l:legacy) {
            for (int k:l.type) write(k,at(k).initial);
            for (int k:l.param) write(k,at(k).initial);
            write(l.order,at(l.order).initial);
        }
        for (auto& r:legacyRoutes) for (int k:{r.source,r.lane,r.dest,r.depth}) write(k,at(k).initial);
    }

    // ---- Audio thread's copy ----
    struct Frame
    {
        struct Slot { int type=0, unit=0; unsigned serial=0; float v[3]{}; bool on=true; } slots[7][maxSlots];
        struct Route { int source=0, target=0; float amount=0, power=1, lo=0, hi=1; } routes[maxRoutes];
        int used[7]{}, count=0;
    } frame, draft;
    void refreshFrame()
    {
        if (editing.load(std::memory_order_acquire)) return;
        const unsigned before=revision.load(std::memory_order_acquire);
        auto& f=draft;
        for (int n=0;n<7;++n) {
            f.used[n]=slotCount(n);
            for (int i=0;i<f.used[n];++i) {
                const auto& ids=slotIds[n][i];
                auto& s=f.slots[n][i];
                s.type=int(p(ids.type)); s.on=p(ids.on)>.5f;
                s.unit=unitOf[n][i].load(std::memory_order_relaxed);
                s.serial=serialOf[s.unit].load(std::memory_order_relaxed);
                s.v[0]=p(ids.amount)*.01f; s.v[1]=p(ids.color)*.01f; s.v[2]=p(ids.mix)*.01f;
            }
        }
        f.count=0;
        for (int r=0;r<maxRoutes;++r) {
            const int t=routeTarget(r);
            if (t<0 || p(routeIds[r].on)<.5f) continue;
            const auto& ids=routeIds[r];
            const int source=int(p(ids.source));
            if (source<=0 || source>=sourceCount) continue;
            auto& o=f.routes[f.count++];
            o.source=source; o.target=t;
            o.amount=p(ids.amount)*.01f;
            o.power=std::exp2(-3.f*p(ids.curve)*.01f);
            o.lo=p(ids.lo)*.01f; o.hi=std::max(o.lo,p(ids.hi)*.01f);
        }
        std::atomic_thread_fence(std::memory_order_acquire);
        if (editing.load(std::memory_order_relaxed) || revision.load(std::memory_order_relaxed)!=before) return;
        frame=draft;
    }
    float modulation[targetCount]{};
    bool modulated=false;
    // Normalised value of a control with its modulation.
    float moved(int control) const
    {
        const float v=p(control);
        return modulated ? clip(v+modulation[targetOf[size_t(control)]]) : v;
    }
    // Measured on Snap Heap: target = base + amount * s on the normalised value, with
    // s = sign(s)|s|^(2^(-3 curve)). The bounds are ours: they limit the part of the
    // source's own range that is used, and do nothing at 0 and 100 %.
    void route(const float* sources,const bool* twoSided,const float* scale)
    {
        if (modulated) std::fill(std::begin(modulation),std::end(modulation),0.f);
        modulated=frame.count>0;
        for (int i=0;i<frame.count;++i) {
            const auto& r=frame.routes[i];
            float s=sources[r.source];
            if (r.power!=1.f) s=std::copysign(std::pow(std::abs(s),r.power),s);
            if (r.lo>0.f || r.hi<1.f) {
                const float top=scale[r.source], bottom=twoSided[r.source]?-top:0.f;
                s=std::clamp(s,bottom+(top-bottom)*r.lo,bottom+(top-bottom)*r.hi);
            }
            modulation[r.target]+=r.amount*s;
        }
    }
    // Measured on Snap Heap's macros: inverted is 1 - v.
    static float ranged(float unit,int range) { return range==bipolar ? 2.f*unit-1.f : range==inverted ? 1.f-unit : unit; }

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
    // The reference keeps splits in Hz and converts in single precision, so a stopped
    // split carries that rounding: 240 of 240 measured values match to the bit.
    static float splitBeside(float neighbour,float gap)
    {
        const float low=std::log(60.f), span=std::log(12000.f)-low;
        const auto there=[&](float v){ return (std::log(std::exp(v*span+low))-low)/span; };
        return there(there(neighbour)+gap);
    }
    float neighbourBound(int s,bool upper) const
    {
        int list[5], n=0;
        for (int b=1;b<=5;++b) if (bandOn(b)) list[n++]=b;
        int at=-1;
        for (int i=0;i<n-1;++i) if (list[i]==s+1) at=i;
        if (at<0) return upper ? 1e9f : -1e9f;
        auto eff=[&](int k){ return effNorm[k]>=0.f ? float(effNorm[k]) : splitNorm(p(crossover[k])); };
        if (!upper) return at>0 ? splitBeside(eff(list[at-1]-1),splitGap) : -1e9f;
        return at<n-2 ? splitBeside(eff(list[at+1]-1),-splitGap) : 1e9f;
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
            // a request that was already stopped must not stop somewhere else. That
            // happens before the host has heard of the stopped value; later, the same
            // request is a new one and stops at the neighbours of that moment.
            const bool repeat=isUpdatePending() && std::abs(norm-rack->askedNorm[s])<=1e-6f;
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
    // Watches the splits from the moment the controls have their parameters, so
    // requests before the first prepare() also stop in the order they arrive.
    void attached()
    {
        if (!bands || watching) return;
        // Parameters outlive nothing here: the processor destroys them first,
        // so the listeners are never removed explicitly.
        for (int i=0;i<4;++i) if (auto* param=at(crossover[i]).parameter) {
            splitWatch[i].rack=this; splitWatch[i].s=i; param->addListener(&splitWatch[i]); watching=true;
        }
        loadSplits();
    }
    // Called by the processor around a state load. Saved splits are already apart,
    // so they are taken as they are, in any order; the ramps start at the loaded
    // values, as in the reference.
    std::atomic<bool> restoring{false};
    void stateLoading() override { editing.fetch_add(1); revision.fetch_add(1); restoring=true; }
    void stateLoaded() override
    {
        convertLegacy();
        provideAll();
        restoring=false;
        if (bands) loadSplits();
        jumpPending.store(true);
        revision.fetch_add(1); editing.fetch_sub(1);
    }
    std::atomic<bool> jumpPending{false};
    bool watching=false, started=false;
    // Effective crossover frequency of split s (0-based), for DSP and visuals.
    float splitFrequency(int s) const { return float(hosttext::splitHz(double(effNorm[s]<0.f ? effectiveSplit(s,splitNorm(p(crossover[s]))) : effNorm[s]))); }

    void prepare(double rate,int) override
    {
        sr=float(rate);
        viewRate.store(sr,std::memory_order_relaxed);
        attached();
        if (bands && !started) for (int i=0;i<4;++i) splitMotion[i].block(splitNorm(at(crossover[i]).initial));
        started=true;
        {
            // Audio is stopped here: fetch the delay memory again for the new rate.
            const std::lock_guard<std::recursive_mutex> guard(memoryLock);
            const int size=int(std::ceil(sr*1.25f))+8;
            if (size!=memorySize.load()) {
                for (int u=0;u<unitCount;++u) { memoryOf[u].store(nullptr); memory[u].reset(); }
                memorySize.store(size);
            }
        }
        provideAll();
        for (int n=0;n<7;++n) for (int i=0;i<maxSlots;++i) {
            auto& w=typeWatch[n][i];
            if (w.rack) continue;
            w.rack=this; w.lane=n; w.slot=i;
            if (auto* q=at(slotIds[n][i].type).parameter) q->addListener(&w);
        }
        for(auto& u:units) { u.mem=nullptr; u.prepare(sr); }
        clearAudio();
    }
    Unit units[unitCount];
    // Forgets all audio but keeps the control motion. Real-time safe.
    // After this, and after prepare(), Main Mix and Post go on from the last value
    // that was processed; the rest starts at its new value (measured).
    bool reset() override { clearAudio(); return true; }
    // A bypassed host block: the controls keep moving, without audio.
    void bypassedBlock() override { beginBlock(); }
    void clearAudio()
    {
        firstUpdate=true;
        snapNext=true;
        sleep.reset();
        still=1; hushed=0; // after a reset the first look is one segment later (measured)
        count=0;
        for(auto& s:split) s={};
        for(auto& u:units) if (u.mode) u.reset(u.mode);
        for(int i=0;i<2;++i) {
            auto& d=detector[i];
            d.value=d.follower=0.f;
            d.rising=d.high=d.started=false;
            lfo[i].seed=981u+107u*unsigned(i);
            lfo[i].cursor=0; lfo[i].high=false; lfo[i].quiet=1.f;
            lfo[i].previous=lfo[i].stepRandom(); lfo[i].next=lfo[i].stepRandom();
        }
    }

    float level=0;
    void update(float beats,int block)
    {
        const float dt=float(block)/sr;
        const float c=firstUpdate?1.f:1.f-std::exp(-dt*350.f);
        inputLevel+=c*(gainDb(std::clamp(p(trim)+48.f*modulation[mainTargets+2],-30.f,18.f))-inputLevel);
        protection=p(reduce)>.5f;
        average=!bands && p(sumMode)<.5f;
        silent=bands && hosttext::index(p(outputMode),3)==2;
        auxOn=bands && hosttext::index(p(outputMode),3)>0;
        float sources[sourceCount]{}, scale[sourceCount];
        bool twoSided[sourceCount]{};
        std::fill(std::begin(scale),std::end(scale),1.f);
        for(int i=0;i<8;++i) sources[i+1]=p(macro[i]);
        for(int i=0;i<2;++i) {
            auto& d=detector[i];
            const int lr=int(p(lfoRange[i])), er=int(p(envRange[i]));
            const float depth=moved(lfo[i].id.depth);
            const float wave=lfo[i].tick(*this,int(p(lfoTrigger[i])),beats,dt,level);
            d.trigger=int(p(envTrigger[i]));
            sources[9+i]=(lr==bipolar ? wave : ranged(.5f+.5f*wave,lr))*depth;
            sources[11+i]=ranged(d.value,er)*d.depth;
            sources[13+i]=clip(d.follower*d.depth);
            scale[9+i]=depth; scale[11+i]=d.depth;
            twoSided[9+i]=lr==bipolar; twoSided[11+i]=er==bipolar;
        }
        for(int i=0;i<64;++i) sources[15+i]=p(slotControl(i));
        for(int i=1;i<sourceCount;++i) now[i].store(sources[i],std::memory_order_relaxed);
        route(sources,twoSided,scale);
        solo=bandSolo=echoes=false;
        preSolo=bands && p(lanes[0].soloId)>.5f;
        int newCount=0;
        bool changed=false;
        for(int n=0;n<7;++n)
        {
            auto& lane=lanes[n];
            const bool on=p(lane.status)>.5f;
            const bool band=bands && n>0 && n<6;
            const bool flipped=on!=lane.on;
            if(flipped && band) changed=true;
            lane.on=on;
            lane.muted=p(lane.muteId)>.5f;
            lane.soloed=on && p(lane.soloId)>.5f;
            if (lane.soloed) { solo=true; if (band) bandSolo=true; }
            if (band && on) active[newCount++]=n;
            lane.parallel=!bands && n<6 && p(lane.link)>.5f;
            lane.used=on ? frame.used[n] : 0;
            for(int i=0;i<lane.used;++i) {
                const auto& s=frame.slots[n][i];
                auto& u=units[s.unit];
                lane.chain[i]=&u;
                if (u.serial!=s.serial) { u.serial=s.serial; u.reset(empty); u.fresh=true; }
                for(int j=0;j<3;++j) {
                    float v=clip(s.v[j]+modulation[slotTarget(n,i,j)]);
                    if (j==2 && !s.on) v=0.f; // a bypassed slot fades to its input
                    u.value[j]= c>=1.f || u.fresh ? v : u.value[j]+c*(v-u.value[j]);
                }
                u.fresh=false;
                int type=s.type;
                if (Unit::needsMemory(type) && !u.mem) {
                    u.mem=memoryOf[s.unit].load(std::memory_order_acquire);
                    u.size=memorySize.load(std::memory_order_relaxed);
                    if (!u.mem) type=empty; // not there yet: pass through
                }
                if (flipped) u.reset(u.mode);
                u.configure(type,u.value[0],u.value[1],u.value[2]);
                echoes|=Unit::needsMemory(type);
            }
        }
        count=newCount;
        bandsChanged|=changed;
        firstUpdate=false;
    }
    bool bandsChanged=false, snapNext=true, snapMix=true;

    // Called once per host block: new targets for the controls that ramp.
    void beginBlock()
    {
        if (jumpPending.exchange(false)) {
            for (auto& lane:lanes) lane.gain.known=lane.pan.known=lane.mix.known=lane.post.known=false;
            masterMotion.known=blendMotion.known=false;
            for (auto& m:splitMotion) m.known=false;
            clearAudio(); // a loaded state starts from silence (measured)
            snapMix=true;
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
    void beginSegment(int j,int n,int length,bool asleep)
    {
        // Modulation of one control, on top of its host value.
        const auto with=[&](float base,int target){ return modulated ? clip(base+modulation[target]) : base; };
        const bool snap=snapNext, mixSnap=snapMix;
        snapNext=false;
        if (!asleep) snapMix=false;
        const float main=with(masterMotion.at(j,n),mainTargets);
        outputLevel.to(hosttext::gainCoef(main)*hosttext::panCoef(.5f).left,length,snap);
        masterMix.to(with(blendMotion.at(j,n),mainTargets+1),length,mixSnap);
        for (auto& lane:lanes) {
            const int t=laneTargets+4*int(&lane-lanes);
            const float gain=hosttext::gainCoef(with(lane.gain.at(j,n),t));
            const auto pan=hosttext::panCoef(with(lane.pan.at(j,n),t+1));
            lane.left.to(gain*pan.left,length,snap);
            lane.right.to(gain*pan.right,length,snap);
            // Lane Mix and Post wait while the rack sleeps (measured for Post).
            if (asleep) continue;
            lane.wet.to(with(lane.mix.at(j,n),t+2),length,mixSnap);
            lane.send.to(with(lane.post.at(j,n),t+3),length,mixSnap);
        }
        if (bands) {
            for (int b=0;b<7;++b) {
                const auto& lane=lanes[b];
                const bool band=b>0 && b<6;
                lanes[b].weight.to(lane.muted || (band && bandSolo && !lane.soloed) ? 0.f : 1.f,length,snap);
            }
            float below=-1.f;
            for (int i=0;i<count-1;++i) {
                const int s=active[i]-1;
                float place=splitMotion[s].at(j,n);
                // Modulated splits cannot cross either.
                if (modulated) below=place=std::max(below+splitGap,clip(place+modulation[splitTargets+s]));
                if (bandsChanged) split[i]={};
                // Single-precision log map, as measured on the reference (the exact
                // map leaves up to -117 dBFS at high splits, this one -138).
                static const float low=std::log(60.f), high=std::log(12000.f);
                const double cut=std::exp(place*(high-low)+low);
                const double target=std::tan(3.14159265358979323846*std::min(cut/double(sr),.46));
                cutoff[i].to(target,length,snap||bandsChanged);
                // It waits while the rack sleeps, then catches up in one segment (measured).
                if (!asleep || bandsChanged) dryCutoff[i].to(target,length,snap||mixSnap||bandsChanged);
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
            dry=s.reference.allpass(dry,dryCutoff[i].at(n));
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
        // In bypass only the first segment of a longer host block arrives here.
        const int total=std::max(audio.getNumSamples(),hostBlock);
        beginBlock();
        refreshFrame();
        pw::segments(total,[&](int sub,int len) {
            if (sub>=audio.getNumSamples()) return;
            const float inPeak=pw::TailSleep::peak(audio,sub,len);
            const bool asleep=sleep.skip(audio,sub,len);
            for(int start=sub;start<sub+len;start+=16) {
                const int end=std::min(start+16,sub+len);
                update(beats,end-start);
                if (start==sub) beginSegment(sub+len,total,len,asleep);
                if (asleep) {
                    level=0;
                    for(int i=start;i<end;++i) for(auto& d:detector) d.tick({});
                    continue;
                }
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
            float outPeak=pw::TailSleep::peak(audio,sub,len); // aux outputs count as output
            if (auxOn) for (auto* out:auxOut) if (out) for (int i=sub;i<sub+len;++i) outPeak=std::max(outPeak,std::abs(out[i]));
            if (inPeak>=pw::TailSleep::floor) { still=hushed=0; return; }
            hushed= outPeak<pw::TailSleep::floor ? hushed+len : 0;
            // Every second segment of silent input, from the first one on, looks at the
            // output and falls asleep if it is below 2^-20 there (measured on Multipass).
            // A slot with a delay line may be silent now and still hold an echo.
            const bool look=(still++&1)==0;
            if (look && hushed>0 && (!echoes || hushed>=memorySize.load(std::memory_order_relaxed))) {
                sleep.asleep=true;
                clearTails();
            }
        });
    }
    pw::TailSleep sleep;
    bool echoes=false;
    int still=0, hushed=0; // segments of silent input, samples without input or output
    void clearTails()
    {
        for(auto& s:split) { const double g=s.g; s={}; s.g=g; }
        for(auto& u:units) if (u.mode) u.reset(u.mode);
    }
};
