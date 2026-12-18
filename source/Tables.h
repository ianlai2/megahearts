#pragma once
// Fold (ShaperTable), Prism (FilterTable) and Imprint (Convolver).
// Every law below was measured black-box (audio in, audio out) against the
// reference devices; see Tables-QA.md for the method and the residuals.
#include "Engine.h"
#include "HostText.h"
#include "Filters.h" // pw::TailSleep
#include <juce_dsp/juce_dsp.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <complex>
#include <array>
#include <algorithm>
#include <cmath>
#include <memory>
#include <mutex>
#include <atomic>
#include <cstring>

namespace tablefx {
using Buffer = juce::AudioBuffer<float>;
using C = std::complex<float>;
using Z = std::complex<double>;
constexpr int N = 2048;
constexpr float pi = juce::MathConstants<float>::pi;
constexpr double dpi = juce::MathConstants<double>::pi;
inline float mix(float a, float b, float f) { return a + f*(b-a); }

// In-place radix-2 FFT in double precision. The inverse is not scaled.
class Fft {
    int n;
    std::vector<Z> tw;
    std::vector<int> rev;
public:
    explicit Fft(int size) : n(size), tw(size_t(size/2)), rev(size_t(size)) {
        for (int i=0;i<n/2;++i) tw[size_t(i)]=std::polar(1.,-2.*dpi*i/n);
        for (int i=1,j=0;i<n;++i) {
            int bit=n>>1;
            for (;j&bit;bit>>=1) j^=bit;
            j^=bit;
            rev[size_t(i)]=j;
        }
    }
    void run(Z* x, bool inverse) const {
        for (int i=0;i<n;++i) if (i<rev[size_t(i)]) std::swap(x[i],x[rev[size_t(i)]]);
        for (int len=2;len<=n;len<<=1) {
            const int half=len/2, step=n/len;
            for (int i=0;i<n;i+=len)
                for (int k=0;k<half;++k) {
                    const Z w=tw[size_t(k*step)], b=x[i+k+half], a=x[i+k];
                    const double wi=inverse?-w.imag():w.imag();
                    const Z t(b.real()*w.real()-b.imag()*wi, b.real()*wi+b.imag()*w.real());
                    x[i+k]=a+t;
                    x[i+k+half]=a-t;
                }
        }
    }
};

struct Clip {
    Buffer sound;
    double sr = 48000.0;
};
inline std::shared_ptr<Clip> read(juce::File file, int limit, int seconds) {
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r(formats.createReaderFor(file));
    if (!r || !r->numChannels || !(r->sampleRate >= 8000 && r->sampleRate <= 384000) || r->lengthInSamples < 1) return {};
    auto c = std::make_shared<Clip>();
    c->sr = r->sampleRate;
    const int n = int(std::min<juce::int64>(r->lengthInSamples, std::min(limit,int(seconds*c->sr))));
    c->sound.setSize(int(std::min(2u,r->numChannels)),n);
    if (!r->read(&c->sound,0,n,0,true,true)) return {};
    for (int ch=0; ch<c->sound.getNumChannels(); ++ch) {
        auto* data=c->sound.getWritePointer(ch);
        for (int i=0;i<n;++i) data[i] = std::isfinite(data[i]) ? std::clamp(data[i],-16.f,16.f) : 0.f;
    }
    return c;
}
// Table files may carry a playback gain in a FLAC APPLICATION block ("MsHk",
// uint32 version, float32 gain). Returns 1 when there is none.
inline float tableGain(const juce::File& file) {
    juce::FileInputStream in(file);
    char magic[4]{};
    if (!in.openedOk() || in.read(magic,4)!=4 || std::memcmp(magic,"fLaC",4)!=0) return 1.f;
    for (int block=0;block<64;++block) {
        unsigned char head[4]{};
        if (in.read(head,4)!=4) break;
        const int size=(head[1]<<16)|(head[2]<<8)|head[3];
        const auto next=in.getPosition()+size;
        if ((head[0]&127)==2 && size>=12) {
            unsigned char d[12]{};
            if (in.read(d,12)==12 && std::memcmp(d,"MsHk",4)==0) {
                float g=1.f;
                std::memcpy(&g,d+8,4);
                if (std::isfinite(g) && g>0.f && g<100.f) return g;
            }
        }
        if ((head[0]&128) || !in.setPosition(next)) break;
    }
    return 1.f;
}

// Frame data is immutable once the audio thread has accepted it.
// bins[k] is the filter response of the frame at harmonic k: the spectrum
// weighted by k, so that a full-scale saw reads exactly 1 everywhere.
struct Frame {
    std::array<float,N> wave{};
    std::array<C,N/2+1> bins{};
    void finish(const Fft& fft) {
        std::array<Z,N> a;
        for (int i=0;i<N;++i) a[size_t(i)]=double(wave[size_t(i)]);
        fft.run(a.data(),false);
        for (int k=1;k<=N/2;++k) bins[size_t(k)]=C(a[size_t(k)]*(k*dpi/N));
        bins[0]=std::abs(bins[1]);
    }
    float point(float x) const {
        const int k=std::clamp(int(x),0,N-1);
        return mix(wave[size_t(k)],wave[size_t(std::min(k+1,N-1))],x-float(k));
    }
};
using Bank = std::vector<Frame>;
using BankPtr = std::shared_ptr<const Bank>;

inline BankPtr loadBank(const juce::File& file) {
    auto clip=read(file,N*256,90);
    if (!clip) return {};
    const float gain=tableGain(file);
    auto& b=clip->sound;
    const int n=b.getNumSamples(), last=b.getNumChannels()-1;
    auto bank=std::make_shared<Bank>(size_t(std::max(1,n/N)));
    const Fft fft(N);
    for (size_t f=0;f<bank->size();++f) {
        auto& x=(*bank)[f];
        for (int j=0;j<N;++j) {
            const int ix=n<N ? j*n/N : int(f)*N+j;
            x.wave[size_t(j)]=gain*.5f*(b.getSample(0,ix)+b.getSample(last,ix));
        }
        x.finish(fft);
    }
    return bank;
}
// The default tables are the ones the user already has installed. They are only
// ever read at runtime from that folder: nothing is embedded or copied.
inline BankPtr factoryBank(bool shape) {
    static std::mutex lock;
    static std::weak_ptr<const Bank> shared[2];
    const std::lock_guard<std::mutex> guard(lock);
    auto& slot=shared[shape?1:0];
    if (auto live=slot.lock()) return live;
    const auto root=juce::SystemStats::getEnvironmentVariable("ProgramData",{});
    if (!juce::File::isAbsolutePath(root)) return {};
    const auto file=juce::File(root).getChildFile("Kilohearts/dependencies/factory_wavetables")
        .getChildFile(shape?"Waveshaping/Distortion/Foldback.flac":"Filters/Classic/Filter Morph.flac");
    if (!file.existsAsFile()) return {};
    auto bank=loadBank(file);
    slot=bank;
    return bank;
}

struct Tables : Engine {
    Bank built[3], plain;          // plain: one-frame identity, used when no default table is installed
    BankPtr factory, external, pending;
    mutable juce::SpinLock gate;
    bool queued=false;
    std::atomic<bool> custom{false};
    int table;
    explicit Tables(bool shape) {
        table = shape ? choice("Transfer","Table",{"Default / File","Folds","Steps","Silk"})
                      : choice("Spectrum","Table",{"Default / File","Comb","Hollow","Vowels"});
        hosttext::hidden(*this,table);
        const Fft fft(N);
        plain.resize(1);
        for (int j=0;j<N;++j) {
            // Shaper: the straight line y = x. Filter: a saw, whose response is flat 1.
            plain[0].wave[size_t(j)]=shape ? 2.f*float(j)/(N-1)-1.f : float((j?1.-2.*j/N:0.));
        }
        plain[0].finish(fft);
        for(int k=0;k<3;++k) {
            built[k].resize(33);
            for(int i=0;i<=32;++i) {
                float f=i/32.f;
                auto& frame=built[k][size_t(i)];
                if (shape) {
                    for (int j=0;j<N;++j) {
                        float x=2.f*j/(N-1)-1.f;
                        float drive=.01f+16*f*f;
                        int levels=2+int(31*(1-f)*(1-f));
                        frame.wave[size_t(j)]=k==0 ? std::tanh(x*drive)/std::tanh(drive) :
                                      k==1 ? std::sin(pi*x*(.5f+5*f)) : std::round(x*levels)/levels;
                    }
                } else {
                    // Synthesize an impulse-like frame from an analytic spectral envelope.
                    std::vector<Z> data(size_t(N),Z{});
                    float sum=0;
                    for (int h=1;h<=320;++h) {
                        auto bell = [h](float centre,float width) {
                            float x=(h-centre)/width; return std::exp(-.5f*x*x);
                        };
                        float a = k==0 ? .13f+.88f*bell(2+9*f,1.6f)+.8f*bell(22-12*f,2.3f)+.58f*bell(23+19*f,3) :
                                  k==1 ? .06f+.94f*std::pow(std::abs(std::cos(pi*h/(3+13*f))),4.f) :
                                  .04f+(1-.995f*bell(5+28*f,5))*(.57f+.43f*std::cos(.45f*h));
                        a/=1+std::pow(h/55.f,2.f);
                        // Divided by the harmonic number: the response law multiplies it back.
                        const Z bin=std::polar(double(a/h),double(.1f*h*std::sin(.1f*h+f)));
                        data[size_t(h)]=bin;
                        data[size_t(N-h)]=std::conj(bin);
                        sum=std::max(sum,a);
                    }
                    fft.run(data.data(),true);
                    for(int j=0;j<N;++j) frame.wave[size_t(j)]=float(data[size_t(j)].real()/(dpi*sum));
                }
                frame.finish(fft);
            }
        }
        factory=factoryBank(shape);
        external=factory;
    }
    // An empty file returns to the default table.
    void loadFile(juce::File file) override {
        BankPtr publication=factory;
        if(file!=juce::File{}) {
            publication=loadBank(file);
            if (!publication) return;
        }
        custom.store(file!=juce::File{});
        const juce::SpinLock::ScopedLockType lock(gate);
        publication.swap(pending);
        queued=true;
    }
    // UI thread only. Retain the snapshot while drawing to keep the old
    // bank valid across file changes. Audio only swaps owning handles.
    BankPtr importedBank() const {
        const juce::SpinLock::ScopedLockType lock(gate);
        return queued ? pending : external;
    }
    bool pull() {
        const juce::SpinLock::ScopedTryLockType lock(gate);
        if (!lock.isLocked() || !queued) return false;
        pending.swap(external);
        queued=false;
        return true;
    }
    const Bank& choose(const BankPtr& file) const {
        const int k=std::clamp(int(p(table)),0,3);
        if (k==0) return file && !file->empty() ? *file : plain;
        return built[k%3];
    }
    const Bank& select() const { return choose(external); }
protected:
    using S = juce::String;
    using Text = std::function<S(double)>;
    int host(const char* group,const char* label,const char* name,const char* id,float lo,float hi,float initial,Text text,
             std::function<float(float)> toNorm={},std::function<float(float)> fromNorm={}) {
        return hostControl(*this,group,label,name,id,lo,hi,initial,std::move(text),std::move(toNorm),std::move(fromNorm));
    }
public:
    // A float host control in plain units whose text is computed from the normalised value.
    static int hostControl(Engine& e,const char* group,const char* label,const char* name,const char* id,float lo,float hi,
                           float initial,Text text,std::function<float(float)> toNorm={},std::function<float(float)> fromNorm={}) {
        const int k=e.add(group,label,lo,hi,initial,0.f);
        auto& c=e.at(k);
        c.hostName=name; c.id=id;
        c.normText=[text](double t,int) { return text(double(float(t))); };
        c.toNorm=std::move(toNorm); c.fromNorm=std::move(fromNorm);
        return k;
    }
    static int bypassControl(Engine& e,const char* group) {
        const int k=hosttext::flag(e,group,"Bypass","Bypass","Off","On");
        auto& c=e.at(k);
        c.bypass=true; c.id="bypass";
        c.normText=[](double v,int) { return S(v>.5?"On":"Off"); };
        return k;
    }
    static int pickControl(Engine& e,const char* group,const char* label,const char* name,const char* id,juce::StringArray items,int initial=0) {
        const int k=hosttext::pick(e,group,label,name,std::move(items),initial);
        e.at(k).id=id;
        return k;
    }
    static S frameText(double t) { return S(int(std::nearbyint(1.f+float(t)*255.f))); }
};

// Second-order section, transposed direct form II, double precision.
struct Section {
    double b0=1,b1=0,b2=0,a1=0,a2=0;
    void pass(bool high,double f,double sr) {   // Butterworth low- or high-pass
        const double w=2*dpi*f/sr,c=std::cos(w),al=std::sin(w)/std::sqrt(2.),a0=1+al;
        b1=(high?-(1+c):1-c)/a0; b0=b2=std::abs(b1)*.5; a1=-2*c/a0; a2=(1-al)/a0;
    }
    void shelf(double f,double q,double db,double sr) {   // high shelf
        const double A=std::pow(10.,db/40),w=2*dpi*f/sr,c=std::cos(w),s=2*std::sqrt(A)*std::sin(w)/(2*q);
        const double a0=(A+1)-(A-1)*c+s;
        b0=A*((A+1)+(A-1)*c+s)/a0; b1=-2*A*((A-1)+(A+1)*c)/a0; b2=A*((A+1)+(A-1)*c-s)/a0;
        a1=2*((A-1)-(A+1)*c)/a0; a2=((A+1)-(A-1)*c-s)/a0;
    }
};
struct State {
    double s1=0,s2=0;
    double tick(double x,const Section& c) {
        const double y=c.b0*x+s1;
        s1=c.b1*x-c.a1*y+s2;
        s2=c.b2*x-c.a2*y;
        return y;
    }
};

// Parameters move linearly across each host block and land on its end.
struct Ramp {
    double from=0,to=0;
    void next(double target,bool initial=false) { from=initial?target:to; to=target; }
    double at(double f) const { return from==to ? to : from+(to-from)*f; }
    bool moving() const { return from!=to; }
};
}

struct ShaperTable final : tablefx::Tables {
    int drive,frame,bypass,dc,wet,edge,bias,smooth,phase,trim;
    // Two-path polyphase IIR half-band for 2x up and down: an elliptic design with
    // seven all-pass sections and a transition width of 0.05 (the textbook design
    // equations give these values to within 6e-7; the last digits are fitted).
    static constexpr int allpasses=7;
    static constexpr double coef[allpasses]{.04572804,.16808813,.33250088,.50448608,.66320198,.80378096,.93385601};
    struct Path { double x[allpasses]{},y[allpasses]{}; };
    struct Channel {
        Path up,down;
        double odd=0,previous=0;        // delayed odd sample, previous table position
        tablefx::State high;
    } channel[2];
    bool asleep=false;
    tablefx::State gateFilter;          // both channels share the silence gate
    tablefx::Section low20,high30;
    tablefx::Ramp gain,offset,turn,width,wetness,level,dcAmount;
    // The frame is a staircase: cell k holds sample k over [k, k+1), repeated with
    // period N. once() and twice() are its exact first and second integrals.
    // Around it sits the loop: positions are clamped (Hold) or reflected (Mirror)
    // at 0 and N before the phase offset is added.
    static constexpr double span=tablefx::N;
    struct Curve {
        std::array<double,tablefx::N> f{};
        std::array<double,tablefx::N+1> sum{},area{};
        double ph=0,base=0,base2=0,one=0,two=0,first=0,last=0;
        int mode=0;
        void set(const tablefx::Frame& frame) {
            for(int i=0;i<tablefx::N;++i) {
                const size_t k=size_t(i);
                f[k]=frame.wave[k];
                sum[k+1]=sum[k]+f[k];
                area[k+1]=area[k]+sum[k]+.5*f[k];
            }
        }
        double value(double v) const {
            v-=span*std::floor(v/span);
            return f[size_t(std::min(int(v),tablefx::N-1))];
        }
        double once(double v) const {
            const double q=std::floor(v/span);
            v-=span*q;
            const size_t k=size_t(std::min(int(v),tablefx::N-1));
            return q*sum[tablefx::N]+sum[k]+(v-double(k))*f[k];
        }
        double twice(double v) const {
            const double q=std::floor(v/span);
            v-=span*q;
            const size_t k=size_t(std::min(int(v),tablefx::N-1));
            const double t=v-double(k);
            return .5*q*(q-1)*span*sum[tablefx::N]+q*(area[tablefx::N]+sum[tablefx::N]*v)+area[k]+t*sum[k]+.5*t*t*f[k];
        }
        void loop(int loopMode,double phaseCells) {
            mode=loopMode;
            ph=phaseCells;
            base=once(ph); base2=twice(ph);
            one=once(span+ph)-base;
            two=twice(span+ph)-base2-span*base;
            first=value(ph); last=value(span+ph-1e-9);
        }
        // First integral of the looped curve.
        double A(double j) const {
            if(mode==2) return once(j+ph);
            if(mode==0) return j<0 ? j*first : j>span ? one+(j-span)*last : once(j+ph)-base;
            const double q=std::floor(j/(2*span));
            j-=2*span*q;
            return 2*one*q+(j<=span ? once(j+ph)-base : 2*one-(once(2*span-j+ph)-base));
        }
        double inner(double j) const { return twice(j+ph)-base2-j*base; }
        // Second integral of the looped curve.
        double B(double j) const {
            if(mode==2) return twice(j+ph);
            if(mode==0) return j<0 ? .5*j*j*first : j>span ? two+(j-span)*(one+.5*(j-span)*last) : inner(j);
            const double q=std::floor(j/(2*span));
            j-=2*span*q;
            return 2*one*(q*span+q*(q-1)*span+q*j)+(j<=span ? inner(j) : 2*one*(j-span)+inner(2*span-j));
        }
        // Mean of A over a short interval. A is linear between cell and loop edges,
        // so splitting there is exact and avoids the cancellation of B.
        double mean(double lo,double hi) const {
            double cut[4]{std::floor(hi+ph)-ph,std::floor(hi/span)*span,hi,hi};
            if(!(cut[0]>lo)) cut[0]=lo;
            if(!(cut[1]>lo)) cut[1]=lo;
            if(cut[0]>cut[1]) std::swap(cut[0],cut[1]);
            double total=0,from=lo;
            for(int i=0;i<3;++i) {
                if(cut[i]>from) total+=(cut[i]-from)*A(.5*(from+cut[i]));
                from=cut[i];
            }
            return total/(hi-lo);
        }
        // Smoothed curve (box of `width` cells) at one position.
        double still(double j,double width) const { return (A(j+.5*width)-A(j-.5*width))/width; }
        // The same, averaged over the path from the previous position: antialiasing.
        double moved(double a,double b,double width) const {
            const double d=std::abs(a-b),h=.5*width;
            if(d<1e-9) return still(.5*(a+b),width);
            const double lo=std::min(a,b),hi=std::max(a,b);
            if(d<.25) return (mean(lo+h,hi+h)-mean(lo-h,hi-h))/width;
            return (B(hi+h)-B(lo+h)-B(hi-h)+B(lo-h))/(d*width);
        }
    } curve,oldCurve;
    const tablefx::Frame* shown=nullptr;
    static juce::String driveText(double t) {
        const double v=lowDb+(20.-lowDb)*t;
        return hosttext::fmt("%+.2f",std::abs(v)<.005?0.:v)+hosttext::nb()+"dB";
    }
    static constexpr double lowDb=-6.020599913279624;
    static juce::String smoothText(double t) {
        const double v=100./tablefx::N*std::pow(409.6,t);
        const double q=std::floor(v*100.+.5)*.01;   // two decimals first, then the shown precision
        return hosttext::fmt(q<1?"%.2f":q<10?"%.1f":"%.0f",q)+hosttext::nb()+"%";
    }
    ShaperTable() : Tables(true) {
        constexpr float smoothLow=100.f/tablefx::N;
        drive=host("Transfer","Drive","Drive","drive",float(lowDb),20.f,0.f,driveText);
        frame=host("Transfer","Frame","Frame","frame",1.f,256.f,1.f,frameText);
        bypass=bypassControl(*this,"Transfer");
        dc=hosttext::flag(*this,"Transfer","DC filter","DC Filter","false","true",true);
        at(dc).id="dc_filter";
        wet=host("Transfer","Mix","Mix","mix",0.f,100.f,100.f,hosttext::percentText);
        edge=pickControl(*this,"Transfer","Loop mode","Loop mode","loop_mode",{"Hold","Mirror","Repeat"});
        bias=host("Transfer","Bias","Bias","bias",-100.f,100.f,0.f,hosttext::bipolarText);
        smooth=host("Transfer","Smooth","Smooth","smooth",smoothLow,20.f,smoothLow,smoothText,
            [](float v) { return float(std::log(std::max(double(v),1e-9)*tablefx::N/100.)/std::log(409.6)); },
            [](float t) { return float(100./tablefx::N*std::pow(409.6,double(t))); });
        phase=host("Transfer","Phase","Phase","phase",-180.f,180.f,0.f,hosttext::phaseText);
        trim=hosttext::hidden(*this,add("Transfer","Output",-36,12,0,.01f,"dB"));
    }
    int loopMode() const { return hosttext::index(p(edge),3); }
    int latency() const override { return 3; }
    double allpass(Path& s,double v,int first) const {
        for(int i=first;i<allpasses;i+=2) {
            const double y=coef[i]*(v-s.y[i])+s.x[i];
            s.x[i]=v; s.y[i]=y; v=y;
        }
        return v;
    }
    void targets(bool initial) {
        const float db=p(drive);
        gain.next(std::abs(db)<1e-5f?1.:std::pow(10.,double(db)/20.),initial);
        offset.next(double(p(bias))*.01,initial);
        turn.next(double(p(phase))/360.*tablefx::N,initial);
        width.next(double(p(smooth))*.01*tablefx::N,initial);
        wetness.next(std::clamp(double(p(wet))*.01,0.,1.),initial);
        level.next(std::pow(10.,double(p(trim))/20.),initial);
        dcAmount.next(p(dc)>=.5f?1.:0.,initial);
    }
    // Input -1..1 spans the centres of the first and the last cell.
    static double cell(double v) { return .5*(v+1)*(tablefx::N-1)+.5; }
    const tablefx::Frame& picked() const {
        const auto& bank=select();
        const double f=std::clamp((double(p(frame))-1)/255.,0.,1.)*double(bank.size()-1);
        return bank[std::min(size_t(std::floor(f+.5)),bank.size()-1)];
    }
    void prepare(double rate,int) override {
        pull();
        low20.pass(false,20.,2*rate);
        high30.pass(true,30.,2*rate);
        targets(true);
        for(auto& c:channel) { c=Channel{}; c.previous=cell(offset.to); }
        gateFilter={}; asleep=false;
        shown=&picked();
        curve.set(*shown);
    }
    void process(juce::AudioBuffer<float>& audio,juce::MidiBuffer&,double) override {
        const int n=audio.getNumSamples();
        if(!n) return;
        if(pull()) shown=nullptr;       // a new bank may reuse the old address
        targets(false);
        const int mode=loopMode();
        const auto* wanted=&picked();
        const bool fade=wanted!=shown;
        if(fade) { oldCurve=curve; curve.set(*wanted); shown=wanted; }
        const bool moving=offset.moving()||turn.moving()||width.moving()||fade;
        const double step=1./n;
        curve.loop(mode,turn.to);
        if(fade) oldCurve.loop(mode,turn.from);
        double f0=curve.still(cell(offset.to),width.to);
        // Blocks are cut into ceil(n/64) slices of nearly equal length.
        const int slices=(n+63)/64;
        for(int slice=0;slice<slices;++slice) {
            const int at=int(juce::int64(slice)*n/slices),count=int(juce::int64(slice+1)*n/slices)-at;
            const float* left=audio.getReadPointer(0,at);
            const float* right=audio.getReadPointer(1,at);
            // Asleep (see pw::TailSleep): exact zeros and frozen state, until the
            // first non-zero sample.
            int onset=0;
            if(asleep) {
                while(onset<count && left[onset]==0.f && right[onset]==0.f) ++onset;
                if(onset==count) continue;
                asleep=false;
            }
            // The silence gate is open for every slice with an audible sample.
            const float loudest=pw::TailSleep::peak(audio,at,count);
            const double open=loudest>pw::TailSleep::floor?1.:0.;
            for(int i=onset;i<count;++i) {
                double in[2][2];
                for(int ch=0;ch<2;++ch) {
                    const float x=audio.getSample(ch,at+i);
                    const double v=std::isfinite(x)?std::clamp(double(x),-1e4,1e4):0.;
                    in[ch][0]=allpass(channel[ch].up,v,0);
                    in[ch][1]=allpass(channel[ch].up,v,1);
                }
                double out[2][2];
                for(int half=0;half<2;++half) {
                    const double pos=(at+i+.5*half)*step;
                    const double g=gain.at(pos),off=offset.at(pos),ph=turn.at(pos),w=width.at(pos),m=wetness.at(pos);
                    const double dry=1-m,volume=level.at(pos),block=dcAmount.at(pos);
                    if(moving) {
                        if(turn.moving()) {
                            curve.loop(mode,ph);
                            if(fade) oldCurve.loop(mode,ph);
                        }
                        f0=curve.still(cell(off),w);
                        if(fade) f0=pos*f0+(1-pos)*oldCurve.still(cell(off),w);
                    }
                    const double steady=gateFilter.tick(open,low20);
                    for(int ch=0;ch<2;++ch) {
                        auto& c=channel[ch];
                        const double u=in[ch][half],j=cell(g*u+off);
                        double v=curve.moved(j,c.previous,w);
                        if(fade) v=pos*v+(1-pos)*oldCurve.moved(j,c.previous,w);
                        c.previous=j;
                        v=dry*u+m*volume*(v-f0+f0*steady);
                        const double hp=c.high.tick(v,high30);
                        out[ch][half]=block>=1?hp:v+block*(hp-v);
                    }
                }
                for(int ch=0;ch<2;++ch) {
                    auto& c=channel[ch];
                    const double y=.5*(allpass(c.down,out[ch][0],0)+allpass(c.down,c.odd,1));
                    c.odd=out[ch][1];
                    audio.setSample(ch,at+i,float(y));
                }
            }
            // One quiet slice, in and out, is enough to fall asleep.
            asleep=open==0 && pw::TailSleep::peak(audio,at,count)<pw::TailSleep::floor;
        }
    }
};

namespace tablefx {
// A filter impulse response in table time: 4096 points per cycle (half cells),
// each held constant around its point. sample() returns that function convolved
// with a triangle, which is the antialiasing filter of the resampling.
struct Lattice {
    std::vector<double> k,f1,f2;
    double mean=0;
    void finish() {
        const size_t m=k.size();
        f1.resize(m+1); f2.resize(m+1);
        mean=0;
        for(double v:k) mean+=v;
        mean/=double(m);
        f1[0]=f2[0]=0;
        for(size_t i=0;i<m;++i) {
            k[i]-=mean;
            f2[i+1]=f2[i]+f1[i]+.5*k[i];
            f1[i+1]=f1[i]+k[i];
        }
    }
    double twice(double x) const {
        const double m=double(k.size());
        x+=.5;
        const double q=std::floor(x/m);
        x-=q*m;
        const size_t i=std::min(size_t(x),k.size()-1);
        const double t=x-double(i);
        return f2[i]+t*f1[i]+.5*t*t*k[i]+q*f2.back();
    }
    // u: table cells; speed: cells per output sample.
    double sample(double u,double speed) const {
        const double h=2*std::max(speed,.75);
        u*=2;
        return speed*((twice(u+h)-2*twice(u)+twice(u-h))/(h*h)+mean);
    }
};
// Uniformly partitioned convolution kernel with a direct first partition, so
// the convolution itself adds no latency.
struct Kernel {
    static constexpr int hop=128,bins=hop+1;
    std::array<float,hop> head{};           // reversed
    std::vector<C> parts;                   // (count-1) spectra of 2*hop
    int count=0,delay=0;                    // delay: what the dry path needs
};
struct Design {
    float frame=-1,cutoff=440,resonance=100;
    int mode=0,table=0;
    const Bank* bank=nullptr;
    BankPtr owner;                          // keeps an imported bank alive for the worker
    bool sameShape(const Design& o) const { return frame==o.frame&&resonance==o.resonance&&mode==o.mode&&table==o.table&&bank==o.bank; }
    bool operator==(const Design& o) const { return sameShape(o)&&cutoff==o.cutoff; }
};
// Builds kernels. Resonance is a linear blend of the two nearest of seven fixed
// shapes, r = 0.25 * 16^(i/6): below 1 the impulse response is shortened, above
// 1 the magnitude is raised to the power r at constant (1/k^2 weighted) energy.
struct Designer {
    static constexpr int P=4096,cycles=16;
    static constexpr double fadeStart=.9483;
    Fft small{P},large{P*cycles};
    std::vector<Z> a=std::vector<Z>(size_t(P)), b=std::vector<Z>(size_t(P*cycles));
    Lattice lattice;
    Design built;
    bool valid=false;
    juce::dsp::FFT partFft{8};
    static double hann(double t) { return t<1 ? .5+.5*std::cos(dpi*t) : 0.; }
    static double fade(double t,double from) { return t<=from ? 1. : t<1 ? .5+.5*std::cos(dpi*(t-from)/(1-from)) : 0.; }
    void addNode(const Design& d,const std::array<Z,N/2+1>& G,double r,double weight) {
        auto& k=lattice.k;
        // Harmonic magnitudes for this node.
        double scale=1,energy=0,raised=0;
        if(r>1) {
            for(int h=0;h<=N/2;++h) {
                const double w=h?1./(double(h)*h):1.,m=std::abs(G[size_t(h)]);
                energy+=w*m*m;
                raised+=w*std::pow(m,2*r);
            }
            scale=raised>0?std::sqrt(energy/raised):0;
        }
        double total=0;
        std::fill(a.begin(),a.end(),Z{});
        for(int h=0;h<=N/2;++h) {
            const double m=std::abs(G[size_t(h)]);
            const double to=r>1?scale*std::pow(m,r):m;
            total+=to*to;
            Z v(to,0);
            if(d.mode>=2 && h>0) v=m>0?G[size_t(h)]*(to/m):Z{};
            // Original phase: the table without its fixed offset of 257 cells and a quarter turn.
            if(d.mode==2 && h>0) v*=std::polar(1.,2*dpi*257*h/N-.5*dpi);
            a[size_t(h)]=v;
            if(h>0) a[size_t(P-h)]=std::conj(v);
        }
        small.run(a.data(),true);
        const double g=2./P, reach=std::min(r,1.);
        if(d.mode==1||d.mode==2) {
            for(int i=0;i<2*P;++i) {
                const double t=double(i<P?i:2*P-i)/P;
                k[size_t(i)]+=weight*g*a[size_t(i%P)].real()*hann(t/reach);
            }
        } else if(d.mode==3) {
            for(int i=0;i<2*P;++i) {
                const double t=double(i<P?i:i-2*P)/P;
                if(t>-.02) k[size_t(i)]+=weight*g*a[size_t(i%P)].real()*fade(t,fadeStart*reach);
            }
        } else {
            constexpr int M=P*cycles;
            std::fill(b.begin(),b.end(),Z{});
            for(int i=0;i<P;++i) {
                const double w=hann(double(i)/P)/P;
                b[size_t(i)]=a[size_t(i)].real()*w;
                if(i) b[size_t(M-i)]=a[size_t(P-i)].real()*w;
            }
            large.run(b.data(),false);
            const double floor=std::max(1e-30,5.0118723e-9*std::sqrt(total));
            for(auto& v:b) v=std::log(std::max(std::abs(v),floor));
            large.run(b.data(),true);
            for(int i=1;i<M/2;++i) b[size_t(i)]*=2.;
            for(int i=M/2+1;i<M;++i) b[size_t(i)]=0.;
            for(auto& v:b) v/=double(M);
            large.run(b.data(),false);
            for(auto& v:b) v=std::exp(v);
            large.run(b.data(),true);
            for(int i=0;i<M;++i) {
                double v=b[size_t(i)].real()*2./M;
                if(r<1) v*=fade(double(i)/P,fadeStart*r);
                k[size_t(i)]+=weight*v;
            }
        }
    }
    void shape(const Design& d) {
        const auto& bank=*d.bank;
        const double pos=std::clamp((double(d.frame)-1)/255.,0.,1.)*double(bank.size()-1);
        const size_t lo=size_t(pos),hi=std::min(lo+1,bank.size()-1);
        std::array<Z,N/2+1> G;
        for(size_t h=0;h<G.size();++h) G[h]=Z(bank[lo].bins[h])*(1-(pos-double(lo)))+Z(bank[hi].bins[h])*(pos-double(lo));
        G[0]=std::abs(G[1]);
        lattice.k.assign(size_t(P*(d.mode==0?cycles:2)),0.);
        const double node=std::clamp(std::log2(std::max(double(d.resonance),1.)/25.)/4.,0.,1.)*6.;
        int i=std::min(int(node+1e-6),5);
        double w=node-i;
        if(w<1e-5) w=0;
        if(w>1-1e-5) w=1;
        if(w<1) addNode(d,G,.25*std::pow(16.,i/6.),1-w);
        if(w>0) addNode(d,G,.25*std::pow(16.,(i+1)/6.),w);
        lattice.finish();
    }
    static int half(double sr) { return int(std::lround(sr*N/48000.)); }
    void build(const Design& d,double sr,Kernel& out) {
        if(!valid || !built.sameShape(d)) shape(d);
        built=d;
        valid=true;
        const int D=half(sr),L=2*D;
        const bool centred=d.mode==1||d.mode==2;
        const double speed=N*double(d.cutoff)/(24.*sr),cycle=N/speed;
        out.delay=centred?D:0;
        out.count=(L+Kernel::hop-1)/Kernel::hop;
        out.parts.resize(size_t((out.count-1)*Kernel::bins));
        std::array<float,4*Kernel::hop> x;
        const double reach=centred||d.mode==3?cycle:4*cycle;
        for(int part=0;part<out.count;++part) {
            x.fill(0.f);
            for(int i=0;i<Kernel::hop;++i) {
                const int n=part*Kernel::hop+i-out.delay;
                if(part*Kernel::hop+i>=L || std::abs(n)>=reach) continue;
                const double window=centred?hann(std::abs(n)/double(D)):fade(n/double(L),fadeStart);
                x[size_t(i)]=float(window*lattice.sample(n*speed,speed));
            }
            if(part==0) { for(int i=0;i<Kernel::hop;++i) out.head[size_t(Kernel::hop-1-i)]=x[size_t(i)]; continue; }
            partFft.performRealOnlyForwardTransform(x.data(),true);
            for(int i=0;i<Kernel::bins;++i) out.parts[size_t((part-1)*Kernel::bins+i)]={x[size_t(2*i)],x[size_t(2*i+1)]};
        }
    }
};
}

struct FilterTable final : tablefx::Tables, private juce::Thread {
    using C=tablefx::C;
    using Kernel=tablefx::Kernel;
    static constexpr int hop=Kernel::hop,bins=Kernel::bins,fadeLength=512;
    int bypass,frame,cutoff,resonance,wet,mode,trim;
    juce::dsp::FFT fft{8};
    // Kernels: active, incoming (while fading) and the one being designed.
    Kernel kernels[3];
    int now=0,next=1,spare=2,fading=-1;
    // The worker holds `desk` while it designs; the audio thread only try-locks it.
    juce::SpinLock desk;
    tablefx::Designer designer;
    tablefx::Design asked,job;
    bool jobReady=false,jobDone=false;
    struct Voice {
        std::vector<float> past;            // input history for the head and the dry delay
        std::vector<C> spectra;             // ring of input spectra
        std::array<float,hop> tail[2]{};
        std::array<float,2*hop> frame{};
    } voice[2];
    int write=0,fill=0,ring=0,slots=1,mask=0;
    double sr=48000;
    tablefx::Ramp blend,volume;
    FilterTable() : Tables(false), juce::Thread("Prism design") {
        bypass=bypassControl(*this,"Spectrum");
        frame=host("Spectrum","Frame","Frame","frame",1.f,256.f,1.f,frameText);
        cutoff=host("Spectrum","Cutoff","Cutoff","cutoff",20.f,20480.f,440.f,
            [](double t) { return hosttext::hzText(20.*std::pow(1024.,t)); },
            [](float v) { return float(std::log2(std::max(double(v),1e-3)/20.)/10.); },
            [](float t) { return float(20.*std::pow(1024.,double(t))); });
        resonance=host("Spectrum","Resonance","Resonance","resonance",25.f,400.f,100.f,
            [](double t) { return hosttext::fmt("%.0f",std::floor(250.*std::pow(16.,t)+.5)/10.)+hosttext::nb()+"%"; },
            [](float v) { return float(std::log2(std::max(double(v),1e-3)/25.)/4.); },
            [](float t) { return float(25.*std::pow(16.,double(t))); });
        wet=host("Spectrum","Mix","Mix","mix",0.f,100.f,100.f,hosttext::percentText);
        mode=pickControl(*this,"Spectrum","Phase","Phase","phase",{"Minimum","Linear","Original","Raw"});
        trim=hosttext::hidden(*this,add("Spectrum","Output",-36,18,0,.01f,"dB"));
    }
    ~FilterTable() override { stopThread(-1); }
    int phaseMode() const { return hosttext::index(p(mode),4); }
    int latency() const override {
        const int m=phaseMode();
        return m==1||m==2 ? tablefx::Designer::half(sr) : 0;
    }
    // Response magnitude at harmonic h (cutoff = 24) of one frame position, after
    // the resonance law. Pure; the editor draws exactly what the design uses.
    struct Response {
        std::array<double,tablefx::N/2+1> value{};
        double at(double h) const {
            if(h>=tablefx::N/2) return 0;
            const int k=int(h);
            return value[size_t(k)]+(h-k)*(value[size_t(k)+1]-value[size_t(k)]);
        }
    };
    static Response response(const tablefx::Bank& bank,double scan,double percent) {
        Response out;
        const double pos=scan*double(bank.size()-1),f=pos-std::floor(pos);
        const auto& a=bank[size_t(pos)];
        const auto& b=bank[std::min(size_t(pos)+1,bank.size()-1)];
        std::array<double,tablefx::N/2+1> m;
        for(size_t k=0;k<m.size();++k) m[k]=std::abs(tablefx::Z(a.bins[k])*(1-f)+tablefx::Z(b.bins[k])*f);
        m[0]=m[1];
        const double node=std::clamp(std::log2(percent/25.)/4.,0.,1.)*6.;
        const int i=std::min(int(node+1e-6),5);
        for(int j=0;j<2;++j) {
            const double w=std::clamp(j?node-i:1-(node-i),0.,1.),r=std::max(1.,.25*std::pow(16.,(i+j)/6.));
            if(w<=0) continue;
            double e=0,q=0;
            for(size_t k=0;k<m.size();++k) { const double v=k?1./(double(k)*double(k)):1.; e+=v*m[k]*m[k]; q+=v*std::pow(m[k],2*r); }
            const double c=q>0?std::sqrt(e/q):0;
            for(size_t k=0;k<m.size();++k) out.value[k]+=w*c*std::pow(m[k],r);
        }
        return out;
    }
    tablefx::Design desired() const {
        tablefx::Design d;
        d.frame=p(frame); d.cutoff=p(cutoff); d.resonance=p(resonance);
        d.mode=phaseMode(); d.table=int(p(table));
        d.bank=&select(); d.owner=external;
        return d;
    }
    void prepare(double rate,int) override {
        stopThread(-1);
        sr=rate;
        pull();
        asked=desired();
        designer.build(asked,sr,kernels[now]);
        // Size every kernel now: nothing allocates on the audio thread later.
        for(auto& k:kernels) if(&k!=&kernels[now]) k=kernels[now];
        fading=-1; jobReady=jobDone=false;
        slots=kernels[now].count;
        const int need=tablefx::Designer::half(sr)+2*hop;
        int size=1;
        while(size<need) size<<=1;
        mask=size-1;
        for(auto& v:voice) {
            v.past.assign(size_t(size+hop),0.f);
            v.spectra.assign(size_t(slots*bins),C{});
            for(auto& t:v.tail) t.fill(0.f);
            v.frame.fill(0.f);
        }
        write=fill=ring=0;
        blend.next(std::clamp(double(p(wet))*.01,0.,1.),true);
        volume.next(std::pow(10.,double(p(trim))/20.),true);
        startThread();
    }
    void run() override {
        while(!threadShouldExit()) {
            wait(5);
            const juce::SpinLock::ScopedLockType lock(desk);
            if(!jobReady) continue;
            designer.build(job,sr,kernels[spare]);
            jobReady=false;
            jobDone=true;
        }
    }
    // Called at hop boundaries. Cheap designs run here; a new minimum-phase shape
    // needs long transforms and goes to the worker.
    void refresh() {
        if(fading>=0) return;
        const juce::SpinLock::ScopedTryLockType lock(desk);
        if(!lock.isLocked() || jobReady) return;
        bool ready=jobDone;
        jobDone=false;
        if(!ready) {
            auto d=desired();
            if(d==asked) return;
            asked=d;
            if(d.mode==0 && !designer.built.sameShape(d)) { job=d; jobReady=true; return; }
            designer.build(d,sr,kernels[spare]);
        }
        std::swap(next,spare);
        fading=0;
        for(int ch=0;ch<2;++ch) tail(ch,next,1);
    }
    void tail(int ch,int kernel,int slot) {
        auto& v=voice[ch];
        const auto& k=kernels[kernel];
        std::array<C,bins> sum{};
        for(int part=1;part<k.count;++part) {
            const C* h=k.parts.data()+(part-1)*bins;
            int at=ring-part;
            if(at<0) at+=slots;
            const C* x=v.spectra.data()+at*bins;
            for(int i=0;i<bins;++i)
                sum[size_t(i)]+=C(h[i].real()*x[i].real()-h[i].imag()*x[i].imag(),h[i].real()*x[i].imag()+h[i].imag()*x[i].real());
        }
        std::array<float,4*hop> y{};
        for(int i=0;i<bins;++i) { y[size_t(2*i)]=sum[size_t(i)].real(); y[size_t(2*i+1)]=sum[size_t(i)].imag(); }
        fft.performRealOnlyInverseTransform(y.data());
        std::copy_n(y.data()+hop,hop,v.tail[slot].data());
    }
    void finishHop() {
        for(auto& v:voice) {
            std::array<float,4*hop> x{};
            std::copy(v.frame.begin(),v.frame.end(),x.begin());
            fft.performRealOnlyForwardTransform(x.data(),true);
            for(int i=0;i<bins;++i) v.spectra[size_t(ring*bins+i)]={x[size_t(2*i)],x[size_t(2*i+1)]};
            std::copy_n(v.frame.data()+hop,hop,v.frame.data());
        }
        if(++ring==slots) ring=0;
        if(fading>=fadeLength) { std::swap(now,next); fading=-1; for(auto& v:voice) v.tail[0]=v.tail[1]; }
        for(int ch=0;ch<2;++ch) {
            tail(ch,now,0);
            if(fading>=0) tail(ch,next,1);
        }
    }
    float convolve(const Voice& v,const Kernel& k,int slot) const {
        const float* x=v.past.data()+write;     // oldest of the last `hop` inputs
        const float* h=k.head.data();
        float s[8]{};
        for(int i=0;i<hop;i+=8) for(int j=0;j<8;++j) s[j]+=h[i+j]*x[i+j];
        return ((s[0]+s[4])+(s[1]+s[5]))+((s[2]+s[6])+(s[3]+s[7]))+v.tail[slot][size_t(fill)];
    }
    void process(juce::AudioBuffer<float>& audio,juce::MidiBuffer&,double) override {
        const int n=audio.getNumSamples();
        if(!n) return;
        pull();
        blend.next(std::clamp(double(p(wet))*.01,0.,1.));
        volume.next(std::pow(10.,double(p(trim))/20.));
        for(int i=0;i<n;++i) {
            if(fill==0) refresh();
            const float f=float(blend.at(double(i)/n)),g=float(volume.at(double(i)/n));
            const float turn=fading>=0?float(fading)/fadeLength:0.f;
            // past[] is a ring of mask+1 samples whose first `hop` entries are mirrored
            // past the end, so the head always reads a contiguous run.
            const int newest=(write+hop-1)&mask;
            for(int ch=0;ch<2;++ch) {
                auto& v=voice[ch];
                auto& z=audio.getWritePointer(ch)[i];
                const float in=std::isfinite(z)?z:0.f;
                v.past[size_t(newest)]=in;
                if(newest<hop) v.past[size_t(newest+mask+1)]=in;
                v.frame[size_t(hop+fill)]=in;
                float y=convolve(v,kernels[now],0);
                float dry=v.past[size_t((newest-kernels[now].delay)&mask)];
                if(fading>=0) {
                    y+=turn*(convolve(v,kernels[next],1)-y);
                    dry+=turn*(v.past[size_t((newest-kernels[next].delay)&mask)]-dry);
                }
                z=f>=1?g*y:dry+f*(g*y-dry);
            }
            write=(write+1)&mask;
            if(fading>=0) ++fading;
            if(++fill==hop) { fill=0; finishHop(); }
        }
    }
};

// The editor and IR worker share only immutable source clips. Rebuild and
// resampling happen off the audio thread. JUCE performs a second asynchronous
// partition build and crossfades its convolvers when that build has finished.
struct Convolver final : Engine, private juce::Thread {
    using Conv=juce::dsp::Convolution;
    using Clip=tablefx::Clip;
    using Buffer=tablefx::Buffer;
    using Settings=std::array<float,7>;
    // The convolution stage is 64 samples late; the feedback loop adds one more.
    static constexpr int stage=64;
    Conv conv{Conv::NonUniform{512}};
    int bypass,model,start,end,fadeIn,fadeOut,stretch,reverse,wet,fb,tone,delay,sync,steps,denom,trim;
    std::shared_ptr<Clip> user;
    juce::SpinLock gate;
    Settings requested{};
    bool dirty=false,ready=false;
    bool unity=true,preparedUnity=true;     // unity: no impulse loaded, the stage is a pure delay
    unsigned serial=0;
    Buffer prepared, delayLine, chunk;
    float late[2][2*stage]{},dryRing[2][stage]{};
    tablefx::Section shelf[2];
    tablefx::State toneState[2][2];
    double toneGain=1,toneNow=1e9;
    int pos=0,head=0,ringPos=0;
    int tap=0,oldTap=0;
    float unityMix=1;
    double sr=48000.0;
    tablefx::Ramp feedback,colour,blend,volume;
    static juce::String msValue(double t) { return hosttext::msText(std::pow(2001.,t)-1.); }
    Convolver() : juce::Thread("Imprint IR worker") {
        using T=tablefx::Tables;
        bypass=T::bypassControl(*this,"Space");
        wet=T::hostControl(*this,"Space","Mix","Mix","mix",0.f,100.f,100.f,hosttext::percentText);
        fb=T::hostControl(*this,"Space","Feedback","Feedback","feedback",-100.f,100.f,0.f,hosttext::bipolarText);
        tone=T::hostControl(*this,"Space","Tone","Tone","tone",-100.f,100.f,0.f,hosttext::bipolarText);
        delay=T::hostControl(*this,"Space","Delay time","Delay Time (ms)","delay_time_ms",0.f,2000.f,0.f,msValue,
            [](float v) { return float(std::log(std::max(double(v),0.)+1.)/std::log(2001.)); },
            [](float t) { return float(std::pow(2001.,double(t))-1.); });
        steps=hosttext::integer(*this,"Space","Delay steps","Delay Time (steps)",0,64,0);
        at(steps).id="delay_time_steps";
        denom=T::pickControl(*this,"Space","Division","Delay Denominator","delay_denominator",{"4","4t","8","8t","16","16t","32"},4);
        sync=T::pickControl(*this,"Space","Sync mode","Sync Mode","sync_mode",{"TIME","SYNC"});
        auto own=[this](int k) { return hosttext::hidden(*this,k); };
        trim=own(add("Space","Output",-36,12,0,.01f,"dB"));
        model=own(choice("Impulse","Source",{"File / Unity","Chamber","Hall","Plate","Room"}));
        start=own(add("Impulse","Start",0,99.99f,0,.01f,"%"));
        end=own(add("Impulse","End",.01f,100,100,.01f,"%"));
        fadeIn=own(add("Impulse","Fade in",0,100,0,.01f,"%"));
        fadeOut=own(add("Impulse","Fade out",0,100,0,.01f,"%"));
        stretch=own(add("Impulse","Stretch",25,400,100,.01f,"%"));
        reverse=own(choice("Impulse","Reverse",{"Off","On"}));
    }
    ~Convolver() override { stopThread(-1); }
    int latency() const override { return stage; }
    bool synced() const { return hosttext::index(p(sync),2)==1; }
    void loadFile(juce::File file) override {
        std::shared_ptr<Clip> next;
        if(file!=juce::File{}) {
            next=tablefx::read(file,384000*12,12);
            if(!next) return;
        }
        const juce::SpinLock::ScopedLockType lock(gate);
        user.swap(next);
        dirty=true;
        ready=false;
        ++serial;
    }
    Settings settings() const {
        return {p(model),p(start),p(end),p(fadeIn),p(fadeOut),p(stretch),p(reverse)};
    }
    static std::shared_ptr<Clip> room(int k) {
        auto clip=std::make_shared<Clip>();
        const float decay[]={.48f,1.12f,3.8f,2.25f};
        int n=int(clip->sr*decay[k]);
        clip->sound.setSize(2,n);
        juce::Random random(571+k);
        for(int ch=0;ch<2;++ch) {
            float prev=0;
            auto* x=clip->sound.getWritePointer(ch);
            float pole=k==3?.88f:.25f;
            for(int j=0;j<n;++j) {
                float s=float(j)/n;
                prev+=pole*(random.nextFloat()*2-1-prev);
                x[j]=prev*std::exp(-6.91f*s)*.032f*std::min(1.f,150*s);
            }
            x[0]=.33f;
            for (int i=0;i<13;++i) {
                int at=int(n*(.005f+.065f*random.nextFloat()));
                x[at]+=(i%2?-1.f:1.f)*.21f*std::exp(-20.f*at/n);
            }
        }
        return clip;
    }
    static bool isUnity(const Settings& s,const std::shared_ptr<Clip>& source) { return !source && s[0]==0; }
    Buffer construct(Settings s,std::shared_ptr<Clip> source) const {
        if(isUnity(s,source)) {
            Buffer one(1,1);
            one.setSample(0,0,1.f);
            return one;
        }
        if(s[0]>0) source=room(int(s[0])%4);
        const auto& b=source->sound;
        const int n=b.getNumSamples();
        const int first=std::clamp(int(n*(s[1]*.01f)),0,n-1);
        const int last=std::clamp(int(std::round(n*(s[2]*.01f))),first+1,n);
        const double ratio=source->sr/(sr*(s[5]*.01));
        const int len=std::clamp(int(std::round((last-first)/ratio)),1,int(12*sr));
        Buffer output(b.getNumChannels(),len);
        double maxPower=0;
        for(int ch=0;ch<b.getNumChannels();++ch) {
            double power=0;
            const float* x=b.getReadPointer(ch);
            auto* dest=output.getWritePointer(ch);
            const float rise=std::max(.00001f,len*s[3]*.01f);
            const float fall=std::max(.00001f,len*s[4]*.01f);
            for(int i=0;i<len;++i) {
                double ix=first+i*ratio;
                int a=std::min(int(ix),last-1);
                float v;
                if(ratio<=1.00001) {
                    v=tablefx::mix(x[a],x[std::min(a+1,last-1)],float(ix-a));
                } else {
                    // Integrate over the source footprint before decimation.
                    double hi=std::min(double(last),ix+ratio), sum=0;
                    for(int j=a;j<hi;++j)
                        sum+=x[j]*(std::min(hi,double(j+1))-std::max(ix,double(j)));
                    v=float(sum/ratio);
                }
                if(s[3]>0) v*=std::min(1.f,i/rise);
                if(s[4]>0) v*=std::min(1.f,(len-i-1)/fall);
                power+=double(v)*v;
                dest[s[6]>.5f?len-1-i:i]=v;
            }
            maxPower=std::max(maxPower,power);
        }
        output.applyGain(float(1/std::sqrt(std::max(1e-6,maxPower))));
        return output;
    }
    void run() override {
        while(!threadShouldExit()) {
            wait(40);
            std::shared_ptr<Clip> source;
            Settings s;
            unsigned generation;
            {
                const juce::SpinLock::ScopedLockType lock(gate);
                if(!dirty || threadShouldExit()) continue;
                dirty=false;
                s=requested;
                generation=serial;
                source=user;
            }
            const bool plain=isUnity(s,source);
            auto response=construct(s,std::move(source));
            {
                const juce::SpinLock::ScopedLockType lock(gate);
                if(generation!=serial) continue;
                std::swap(prepared,response);
                preparedUnity=plain;
                ready=true;
            }
        }
    }
    void install(Buffer&& b) {
        conv.loadImpulseResponse(std::move(b),sr,Conv::Stereo::yes,Conv::Trim::no,Conv::Normalise::no);
    }
    void update(double bpm,bool initial) {
        constexpr double divisions[]={4,6,8,12,16,24,32};
        const double seconds=synced() ? p(steps)*240.0/(std::max(1.0,bpm)*divisions[hosttext::index(p(denom),7)]) : .001*p(delay);
        oldTap=tap;
        tap=std::clamp(int(std::lround(std::clamp(seconds,0.0,16.0)*sr)),0,delayLine.getNumSamples()-2);
        if(initial) oldTap=tap;
        feedback.next(double(p(fb))*.01,initial);
        colour.next(double(p(tone))*.01,initial);
        blend.next(std::clamp(double(p(wet))*.01,0.,1.),initial);
        volume.next(std::pow(10.,double(p(trim))/20.),initial);
    }
    // Two high shelves around a fixed pivot, trimmed so that the tilt runs from
    // -20 dB to +20 dB of slope at full setting.
    void setTone(double t) {
        if(t==toneNow) return;
        toneNow=t;
        shelf[0].shelf(122.,.354,20*t,sr);
        shelf[1].shelf(4000.,.354,20*t,sr);
        toneGain=std::pow(10.,-t);
    }
    void prepare(double rate,int) override {
        stopThread(-1);
        sr=rate;
        Settings s=settings();
        std::shared_ptr<Clip> source;
        {
            const juce::SpinLock::ScopedLockType lock(gate);
            source=user;
            requested=s;
            dirty=ready=false;
        }
        unity=isUnity(s,source);
        unityMix=unity?1.f:0.f;
        install(construct(s,std::move(source)));
        conv.prepare({sr,juce::uint32(stage),2});
        conv.reset();
        chunk.setSize(2,stage);
        delayLine.setSize(2,int(sr*16)+4);
        delayLine.clear();
        for(auto& c:late) std::fill_n(c,2*stage,0.f);
        for(auto& c:dryRing) std::fill_n(c,stage,0.f);
        for(auto& c:toneState) for(auto& t:c) t={};
        pos=head=ringPos=0;
        toneNow=1e9;
        update(120,true);
        startThread();
    }
    void process(Buffer& b,juce::MidiBuffer&,double bpm) override {
        const int n=b.getNumSamples();
        if(!n) return;
        {
            const juce::SpinLock::ScopedTryLockType lock(gate);
            if(lock.isLocked()) {
                auto s=settings();
                if(requested!=s) {
                    requested=s;
                    dirty=true;
                }
                if(ready) {
                    install(std::move(prepared));
                    unity=preparedUnity;
                    ready=false;
                }
            }
        }
        update(bpm,false);
        const int length=delayLine.getNumSamples();
        constexpr int wrap=2*stage-1;
        for(int at=0;at<n;at+=stage) {
            const int count=std::min(stage,n-at);
            for(int i=0;i<count;++i) {
                const double f=double(at+i)/n;
                const float g=float(feedback.at(f));
                for(int ch=0;ch<2;++ch) {
                    auto* line=delayLine.getWritePointer(ch);
                    const float x=b.getSample(ch,at+i);
                    // late[] holds the stage output; 65 samples back closes the loop.
                    line[pos]=(std::isfinite(x)?x:0.f)+g*late[ch][(head+i-stage-1)&wrap];
                    auto read=[&](int d) { int a=pos-d; if(a<0) a+=length; return line[a]; };
                    float v=read(tap);
                    if(tap!=oldTap) v=tablefx::mix(read(oldTap),v,float(f));
                    chunk.setSample(ch,i,v);
                }
                if(++pos==length) pos=0;
            }
            const float target=unity?1.f:0.f;
            if(target==1.f && unityMix==1.f) {
                for(int ch=0;ch<2;++ch) for(int i=0;i<count;++i) late[ch][(head+i)&wrap]=chunk.getSample(ch,i);
            } else {
                float held[2][stage];
                for(int ch=0;ch<2;++ch) std::copy_n(chunk.getReadPointer(ch),count,held[ch]);
                juce::dsp::AudioBlock<float> all(chunk);
                auto block=all.getSubBlock(0,size_t(count));
                conv.process(juce::dsp::ProcessContextReplacing<float>(block));
                for(int i=0;i<count;++i) {
                    unityMix=target>unityMix?std::min(1.f,unityMix+1.f/512):std::max(0.f,unityMix-1.f/512);
                    for(int ch=0;ch<2;++ch) late[ch][(head+i)&wrap]=tablefx::mix(chunk.getSample(ch,i),held[ch][i],unityMix);
                }
            }
            for(int i=0;i<count;++i) {
                const double f=double(at+i)/n;
                if(toneNow>1e8 || (colour.moving() && (i&7)==0) || (!colour.moving() && i==0)) setTone(colour.at(f));
                const double w=blend.at(f),v=volume.at(f);
                for(int ch=0;ch<2;++ch) {
                    double y=late[ch][(head+i-stage)&wrap];
                    y=toneGain*toneState[ch][1].tick(toneState[ch][0].tick(y,shelf[0]),shelf[1]);
                    float& z=b.getWritePointer(ch)[at+i];
                    const float dry=dryRing[ch][ringPos];
                    dryRing[ch][ringPos]=std::isfinite(z)?z:0.f;
                    z=float(double(dry)+w*(v*y-double(dry)));
                }
                ringPos=(ringPos+1)&(stage-1);
            }
            head=(head+count)&wrap;
        }
    }
};
