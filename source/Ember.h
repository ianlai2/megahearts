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
    double sr=48000,peak[2]{},prev[2]{},width=0;
    Section eq[2]{};
    // Color pre-emphasis, fitted to measurements of the reference at Drive 0 / Fuzz 0
    // (work/fat_color.py): a peaking boost times a level trim, interpolated over
    // log(Color). At 50 Hz the stage is an exact bypass, so there is no filter tail.
    struct ColorFit { double hz,trim,q,db,ratio; };
    static constexpr ColorFit colorFit[]={
        {50,1,.466,0,1},{55,.6636,.466,4.257,.9337},{60,.5822,.481,5.790,.9441},{75,.4990,.516,7.914,.9623},
        {100,.4984,.556,8.405,.9735},{200,.4962,.619,9.374,.9792},{500,.4902,.638,10.351,.9652},
        {1000,.4834,.614,11.135,.9447},{2000,.4832,.571,12.072,.9277}};
    static ColorFit color(double hz){
        hz=std::clamp(hz,50.,2000.);
        int k=0;while(k<7&&hz>colorFit[k+1].hz)k++;
        const auto& a=colorFit[k];const auto& b=colorFit[k+1];
        double t=std::log(hz/a.hz)/std::log(b.hz/a.hz);
        auto mix=[t](double u,double v){return u+(v-u)*t;};
        return {hz,mix(a.trim,b.trim),mix(a.q,b.q),mix(a.db,b.db),mix(a.ratio,b.ratio)};
    }
    // Static shaper at unit envelope: u = input / envelope, drive and fuzz in 0..1.
    // Returns output / envelope, including the output trim. Pure, so the editor
    // visual can draw exactly what process() applies.
    static double shape(double u,double drive,double fuzz){
        const double gain=1.+10.*drive*drive,amount=std::min(1.,drive*3);
        const double sat=std::tanh(gain*u);
        const double edge=std::tanh(6.*u+fuzz*.15)-std::tanh(fuzz*.15);
        return (1.-.18*drive)*((1.-fuzz)*((1.-amount)*u+amount*sat)+fuzz*edge);
    }
    // Output kernel and latency measured from the reference's small-signal impulse
    // response at Drive 0 / Fuzz 0 / Color 50 (work/fat_id4.py). The same 15 taps at
    // 44.1, 48 and 96 kHz; centred 38 samples late. Dry is delayed to match.
    static constexpr int kLatency=38,kHalf=7,kRing=64;
    static constexpr double kernel[2*kHalf+1]={
        0.00005417,-0.00047917,0.00263344,-0.01331268,0.03316668,-0.06258163,0.08641716,0.88951898,
        0.08680752,-0.06264669,0.03323449,-0.01332758,0.00263632,-0.00047982,0.00005417};
    double wetRing[2][kRing]{},dryRing[2][kRing]{};
    int ring=0;
    int latency() const override { return kLatency; }
    Buffer delay; int pos=0;
    void prepare(double rate,int) override{
        sr=rate;pos=0;ring=0;width=p(2);delay.setSize(2,int(sr*.011)+4);delay.clear();
        for(int c=0;c<2;c++){eq[c]={};peak[c]=prev[c]=0;for(int k=0;k<kRing;k++)wetRing[c][k]=dryRing[c][k]=0;}
    }
    void process(Buffer& buf,juce::MidiBuffer&,double) override{
        const double drive=p(0)*.01,fuzz=p(1)*.01,mix=p(4)*.01,release=exp(-1./(.055*sr));
        const auto fit=color(p(3));
        const bool coloured=fit.db>0;
        auto co=Coeff::make(1,fit.hz*fit.ratio,fit.q,fit.db,sr);
        int size=delay.getNumSamples();
        for(int i=0;i<buf.getNumSamples();i++){
            width+=(p(2)-width)*(1.-exp(-180./sr));
            for(int c=0;c<2;c++){
                double x=buf.getSample(c,i),y=coloured?fit.trim*eq[c].tick(x,co):x;
                peak[c]=std::max(abs(x),peak[c]*release);
                double env=std::max(1.e-9,peak[c]);
                auto transfer=[&](double v){return env*shape(v/env,drive,fuzz);};
                double out=transfer(y);prev[c]=y;
                // Kernel output for sample n-38: sum_j kernel[j+7]*wet[n-38-j], j=-7..7.
                wetRing[c][ring]=out;dryRing[c][ring]=x;
                double shaped=0;
                for(int j=-kHalf;j<=kHalf;j++)shaped+=kernel[j+kHalf]*wetRing[c][(ring-kLatency-j+2*kRing)%kRing];
                x=dryRing[c][(ring-kLatency+kRing)%kRing];
                out=shaped;
                delay.setSample(c,pos,float(out));
                double lag=std::max(0.,(c?-width:width)*.0001*sr);
                int slot=(pos+size-int(lag))%size;
                double a=delay.getSample(c,slot),b=delay.getSample(c,(slot+size-1)%size);
                buf.setSample(c,i,float(x+mix*(a+(b-a)*(lag-int(lag))-x)));
            }
            pos=(pos+1)%size;ring=(ring+1)%kRing;
        }
    }
};
}
