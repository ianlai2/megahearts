#pragma once
// PW Ember: dynamic saturation. Owned by the build lead; moved out of Filters.h.
#include "Filters.h"
namespace pw {
struct Ember : Engine {
    Ember(){
        // Host identity matches the reference: names, order, ranges, defaults,
        // normalised curves and display strings (work/fat_params.py).
        auto pct=[](float v,int){return pwtext::percent(v);};
        auto pctN=[](double t,int){return pwtext::percent(t*100.);};
        int k=add("Saturation","Drive",0,100,52,0,"");at(k).hostName="Drive";at(k).id="drive";at(k).toText=pct;at(k).normText=pctN;at(k).fromText=pwtext::parse;
        k=add("Saturation","Fuzz",0,100,27,0,"");at(k).hostName="Fuzz";at(k).id="fuzz";at(k).toText=pct;at(k).normText=pctN;at(k).fromText=pwtext::parse;
        k=add("Saturation","Width",-100,100,0,0,"");at(k).hostName="Width";at(k).id="width";
        at(k).toText=[](float v,int){return pwtext::side(v);};// Width text = (t-0.5)*200 in float, rounded half-to-even (fitted exactly
        // to the reference over a 2001-point sweep).
        at(k).normText=[](double t,int){volatile float u=float(t)-.5f;volatile float v=u*200.f;return pwtext::side(double(v));};
        k=add("Saturation","Color",50,2000,50,0,"");at(k).hostName="Color";at(k).id="color";
        at(k).toNorm=[](float hz){return std::sqrt(std::clamp((hz-50.f)/1950.f,0.f,1.f));};
        at(k).fromNorm=[](float t){return 50.f+1950.f*t*t;};
        at(k).toText=[](float v,int){return pwtext::hertz(v);};at(k).normText=[](double t,int){return pwtext::hertz(50.+1950.*t*t);};at(k).fromText=pwtext::parse;
        k=add("Saturation","Mix",0,100,100,0,"");at(k).hostName="Mix";at(k).id="mix";at(k).toText=pct;at(k).normText=pctN;at(k).fromText=pwtext::parse;
    }
    // Signal path, identified from audio in/out of the reference only (Ember-QA.md):
    // 2x upsampling, a per-channel envelope that normalises the signal to u = v / env, the
    // Color peaking filter on u, a tabulated shaper, the Fuzz pulse, the envelope put back,
    // a stereo-linked lookahead limiter, 2x downsampling, then Width and Mix.

    // Color: peaking filter on the normalised signal at the 2x rate. depth = min(1, 10 * knob),
    // Q 0.66, peak gain (1 + depth)^2 and level trim 1 / (1 + depth). At 50 Hz it is bypassed.
    struct ColorFit { double hz,trim,q,db,ratio; };
    static ColorFit color(double hz){
        hz=std::clamp(hz,50.,2000.);
        const double lift=1.+std::min(1.,10.*std::sqrt((hz-50.)/1950.));
        return {hz,1./lift,.66,40.*std::log10(lift),1.};
    }
    // Shaper curve: rises like tanh, peaks near 0.91 and folds back as 1/x^2. The formula is
    // fitted to measurements (no simpler closed form was found): x / (P(t) * (1 + 0.149 x^2))^1.5
    // with P a 12-term Chebyshev series in t = (x - 3.9) / (x + 3.9). It is sampled on 64 steps
    // of 15/64 and read linearly, as the reference does; input above 15 holds the last value.
    static constexpr int kCurve=65;
    static constexpr double kFold[12]={
        1.05601213,0.05815182,0.017633836,0.051754625,0.037404404,0.019608237,
        0.013966899,0.00848888,0.003856625,0.001487756,0.000631298,0.000149652};
    static double fold(double x){
        const double t=(x-3.9)/(x+3.9);
        double b1=0,b2=0;
        for(int k=11;k>0;k--){const double b=2.*t*b1-b2+kFold[k];b2=b1;b1=b;}
        return x*std::pow((t*b1-b2+kFold[0])*(1.+.149*x*x),-1.5);
    }
    // The positive half then runs through tanh, sampled in steps of 3/64 up to 3, where it is 1.
    struct Curves {
        double fold[kCurve],tanh[65];
        Curves(){
            for(int k=0;k<kCurve;k++)fold[k]=Ember::fold(k*15./64.);
            for(int k=0;k<64;k++)tanh[k]=std::tanh(k*3./64.);
            tanh[64]=1;
        }
    };
    static const Curves& curves(){ static const Curves c; return c; }
    static double curveAt(double x){
        const double* v=curves().fold;
        x*=64./15.;
        if(x>=kCurve-1)return v[kCurve-1];
        const int k=int(x);return v[k]+(v[k+1]-v[k])*(x-k);
    }
    static double tanhAt(double w){
        const double* v=curves().tanh;
        w*=64./3.;
        if(w>=64)return 1;
        const int k=int(w);return v[k]+(v[k+1]-v[k])*(w-k);
    }
    // Drive stage alone, at unit envelope.
    static double saturate(double u,double drive){
        const double gain=.1+5.*drive,trim=1./std::min(1.,gain);
        const double q=curveAt(std::abs(u)*gain);
        return trim*(u<0?-q:tanhAt(std::max(1.,gain)*q));
    }
    // Fuzz subtracts a pulse while the shaped signal lies between these two levels.
    static constexpr double kFuzzLow=.1,kFuzzHigh=.5;
    // Static shaper at unit envelope: u = input / envelope, drive and fuzz in 0..1.
    // Returns output / envelope. Pure, so the editor visual can draw exactly what
    // process() applies to a slowly moving signal.
    static double shape(double u,double drive,double fuzz){
        const double f=saturate(u,drive);
        return f>kFuzzLow&&f<=kFuzzHigh?f-fuzz:f;
    }
    // The pulse between two neighbouring samples: both edges are softened by how far the
    // lower of the two has passed the threshold, relative to the step between them.
    static double pulse(double now,double before){
        const double low=std::min(now,before),step=std::max(std::abs(now-before),1.e-9);
        return std::clamp((low-kFuzzLow)/step,0.,1.)-std::clamp((low-kFuzzHigh)/step,0.,1.);
    }

    // Halfband resampler, 15 taps, used both ways: one half of the odd taps, scaled for unity
    // DC gain. The pair delays by 7 samples and the limiter looks ahead 31: 38 in total.
    static constexpr int kLatency=38,kDry=64,kLook=64,kBlock=64,kRamp=63;
    static constexpr double kOddSum=2.*(.307699244-.076105969+.023211135-.005239187);
    static constexpr double kOdd[4]={.307699244/kOddSum,-.076105969/kOddSum,.023211135/kOddSum,-.005239187/kOddSum};
    // The downsampler keeps the unscaled ratio between its centre tap and its odd taps.
    static constexpr double kCentre=.5/(.5+.5*kOddSum*kOddSum*4.),kSide=1.-kCentre;
    static constexpr float kFloor=9.5367431640625e-7f;   // 2^-20, the sleep threshold
    static constexpr double kMargin=.001;                // limiter headroom added to every peak

    struct Lane {
        double in[8]{},evens[8]{},odds[8]{},look[kLook]{},before=0;
        float env=0;
        double x1=0,x2=0,y1=0,y2=0;        // Color filter, direct form 1 (it matters while Color moves)
        double tone(double x,const Coeff& f){
            const double y=f.a*x+f.b*x1+f.c*x2-f.d*y1-f.e*y2;
            x2=x1;x1=x;y2=y1;y1=y;return y;
        }
    };
    Lane lane[2];
    double sr=48000;
    double last[5]{};                     // control values at the end of the previous host block
    float envRelease=0,limitRelease=0,limit=1;
    double ramp[kRamp+1]{},over[kLook]{};   // limiter attack ramp; peak overshoot, newest at lookAt
    int lookAt=0,hot=0;
    Buffer delay,dry; int pos=0,dryPos=0;
    int quiet=0,quietNeeded=0;
    int latency() const override { return kLatency; }
    void prepare(double rate,int) override{
        sr=rate;pos=dryPos=0;
        for(int k=0;k<5;k++)last[k]=target(k);
        delay.setSize(2,int(sr*.011)+4);delay.clear();dry.setSize(2,kDry);dry.clear();
        envRelease=float(std::exp(-1./(.010*2.*sr)));                  // 10 ms
        // 10 ms half-life. The reference's own constant rounds one float step away from the exact
        // value at 48 and 96 kHz (measured); other rates use the exact one.
        float keep=float(std::pow(.5,1./(.010*2.*sr)));
        if(sr==48000.)keep=std::nextafter(keep,0.f);
        if(sr==96000.)keep=std::nextafter(keep,1.f);
        limitRelease=1.f-keep;
        for(int k=0;k<=kRamp;k++){const double t=double(k)/kRamp;ramp[k]=t*t*(3.-2.*t);}
        curves();   // build the tables off the audio thread
        for(auto& l:lane)l={};
        for(auto& v:over)v=0;
        lookAt=hot=0;limit=1;
        // Sleep starts after the Width line has emptied plus two quiet blocks.
        quiet=0;quietNeeded=(int(std::ceil(.010*sr/kBlock))+2)*kBlock;
    }
    // Controls glide linearly over each host block, Color in its normalised (knob) range.
    double target(int k) const { return k==3?std::sqrt(std::clamp((p(3)-50.)/1950.,0.,1.)):p(k)*(k==2?1.:.01); }
    Coeff toneAt(double knob) const {
        const auto fit=color(50.+1950.*knob*knob);
        auto f=Coeff::make(1,fit.hz,fit.q,fit.db,2.*sr);
        f.a*=fit.trim;f.b*=fit.trim;f.c*=fit.trim;
        return f;
    }
    // Envelope: instant attack, one-pole release toward |v|, in single precision.
    float follow(float& env,float a) const noexcept { env=a>env?a:a+envRelease*(env-a);return env; }

    // One step at the 2x rate for both channels: shape, feed the limiter, return its output.
    void step(const double* v,double* out,double drive,double fuzz,const Coeff& co,bool follows){
        lookAt=(lookAt+1)&(kLook-1);
        double peak=0;
        for(int c=0;c<2;c++){
            Lane& l=lane[c];
            const double env=follows?follow(l.env,float(std::abs(v[c]))):l.env;
            const double u=l.tone(env>1.e-30?v[c]/env:0.,co);
            const double f=saturate(u,drive);
            const double w=env*(f-(fuzz>0?fuzz*pulse(f,l.before):0.));
            l.before=f;l.look[lookAt]=w;
            peak=std::max(peak,std::abs(w));
        }
        over[lookAt]=std::max(0.,peak+kMargin-1.);
        hot=over[lookAt]>0?kRamp:std::max(0,hot-1);
        // Attack: each coming peak pulls the gain down along a smoothstep that completes as the
        // peak arrives; the deepest one wins.
        double target=0;
        if(hot)for(int k=0;k<kRamp;k++)target=std::max(target,over[(lookAt-(kRamp-1)+k)&(kLook-1)]*ramp[kRamp-k]);
        limit=std::max(float(1.+target),limit+(1.f-limit)*limitRelease);
        for(int c=0;c<2;c++)out[c]=lane[c].look[(lookAt-(kRamp-1))&(kLook-1)]/limit;
    }
    void process(Buffer& buf,juce::MidiBuffer&,double) override{
        const int total=buf.getNumSamples();
        if(total<1)return;
        double now[5],slope[5];   // read each control once: the editor or host may move it meanwhile
        for(int k=0;k<5;k++){now[k]=target(k);slope[k]=(now[k]-last[k])/total;}
        for(int start=0;start<total;start+=kBlock)
            block(buf,start,std::min(kBlock,total-start),slope);
        for(int k=0;k<5;k++)last[k]=now[k];
    }
    void block(Buffer& buf,int start,int n,const double* slope){
        auto glide=[&](int k,double i){return last[k]+slope[k]*(start+i);};
        // Color coefficients glide linearly from the start to the end of each sub-block.
        const Coeff from=toneAt(glide(3,0)),to=toneAt(glide(3,n));
        auto blend=[&](double t){
            auto mix=[t](double a,double b){return a+(b-a)*t;};
            return Coeff{mix(from.a,to.a),mix(from.b,to.b),mix(from.c,to.c),mix(from.d,to.d),mix(from.e,to.e)};
        };
        const int size=delay.getNumSamples();
        const float inPeak=TailSleep::peak(buf,start,n);
        const bool asleep=inPeak<kFloor&&quiet>=quietNeeded;
        float outPeak=0;
        for(int i=0;i<n;i++){
            const double drive=glide(0,i),fuzz=glide(1,i),width=glide(2,i),mix=glide(4,i);
            double even[2],odd[2],a[2],b[2];
            for(int c=0;c<2;c++){
                Lane& l=lane[c];
                float x=buf.getSample(c,start+i);
                if(!std::isfinite(x))x=0;   // a NaN or infinity would stay in the filter state
                dry.setSample(c,dryPos,x);
                for(int k=7;k>0;k--)l.in[k]=l.in[k-1];
                l.in[0]=x;
                // Upsample around input 4 back: the even phase is that input, the odd phase is
                // the halfband sum half a sample later.
                even[c]=l.in[4];odd[c]=0;
                for(int j=0;j<4;j++)odd[c]+=kOdd[j]*(l.in[4+j]+l.in[3-j]);
            }
            // While asleep the reference advances its envelope by n instead of 2n steps.
            const bool follows=!asleep;
            step(even,a,drive,fuzz,blend(double(i)/n),true);
            step(odd,b,glide(0,i+.5),glide(1,i+.5),blend((i+.5)/n),follows);
            for(int c=0;c<2;c++){
                Lane& l=lane[c];
                for(int k=7;k>0;k--){l.evens[k]=l.evens[k-1];l.odds[k]=l.odds[k-1];}
                l.evens[0]=a[c];l.odds[0]=b[c];
                // Downsample around the even sample 3 back: odd neighbours at +-1, 3, 5 and 7.
                double out=kCentre*l.evens[3];
                for(int j=0;j<4;j++)out+=kSide*kOdd[j]*(l.odds[3-j]+l.odds[4+j]);
                // Mix first; Width then delays the whole mixed signal of one side.
                const double clean=dry.getSample(c,(dryPos+kDry-kLatency)%kDry);
                const float mixed=float(clean+mix*(out-clean));
                delay.setSample(c,pos,mixed);
                // The lag is a whole number of samples, 0.1 ms per %.
                const int lag=int(std::floor(std::max(0.,c?-width:width)*.0001*sr+.5));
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
