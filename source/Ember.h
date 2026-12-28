#pragma once
// PW Ember: dynamic saturation. Owned by the build lead; moved out of Filters.h.
#include "Filters.h"
#include "Motion.h"
#include <cstring>
namespace pw {
struct Ember : Engine {
    // The exact knob position (0..1) behind a plain value. Converting to % or Hz and back loses the
    // last bit, which shows up at the Fuzz edges (-95 dBFS against the reference). fromNorm runs
    // with the exact position whenever a control is set, so the last few positions are kept here
    // with their results. A few, because hosts also call fromNorm just to ask about other values.
    struct Knob {
        std::array<std::atomic<std::uint64_t>,8> slot{};
        std::atomic<unsigned> newest{0};
        static std::uint64_t pack(float position,float plain){
            std::uint32_t a,b;std::memcpy(&a,&position,4);std::memcpy(&b,&plain,4);return (std::uint64_t(a)<<32)|b;
        }
        static float part(std::uint64_t pair,int shift){
            const std::uint32_t bits=std::uint32_t(pair>>shift);float v;std::memcpy(&v,&bits,4);return v;
        }
        // Calls f(position, plain) from the newest slot back until it returns true.
        template<class F> bool find(F&& f) const {
            const unsigned top=newest.load(std::memory_order_relaxed);
            for(unsigned k=0;k<slot.size();k++){
                const auto pair=slot[(top-k)%slot.size()].load(std::memory_order_relaxed);
                if(pair!=0&&f(part(pair,32),part(pair,0)))return true;
            }
            return false;
        }
        // `back` converts plain to position. JUCE repeats every change with that rounded position;
        // the repeat returns the value already kept and is not stored.
        template<class Back> float note(float position,float plain,Back&& back){
            float kept=plain;bool repeat=false;
            find([&](float t,float v){if(t!=position&&back(v)!=position)return false;kept=v;repeat=t!=position;return true;});
            if(repeat)return kept;
            const auto pair=pack(position,plain);
            const unsigned top=newest.load(std::memory_order_relaxed);
            if(slot[top%slot.size()].load(std::memory_order_relaxed)!=pair){
                slot[(top+1)%slot.size()].store(pair,std::memory_order_relaxed);
                newest.store(top+1,std::memory_order_relaxed);
            }
            return plain;
        }
        // The kept position if one belongs to this plain value, else the computed one.
        float position(float plain,float computed) const {
            float t=computed;
            find([&](float a,float v){if(v!=plain||std::abs(a-computed)>1.e-5f)return false;t=a;return true;});
            return t;
        }
    };
    Knob knobs[5];
    static float percentPosition(float v){ return float(v/100.); }
    static float widthPosition(float v){ return float((v+100.)/200.); }
    static float colorPosition(float hz){ return float(std::sqrt(std::clamp((hz-50.)/1950.,0.,1.))); }
    Ember(){
        // Host identity matches the reference: names, order, ranges, defaults,
        // normalised curves and display strings (work/fat_params.py).
        auto pct=[](float v,int){return pwtext::percent(v);};
        auto pctN=[](double t,int){return pwtext::percent(t*100.);};
        int k=add("Saturation","Drive",0,100,52,0,"");at(k).hostName="Drive";at(k).id="drive";
        auto percentRange=[this](int c){
            at(c).toNorm=percentPosition;at(c).fromNorm=[this,c](float t){return knobs[c].note(t,100.f*t,percentPosition);};
        };
        percentRange(k);
        at(k).toText=pct;at(k).normText=pctN;at(k).fromText=pwtext::parse;
        k=add("Saturation","Fuzz",0,100,27,0,"");at(k).hostName="Fuzz";percentRange(k);at(k).id="fuzz";at(k).toText=pct;at(k).normText=pctN;at(k).fromText=pwtext::parse;
        k=add("Saturation","Width",-100,100,0,0,"");at(k).hostName="Width";at(k).id="width";
        at(k).toNorm=widthPosition;
        at(k).fromNorm=[this](float t){return knobs[2].note(t,-100.f+200.f*t,widthPosition);};
        at(k).toText=[](float v,int){return pwtext::side(v);};// Width text = (t-0.5)*200 in float, rounded half-to-even (fitted exactly
        // to the reference over a 2001-point sweep).
        at(k).normText=[](double t,int){volatile float u=float(t)-.5f;volatile float v=u*200.f;return pwtext::side(double(v));};
        k=add("Saturation","Color",50,2000,50,0,"");at(k).hostName="Color";at(k).id="color";
        at(k).toNorm=colorPosition;
        at(k).fromNorm=[this](float t){return knobs[3].note(t,50.f+1950.f*t*t,colorPosition);};
        at(k).toText=[](float v,int){return pwtext::hertz(v);};at(k).normText=[](double t,int){return pwtext::hertz(50.+1950.*t*t);};at(k).fromText=pwtext::parse;
        k=add("Saturation","Mix",0,100,100,0,"");at(k).hostName="Mix";percentRange(k);at(k).id="mix";at(k).toText=pct;at(k).normText=pctN;at(k).fromText=pwtext::parse;
        for(int i=0;i<5;i++)last[i]=target(i);   // a new instance glides from the defaults, as the reference does
    }
    // Signal path, identified from audio in/out of the reference only (Ember-QA.md):
    // 2x upsampling, a per-channel envelope that normalises the signal to u = v / env, the
    // Color peaking filter on u, a tabulated shaper, the Fuzz pulse, the envelope put back,
    // a stereo-linked lookahead limiter, 2x downsampling, then Mix and Width.
    // Everything except the Color filter runs in single precision, and the order of the float
    // operations below is part of the match: changing it costs up to 50 dB at the Fuzz edges.

    // Color: peaking filter on the normalised signal at the 2x rate. depth = min(1, 10 * knob),
    // Q 0.66, peak gain (1 + depth)^2 and level trim 1 / (1 + depth). At 50 Hz it is bypassed.
    struct ColorFit { double hz,trim,q,db,ratio; };
    static ColorFit color(double hz){
        hz=std::clamp(hz,50.,2000.);
        const double lift=1.+std::min(1.,10.*std::sqrt((hz-50.)/1950.));
        return {hz,1./lift,.66,40.*std::log10(lift),1.};
    }
    // Shaper curve: rises like tanh, peaks near 0.91 and folds back as 1/x^2. The formula is
    // fitted to measurements (no simpler closed form was found): x / (P(t) * (1 + 0.047 x^2))^1.5
    // with P a 12-term Chebyshev series in t = (x - 6.34) / (x + 6.34). It is sampled on 64 steps
    // of 15/64 and read linearly, as the reference does; input above 15 holds the last value.
    static constexpr int kCurve=65;
    static constexpr double kFold[12]={
        1.0129901716,-1.0803969355,-2.2517124903,-1.8033221266,-1.096207136,-0.7405118099,
        -0.4560922119,-0.2246685486,-0.0953880176,-0.0361941322,-0.0103421137,-0.0017274575};
    static double fold(double x){
        const double t=(x-6.34)/(x+6.34);
        double b1=0,b2=0;
        for(int k=11;k>0;k--){const double b=2.*t*b1-b2+kFold[k];b2=b1;b1=b;}
        return x*std::pow((t*b1-b2+kFold[0])*(1.+.047*x*x),-1.5);
    }
    // The positive half then runs through tanh, sampled in steps of 3/64 up to 3, where it is 1.
    struct Curves {
        float fold[kCurve],tanh[kCurve];
        Curves(){
            for(int k=0;k<kCurve;k++)fold[k]=float(Ember::fold(k*15./64.));
            for(int k=0;k<64;k++)tanh[k]=float(std::tanh(k*3./64.));
            for(int k:{4,7,15})tanh[k]=std::nextafter(tanh[k],0.f);   // the reference's tanh rounds down here
            tanh[64]=1;
        }
    };
    static const Curves& curves(){ static const Curves c; return c; }
    // Linear read at position y, in steps.
    static float read(const float* v,float y){
        if(!(y<kCurve-1))return v[kCurve-1];
        const int k=int(y);return v[k]+(v[k+1]-v[k])*(y-float(k));
    }
    static float driveGain(float drive){ return .1f+5.f*drive; }
    // Drive stage alone, at unit envelope.
    static float driveTrim(float gain){ return 1.f/std::min(1.f,gain); }
    static float saturate(float u,float gain,float trim,const Curves& c){
        const float q=read(c.fold,std::abs(u)*gain*(64.f/15.f))*trim;
        return u<0?-q:read(c.tanh,q*gain*(64.f/3.f))*trim;
    }
    // Fuzz subtracts a pulse while the shaped signal lies between these two levels.
    static constexpr float kFuzzLow=.1f,kFuzzHigh=.5f;
    // Static shaper at unit envelope: u = input / envelope, drive and fuzz in 0..1.
    // Returns output / envelope. Pure, so the editor visual can draw exactly what
    // process() applies to a slowly moving signal.
    static double shape(double u,double drive,double fuzz){
        const float gain=driveGain(float(drive)),f=saturate(float(u),gain,driveTrim(gain),curves());
        return f>kFuzzLow&&f<=kFuzzHigh?f-fuzz:f;
    }
    // The pulse between two neighbouring samples: both edges are softened by how far the
    // lower of the two has passed the threshold, relative to the step between them.
    static float pulse(float now,float before){
        const float low=std::min(now,before),scale=1.f/std::max(std::abs(now-before),1.e-9f);
        return std::clamp((low-kFuzzLow)*scale,0.f,1.f)-std::clamp((low-kFuzzHigh)*scale,0.f,1.f);
    }

    // Halfband resampler, used both ways: sinc(n/2)/2 with a 17-point Hamming window, so only the
    // centre tap (0.5) and the taps at n = 1, 3, 5 and 7 are not zero. The upsampler scales its two
    // phases to unity gain separately, the downsampler scales the whole filter. The pair delays
    // by 7 samples and the limiter looks ahead 31: 38 in total.
    static constexpr int kLatency=38,kDry=64,kLook=64,kBlock=64,kRamp=63;
    static constexpr float kTap[4]={.307164133f,-.0759736076f,.0231707692f,-.00523007615f};
    static constexpr float kUp=2.00697446f,kDown=1.00174057f;
    static constexpr float kFloor=9.5367431640625e-7f;   // 2^-20, the sleep threshold
    static constexpr float kEnvFloor=1.1920929e-7f;      // 2^-23, least envelope the signal is divided by (measured)
    static constexpr float kCeiling=1.f-.001f;           // the limiter acts above this level

    struct Lane {
        float in[8]{},evens[4]{},odds[8]{},look[kLook]{},before=0;
        float env=0;
        double x1=0,x2=0,y1=0,y2=0;        // Color filter, direct form 1 (it matters while Color moves)
        double tone(double x,const Coeff& f){
            const double y=f.a*x+f.b*x1+f.c*x2-f.d*y1-f.e*y2;
            x2=x1;x1=x;y2=y1;y1=y;return y;
        }
    };
    Lane lane[2];
    double sr=48000;
    float last[5]{};                      // control values at the end of the previous segment
    std::atomic<bool> loaded{false};      // a state was loaded: clear the audio, start at its values
    float envRelease=0,limitKeep=0,limit=0;   // limit: gain reduction, the output is divided by 1 + limit
    float ramp[kRamp+1]{},over[kLook]{};   // limiter attack ramp; peak overshoot, newest at lookAt
    int lookAt=0,hot=0;
    Buffer delay,dry; int pos=0,dryPos=0;
    int quiet=0,quietNeeded=0;
    static constexpr double kToneSlew=10; // Hz per sample
    double toneNow=0;                     // Color frequency / 2x rate at the end of the last segment
    Coeff toneLast;                       // and its coefficients
    float gainLast=0,lowLast=1,fuzzLast=0,mixLast=1,lagLast[2]{};   // values at the end of the last processed segment
    bool fresh=true;                      // no segment processed since the last reset
    int latency() const override { return kLatency; }
    void prepare(double rate,int) override{
        sr=rate;
        delay.setSize(2,int(sr*.011)+4);dry.setSize(2,kDry);
        envRelease=float(std::exp(-1./(.010*2.*sr)));                  // 10 ms
        // 10 ms half-life. At 48, 64 and 96 kHz the reference's own constant lies one float step
        // away from the exact value (measured); at the other rates it is the nearest float.
        limitKeep=float(std::pow(.5,1./(.010*2.*sr)));
        if(sr==48000.||sr==64000.)limitKeep=std::nextafter(limitKeep,0.f);
        if(sr==96000.)limitKeep=std::nextafter(limitKeep,1.f);
        for(int k=0;k<=kRamp;k++){const float t=float(k)*(1.f/float(kRamp));ramp[k]=t*t*(3.f-2.f*t);}
        curves();   // build the tables off the audio thread
        // Sleep starts once whole quiet segments add up to the longest Width delay, the latency and
        // one block, and one sample more (measured at ten segment lengths).
        quietNeeded=int(std::ceil(.010*sr))+kLatency+kBlock+1;
        reset();
    }
    // Audio state only: the controls keep their motion through a reset, as in the reference.
    bool reset() override {
        pos=dryPos=0;delay.clear();dry.clear();
        for(auto& l:lane)l={};
        for(auto& v:over)v=0;
        lookAt=hot=0;limit=0;quiet=0;fresh=true;
        return true;
    }
    void stateLoaded() override { loaded=true; }
    void bypassedBlock() override { for(int k=0;k<5;k++)last[k]=target(k); }
    // Controls glide linearly over each host block, as knob positions. The glide is a running
    // single-precision sum: each segment adds its share of the distance that is left.
    float target(int k) const {
        const float v=p(k);
        return knobs[k].position(v,k==3?colorPosition(v):k==2?widthPosition(v):percentPosition(v));
    }
    // color() above, with the reference's rounding: double trigonometry on single-precision values.
    static float toneHz(float knob){ return 50.f+1950.f*(knob*knob); }
    static float toneLift(float knob){ return 1.f+std::min(1.f,10.f*knob); }
    static Coeff toneAt(double ratio,float lift){
        const double w=juce::MathConstants<double>::twoPi*ratio,trim=1.f/lift;
        const double alpha=std::sin(w)/(2.*double(.66f)),n=1./(1.+alpha/lift),c=-2.*std::cos(w)*n;
        return {(1.+alpha*lift)*n*trim,c*trim,(1.-alpha*lift)*n*trim,c,(1.-alpha/lift)*n};
    }
    // Envelope: instant attack, one-pole release toward |v|, in single precision.
    float follow(float& env,float a) const noexcept { env=a>env?a:a+envRelease*(env-a);return env; }

    // One step at the 2x rate for both channels: shape, feed the limiter, return its output.
    void step(const float* v,float* out,float gain,float trim,float fuzz,const Coeff& co,const Curves& tables){
        lookAt=(lookAt+1)&(kLook-1);
        float peak=0;
        for(int c=0;c<2;c++){
            Lane& l=lane[c];
            const float env=follow(l.env,std::abs(v[c]));
            const float u=float(l.tone(v[c]/std::max(env,kEnvFloor),co));
            const float f=saturate(u,gain,trim,tables);
            const float w=(f-fuzz*pulse(f,l.before))*env;
            l.before=f;l.look[lookAt]=w;
            peak=std::max(peak,std::abs(w));
        }
        over[lookAt]=std::max(0.f,peak-kCeiling);
        hot=over[lookAt]>0?kRamp:std::max(0,hot-1);
        // Attack: each coming peak pulls the gain down along a smoothstep that completes as the
        // peak arrives; the deepest one wins.
        float target=0;
        if(hot)for(int k=0;k<kRamp;k++)target=std::max(target,over[(lookAt-(kRamp-1)+k)&(kLook-1)]*ramp[kRamp-k]);
        limit=std::max(target,limit*limitKeep);
        const float level=1.f/(1.f+limit);
        for(int c=0;c<2;c++)out[c]=lane[c].look[(lookAt-(kRamp-1))&(kLook-1)]*level;
    }
    void process(Buffer& buf,juce::MidiBuffer&,double) override{
        const int total=buf.getNumSamples();
        if(total<1)return;
        float now[5];   // read each control once: the editor or host may move it meanwhile
        const bool snap=loaded.exchange(false);
        if(snap)reset();   // loading a state also clears the reference's audio state (measured)
        for(int k=0;k<5;k++){now[k]=target(k);if(snap)last[k]=now[k];}
        // In the block where Bypass switches on only the first segment arrives here, but the
        // controls move across the whole host block.
        const int whole=std::max(total,hostBlock);
        segments(whole,[&](int start,int n){
            if(start>=total)return;
            for(int k=0;k<5;k++)last[k]=start+n==whole?now[k]:last[k]+(now[k]-last[k])*float(n)/float(whole-start);
            block(buf,start,n);
        });
        for(int k=0;k<5;k++)last[k]=now[k];
    }
    void block(Buffer& buf,int start,int n){
        const float inPeak=TailSleep::peak(buf,start,n);
        if(inPeak<kFloor&&quiet>=quietNeeded){
            // Asleep: the input passes untouched and undelayed. Only the envelopes keep
            // falling, n steps instead of 2n; the limiter and all else wait for the next loud segment.
            for(int c=0;c<2;c++)for(int i=0;i<n;i++){
                lane[c].env*=envRelease;
                if(std::isnan(buf.getSample(c,start+i)))buf.setSample(c,start+i,0);
            }
            return;
        }
        // Values are computed at the segment borders and glide linearly between them, from the end
        // of the last processed segment. The first segment after a reset starts at its end values
        // (Motion.h). The Color frequency moves at most 10 Hz per sample, so a large jump takes
        // several segments.
        const float knob=last[3];
        const double want=toneHz(knob)/float(2.*sr),reach=kToneSlew*n/(2.*sr);
        const float gainTo=driveGain(last[0]),lowTo=std::min(1.f,gainTo);   // level trim = 1 / low
        const float fuzzTo=last[1],mixTo=last[4];
        // Each side's delay in seconds, up to 10 ms, glides on its own.
        const float most=10.f*.001f,rate=float(sr),width=2.f*last[2]-1.f,lagTo[2]={std::max(0.f,width)*most,std::max(0.f,-width)*most};
        toneNow=fresh?want:std::clamp(want,toneNow-reach,toneNow+reach);
        const Coeff to=toneAt(toneNow,toneLift(knob));
        if(fresh){lagLast[0]=lagTo[0];lagLast[1]=lagTo[1];toneLast=to;gainLast=gainTo;lowLast=lowTo;fuzzLast=fuzzTo;mixLast=mixTo;fresh=false;}
        const Coeff from=toneLast;
        const float lagFrom[2]={lagLast[0],lagLast[1]};lagLast[0]=lagTo[0];lagLast[1]=lagTo[1];
        const float gainFrom=gainLast,lowFrom=lowLast,fuzzFrom=fuzzLast,mixFrom=mixLast;
        toneLast=to;gainLast=gainTo;lowLast=lowTo;fuzzLast=fuzzTo;mixLast=mixTo;
        auto blend=[&](double t){
            auto mix=[t](double a,double b){return a+(b-a)*t;};
            return Coeff{mix(from.a,to.a),mix(from.b,to.b),mix(from.c,to.c),mix(from.d,to.d),mix(from.e,to.e)};
        };
        const Curves& tables=curves();
        const int size=delay.getNumSamples();
        // Both run as single-precision sums, one step per 2x sample, as in the reference.
        const float gainStep=(gainTo-gainFrom)/float(2*n),lowStep=(lowTo-lowFrom)/float(2*n);
        float gain=gainFrom,low=lowFrom,outPeak=0;
        for(int i=0;i<n;i++){
            const float at=float(i)/float(n),half=(float(i)+.5f)/float(n);
            const float fuzz=fuzzFrom+(fuzzTo-fuzzFrom)*at,mix=mixFrom+(mixTo-mixFrom)*at;
            float even[2],odd[2],a[2],b[2];
            for(int c=0;c<2;c++){
                Lane& l=lane[c];
                float x=buf.getSample(c,start+i);
                if(!std::isfinite(x))x=0;   // a NaN or infinity would stay in the filter state
                dry.setSample(c,dryPos,x);
                for(int k=7;k>0;k--)l.in[k]=l.in[k-1];
                l.in[0]=x;
                // Upsample around input 4 back: the even phase is that input, the odd phase is
                // the halfband sum half a sample later.
                float t[4];
                for(int j=0;j<4;j++)t[j]=kTap[j]*(l.in[4+j]+l.in[3-j]);
                even[c]=l.in[4];odd[c]=((t[0]+t[1])+(t[2]+t[3]))*kUp;
            }
            step(even,a,gain,1.f/low,fuzz,blend(double(i)/n),tables);
            gain+=gainStep;low+=lowStep;
            step(odd,b,gain,1.f/low,fuzzFrom+(fuzzTo-fuzzFrom)*half,blend((i+.5)/n),tables);
            gain+=gainStep;low+=lowStep;
            for(int c=0;c<2;c++){
                Lane& l=lane[c];
                for(int k=3;k>0;k--)l.evens[k]=l.evens[k-1];
                for(int k=7;k>0;k--)l.odds[k]=l.odds[k-1];
                l.evens[0]=a[c];l.odds[0]=b[c];
                // Downsample around the even sample 3 back: odd neighbours at +-1, 3, 5 and 7.
                float t[4];
                for(int j=0;j<4;j++)t[j]=kTap[j]*(l.odds[3-j]+l.odds[4+j]);
                const float out=(((t[0]+t[2])+(t[1]+t[3]))+.5f*l.evens[3])*kDown;
                // Mix first; Width then delays the whole mixed signal of one side.
                const float clean=dry.getSample(c,(dryPos+kDry-kLatency)%kDry);
                const float mixed=clean*(1.f-mix)+out*mix;
                delay.setSample(c,pos,mixed);
                const int lag=int((lagFrom[c]+(lagTo[c]-lagFrom[c])*float(i)/float(n))*rate+.5f);   // whole samples
                const float y=delay.getSample(c,(pos+size-lag)%size);
                outPeak=std::max(outPeak,std::abs(y));
                buf.setSample(c,start+i,y);
            }
            pos=(pos+1)%size;dryPos=(dryPos+1)%kDry;
        }
        quiet=inPeak<kFloor&&outPeak<kFloor?std::min(quiet+n,quietNeeded):0;
    }
};
}
