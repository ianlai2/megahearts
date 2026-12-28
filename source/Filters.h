#pragma once
#include "Engine.h"
#include "HostText.h"
#include "Motion.h"
#include <complex>
namespace pw {
using Buffer=juce::AudioBuffer<float>;
constexpr double tau=juce::MathConstants<double>::twoPi;
struct Coeff {
    double a=1,b=0,c=0,d=0,e=0;
    std::complex<double> eval(std::complex<double> z)const{return (a+z*(b+z*c))/(1.+z*(d+z*e));}
    static Coeff make(int type,double hz,double q,double db,double sr){
        double w=tau*std::clamp(hz/sr,0.00001,.485), x=cos(w),s=sin(w),h=s/(2*q),A=pow(10.,db/40),t=A+1,r=A-1,k=2*sqrt(A)*h;
        auto norm=[](double a,double b,double c,double u,double v,double z){return Coeff{a/u,b/u,c/u,v/u,z/u};};
        switch(type){
        case 1:return norm(1+h*A,-2*x,1-h*A,1+h/A,-2*x,1-h/A);
        case 2:return norm(A*(t-r*x+k),2*A*(r-t*x),A*(t-r*x-k),t+r*x+k,-2*(r+t*x),t+r*x-k);
        case 3:return norm(A*(t+r*x+k),-2*A*(r+t*x),A*(t+r*x-k),t-r*x+k,2*(r-t*x),t-r*x-k);
        case 4:return norm(1,-2*x,1,1+h,-2*x,1-h);
        case 5:return norm((1+x)*.5,-1-x,(1+x)*.5,1+h,-2*x,1-h);
        case 6:return norm((1-x)*.5,1-x,(1-x)*.5,1+h,-2*x,1-h);
        case 7:return norm(1-h,-2*x,1+h,1+h,-2*x,1-h);
        case 8:case 9:{double f=tan(w*.5);return type==8?norm(1,-1,0,1+f,f-1,0):norm(f,f,0,1+f,f-1,0);}
        default:return {};
        }
    }
};
// Trapezoidal state-variable filter, the form the references use. In a steady state it equals the
// bilinear-transform biquad; while a control moves, its two integrator states decide how the old
// sound carries over, and this form reproduces the references there too.
struct Svf {
    // Analog section (n2 s^2+n1 s+n0)/(s^2+d1 s+d0), or (n1 s+n0)/(s+d0) when first is set.
    struct Design {
        double a1=0,a2=0,a3=0,m0=1,m1=0,m2=0;
        bool first=false;
        // g = tan(pi*f/rate)
        static Design second(double n2,double n1,double n0,double d1,double d0,double g){
            const double r=std::sqrt(d0),k=d1/r;g*=r;
            Design d;d.a1=1/(1+g*(g+k));d.a2=g*d.a1;d.a3=g*d.a2;
            d.m0=n2;d.m1=n1/r-n2*k;d.m2=n0/d0-n2;return d;
        }
        static Design one(double n1,double n0,double d0,double g){
            g*=d0;Design d;d.first=true;d.a1=g/(1+g);d.m0=n1;d.m1=n0/d0-n1;return d;
        }
    };
    double s1=0,s2=0;
    double tick(double in,const Design& d){
        if(d.first){const double v=(in-s1)*d.a1,low=v+s1;s1=low+v;return d.m0*in+d.m1*low;}
        const double v3=in-s2,v1=d.a1*s1+d.a2*v3,v2=s2+d.a2*s1+d.a3*v3;
        s1=2*v1-s1;s2=2*v2-s2;
        return d.m0*in+d.m1*v1+d.m2*v2;
    }
};
// Direct form 1 in double precision, the form of the EQ references: when a control moves, the
// section keeps its last two inputs and outputs (measured to -150 dBFS through cutoff and Q jumps).
struct DirectForm {
    double x1=0,x2=0,y1=0,y2=0;
    double tick(double x,const Coeff& f){
        const double y=f.a*x+f.b*x1+f.c*x2-f.d*y1-f.e*y2;
        x2=x1;x1=x;y2=y1;y1=y;return y;
    }
};
// Tail sleep, as measured on the reference devices: audio runs in 64-sample sub-blocks from the
// start of each host block. After two consecutive sub-blocks whose input and output both stay
// below 2^-20 (about -120.4 dBFS), the device outputs exact zeros and clears its state until the
// input is non-zero again.
struct TailSleep {
    static constexpr int block=64;
    static constexpr float floor=9.5367431640625e-7f;   // 2^-20
    int quiet=0; bool asleep=false;
    void reset(){quiet=0;asleep=false;}
    static float peak(const Buffer& b,int start,int n){
        float m=0;for(int c=0;c<b.getNumChannels();c++)for(int i=0;i<n;i++)m=std::max(m,std::abs(b.getSample(c,start+i)));return m;
    }
    // Before processing a sub-block: true = stay asleep and leave the (silent) input as zeros.
    bool skip(Buffer& b,int start,int n){
        if(!asleep)return false;
        if(peak(b,start,n)!=0){asleep=false;quiet=0;return false;}
        for(int c=0;c<b.getNumChannels();c++)b.clear(c,start,n);
        return true;
    }
    // After processing: inPeak is the sub-block's input peak. Returns true when the device falls asleep.
    bool after(float inPeak,const Buffer& b,int start,int n){
        if(inPeak<floor&&peak(b,start,n)<floor){if(++quiet>=2){asleep=true;return true;}}
        else quiet=0;
        return false;
    }
};
// Frequency text with three significant digits: "79.6 Hz", "632 Hz", "2.52 kHz", "10.0 kHz".
// Takes the single-precision plain value, as the references do (0 of 2001 points differ).
inline juce::String hz3(double v){
    if(v<99.95)return pwtext::fixed(v,1)+pwtext::nb()+"Hz";
    if(v<999.5)return pwtext::fixed(v,0)+pwtext::nb()+"Hz";
    if(v<9995)return pwtext::fixed(v/1000.,2)+pwtext::nb()+"kHz";
    return pwtext::fixed(v/1000.,1)+pwtext::nb()+"kHz";
}
// A control's way to its new 0..1 value inside one host block, with the references' rounding: a
// running single-precision sum, each segment adding its share of the distance that is left. The
// last segment uses the target itself. (Rule found by the Ember work, confirmed on Carve EQ.)
struct Glide {
    float at=0;
    bool known=false;
    void jump(float v){at=v;known=true;}
    float step(float target,int start,int size,int total){
        at=start+size>=total?target:at+(target-at)*float(size)/float(total-start);return at;
    }
};
struct Drift : Engine {
    // Host surface identical to the reference (Amount, Frequency, Pinch, Please Ignore :(, then Bypass, MIDI).
    Drift(){
        int k=add("Phase","Amount",0,32,16,1);
        at(k).hostName="Amount";at(k).id="amount";
        at(k).toText=[](float v,int){return S(int(std::lround(v)));};at(k).fromText=pwtext::parse;
        at(k).hostSteps=33;at(k).normText=[](double t,int){return S(int(std::floor(t*32.+.5)));};
        k=add("Phase","Frequency",20,20000,130,0);
        at(k).hostName="Frequency";at(k).id="frequency";
        // Single-precision log mapping, as measured on the reference: f = expf(t*(lnf 20000 - lnf 20) + lnf 20).
        at(k).toNorm=[](float hz){const float a=std::log(20.f),b=std::log(20000.f);return (std::log(std::clamp(hz,20.f,20000.f))-a)/(b-a);};
        at(k).fromNorm=[](float t){const float a=std::log(20.f),b=std::log(20000.f);return std::exp(t*(b-a)+a);};
        at(k).toText=[](float v,int){return hz3(v);};at(k).fromText=pwtext::parse;
        k=add("Phase","Pinch",.5f,16,.5f,0);
        at(k).hostName="Pinch";at(k).id="pinch";
        at(k).toNorm=[](float q){return float(std::pow(std::clamp((double(q)-.5)/15.5,0.,1.),.25));};
        at(k).fromNorm=[](float t){return std::pow(t,4.f)*15.5f+.5f;};   // single-precision power, as measured
        at(k).toText=[](float v,int){return pwtext::fixed(v,2);};at(k).fromText=pwtext::parse;
        k=choice("Phase","Please Ignore :(",{"Lol","Wut"},1);
        at(k).boolean=true;at(k).hostName="Please Ignore :(";at(k).id="please_ignore";
    }
    // The reference, measured to the last bit: Amount equal all-pass stages, double precision inside
    // a stage and single precision between stages. Frequency and Pinch move in a straight line
    // (normalised) over one host block; each segment uses the value at its end. A new Amount takes
    // effect at once, with fresh states for added stages and a fade over one segment.
    Svf ap[2][32]{};
    Glide frequency,pinch;
    double sr=48000;
    int count=0;
    bool started=false;
    std::atomic<bool> loaded{false};
    std::atomic<float> start[2]{};   // the loaded Frequency and Pinch
    void stateLoaded()override{start[0]=p(1);start[1]=p(2);loaded=true;}
    TailSleep sleep;
    void clear(){for(auto& row:ap)for(auto& x:row)x={};}
    bool reset()override{clear();started=false;sleep.reset();return true;}
    void prepare(double rate,int) override {
        sr=rate;reset();
        // A host change made before the first block moves from the default (measured).
        if(!frequency.known){frequency.jump(at(1).toNorm(at(1).initial));pinch.jump(at(2).toNorm(at(2).initial));}
    }
    void bypassedBlock()override{frequency.jump(n(1));pinch.jump(n(2));}
    void process(Buffer& buf,juce::MidiBuffer&,double)override{
        // In the block that switches Bypass on only the first segment arrives; controls still move
        // across the whole host block.
        const int have=buf.getNumSamples(),target=int(p(0)),total=std::max(have,hostBlock);
        if(loaded.exchange(false)){reset();frequency.jump(at(1).toNorm(start[0]));pinch.jump(at(2).toNorm(start[1]));}
        const float toF=n(1),toP=n(2);
        int old=started?count:target;count=target;started=true;
        for(auto& row:ap)for(int k=old;k<count;k++)row[k]={};
        segments(total,[&](int start,int n){
            if(start>=have)return;
            const float atF=frequency.step(toF,start,n,total),atP=pinch.step(toP,start,n,total);
            const bool last=start+n>=total;
            const double hz=last?p(1):at(1).fromNorm(atF),q=last?p(2):at(2).fromNorm(atP);
            if(sleep.skip(buf,start,n)){old=count;return;}
            const float inPeak=TailSleep::peak(buf,start,n);
            // The reference's effective cutoff is expf(logf(f)), in single precision (measured).
            const double g=std::tan(juce::MathConstants<double>::pi*double(std::exp(std::log(float(hz))))/sr);
            const auto d=Svf::Design::second(1,-1/q,1,1/q,1,g);
            const int run=std::max(old,count);
            for(int c=0;c<2;c++)for(int i=0;i<n;i++){
                float v=buf.getSample(c,start+i),a=v,b=v;
                for(int j=0;j<run;j++){
                    v=float(ap[c][j].tick(v,d));
                    if(j+1==old)a=v;
                    if(j+1==count)b=v;
                }
                buf.setSample(c,start+i,old==count?b:a+(b-a)*float(i)/float(n));
            }
            old=count;
            sleep.after(inPeak,buf,start,n);
        });
        frequency.jump(toF);pinch.jump(toP);
    }
};
constexpr float centres[31]={20,25,31.5f,40,50,63,80,100,125,160,200,250,315,400,500,630,800,1000,1250,1600,2000,2500,3150,4000,5000,6300,8000,10000,12500,16000,20000};
// Signed decibel / semitone text as the references show it: "+6.00 dB", U+2212 for minus.
inline juce::String signed2(double v,const char* unit){
    const double r=std::abs(v);
    return (v<0?juce::String::fromUTF8("\xe2\x88\x92"):juce::String("+"))+pwtext::fixed(r,2)+pwtext::nb()+unit;
}
inline float parseSigned(const juce::String& t){return pwtext::parse(t.replace(juce::String::fromUTF8("\xe2\x88\x92"),"-"));}
// Vertex (parametric) and Contour (31-band graphic).
// Host parameters match the references one to one. Everything the references do not expose to
// the host (filter shapes, the 2 x 31 graphic band gains, link, depth) is hidden state: use the
// index helpers below instead of fixed offsets.
struct Equalizer: Engine {
    bool graphic;
    static constexpr int bands=32,perBand=12,slots=bands*perBand;
    enum Field{Enabled,Slope,Freq,Q,Gain,Channel,Shape};
    // Vertex layout: Oversample, Bypass, filters 1-8 (five controls each), Mix, EQ Mode, Gain,
    // Stereo 1-8, filters 9-32 (six controls each), Offset, then the hidden controls.
    static constexpr int ctl(int band,Field f){
        if(f==Shape)return 198+band;
        if(band<8)return f==Channel?45+band:2+5*band+int(f);
        return 53+6*(band-8)+int(f);
    }
    enum VertexMaster{Oversample=0,VBypass=1,VMix=42,VMode=43,VGain=44,Offset=197,VLink=230};
    // Contour layout: Mix, Bypass, EQ Mode, Gain, then hidden Link, Depth and both banks.
    enum ContourMaster{CMix=0,CBypass=1,CMode=2,CGain=3,CLink=4,Depth=5};
    static constexpr int cell(int bank,int band){return 6+31*bank+band;}
    int mixIx()const{return graphic?int(CMix):int(VMix);}
    int modeIx()const{return graphic?int(CMode):int(VMode);}
    int gainIx()const{return graphic?int(CGain):int(VGain);}
    int linkIx()const{return graphic?int(CLink):int(VLink);}
    bool midSide()const{return p(modeIx())>=.5f;}
    // Linked: Contour uses bank A for both channels; Vertex's editor adds new filters in stereo.
    bool linked()const{return p(linkIx())>=.5f;}
    static double bandHz(double hz,double semis){return double(std::clamp(float(hz)*std::exp2(float(semis)/12.f),20.f,20480.f));}
    // Every reference range that is logarithmic is evaluated like this, in single precision
    // (measured to the last bit on cutoff and on all three Q ranges below).
    static float logMap(float t,float lo,float hi){const float a=std::log(lo),b=std::log(hi);return std::exp(t*(b-a)+a);}
    // Q control 0..1 to the factor applied to the sharpest Butterworth pair (times sqrt 2), or to a bandwidth.
    static double cutQ(double q){return std::sqrt(2.)*double(logMap(float(q),float(std::pow(10.,-1.5)),float(std::pow(10.,1.5))));}
    static double shelfQ(double q){return std::sqrt(2.)*double(logMap(float(q),float(std::pow(2.,-1.5)),float(std::sqrt(2.))));}
    static double bandwidth(double q){return 2./std::log(2.)*std::asinh(1./(2.*std::sqrt(2.)*double(logMap(float(q),.025f,40.f))));}

    int channelOf(int band)const{return hosttext::index(p(ctl(band,Channel)),3);}   // 0 stereo, 1 A, 2 B

    void percentControl(int k){
        at(k).normText=[](double t,int){return pwtext::percent(100.*t);};
        at(k).toText=[](float v,int){return pwtext::percent(100.*double(v));};at(k).fromText=[](const S& t){return pwtext::parse(t)*.01f;};
    }
    void signedControl(int k,double range,const char* unit){
        at(k).normText=[range,unit](double t,int){return signed2(range*(2.*t-1.),unit);};
        at(k).toText=[unit](float v,int){return signed2(v,unit);};at(k).fromText=parseSigned;
    }
    int named(S group,S label,S host,float lo,float hi,float init){
        int k=add(group,label,lo,hi,init,0);at(k).hostName=host;at(k).id=host.toLowerCase().replaceCharacter(' ','_');return k;
    }
    int flag(S group,S label,S host,juce::StringArray text,bool init){
        int k=choice(group,label,text,init?1:0);at(k).boolean=true;at(k).hostName=host;at(k).id=host.toLowerCase().replaceCharacter(' ','_');return k;
    }
    int hiddenChoice(S group,S label,juce::StringArray items,int init,S id){int k=choice(group,label,items,init);at(k).hidden=true;at(k).id=id;return k;}
    void bypassSwitch(){
        const int k=flag("Master","Bypass","Bypass",{"Off","On"},false);at(k).bypass=true;
        at(k).normText=[](double v,int){return S(v>.5?"On":"Off");};
    }
    void masters(){
        int k=named("Master","Mix","Mix",0,1,1);percentControl(k);
        if(graphic)bypassSwitch();
        flag("Master","EQ Mode","EQ Mode",{"Left/Right","Mid/Side"},true);
        k=named("Master","Gain","Gain",-30,30,0);signedControl(k,30,"dB");
    }
    void stereo(int i){
        const int k=hosttext::pick(*this,"Band "+S(i+1),"Channel","Filter "+S(i+1)+" Stereo",{"Stereo","A","B"});
        at(k).id="filter_"+S(i+1)+"_stereo";
    }
    void filter(int i){
        S g="Band "+S(i+1),n="Filter "+S(i+1)+" ";
        int k=flag(g,"Enabled",n+"Enabled",{"Off","On"},true);at(k).toText=[](float,int){return S();};
        k=choice(g,"Slope",{"6 dB/oct","12 dB/oct","18 dB/oct","24 dB/oct","36 dB/oct","48 dB/oct","72 dB/oct","96 dB/oct"},1);
        at(k).hostName=n+"Roll-off";at(k).id="filter_"+S(i+1)+"_roll_off";
        k=named(g,"Frequency",n+"Cutoff",20,20480,440);
        at(k).toNorm=[](float hz){const float a=std::log(20.f),b=std::log(20480.f);return (std::log(std::clamp(hz,20.f,20480.f))-a)/(b-a);};
        at(k).fromNorm=[](float t){const float a=std::log(20.f),b=std::log(20480.f);return std::exp(t*(b-a)+a);};
        at(k).toText=[](float v,int){return hz3(v);};at(k).fromText=pwtext::parse;
        k=named(g,"Q",n+"Q",0,1,.5f);percentControl(k);
        k=named(g,"Gain",n+"Gain",-30,30,0);signedControl(k,30,"dB");
    }
    Equalizer(bool g):graphic(g){
        if(g){
            masters();
            hiddenChoice("Master","Link",{"Separate","Linked"},1,"link");
            int k=add("Master","Depth",-150,150,100,.1f,"%");at(k).hidden=true;at(k).id="depth";
            for(int ch=0;ch<2;ch++)for(int i=0;i<31;i++){
                k=add(S(ch?"B  /  ":"A  /  ")+S(i/8+1),S(centres[i])+" Hz",-16,16,0,.01f,"dB");signedControl(k,16,"dB");
                at(k).hidden=true;at(k).id=S(ch?"b":"a")+S(i+1);
            }
            jassert(int(controls.size())==cell(1,31));
        }else{
            int k=hosttext::pick(*this,"Master","Oversample","Oversample",{"Off","x2","Auto"},2);at(k).id="oversample";
            bypassSwitch();
            for(int i=0;i<8;i++)filter(i);
            masters();
            for(int i=0;i<8;i++)stereo(i);
            for(int i=8;i<bands;i++){filter(i);stereo(i);}
            k=named("Master","Offset","Offset",-120,120,0);signedControl(k,120,"semis");
            for(int i=0;i<bands;i++)
                hiddenChoice("Band "+S(i+1),"Shape",{"Off","Peak","Low shelf","High shelf","Notch","Low cut","High cut"},0,"shape_"+S(i+1));
            hiddenChoice("Master","Link",{"Separate","Linked"},1,"link");
            jassert(int(controls.size())==VLink+1);
        }
        start=std::make_unique<std::atomic<float>[]>(controls.size());
    }
    struct Chain {
        Coeff co[slots];
        bool active[slots]{};
        double db(double hz,double rate)const{
            auto z=std::polar(1.,-tau*hz/rate);
            double mag=1;
            for(int k=0;k<slots;k++)if(active[k])mag*=std::abs(co[k].eval(z));
            return 20*log10(std::max(mag,1.e-8));
        }
        // (n2 s^2+n1 s+n0)/(s^2+d1 s+d0), normalised to the cutoff; g = tan(pi*f/rate).
        void second(int i,double n2,double n1,double n0,double d1,double d0,double g){
            active[i]=true;
            const double k=1/g,kk=k*k,a0=kk+d1*k+d0;
            co[i]={(n2*kk+n1*k+n0)/a0,2*(n0-n2*kk)/a0,(n2*kk-n1*k+n0)/a0,2*(d0-kk)/a0,(kk-d1*k+d0)/a0};
        }
        void digital(int i,const Coeff& f){active[i]=true;co[i]=f;}
        // (n1 s+n0)/(s+d0)
        void first(int i,double n1,double n0,double d0,double g){
            active[i]=true;
            const double k=1/g,a0=k+d0;co[i]={(n1*k+n0)/a0,(n0-n1*k)/a0,0,(d0-k)/a0,0};
        }
    };
    // Exact third octaves around 1 kHz, as single-precision numbers. The reference's own power
    // function rounds some of them by a few units in the last place. The function is not known,
    // so its rounding is written out here; it was measured from the filters' pole frequencies.
    static double thirdOctave(int i){
        static constexpr signed char units[31]={-2,-2,-5,-2,-2,0,-2,-2,-3,-2,-2,-3,-2,-2,0,-2,-2,0,-2,-2,0,-2,-2,0,-2,3,0,-2,3,0,-2};
        float f=float(1000.*std::exp2((i-17)/3.));
        for(int n=units[i];n;n+=n<0?1:-1)f=std::nextafter(f,n<0?0.f:1.e9f);
        return f;
    }
    // Contour, measured on the reference: 31 bells of 2/3 octave at exact third octaves, in Martin
    // Vicanek's published matched form (impulse-invariant poles; gain matched at 0 Hz and at the
    // peak), so the high bands keep their analog shape up to the Nyquist frequency. The requested
    // values are limited to 16 dB. Mix scales the solved bell gains, not the targets, and it does
    // not touch the master Gain. The bell gains come from a fixed matrix of the bells' overlap at 40 dB, inverted once per rate, and
    // six corrections with it. The reference stops there, so small ripples of some 0.01 dB stay.
    static constexpr double cellLimit=16;
    struct Graphic {
        double rate=0;
        int count=0;
        double w[31]{},half[31]{},inverse[31][31]{};   // half = sin^2(w/2)
        static Coeff bell(double w,double gain){
            const double G=std::pow(10.,gain/20),q=std::sinh(std::log(2.)/3)/std::sqrt(G);   // half of 1/Q
            const double root=std::sqrt(std::abs(1-q*q)),e=std::exp(-q*w);
            const double a1=-2*e*(q<=1?std::cos(root*w):std::cosh(root*w)),a2=e*e;
            const double p1=std::pow(std::sin(w/2),2),p0=1-p1,p2=4*p0*p1;
            const double A0=std::pow(1+a1+a2,2),A1=std::pow(1-a1+a2,2),A2=-4*a2;
            const double R1=(A0*p0+A1*p1+A2*p2)*G*G,R2=(-A0+A1+4*(p0-p1)*A2)*G*G;
            const double B2=(R1-R2*p1-A0)/(4*p1*p1),B1=R2+A0-4*(p0-p1)*B2;
            const double s0=1+a1+a2,s1=std::sqrt(std::max(0.,B1)),v=.5*(s0+s1);
            const double b0=.5*(v+std::sqrt(std::max(0.,v*v+B2)));
            return {b0,.5*(s0-s1),-B2/(4*b0),a1,a2};
        }
        // Level of a bell at frequency w_i, from the power response of its coefficients.
        double db(const Coeff& f,int i)const{
            const double p1=half[i],p0=1-p1,p2=4*p0*p1;
            auto power=[&](double x,double y,double z){return std::pow(x+y+z,2)*p0+std::pow(x-y+z,2)*p1-4*x*z*p2;};
            return 10*std::log10(power(f.a,f.b,f.c)/power(1,f.d,f.e));
        }
        void prepare(double r){
            if(r==rate)return;
            rate=r;count=0;
            while(count<31&&thirdOctave(count)<.499*r)++count;
            for(int i=0;i<count;i++){w[i]=tau*thirdOctave(i)/r;half[i]=std::pow(std::sin(w[i]/2),2);}
            double m[31][62]{};
            for(int j=0;j<count;j++){const auto f=bell(w[j],40.);for(int i=0;i<count;i++){m[i][j]=db(f,i)/40.;m[i][count+j]=i==j;}}
            for(int k=0;k<count;k++){
                int best=k;
                for(int i=k+1;i<count;i++)if(std::abs(m[i][k])>std::abs(m[best][k]))best=i;
                for(int j=0;j<2*count;j++)std::swap(m[k][j],m[best][j]);
                const double v=1/m[k][k];
                for(int j=0;j<2*count;j++)m[k][j]*=v;
                for(int i=0;i<count;i++)if(i!=k){const double f=m[i][k];if(f!=0)for(int j=k;j<2*count;j++)m[i][j]-=f*m[k][j];}
            }
            for(int i=0;i<count;i++)for(int j=0;j<count;j++)inverse[i][j]=m[i][count+j];
        }
        void solve(const double* target,double* out)const{
            double error[31];
            for(int i=0;i<31;i++)out[i]=0;
            for(int i=0;i<count;i++)error[i]=target[i];
            for(int pass=0;pass<7;pass++){
                if(pass){
                    for(int i=0;i<count;i++)error[i]=target[i];
                    for(int j=0;j<count;j++){const auto f=bell(w[j],out[j]);for(int i=0;i<count;i++)error[i]-=db(f,i);}
                }
                for(int i=0;i<count;i++)for(int j=0;j<count;j++)out[i]+=inverse[i][j]*error[j];
            }
        }
    };
    // Band transform of a complex prototype root r: the two roots of s^2 - r*width*s + 1.
    static std::array<std::complex<double>,2> split(double radius,double q,double width){
        const std::complex<double> r(-radius/(2*q),radius*std::sqrt(std::max(0.,1-1/(4*q*q))));
        const auto rb=r*width,root=std::sqrt(rb*rb-4.);
        auto x=(rb+root)*.5,y=(rb-root)*.5;
        if(std::abs(x)<std::abs(y))std::swap(x,y);
        return {y,x};   // smaller root first, as on the reference
    }
    // One filter of the parametric EQ. n = Butterworth prototype order; peak and notch apply the
    // prototype through a band transform, so they have n biquads.
    static void addFilter(Chain& chain,int slot,int type,int n,double q,double db,double hz,double rate){
        const double g=std::tan(juce::MathConstants<double>::pi*std::min(hz,.499*rate)/rate);
        const double A=std::pow(10.,db/40.),rz=std::pow(A,1./n),rp=1./rz,width=bandwidth(q);
        auto odd=[&]{
            switch(type){
            case 1:chain.second(slot++,1,rz*width,1,rp*width,1,g);break;
            case 2:chain.first(slot++,1,rz,rp,g);break;
            case 3:chain.first(slot++,rz/rp,1/rp,1/rp,g);break;
            case 4:chain.second(slot++,1,0,1,width,1,g);break;
            case 5:chain.first(slot++,1,0,1,g);break;
            default:chain.first(slot++,0,1,1,g);
            }
        };
        
        for(int j=n/2-1;j>=0;j--){   // sharpest pair first, the real pole last, as on the reference
            double Q=.5/std::cos(juce::MathConstants<double>::pi*(n%2?double(j+1)/n:(2*j+1)/(2.*n)));
            const bool top=j==n/2-1;
            if(type==1||type==4){
                const auto d=split(type==1?rp:1,Q,width);
                const auto z=split(type==1?rz:1,Q,width);
                for(int m=0;m<2;m++){
                    if(type==4)chain.second(slot++,1,0,1,-2*d[m].real(),std::norm(d[m]),g);
                    else chain.second(slot++,1,-2*z[m].real(),std::norm(z[m]),-2*d[m].real(),std::norm(d[m]),g);
                }
                continue;
            }
            if(top)Q*=type>=5?cutQ(q):shelfQ(q);
            switch(type){
            case 2:chain.second(slot++,1,rz/Q,rz*rz,rp/Q,rp*rp,g);break;
            case 3:chain.second(slot++,rz*rz/(rp*rp),rz/Q/(rp*rp),1/(rp*rp),1/(Q*rp),1/(rp*rp),g);break;
            case 5:chain.second(slot++,1,0,0,1/Q,1,g);break;
            default:chain.second(slot++,0,0,1,1/Q,1,g);
            }
        }
        if(n%2)odd();
    }
    // Measured: the settings labelled 72 and 96 dB/oct are orders 10 and 12.
    static int prototypeOrder(int choice){constexpr int orders[]={1,2,3,4,6,8,10,12};return orders[std::clamp(choice,0,7)];}
    // channel 0 = left or mid, 1 = right or side. Mix scales every decibel gain (measured), so it
    // does not affect cut and notch filters.
    // `value` holds plain control values while they move; the editor leaves it out.
    Chain design(int channel,double rate,const float* value=nullptr)const{
        Chain chain;
        auto p=[&](int k){return value?value[k]:Engine::p(k);};
        const double mix=p(mixIx());
        if(graphic){
            double target[31],db[31];bool flat=true;
            for(int i=0;i<31;i++){
                target[i]=std::clamp(p(cell(linked()?0:channel,i))*p(Depth)*.01,-cellLimit,cellLimit);
                flat&=target[i]==0;
            }
            if(flat||mix==0)return chain;
            Graphic local;const bool ready=curve.rate==rate;   // the editor may ask for another rate
            if(!ready)local.prepare(rate);
            const auto& c=ready?curve:local;c.solve(target,db);
            for(int i=0;i<c.count;i++)chain.digital(i,Graphic::bell(c.w[i],db[i]*mix));
        }else for(int i=0;i<bands;i++){
            const int type=int(p(ctl(i,Shape))),ch=hosttext::index(p(ctl(i,Channel)),3);
            if(!type||p(ctl(i,Enabled))<.5f||(ch&&ch!=channel+1))continue;
            addFilter(chain,i*perBand,type,prototypeOrder(int(p(ctl(i,Slope)))),p(ctl(i,Q)),p(ctl(i,Gain))*mix,
                      bandHz(p(ctl(i,Freq)),p(Offset)),rate);
        }
        return chain;
    }
    Graphic curve;   // written in prepare() only
    // Two complete filter chains. Enabled, Slope, Stereo and the filter type never change inside a
    // chain: a new chain starts from silence and fades in over 0.1 s, and a change made during a
    // fade waits for its end. Cutoff, Q, gains, Mix and Offset move in both. (All measured.)
    struct Voice {
        DirectForm filters[2][slots]{};
        Chain chain[2]{};
        int ids[2][slots]{},used[2]{};
        std::array<float,size_t(bands)*4> fixed{};
        void clear(){for(auto& row:filters)for(auto& f:row)f={};}
        double run(int c,double v){
            for(int j=0;j<used[c];j++){const int k=ids[c][j];v=float(filters[c][k].tick(v,chain[c].co[k]));}
            return v;
        }
    };
    static constexpr Field fixedFields[4]={Enabled,Slope,Channel,Shape};
    static constexpr double fadeTime=.1;
    Voice voices[2];
    int live=0;
    bool fading=false;
    double fadePos=0;
    // 0 = Mid/Side, 1 = Left/Right. Between them the reference turns the channel matrix: filter
    // path A gets mid+t*side and path B side-t*mid, with t = smoothstep(turn), and the inverse
    // matrix follows the filters. The elements are linear inside each segment.
    double turn=0;
    bool snapSwitches=true;   // after prepare() or Bypass, switches and EQ Mode start without a fade (measured)
    bool primed=false;   // the first segment after prepare() or Bypass starts at its end gain
    std::vector<Glide> glide;   // the 0..1 value of every control on its way
    std::vector<float> current,segmentValue;   // plain values: target of the last block, and now
    double cachedRate=0,sr=48000;
    int wasUp=-1;
    Ramp gainRamp;
    // 2x oversampling, measured on the reference to the last bit: one 63-tap half-band sinc with
    // a Hann window, 15 samples of latency. The signal is interpolated with it, filtered at the
    // double rate, and every second filtered sample is kept. The sinc uses single-precision pi,
    // so the taps that would be zero are about 3e-8, and they are part of the reference's sound.
    static constexpr int osLatency=15;
    std::array<float,64> kernel{};      // [63] stays 0
    float history[2][32]{};
    // Two interleaved partial sums, newest sample first: the reference's summation order.
    float interpolate(int c,int phase)const{
        float sum[2]{};
        for(int j=0;j<32;j++)sum[j&1]+=kernel[size_t(2*j+phase)]*history[c][(head-j)&31];
        return sum[0]+sum[1];
    }
    int head=0;
    TailSleep sleep;
    bool use2x(double rate)const{
        if(graphic)return false;
        const int setting=hosttext::index(p(Oversample),3);return setting==1||(setting==2&&rate<72000);
    }
    int latency()const override{return use2x(sr)?osLatency:0;}
    void clearState(){for(auto& v:voices)v.clear();fading=false;for(auto& row:history)for(auto& v:row)v=0;head=0;}
    // Clears the audio only: the control motion goes on, as on the reference.
    bool reset()override{wasUp=-1;cachedRate=0;primed=false;snapSwitches=true;clearState();sleep.reset();return true;}
    // A loaded state applies at once. A host change, also one made before the first block, moves
    // over the next block from the value before it (measured).
    std::atomic<bool> loaded{false};
    std::unique_ptr<std::atomic<float>[]> start;   // the loaded values
    void stateLoaded()override{for(size_t k=0;k<controls.size();k++)start[k]=p(int(k));loaded=true;}
    void prepare(double rate,int) override{
        sr=rate;primed=false;if(graphic)curve.prepare(rate);segmentValue.reserve(controls.size());
        if(current.size()!=controls.size()){current.clear();glide.resize(controls.size());for(const auto& c:controls){current.push_back(c.initial);glide[current.size()-1].jump(norm(int(current.size())-1,c.initial));}
            turn=current[size_t(modeIx())]>=.5f?0:1;fix(voices[0],current.data());}
        for(int j=0;j<63;j++){
            const int d=j-31;const double x=double(float(juce::MathConstants<double>::pi))*d*.5;
            kernel[size_t(j)]=float((d?std::sin(x)/x:1.)*(.5+.5*std::cos(juce::MathConstants<double>::pi*d/32.)));
        }
        reset();
    }
    float norm(int k,float v)const{const auto& c=controls[size_t(k)];return c.toNorm?c.toNorm(v):(v-c.lo)/(c.hi-c.lo);}
    float plain(int k,float t)const{const auto& c=controls[size_t(k)];return c.fromNorm?c.fromNorm(t):t*(c.hi-c.lo)+c.lo;}
    void fix(Voice& v,const float* value)const{
        if(!graphic)for(int i=0;i<bands;i++)for(int f=0;f<4;f++)v.fixed[size_t(4*i+f)]=value[ctl(i,fixedFields[f])];
    }
    bool outdated(const Voice& v)const{
        if(!graphic)for(int i=0;i<bands;i++)for(int f=0;f<4;f++)if(v.fixed[size_t(4*i+f)]!=p(ctl(i,fixedFields[f])))return true;
        return false;
    }
    void build(Voice& v,double rate){
        if(!graphic)for(int i=0;i<bands;i++)for(int f=0;f<4;f++)segmentValue[size_t(ctl(i,fixedFields[f]))]=v.fixed[size_t(4*i+f)];
        for(int c=0;c<2;c++){
            v.chain[c]=design(c,rate,segmentValue.data());v.used[c]=0;
            for(int k=0;k<slots;k++){if(v.chain[c].active[k])v.ids[c][v.used[c]++]=k;else v.filters[c][k]={};}
        }
    }
    // Every switch at its end position: after loading a state, and in bypass.
    void settle(){turn=midSide()?0:1;fading=false;fix(voices[live],current.data());cachedRate=0;}
    void bypassedBlock()override{for(size_t k=0;k<current.size();k++){current[k]=p(int(k));glide[k].jump(n(int(k)));}settle();}
    void process(Buffer& buf,juce::MidiBuffer&,double) override{
        // Loading a state clears the audio and applies the loaded values at once (measured).
        const bool snap=loaded.exchange(false);
        if(snap){for(size_t k=0;k<current.size();k++)current[k]=start[k].load();reset();}
        const bool up=use2x(sr);
        if(wasUp!=int(up)){wasUp=int(up);clearState();}
        const double rate=up?2*sr:sr;
        const size_t count=controls.size();
        const int have=buf.getNumSamples(),total=std::max(have,hostBlock),over=up?2:1;   // see hostBlock in Engine.h
        // Continuous controls move in a straight line (normalised) over the host block; every
        // segment is designed with the values at its end. Named options change at once, or fade.
        segmentValue.resize(count);
        if(snap)for(size_t k=0;k<count;k++)glide[k].jump(norm(int(k),current[k]));
        if(snapSwitches){
            snapSwitches=false;fading=false;turn=midSide()?0:1;
            for(size_t k=0;k<count;k++)segmentValue[k]=p(int(k));
            fix(voices[live],segmentValue.data());
        }
        const auto stepped=[&](size_t k){return controls[k].step>=1||controls[k].hostSteps>0;};
        bool moving=false;
        for(size_t k=0;k<count;k++)if(p(int(k))!=current[k]&&!stepped(k))moving=true;
        const bool fresh=cachedRate==0;
        bool changed=rate!=cachedRate||snap||moving;
        cachedRate=rate;
        const double side=midSide()?0:1;
        const auto loudness=[&](const float* v){return std::exp2(v[gainIx()]*(graphic?1.f:v[mixIx()])*float(std::log2(10.)/20.));};
        if(fresh||snap)gainRamp.b=loudness(current.data());
        segments(total,[&](int at0,int size){
            if(at0>=have)return;
            if(fading&&fadePos>fadeTime*sr){fading=false;live^=1;}
            const bool begin=!fading&&outdated(voices[live]);
            if(begin){
                fading=true;fadePos=0;auto& v=voices[live^1];v.clear();
                for(size_t k=0;k<count;k++)segmentValue[k]=p(int(k));
                fix(v,segmentValue.data());
            }
            if(changed||begin){
                const bool last=at0+size>=total;
                for(size_t k=0;k<count;k++){
                    const float a=current[k],b=p(int(k));segmentValue[k]=b;
                    if(a==b||last||stepped(k))continue;
                    segmentValue[k]=plain(int(k),glide[k].step(n(int(k)),at0,size,total));
                }
                gainRamp.to(loudness(segmentValue.data()),size,!primed);primed=true;
                gainRamp.d=(gainRamp.b-gainRamp.a)*(1.f/float(size));   // as on the reference
                build(voices[live],rate);
                if(fading)build(voices[live^1],rate);
                changed=moving&&!last;
            }else gainRamp.to(gainRamp.b,size,false);
            const double t0=turn;
            if(turn!=side)turn=side>turn?std::min(side,turn+size/(fadeTime*sr)):std::max(side,turn-size/(fadeTime*sr));
            const double fadeStart=fadePos;
            if(fading)fadePos+=size;
            if(sleep.skip(buf,at0,size))return;
            const float inPeak=TailSleep::peak(buf,at0,size);
            const auto smooth=[](double x){return x*x*(3-2*x);};
            const double r0=smooth(t0),r1=smooth(turn);
            const auto plus=[](double x){return (1+x)/(1+x*x);};
            const auto minus=[](double x){return (1-x)/(1+x*x);};
            const double p0=plus(r0),p1=plus(r1),m0=minus(r0),m1=minus(r1);
            auto& now=voices[live];auto& next=voices[live^1];
            // j counts samples at the filter rate inside this segment.
            auto pass=[&](float l,float r,int j)->std::array<float,2>{
                const double u=double(j+1)/(size*over);
                double a,b;
                if(r0==r1){a=r0==0?(l+r)*.5f:l;b=r0==0?(l-r)*.5f:-r;}
                else{const double m=(double(l)+r)*.5,s=(double(l)-r)*.5,t=r0+(r1-r0)*u;a=float(m+t*s);b=float(s-t*m);}
                float x=float(now.run(0,a)),y=float(now.run(1,b));
                if(fading){
                    const double w=std::min(1.,(fadeStart+double(j)/over)/(fadeTime*sr));
                    const double c=next.run(0,a),d=next.run(1,b);
                    x=float(x*(1-w)+c*w);y=float(y*(1-w)+d*w);
                }
                if(r0==r1){if(r0==0)return {x+y,x-y};return {x,-y};}
                const double pl=p0+(p1-p0)*u,mi=m0+(m1-m0)*u;
                return {float(pl*x+mi*y),float(mi*x-pl*y)};
            };
            for(int i=0;i<size;i++){
                float l=buf.getSample(0,at0+i),r=buf.getSample(1,at0+i);
                if(up){
                    head=(head+1)&31;history[0][head]=l;history[1][head]=r;
                    pass(interpolate(0,0),interpolate(1,0),2*i);   // the sample that is not kept
                    l=interpolate(0,1);r=interpolate(1,1);
                }
                const auto y=pass(l,r,up?2*i+1:i);
                const float gain=up?gainRamp.a+gainRamp.d*(float(i)+.5f):gainRamp.at(i);
                buf.setSample(0,at0+i,gain*y[0]);buf.setSample(1,at0+i,gain*y[1]);
            }
            sleep.after(inPeak,buf,at0,size);   // the filter state is kept, not cleared, as on the reference
        });
        for(size_t k=0;k<count;k++)if(const float v=p(int(k));v!=current[k]){current[k]=v;glide[k].jump(n(int(k)));}
    }
};
}
