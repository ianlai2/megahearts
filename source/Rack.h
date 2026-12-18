#pragma once
#include "Engine.h"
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
    struct Split
    {
        Filter first, second, align[5], reference;
        float g=0;
        Pair cut(Pair& residual)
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

    struct Lane
    {
        int status, link=-1, order, type[3], param[12];
        int mode=0;
        bool parallel=false, reverse=false;
        Unit unit[3];
        float mod[12]{}, value[12]{}, left=1,right=1,wet=1,send=1;
        Pair tick(Pair x)
        {
            if(mode==0 || mode==2) return x;
            Pair y=x;
            if (reverse) for (int j=2;j>=0;--j) y=unit[j].tick(y);
            else for (auto& u:unit) y=u.tick(y);
            y=blend(x,y,wet);
            return {y.l*left,y.r*right};
        }
    } lanes[7];
    struct Lfo
    {
        int shape, rate, clock, phase, depth, trigger;
        float cursor=0,random=0;
        unsigned seed=3977;
        void stepRandom()
        {
            seed=1664525u*seed+1013904223u;
            random=float(seed>>8)*(1.f/8388608.f)-1.f;
        }
        float next(const Rack& rack,float beats,float dt,bool attack)
        {
            static constexpr float speeds[]={0.f,8.f,6.f,4.f,3.f,2.f,4.f/3.f,1.f,.5f,.25f,.125f};
            int sync=int(rack.p(clock));
            float speed=sync ? beats*speeds[sync] : rack.p(rate);
            if (attack && rack.p(trigger)>.5f) {cursor=0;stepRandom();}
            float pos=cursor+rack.p(phase)/360.f;
            pos-=std::floor(pos);
            cursor+=dt*speed;
            float v=0;
            switch (int(rack.p(shape))) {
                case 0: v=std::sin(pos*2.f*pi); break;
                case 1: v=1.f-std::abs(4.f*pos-2.f); break;
                case 2: v=pos<.5f?1.f:-1.f; break;
                case 3: v=2.f*pos-1.f; break;
                case 4: v=1.f-2.f*pos; break;
                default: v=random; break;
            }
            if (cursor>=1.f) {cursor-=std::floor(cursor);stepRandom();}
            return v*rack.p(depth)*.01f;
        }
    } lfo[2];

    struct Detector
    {
        int attack, decay, sustain, release, threshold, sensitivity;
        bool high=false, rising=false, trigger=false;
        float value=0,followIn=0,peak=0,att=0,dec=0,rel=0,sus=0,thresh=0,scale=0,drop=0;
        void configure(const Rack& rack)
        {
            auto coef=[&](int i){return 1.f-std::exp(-1000.f/(rack.sr*rack.p(i)));};
            att=coef(attack);dec=coef(decay);rel=coef(release);
            sus=rack.p(sustain)*.01f; thresh=gainDb(rack.p(threshold));
            scale=gainDb(rack.p(sensitivity));
            drop=std::exp(-100.f/rack.sr);
        }
        void tick(float level)
        {
            peak=std::max(level,peak*drop);
            followIn=follow(followIn,level,att,rel);
            if(!high && peak>=thresh) high=rising=trigger=true;
            if(high && peak<thresh*.8f) high=rising=false;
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
    int master, trim, blendId, reduce, crossover[4]{}, macro[8], sumMode=-1;
    int active[5]{}, count=0;
    float sr=48000.f, inputLevel=1.f, outputLevel=1.f, masterMix=1.f;
    // Sample rate for the editor visual; written in prepare(), read relaxed from paint().
    std::atomic<float> viewRate{48000.f};
    bool solo=false, firstUpdate=true, average=true, protection=false;

    explicit Rack(bool multiband):bands(multiband)
    {
        const S main=bands?"Crossover":"Routing";
        auto percent=[&](S group,S label,float init=100.f) {
            return add(group,label,0,100,init,.1f,"%");
        };
        if (bands) {
            static constexpr float init[4]={169.f,250.f,3000.f,4040.f};
            for (int i=0;i<4;++i)
                crossover[i]=add(main,"Split "+S(i+1),60,12000,init[i],1,"Hz",850);
        } else {
            for (int n=0;n<6;++n)
                lanes[n].link=choice(main,S(n+1)+" into "+S(n+2),{"Series","Parallel"});
            sumMode=choice(main,"Parallel sum",{"Average","Add"});
        }
        trim=add(main,"Input",-30,18,0,.1f,"dB");
        master=add(main,"Output",-60,18,0,.1f,"dB");
        blendId=percent(main,"Mix");
        reduce=choice(main,"Ceiling",{"Off","Soft limit"});
        juce::StringArray names;
        if (bands) names={"Pre FX","Band 1","Band 2","Band 3","Band 4","Band 5","Post FX"};
        else for(int n=1;n<=7;++n) names.add("Lane "+S(n));
        for(int n=0;n<7;++n)
        {
            auto& lane=lanes[n];
            const S group=names[n];
            for(int j=0;j<3;++j) {
                const S slot=S::charToString("ABC"[j])+S(" ");
                lane.type[j]=choice(group,slot+"Effect",{
                    "Off","Saturate","Fold","Crush","Low pass","High pass","Band pass","Notch",
                    "Bell","Tilt","Compress","Gate","Transient","Stereo","Auto pan","Tremolo",
                    "Chorus","Flanger","Phaser","Delay","Ping pong","Haas","Comb","Limiter",
                    "Disperse","Ring mod","Tape stop"});
                lane.param[j*3]=percent(group,slot+"Amount",50);
                lane.param[j*3+1]=percent(group,slot+"Color",50);
                lane.param[j*3+2]=percent(group,slot+"Mix");
            }
        }
        for(int n=0;n<7;++n) {
            auto& lane=lanes[n];
            const S group="Mixer "+S(1+n/2);
            const S label=names[n]+" ";
            bool band=bands && n>0 && n<6;
            // The measured initial three-way response uses splits 2 and 3.
            int startMode=(band && (n==1 || n==5)) ? 0 : 1;
            lane.status=choice(group,label+"Mode",!bands||band?
                juce::StringArray{"Off","On","Mute","Solo"}:juce::StringArray{"Off","On"},startMode);
            lane.param[9]=add(group,label+"Gain",-90,10,0,.1f,"dB");
            lane.param[10]=add(group,label+"Pan",-100,100,0,.1f,"%");
            lane.param[11]=percent(group,label+"Mix");
            if (band) lane.link=percent(group,label+"Post");
            lane.order=choice(group,label+"Order",{"A B C","C B A"});
        }
        for (int i=0;i<8;++i) macro[i]=percent("Macros","Macro "+S(i+1),0.f);
        for(int i=0;i<2;++i) {
            auto& l=lfo[i];
            S label="LFO "+S(i+1)+" ";
            l.shape=choice("Motion",label+"Shape",{"Sine","Triangle","Square","Rise","Fall","Random"});
            l.rate=add("Motion",label+"Rate",.1f,50,1,.01f,"Hz",2);
            l.clock=choice("Motion",label+"Clock",{"Free","1/32","1/16 T","1/16","1/8 T","1/8","1/8 D","1/4","1/2","1 bar","2 bars"});
            l.phase=add("Motion",label+"Phase",-180,180,0,1,"deg");
            l.depth=percent("Motion",label+"Depth");
            l.trigger=choice("Motion",label+"Reset",{"Off","Env "+S(i+1)});
            auto& d=detector[i];
            label="Env "+S(i+1)+" ";
            d.attack=add("Detection",label+"Attack",.1f,2500,i?100.f:5.f,.1f,"ms",50);
            d.decay=add("Detection",label+"Decay",1,2500,100,1,"ms",200);
            d.sustain=percent("Detection",label+"Sustain",i?0.f:100.f);
            d.release=add("Detection",label+"Release",1,5000,i?300.f:100.f,1,"ms",250);
            d.threshold=add("Detection",label+"Thresh",-80,0,-20,.1f,"dB");
            d.sensitivity=add("Detection",label+"Follow",-24,42,6,.1f,"dB");
        }
        for (int i=0;i<12;++i) {
            auto& r=routes[i];
            S tab="Matrix "+S(i/3+1), label=S(i+1)+" ";
            r.source=choice(tab,label+"Source",{"Off","Macro 1","Macro 2","Macro 3","Macro 4",
                "Macro 5","Macro 6","Macro 7","Macro 8","LFO 1","LFO 2","Env 1","Env 2",
                "Follow 1","Follow 2"});
            r.target=choice(tab,label+"Lane",names);
            r.dest=choice(tab,label+"Target",{"A Amount","A Color","A Mix","B Amount","B Color",
                "B Mix","C Amount","C Color","C Mix","Gain","Pan","Mix"});
            r.depth=add(tab,label+"Depth",-100,100,0,.1f,"%");
        }
    }

    void prepare(double rate,int) override
    {
        sr=float(rate);
        viewRate.store(sr,std::memory_order_relaxed);
        firstUpdate=true;
        count=0;
        for(auto& s:split) s={};
        for(auto& lane:lanes) for(auto& u:lane.unit) u.prepare(sr);
        for(int i=0;i<2;++i) {
            auto& d=detector[i];
            d.value=d.peak=d.followIn=0.f;
            d.rising=d.high=d.trigger=false;
            lfo[i].seed=981u+107u*i;
            lfo[i].cursor=0;
            lfo[i].stepRandom();
        }
    }

    void update(float beats,int block)
    {
        const float dt=float(block)/sr;
        const float c=firstUpdate?1.f:1.f-std::exp(-dt*350.f);
        inputLevel+=c*(gainDb(p(trim))-inputLevel);
        outputLevel+=c*(gainDb(p(master))-outputLevel);
        masterMix+=c*(p(blendId)*.01f-masterMix);
        protection=p(reduce)>.5f;
        average=bands || p(sumMode)<.5f;
        float sources[15]{};
        for(int i=0;i<8;++i) sources[i+1]=p(macro[i])*.01f;
        for(int i=0;i<2;++i) {
            auto& d=detector[i];
            sources[9+i]=lfo[i].next(*this,beats,dt,d.trigger);
            sources[11+i]=d.value;
            sources[13+i]=clip(d.followIn*d.scale);
            d.trigger=false;
        }
        for(auto& lane:lanes) for(float& v:lane.mod) v=0;
        for(auto& r:routes) {
            int src=int(p(r.source));
            if(src) lanes[int(p(r.target))].mod[int(p(r.dest))]+=sources[src]*p(r.depth)*.01f;
        }
        solo=false;
        int newCount=0;
        bool changed=false;
        for(int n=0;n<7;++n)
        {
            auto& lane=lanes[n];
            int next=int(p(lane.status));
            if((next==0)!=(lane.mode==0)) {
                if (bands && n>0 && n<6) changed=true;
                for(auto& u:lane.unit) u.reset(empty);
            }
            lane.mode=next;
            if (next==3) solo=true;
            if (bands && n>0 && n<6 && next) active[newCount++]=n;
            lane.parallel=!bands && n<6 && p(lane.link)>.5f;
            if(!next) continue;
            lane.reverse=p(lane.order)>.5f;
            if(bands && n>0 && n<6) lane.send+=c*(p(lane.link)*.01f-lane.send);
            for(int j=0;j<12;++j) {
                float v=p(lane.param[j]);
                if(j==9) v=std::clamp(v+lane.mod[j]*24.f,-90.f,10.f);
                else if(j==10) v=std::clamp(v*.01f+lane.mod[j],-1.f,1.f);
                else v=clip(v*.01f+lane.mod[j]);
                lane.value[j]+=c*(v-lane.value[j]);
            }
            const float gain=lane.value[9]<=-89.99f?0.f:gainDb(lane.value[9]);
            const float angle=(lane.value[10]+1.f)*pi*.25f;
            lane.left=gain*(lane.value[10]==0.f?1.f:1.414213562f*std::max(0.f,std::cos(angle)));
            lane.right=gain*(lane.value[10]==0.f?1.f:1.414213562f*std::sin(angle));
            lane.wet=lane.value[11];
            for(int j=0;j<3;++j) {
                float* v=lane.value+3*j;
                lane.unit[j].configure(int(p(lane.type[j])),v[0],v[1],v[2]);
            }
        }
        count=newCount;
        if (bands) {
            float last=59.f;
            for(int i=0;i<count-1;++i) {
                auto& s=split[i];
                if(changed) s={};
                float cut=std::clamp(p(crossover[active[i]-1]),last+1.f,12000.f-(count-2-i));
                last=cut;
                s.g+=(changed?1.f:c)*(coeff(cut,sr)-s.g);
            }
        }
        firstUpdate=false;
    }
    Pair multiband(Pair x)
    {
        Pair residual=lanes[0].tick(x), parts[5]{}, dry=x;
        for(int i=0;i<count-1;++i) {
            auto& s=split[i];
            // Later cuts introduce phase rotation. Apply the same all-pass to
            // earlier leaves and the global dry leg, keeping the sum flat.
            for(int j=0;j<i;++j) parts[j]=s.align[j].allpass(parts[j],s.g);
            dry=s.reference.allpass(dry,s.g);
            parts[i]=s.cut(residual);
        }
        if (count>0) parts[count-1]=residual;
        Pair post{}, direct{};
        for(int i=0;i<count;++i) {
            auto& lane=lanes[active[i]];
            if (lane.mode==2 || (solo && lane.mode!=3)) continue;
            Pair y=lane.tick(parts[i]);
            post=post+y*lane.send;
            direct=direct+y*(1.f-lane.send);
        }
        return blend(dry,lanes[6].tick(post)+direct,masterMix);
    }
    Pair series(Pair x)
    {
        Pair y=x;
        for (int i=0;i<7;) {
            Pair sum{};
            int enabled=0;
            bool next;
            do {
                auto& lane=lanes[i++];
                next=lane.parallel;
                if(lane.mode==0 || (solo && lane.mode!=3)) continue;
                sum=sum+lane.tick(y);
                ++enabled;
            } while(next && i<7);
            if(enabled) y=average?sum*(1.f/enabled):sum;
        }
        return blend(x,y,masterMix);
    }
    void process(juce::AudioBuffer<float>& audio,juce::MidiBuffer&,double bpm) override
    {
        juce::ScopedNoDenormals guard;
        const float beats=float(std::clamp(bpm,1.0,999.0)/60.0);
        for(auto& d:detector) d.configure(*this);
        float* l=audio.getWritePointer(0);
        float* r=audio.getWritePointer(1);
        for(int start=0;start<audio.getNumSamples();start+=16) {
            int end=std::min(start+16,audio.getNumSamples());
            update(beats,end-start);
            for(int i=start;i<end;++i) {
                Pair in{l[i]*inputLevel,r[i]*inputLevel};
                for(auto& d:detector) d.tick(in.peak());
                auto out=(bands?multiband(in):series(in))*outputLevel;
                if(protection) out={std::tanh(out.l),std::tanh(out.r)};
                l[i]=out.l;
                r[i]=out.r;
            }
        }
    }
};

