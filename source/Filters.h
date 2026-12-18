#pragma once
#include "Engine.h"
#include "HostText.h"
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
struct Section {
    double s1=0,s2=0;
    double tick(double in,const Coeff& f){
        double y=f.a*in+s1;s1=f.b*in-f.d*y+s2;s2=f.c*in-f.e*y;return y;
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
        at(k).fromNorm=[](float t){return float(15.5*std::pow(double(t),4.))+.5f;};   // rounding order as measured
        at(k).toText=[](float v,int){return pwtext::fixed(v,2);};at(k).fromText=pwtext::parse;
        k=choice("Phase","Please Ignore :(",{"Lol","Wut"},1);
        at(k).boolean=true;at(k).hostName="Please Ignore :(";at(k).id="please_ignore";
    }
    Section ap[2][32]{};
    Coeff f{};
    double sr=48000,fr=130,q=.5,lastFr=-1,lastQ=-1;
    int last=0;
    // The reference's effective cutoff equals expf(logf(f)) evaluated in single precision
    // (measured black-box: 130 Hz -> +2.35e-7, 4 kHz -> -3.66e-7, 20 kHz -> -3.91e-7 relative).
    static double cutoff(double hz){return double(std::exp(std::log(float(hz))));}
    void prepare(double rate,int) override {sr=rate; fr=p(1);q=p(2);last=0;lastFr=lastQ=-1;sleep.reset();for(auto& row:ap)for(auto& x:row)x={};}
    TailSleep sleep;
    void process(Buffer& buf,juce::MidiBuffer&,double)override{
        int count=int(p(0));
        for(auto& row:ap)for(int k=last;k<count;k++)row[k]={};
        last=count;
        const double m=1.-exp(-250./sr);
        const int total=buf.getNumSamples();
        for(int start=0;start<total;start+=TailSleep::block){
            const int n=std::min(TailSleep::block,total-start);
            if(sleep.skip(buf,start,n)){
                for(int i=0;i<n;i++){fr+=(p(1)-fr)*m;q+=(p(2)-q)*m;}
                continue;
            }
            const float inPeak=TailSleep::peak(buf,start,n);
            for(int i=start;i<start+n;i++){
                fr+=(p(1)-fr)*m; q+=(p(2)-q)*m;
                if(fr!=lastFr||q!=lastQ){f=Coeff::make(7,cutoff(fr),q,0,sr);lastFr=fr;lastQ=q;}
                for(int c=0;c<2;c++){
                    double v=buf.getSample(c,i);
                    for(int j=0;j<count;j++)v=ap[c][j].tick(v,f);
                    buf.setSample(c,i,float(v));
                }
            }
            if(sleep.after(inPeak,buf,start,n))for(auto& row:ap)for(auto& x:row)x={};
        }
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
                k=add(S(ch?"B  /  ":"A  /  ")+S(i/8+1),S(centres[i])+" Hz",-30,30,0,.01f,"dB");signedControl(k,30,"dB");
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
    }
    struct Chain {
        Coeff co[slots];
        bool active[slots]{};
        void set(int index,Coeff f){active[index]=true;co[index]=f;}
        double db(double hz,double rate)const{
            auto z=std::polar(1.,-tau*hz/rate);
            double mag=1;
            for(int k=0;k<slots;k++)if(active[k])mag*=std::abs(co[k].eval(z));
            return 20*log10(std::max(mag,1.e-8));
        }
    };
    static double thirdOctave(int i){return 1000.*std::exp2((i-17)/3.);}
    static constexpr double graphicQ=1./.467934;   // bell width measured on the reference
    // Contour: find the peak-filter gains whose combined response hits every requested
    // band gain exactly at the band centres. Starts from the linear (1 dB) interaction
    // matrix and refines with chord-Newton steps, because adjacent bands overlap.
    static void solveGraphic(const double* target,double rate,double* out){
        int idx[31],n=0;
        bool any=false;
        for(int i=0;i<31;i++){
            out[i]=0;
            if(thirdOctave(i)<rate*.49){idx[n]=i;any|=std::abs(target[i])>1.e-6;++n;}
        }
        if(!any||!n)return;
        std::complex<double> z[31];
        for(int k=0;k<n;k++)z[k]=std::polar(1.,-tau*thirdOctave(idx[k])/rate);
        auto resp=[&](int j,double g,int i){
            return 20*std::log10(std::max(1.e-12,std::abs(Coeff::make(1,thirdOctave(idx[j]),graphicQ,g,rate).eval(z[i]))));
        };
        double m[31][31];
        int perm[31];
        for(int i=0;i<n;i++){perm[i]=i;for(int j=0;j<n;j++)m[i][j]=resp(j,1.,i);}
        for(int k=0;k<n;k++){ // LU with partial pivoting
            int best=k;
            for(int i=k+1;i<n;i++)if(std::abs(m[i][k])>std::abs(m[best][k]))best=i;
            if(best!=k){std::swap(perm[k],perm[best]);for(int j=0;j<n;j++)std::swap(m[k][j],m[best][j]);}
            if(std::abs(m[k][k])<1.e-12)return;
            for(int i=k+1;i<n;i++){
                m[i][k]/=m[k][k];
                for(int j=k+1;j<n;j++)m[i][j]-=m[i][k]*m[k][j];
            }
        }
        auto solve=[&](const double* rhs,double* x){
            for(int i=0;i<n;i++){double v=rhs[perm[i]];for(int j=0;j<i;j++)v-=m[i][j]*x[j];x[i]=v;}
            for(int i=n-1;i>=0;i--){double v=x[i];for(int j=i+1;j<n;j++)v-=m[i][j]*x[j];x[i]=v/m[i][i];}
        };
        double g[31],r[31],d[31];
        for(int k=0;k<n;k++)r[k]=target[idx[k]];
        solve(r,g);
        for(int it=0;it<8;it++){
            double worst=0;
            for(int i=0;i<n;i++){
                r[i]=target[idx[i]];
                for(int j=0;j<n;j++)if(g[j]!=0)r[i]-=resp(j,g[j],i);
                worst=std::max(worst,std::abs(r[i]));
            }
            if(worst<1.e-5)break;
            solve(r,d);
            for(int k=0;k<n;k++)g[k]=std::clamp(g[k]+d[k],-60.,60.);
        }
        for(int k=0;k<n;k++)out[idx[k]]=g[k];
    }
    // Digital biquad from the analog section (n2 s^2+n1 s+n0)/(d2 s^2+d1 s+d0), cutoff-normalised,
    // through the bilinear transform with k=1/tan(pi*f/rate).
    static Coeff biquad(double n2,double n1,double n0,double d2,double d1,double d0,double k){
        const double kk=k*k,a0=d2*kk+d1*k+d0;
        return {(n2*kk+n1*k+n0)/a0,2*(n0-n2*kk)/a0,(n2*kk-n1*k+n0)/a0,2*(d0-d2*kk)/a0,(d2*kk-d1*k+d0)/a0};
    }
    static Coeff onePole(double n1,double n0,double d1,double d0,double k){
        const double a0=d1*k+d0;return {(n1*k+n0)/a0,(n0-n1*k)/a0,0,(d0-d1*k)/a0,0};
    }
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
        const double k=1./std::tan(juce::MathConstants<double>::pi*std::min(hz,.499*rate)/rate);
        const double A=std::pow(10.,db/40.),rz=std::pow(A,1./n),rp=1./rz,width=bandwidth(q);
        auto odd=[&]{
            switch(type){
            case 1:chain.set(slot++,biquad(1,rz*width,1,1,rp*width,1,k));break;
            case 2:chain.set(slot++,onePole(1,rz,1,rp,k));break;
            case 3:chain.set(slot++,onePole(rz,1,rp,1,k));break;
            case 4:chain.set(slot++,biquad(1,0,1,1,width,1,k));break;
            case 5:chain.set(slot++,onePole(1,0,1,1,k));break;
            default:chain.set(slot++,onePole(0,1,1,1,k));
            }
        };
        
        for(int j=n/2-1;j>=0;j--){   // sharpest pair first, the real pole last, as on the reference
            double Q=.5/std::cos(juce::MathConstants<double>::pi*(n%2?double(j+1)/n:(2*j+1)/(2.*n)));
            const bool top=j==n/2-1;
            if(type==1||type==4){
                const auto d=split(type==1?rp:1,Q,width);
                const auto z=split(type==1?rz:1,Q,width);
                for(int m=0;m<2;m++){
                    if(type==4)chain.set(slot++,biquad(1,0,1,1,-2*d[m].real(),std::norm(d[m]),k));
                    else chain.set(slot++,biquad(1,-2*z[m].real(),std::norm(z[m]),1,-2*d[m].real(),std::norm(d[m]),k));
                }
                continue;
            }
            if(top)Q*=type>=5?cutQ(q):shelfQ(q);
            switch(type){
            case 2:chain.set(slot++,biquad(1,rz/Q,rz*rz,1,rp/Q,rp*rp,k));break;
            case 3:chain.set(slot++,biquad(rz*rz,rz/Q,1,rp*rp,rp/Q,1,k));break;
            case 5:chain.set(slot++,biquad(1,0,0,1,1/Q,1,k));break;
            default:chain.set(slot++,biquad(0,0,1,1,1/Q,1,k));
            }
        }
        if(n%2)odd();
    }
    // Measured: the settings labelled 72 and 96 dB/oct are orders 10 and 12.
    static int prototypeOrder(int choice){constexpr int orders[]={1,2,3,4,6,8,10,12};return orders[std::clamp(choice,0,7)];}
    // channel 0 = left or mid, 1 = right or side. Mix scales every decibel gain (measured), so it
    // does not affect cut and notch filters.
    Chain design(int channel,double rate)const{
        Chain chain;
        const double mix=p(mixIx());
        if(graphic){
            double target[31],db[31];
            for(int i=0;i<31;i++)target[i]=p(cell(linked()?0:channel,i))*p(Depth)*.01*mix;
            solveGraphic(target,rate,db);
            for(int i=0;i<31;i++)if(std::abs(db[i])>1.e-9)chain.set(i,Coeff::make(1,thirdOctave(i),graphicQ,db[i],rate));
        }else for(int i=0;i<bands;i++){
            const int type=int(p(ctl(i,Shape))),ch=channelOf(i);
            if(!type||p(ctl(i,Enabled))<.5f||(ch&&ch!=channel+1))continue;
            addFilter(chain,i*perBand,type,prototypeOrder(int(p(ctl(i,Slope)))),p(ctl(i,Q)),p(ctl(i,Gain))*mix,
                      bandHz(p(ctl(i,Freq)),p(Offset)),rate);
        }
        return chain;
    }
    Section filters[2][slots]{};
    Chain chainCache[2]{};
    std::vector<float> cachedValues;
    double cachedRate=0,sr=48000;
    int mode=-1;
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
    void clearState(){for(auto& row:filters)for(auto& f:row)f={};for(auto& row:history)for(auto& v:row)v=0;head=0;}
    void prepare(double rate,int) override{
        sr=rate;mode=-1;cachedRate=0;cachedValues.reserve(controls.size());
        for(int j=0;j<63;j++){
            const int d=j-31;const double x=double(float(juce::MathConstants<double>::pi))*d*.5;
            kernel[size_t(j)]=float((d?std::sin(x)/x:1.)*(.5+.5*std::cos(juce::MathConstants<double>::pi*d/32.)));
        }
        clearState();sleep.reset();
    }
    void process(Buffer& buf,juce::MidiBuffer&,double) override{
        const bool up=use2x(sr),ms=midSide();
        const int m=int(ms)+2*int(up);
        if(mode!=m){mode=m;clearState();}
        const double rate=up?2*sr:sr;
        // Designing is costly: redo it only when a control or the rate changes.
        bool changed=rate!=cachedRate||cachedValues.size()!=controls.size();
        if(!changed)for(size_t k=0;k<controls.size();k++)if(cachedValues[k]!=p(int(k))){changed=true;break;}
        if(changed){
            cachedRate=rate;cachedValues.resize(controls.size());
            for(size_t k=0;k<controls.size();k++)cachedValues[k]=p(int(k));
            chainCache[0]=design(0,rate);chainCache[1]=design(1,rate);
        }
        int ids[2][slots],count[2]{};
        for(int c=0;c<2;c++)for(int k=0;k<slots;k++){
            if(chainCache[c].active[k])ids[c][count[c]++]=k;
            else filters[c][k]={};
        }
        auto run=[&](int c,double v){
            for(int j=0;j<count[c];j++){const int k=ids[c][j];v=float(filters[c][k].tick(v,chainCache[c].co[k]));}
            return v;
        };
        // Mid/side encoding sits inside the oversampled part, as on the reference.
        auto pass=[&](float l,float r)->std::array<float,2>{
            const float a=float(run(0,ms?(l+r)*.5f:l)),b=float(run(1,ms?(l-r)*.5f:r));
            return {ms?a+b:a,ms?a-b:b};
        };
        const float gain=std::exp2(float(p(gainIx())*p(mixIx()))*float(std::log2(10.)/20.));
        const int total=buf.getNumSamples();
        for(int start=0;start<total;start+=TailSleep::block){
            const int size=std::min(TailSleep::block,total-start);
            if(sleep.skip(buf,start,size))continue;
            const float inPeak=TailSleep::peak(buf,start,size);
            for(int i=start;i<start+size;i++){
                float l=buf.getSample(0,i),r=buf.getSample(1,i);
                if(up){
                    head=(head+1)&31;history[0][head]=l;history[1][head]=r;
                    pass(interpolate(0,0),interpolate(1,0));   // the sample that is not kept
                    l=interpolate(0,1);r=interpolate(1,1);
                }
                const auto y=pass(l,r);
                buf.setSample(0,i,gain*y[0]);buf.setSample(1,i,gain*y[1]);
            }
            sleep.after(inPeak,buf,start,size);   // the filter state is kept, not cleared, as on the reference
        }
    }
};
}
