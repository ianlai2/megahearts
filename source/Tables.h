#pragma once
// Fold (ShaperTable), Prism (FilterTable) and Imprint (Convolver).
// Every law below was measured black-box (audio in, audio out) against the
// reference devices; see Tables-QA.md for the method and the residuals.
#include "Engine.h"
#include "HostText.h"
#include "Motion.h"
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

// Transform of a real sequence of `size` points by a complex one of half the
// length, in split arrays so that the compiler can vectorise it. The spectrum
// holds bins 0..size/2. The inverse is not scaled (forward, then inverse = size * x).
class RealFft {
    int m;                                  // complex length
    std::vector<double> wr,wi,turnRe,turnIm,re,im;
    std::vector<int> rev;
    void run() {
        for(int i=0;i<m;++i) if(i<rev[size_t(i)]) { std::swap(re[size_t(i)],re[size_t(rev[size_t(i)])]); std::swap(im[size_t(i)],im[size_t(rev[size_t(i)])]); }
        for(int half=1;half<m;half<<=1) {
            const double* c=wr.data()+half; const double* s=wi.data()+half;   // twiddles of this stage, contiguous
            for(int i=0;i<m;i+=2*half) {
                double* __restrict ar=re.data()+i; double* __restrict ai=im.data()+i;
                double* __restrict br=ar+half; double* __restrict bi=ai+half;
                for(int k=0;k<half;++k) {
                    const double tr=br[k]*c[k]-bi[k]*s[k],ti=br[k]*s[k]+bi[k]*c[k];
                    br[k]=ar[k]-tr; bi[k]=ai[k]-ti;
                    ar[k]+=tr; ai[k]+=ti;
                }
            }
        }
    }
public:
    explicit RealFft(int size) : m(size/2),wr(size_t(size/2)),wi(wr),turnRe(size_t(size/4+1)),turnIm(turnRe),re(wr),im(wr),rev(size_t(size/2)) {
        for(int half=1;half<m;half<<=1) for(int k=0;k<half;++k) {
            wr[size_t(half+k)]=std::cos(dpi*k/half); wi[size_t(half+k)]=-std::sin(dpi*k/half);
        }
        for(int k=0;k<=m/2;++k) { turnRe[size_t(k)]=std::cos(dpi*k/m); turnIm[size_t(k)]=-std::sin(dpi*k/m); }
        for(int i=1,j=0;i<m;++i) {
            int bit=m>>1;
            for(;j&bit;bit>>=1) j^=bit;
            j^=bit;
            rev[size_t(i)]=j;
        }
    }
    void forward(const double* x,Z* out) {
        for(int i=0;i<m;++i) { re[size_t(i)]=x[2*i]; im[size_t(i)]=x[2*i+1]; }
        run();
        out[0]=re[0]+im[0]; out[m]=re[0]-im[0];
        for(int k=1;k<=m/2;++k) {
            const size_t a=size_t(k),b=size_t(m-k);
            const Z even(.5*(re[a]+re[b]),.5*(im[a]-im[b])),odd(.5*(im[a]+im[b]),-.5*(re[a]-re[b]));
            const Z t=odd*Z(turnRe[a],turnIm[a]);
            out[b]=std::conj(even-t);
            out[a]=even+t;
        }
    }
    void inverse(const Z* in,double* x) {
        // conj(transform(conj(z))), with z rebuilt from the even and odd halves.
        re[0]=in[0].real()+in[m].real(); im[0]=-(in[0].real()-in[m].real());
        for(int k=1;k<=m/2;++k) {
            const size_t a=size_t(k),b=size_t(m-k);
            const Z even=in[a]+std::conj(in[b]),odd=(in[a]-std::conj(in[b]))*Z(turnRe[a],-turnIm[a]);
            const Z p=even+Z(-odd.imag(),odd.real()),q=std::conj(even)+Z(odd.imag(),odd.real());
            re[a]=p.real(); im[a]=-p.imag();
            re[b]=q.real(); im[b]=-q.imag();
        }
        run();
        for(int i=0;i<m;++i) { x[2*i]=re[size_t(i)]; x[2*i+1]=-im[size_t(i)]; }
    }
};

struct Clip {
    Buffer sound;
    double sr = 48000.0;
    int bits = 0;                       // of an integer file, 0 for float
};
inline std::shared_ptr<Clip> read(juce::File file, int limit, int seconds) {
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r(formats.createReaderFor(file));
    if (!r || !r->numChannels || !(r->sampleRate >= 8000 && r->sampleRate <= 384000) || r->lengthInSamples < 1) return {};
    auto c = std::make_shared<Clip>();
    c->sr = r->sampleRate;
    c->bits = r->usesFloatingPointData ? 0 : int(r->bitsPerSample);
    const int n = int(std::min<juce::int64>(r->lengthInSamples, std::min(limit,int(seconds*c->sr))));
    c->sound.setSize(int(std::min(2u,r->numChannels)),n);
    if (!r->read(&c->sound,0,n,0,true,true)) return {};
    for (int ch=0; ch<c->sound.getNumChannels(); ++ch) {
        auto* data=c->sound.getWritePointer(ch);
        for (int i=0;i<n;++i) data[i] = std::isfinite(data[i]) ? std::clamp(data[i],-16.f,16.f) : 0.f;
    }
    return c;
}
// Loudest sample of each of 454 equal slices, over all channels and scaled to 1, for drawing.
using Overview = std::array<float,454>;
inline std::shared_ptr<const Overview> overview(const Clip& c) {
    auto o=std::make_shared<Overview>();
    o->fill(0.f);
    const juce::int64 n=c.sound.getNumSamples(), slices=juce::int64(o->size());
    float top=0.f;
    for (juce::int64 k=0;k<slices;++k) {
        const int from=int(k*n/slices), to=std::max(from+1,int((k+1)*n/slices));
        for (int ch=0;ch<c.sound.getNumChannels();++ch)
            for (int i=from;i<std::min(to,int(n));++i) (*o)[size_t(k)]=std::max((*o)[size_t(k)],std::abs(c.sound.getSample(ch,i)));
        top=std::max(top,(*o)[size_t(k)]);
    }
    if (top>0.f) for (auto& v:*o) v/=top;
    return o;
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
    // JUCE scales integers by 1/2^(bits-1). Tables use 1/(2^(bits-1)-1), so that the
    // largest integer reads 1.
    const double full=clip->bits>1&&clip->bits<32?double(1ll<<(clip->bits-1)):0.;
    const double gain=double(tableGain(file))*(full>0?full/(full-1):1.);
    auto& b=clip->sound;
    const int n=b.getNumSamples(), last=b.getNumChannels()-1;
    auto bank=std::make_shared<Bank>(size_t(std::max(1,n/N)));
    const Fft fft(N);
    for (size_t f=0;f<bank->size();++f) {
        auto& x=(*bank)[f];
        for (int j=0;j<N;++j) {
            const int ix=n<N ? j*n/N : int(f)*N+j;
            x.wave[size_t(j)]=float(gain*.5*(double(b.getSample(0,ix))+double(b.getSample(last,ix))));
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
    void shelf(bool high,double f,double q,double db,double sr) {
        const double A=std::pow(10.,db/40),w=2*dpi*f/sr,c=high?std::cos(w):-std::cos(w),s=2*std::sqrt(A)*std::sin(w)/(2*q);
        const double a0=(A+1)-(A-1)*c+s,sign=high?1.:-1.;
        b0=A*((A+1)+(A-1)*c+s)/a0; b1=-2*A*((A-1)+(A+1)*c)/a0*sign; b2=A*((A+1)+(A-1)*c-s)/a0;
        a1=2*((A-1)-(A+1)*c)/a0*sign; a2=((A+1)-(A-1)*c-s)/a0;
    }
};
// Direct form I: keeps past inputs and outputs, so it glides smoothly when the
// coefficients step.
struct Direct {
    double x1=0,x2=0,y1=0,y2=0;
    double tick(double x,const Section& c) {
        const double y=c.b0*x+c.b1*x1+c.b2*x2-c.a1*y1-c.a2*y2;
        x2=x1; x1=x; y2=y1; y1=y;
        return y;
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

// One control in motion (see Motion.h): its normalised value moves linearly
// across the host block; value(), in plain units, is exact at rest.
struct Glide {
    const Engine* owner=nullptr;
    int key=0;
    pw::Motion motion,kept;
    // A new instance starts at the default: a control that was set before the first
    // block moves there across that block, as on the references.
    void bind(const Engine& e,int k) { owner=&e; key=k; motion.jump(norm(e.controls[size_t(k)].initial)); }
    float norm(float v) const {
        const auto& c=owner->controls[size_t(key)];
        return c.toNorm ? c.toNorm(v) : c.hi>c.lo ? (v-c.lo)/(c.hi-c.lo) : 0.f;
    }
    // The host's own 0..1 value where the engine keeps it (Engine::n); otherwise worked
    // out from the plain value, which can miss the last bit.
    template<class E> static auto original(const E& e,int k,int) -> decltype(e.n(k)) { return e.n(k); }
    template<class E> static float original(const E& e,int k,long) {
        const auto& c=e.controls[size_t(k)];
        return c.toNorm||c.hi<=c.lo ? Glide{&e,k}.norm(e.p(k)) : float((double(e.p(k))-double(c.lo))/(double(c.hi)-double(c.lo)));
    }
    float norm() const { return original(*owner,key,0); }
    double plain(float t) const {
        const auto& c=owner->controls[size_t(key)];
        return c.fromNorm ? double(c.fromNorm(t)) : c.lo+double(c.hi-c.lo)*double(t);
    }
    // The value at the end of the last block.
    double held() const { return motion.to==norm() ? double(owner->p(key)) : plain(motion.to); }
    void block(bool initial=false) { if(initial) motion.jump(norm()); else motion.block(norm()); }
    bool moving() const { return motion.moving(); }
    // Value after `sample` of the `total` samples of this block.
    double value(int sample,int total) const {
        if(!moving() || sample>=total) return double(owner->p(key));
        return plain(motion.at(sample,total));
    }
    // The same from the host's 0..1 value, without the rounding of the stored one.
    float turn(int sample,int total) const { return moving() && sample<total ? float(motion.at(sample,total)) : norm(); }
    double fine(int sample,int total) const {
        const double t=turn(sample,total);
        const auto& c=owner->controls[size_t(key)];
        return double(c.lo)+(double(c.hi)-double(c.lo))*t;
    }
};
// A coefficient inside one segment: linear from the last segment's end.
struct Line {
    double a=0,b=0,d=0;
    void to(double target,int length,bool snap) { a=snap?target:b; b=target; d=(b-a)/length; }
    double at(double i) const { return d==0?b:a+d*i; }
    bool moving() const { return d!=0; }
};
// Crossfade from one discrete target to the next: smoothstep of fixed length.
// A new one may start only on a segment border after the last one has ended.
struct Crossfade {
    double pos=0,length=1;
    bool on=false;
    void start() { pos=0; on=true; }
    bool finished() const { return on && pos>=length; }
    double at(double i) const { const double t=std::min(1.,(pos+i)/length); return t*t*(3-2*t); }
};
inline double decibels(double db) { return std::abs(db)<1e-5?1.:std::pow(10.,db/20.); }
}

struct ShaperTable final : tablefx::Tables {
    int drive,frame,bypass,dc,wet,edge,bias,smooth,phase,trim;
    // Two-path polyphase IIR half-band for 2x up and down: an elliptic design with
    // seven all-pass sections and a transition width of 0.05 (the textbook design
    // equations give these values to within 6e-7). Single precision throughout: the
    // rounding of the filter is audible in a null test.
    static constexpr int allpasses=7;
    static constexpr float coef[allpasses]{.0457281f,.168088f,.332501f,.504486f,.663202f,.803781f,.933856f};
    struct Path { float x[allpasses]{},y[allpasses]{}; };
    struct Channel {
        Path up,down;
        float odd=0; double previous=0;        // delayed odd sample, previous table position
        tablefx::State high;
    } channel[2];
    bool asleep=false;
    tablefx::State gateFilter;          // both channels share the silence gate
    tablefx::Section low20,high30;
    enum { Gain,Offset,Turn,Width,Wet,Level,lines };
    tablefx::Glide glide[lines];
    tablefx::Line line[lines];
    bool snap=true,blocking=true;       // blocking: the DC filter was on in the last block
    // The frame is a staircase: cell k holds sample k over [k, k+1), repeated with
    // period N. once() and twice() are its exact first and second integrals.
    // Around it sits the loop: positions are clamped (Hold) or reflected (Mirror)
    // at 0 and N before the phase offset is added.
    // Hold clamps at the start of the last cell, which matters once a phase is added.
    static constexpr double span=tablefx::N,top=tablefx::N-1;
    struct Curve {
        std::array<double,tablefx::N> f{};
        std::array<double,tablefx::N+1> sum{},area{};
        std::array<double,tablefx::N+1> slope{},store{};   // the same sums with the mean of the first one removed
        double ph=0,base=0,base2=0,one=0,two=0,first=0,last=0,held=0,held2=0;
        int mode=0;
        void set(const tablefx::Frame& frame) {
            for(int i=0;i<tablefx::N;++i) {
                const size_t k=size_t(i);
                f[k]=frame.wave[k];
                sum[k+1]=sum[k]+f[k];
                area[k+1]=area[k]+sum[k]+.5*f[k];
            }
            double mean=0;
            for(int i=0;i<tablefx::N;++i) mean+=sum[size_t(i)];
            mean/=tablefx::N;
            slope[0]=-mean; store[0]=0;
            for(int i=0;i<tablefx::N;++i) {
                const size_t k=size_t(i);
                slope[k+1]=slope[k]+f[k];
                store[k+1]=store[k]+(slope[k]+.5*f[k]);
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
            first=value(ph); last=value(top+ph);
            held=once(top+ph)-base;
            held2=twice(top+ph)-base2-top*base;
        }
        // First integral of the looped curve.
        double A(double j) const {
            if(mode==2) return once(j+ph);
            if(mode==0) return j<0 ? j*first : j>top ? held+(j-top)*last : once(j+ph)-base;
            const double q=std::floor(j/(2*span));
            j-=2*span*q;
            return 2*one*q+(j<=span ? once(j+ph)-base : 2*one-(once(2*span-j+ph)-base));
        }
        double inner(double j) const { return twice(j+ph)-base2-j*base; }
        // Second integral of the looped curve.
        double B(double j) const {
            if(mode==2) return twice(j+ph);
            if(mode==0) return j<0 ? .5*j*j*first : j>top ? held2+(j-top)*(held+.5*(j-top)*last) : inner(j);
            const double q=std::floor(j/(2*span));
            j-=2*span*q;
            return 2*one*(q*span+q*(q-1)*span+q*j)+(j<=span ? inner(j) : 2*one*(j-span)+inner(2*span-j));
        }
        // Mean of A over a short interval. A is linear between cell and loop edges,
        // so splitting there is exact and avoids the cancellation of B.
        double mean(double lo,double hi) const {
            double cut[4]{std::floor(hi+ph)-ph,mode==0&&hi>=top?top:std::floor(hi/span)*span,hi,hi};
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
        // Second integral at one point, as the stored value of its cell and the small part inside
        // the cell. The reference adds the two kinds separately, so their rounding differs.
        struct Corner { double big,small; };
        Corner cellAt(double v) const {
            const double whole=std::floor(v),q=std::floor(whole/span),u=v-whole;
            const size_t k=size_t(std::clamp(int(whole-q*span),0,tablefx::N-1));
            double more=0;
            if(q!=0) {   // zero for a frame without a mean value
                const double turn=slope[tablefx::N]-slope[0],at=double(k)+u;
                more=.5*q*(q-1)*span*turn+q*(store[tablefx::N]+turn*at);
            }
            return {store[k],u*(slope[k]+.5*u*f[k])+more};
        }
        double slopeAt(double v) const {
            const double whole=std::floor(v),q=std::floor(whole/span);
            const size_t k=size_t(std::clamp(int(whole-q*span),0,tablefx::N-1));
            const double at=slope[k]+(v-whole)*f[k];
            return q!=0 ? at+q*(slope[tablefx::N]-slope[0]) : at;
        }
        Corner corner(double j) const {
            if(mode==2) return cellAt(j+ph);
            if(mode==0) {
                if(j<0) { auto c=cellAt(ph); c.small+=j*(slopeAt(ph)+.5*j*first); return c; }
                if(j>top) { const double t=j-top; auto c=cellAt(top+ph); c.small+=t*(slopeAt(top+ph)+.5*t*last); return c; }
                return cellAt(j+ph);
            }
            return {B(j),0};
        }
        // The same, averaged over the path from the previous position: antialiasing.
        // Measured on the reference: a step below 1e-5 cells is replaced by the step from the
        // middle of the two positions to 1e-5 cells above it. The order of the additions matters.
        double moved(double a,double b,double width) const {
            static constexpr double least=1e-5;
            const double h=.5*width;
            double lo=std::min(a,b),hi=std::max(a,b),d=hi-lo;
            if(mode==1) {
                if(d<1e-9) return still(.5*(a+b),width);
                if(d<.25) return (mean(lo+h,hi+h)-mean(lo-h,hi-h))/width;
                return (B(hi+h)-B(lo+h)-B(hi-h)+B(lo-h))/(d*width);
            }
            if(d<least) {
                const double middle=.5*(a+b);
                const bool outside=mode==0&&(middle-h>top||middle+h<0);   // on the straight lines there: centred
                hi=middle+(outside?.5*least:least);
                lo=outside?middle-.5*least:middle;
                d=least;
            }
            const Corner hh=corner(hi+h),lh=corner(lo+h),hl=corner(hi-h),ll=corner(lo-h);
            const double small=(hh.small+ll.small)-(lh.small+hl.small);
            if(mode==2) {   // Repeat adds the stored values in the order now, before
                return a>=b ? (((hh.big+ll.big)-lh.big)-hl.big+small)/(d*width)
                            : (((lh.big+hl.big)-hh.big)-ll.big-small)/(-d*width);
            }
            return (((hh.big-(lh.big+hl.big))+ll.big)+small)/(d*width);
        }
    } curve[2];
    int front=0;                        // curve[front] is playing, the other one fades in
    tablefx::Crossfade fade;
    const tablefx::Frame* shown=nullptr;
    pw::Motion scan;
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
        const int keys[lines]{drive,bias,phase,smooth,wet,trim};
        for(int k=0;k<lines;++k) glide[k].bind(*this,keys[k]);
        scan.jump(0.f);
    }
    std::atomic<bool> loaded{false};
    void stateLoaded() override { loaded=true; }
    int loopMode() const { return hosttext::index(p(edge),3); }
    int latency() const override { return 3; }
    static float allpass(Path& s,float v,int first) {
        for(int i=first;i<allpasses;i+=2) {
            const float y=(v-s.y[i])*coef[i]+s.x[i];
            s.x[i]=v; s.y[i]=y; v=y;
        }
        return v;
    }
    // A loaded state takes effect at once, without motion. Returns true then.
    bool controlBlock() {
        const bool initial=loaded.exchange(false);
        for(auto& g:glide) g.block(initial);
        const float f=std::clamp((p(frame)-1)/255.f,0.f,1.f);
        if(initial) scan.jump(f); else scan.block(f);
        return initial;
    }
    // Drive, 0.5 to 10, is a straight line between logarithms in single precision.
    static double driveGain(float t) {
        static const float low=float(std::log(.5)),high=float(std::log(10.));
        const float line=low+(high-low)*t;
        return double(float(std::exp(double(line))));
    }
    // Smooth, one cell to 20 % of the table, follows the same law.
    static double cellsWide(float t) {
        static const float low=float(std::log(1./tablefx::N)),high=float(std::log(.2));
        const float line=low+(high-low)*t;
        return double(float(std::exp(double(line))))*tablefx::N;
    }
    // Coefficients at the end of the segment that stops after `end` of n samples.
    void aim(int end,int n,int length) {
        const double v[lines]{driveGain(glide[Gain].turn(end,n)),glide[Offset].fine(end,n)*.01,
            glide[Turn].fine(end,n)/360.*tablefx::N,cellsWide(glide[Width].turn(end,n)),
            std::clamp(glide[Wet].fine(end,n)*.01,0.,1.),tablefx::decibels(glide[Level].value(end,n))};
        for(int k=0;k<lines;++k) line[k].to(v[k],length,snap);
        snap=false;
    }
    // Input -1..1 spans the centres of the first and the last cell.
    static double cell(double v) { return v*(.5*(tablefx::N-1))+.5*tablefx::N; }
    const tablefx::Frame& picked(float where) const {
        const auto& bank=select();
        const double f=double(where)*double(bank.size()-1);
        return bank[std::min(size_t(std::floor(f+.5)),bank.size()-1)];
    }
    void prepare(double rate,int) override {
        pull();
        low20.pass(false,20.,2*rate);
        high30.pass(true,30.,2*rate);
        fade.length=.03*rate;
        if(loaded) controlBlock();
        shown=&picked(scan.to);
        front=0;
        curve[0].set(*shown);
        reset();
    }
    // Clears the audio state only: the controls keep their motion (see Engine::reset).
    bool reset() override {
        for(auto& c:channel) c=Channel{};
        gateFilter={}; asleep=false; fresh=true;
        snap=true;
        blocking=p(dc)>=.5f;
        if(fade.on) { front=1-front; fade.on=false; }
        return true;
    }
    void bypassedBlock() override { controlBlock(); }
    bool fresh=true;                    // no previous table position yet
    void process(juce::AudioBuffer<float>& audio,juce::MidiBuffer&,double) override {
        const int n=audio.getNumSamples();
        if(!n) return;
        if(pull()) shown=nullptr;       // a new bank may reuse the old address
        if(controlBlock()) { snap=true; fade.on=false; }
        const int mode=loopMode();
        const bool dcOn=p(dc)>=.5f;
        if(dcOn && !blocking) for(auto& c:channel) c.high={};
        blocking=dcOn;
        // The controls move across the host's whole block, also when only its first
        // segment is asked for because Bypass switched on (Engine::hostBlock).
        const int whole=std::max(n,hostBlock);
        pw::segments(n,[&](int at,int count) {
            if(snap) {                      // a fresh start: the first segment's frame, unfaded
                const auto* first=&picked(scan.at(at+count,whole));
                if(first!=shown) { shown=first; curve[front].set(*first); }
            }
            aim(at+count,whole,count);
            if(fade.finished()) { front=1-front; fade.on=false; }
            if(!fade.on) {
                const auto* wanted=&picked(scan.at(at+count,whole));
                if(wanted!=shown) { curve[1-front].set(*wanted); shown=wanted; fade.start(); }
            }
            render(audio,at,count,mode,dcOn);
            if(fade.on) fade.pos+=count;
        });
    }
    void render(juce::AudioBuffer<float>& audio,int at,int count,int mode,bool dcOn) {
        using tablefx::Line;
        const Line &gain=line[Gain],&offset=line[Offset],&turn=line[Turn],&width=line[Width],&wetness=line[Wet],&level=line[Level];
        auto& now=curve[front];
        auto& next=curve[1-front];
        const bool fading=fade.on,moving=offset.moving()||turn.moving()||width.moving();
        now.loop(mode,turn.b);
        if(fading) next.loop(mode,turn.b);
        // The level at rest: the same path as a sound that stands still at the Bias position.
        auto rest=[](const Curve& c,double off,double w) { const double j=cell(double(float(off))); return c.moved(j,j,w); };
        double f0=rest(now,offset.b,width.b),g0=fading?rest(next,offset.b,width.b):0;
        if(fresh) { for(auto& c:channel) c.previous=cell(offset.a); fresh=false; }
        const float* left=audio.getReadPointer(0,at);
        const float* right=audio.getReadPointer(1,at);
        // Asleep (see pw::TailSleep): exact zeros and frozen state, until the
        // first non-zero sample.
        int onset=0;
        if(asleep) {
            while(onset<count && left[onset]==0.f && right[onset]==0.f) ++onset;
            if(onset==count) return;
            asleep=false;
        }
        // The silence gate is open for every segment with an audible sample.
        const float loudest=pw::TailSleep::peak(audio,at,count);
        const double open=loudest>pw::TailSleep::floor?1.:0.;
        for(int i=onset;i<count;++i) {
            float in[2][2];
            for(int ch=0;ch<2;++ch) {
                const float x=audio.getSample(ch,at+i);
                const float v=std::isfinite(x)?std::clamp(x,-1e4f,1e4f):0.f;
                in[ch][0]=allpass(channel[ch].up,v,0);
                in[ch][1]=allpass(channel[ch].up,v,1);
            }
            float out[2][2];
            for(int half=0;half<2;++half) {
                const double pos=i+.5*half;
                const double off=offset.at(pos),w=width.at(pos);
                const float g=float(gain.at(pos)),shift=float(off),m=float(wetness.at(pos));
                const float dry=1-m;
                const double volume=level.at(pos),turned=fading?fade.at(pos+.5):0.;
                if(moving) {
                    if(turn.moving()) {
                        now.loop(mode,turn.at(pos));
                        if(fading) next.loop(mode,turn.at(pos));
                    }
                    f0=rest(now,off,w);
                    if(fading) g0=rest(next,off,w);
                }
                const double base=f0+turned*(g0-f0);
                const double steady=gateFilter.tick(open,low20);
                for(int ch=0;ch<2;++ch) {
                    auto& c=channel[ch];
                    const float u=in[ch][half],point=u*g+shift;   // single precision, like the filter
                    const double j=cell(double(point));
                    double v=now.moved(j,c.previous,w);
                    if(fading) v+=turned*(next.moved(j,c.previous,w)-v);
                    c.previous=j;
                    const float wetted=float(volume*(v-base+base*steady));
                    const float sum=m<1.f?dry*u+m*wetted:wetted;
                    out[ch][half]=dcOn?float(c.high.tick(double(sum),high30)):sum;
                }
            }
            for(int ch=0;ch<2;++ch) {
                auto& c=channel[ch];
                const float y=(allpass(c.down,out[ch][0],0)+allpass(c.down,c.odd,1))*.5f;
                c.odd=out[ch][1];
                audio.setSample(ch,at+i,y);
            }
        }
        // One quiet segment, in and out, is enough to fall asleep.
        asleep=open==0 && pw::TailSleep::peak(audio,at,count)<pw::TailSleep::floor;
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
    Fft small{P};
    RealFft large{P*cycles};
    std::vector<Z> a=std::vector<Z>(size_t(P)), bins=std::vector<Z>(size_t(P*cycles/2+1));
    std::vector<double> b=std::vector<double>(size_t(P*cycles));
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
            std::fill(b.begin(),b.end(),0.);
            for(int i=0;i<P;++i) {
                const double w=hann(double(i)/P)/P;
                b[size_t(i)]=a[size_t(i)].real()*w;
                if(i) b[size_t(M-i)]=a[size_t(P-i)].real()*w;
            }
            large.forward(b.data(),bins.data());
            const double floor=std::max(1e-30,5.0118723e-9*std::sqrt(total));
            for(auto& v:bins) v=.5*std::log(std::max(std::norm(v),floor*floor));
            large.inverse(bins.data(),b.data());
            b[0]/=M; b[size_t(M/2)]/=M;
            for(int i=1;i<M/2;++i) b[size_t(i)]*=2./M;
            std::fill(b.begin()+M/2+1,b.end(),0.);
            large.forward(b.data(),bins.data());
            for(auto& v:bins) v=std::exp(v);
            large.inverse(bins.data(),b.data());
            for(int i=0;i<M;++i) {
                double v=b[size_t(i)]*2./M;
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
    // Block size of the control clock: 256 up to 48 kHz, doubling with the rate
    // (measured: 256 at 44.1 and 48, 512 at 88.2 and 96, 1024 at 192 kHz).
    static int grid(double sr) { int g=256; while(g<256*sr/48000.) g*=2; return g; }
    // Half the kernel length (measured: 1882, 2048, 3764, 4096, 7527 samples from 44.1 to 176.4 kHz).
    static int half(double sr) { return int(std::ceil(sr*N/48000.-1e-6)); }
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
    static constexpr int hop=Kernel::hop,bins=Kernel::bins;
    // Every `grid` samples since the last reset the controls are read and, if they
    // changed, a kernel is designed. It fades in over the `grid` samples that start
    // `lead` = 2*grid samples after the reading (see Designer::grid).
    int grid=256,lead=512;
    int bypass,frame,cutoff,resonance,wet,mode,trim;
    juce::dsp::FFT fft{8};
    // One kernel plays (now), one may be fading in (next), the others are on order.
    enum { Free,Ordered,Ready };
    struct Slot {
        Kernel kernel;
        tablefx::Design design;
        juce::int64 due=0;
        unsigned serial=0;
        std::atomic<int> state{Free};
    } slot[6];
    int now=0,next=-1,faded=0;
    int order[6]{},ordered=0;           // slots on order, oldest first (audio thread)
    juce::int64 clock=0;
    unsigned serial=0;
    tablefx::Designer designer;         // worker thread, or prepare() while that is stopped
    tablefx::Design asked;
    struct Voice {
        std::vector<float> past;            // input history for the head and the dry delay
        std::vector<C> spectra;             // ring of input spectra
        std::array<float,hop> tail[2]{};
        std::array<float,2*hop> frame{};
    } voice[2];
    int write=0,fill=0,ring=0,slots=1,mask=0;
    double sr=48000;
    tablefx::Glide scan,pitch,peak,blend,volume;
    tablefx::Line amount,level;
    bool snap=true;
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
        scan.bind(*this,frame); pitch.bind(*this,cutoff); peak.bind(*this,resonance);
        blend.bind(*this,wet); volume.bind(*this,trim);
    }
    std::atomic<bool> loaded{false};
    void stateLoaded() override { loaded=true; }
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
    // The design for the control values after `sample` of the n samples of this block.
    tablefx::Design desired(int sample=1,int n=1) const {
        tablefx::Design d;
        d.frame=float(scan.value(sample,n)); d.cutoff=float(pitch.value(sample,n)); d.resonance=float(peak.value(sample,n));
        return complete(d);
    }
    tablefx::Design complete(tablefx::Design d) const {
        d.mode=phaseMode(); d.table=int(p(table));
        d.bank=&select(); d.owner=external;
        return d;
    }
    // A loaded state takes effect without motion.
    void controlBlock() {
        const bool initial=loaded.exchange(false);
        if(initial) snap=true;
        for(auto* g:{&scan,&pitch,&peak,&blend,&volume}) g->block(initial);
    }
    void prepare(double rate,int maxBlock) override {
        stopThread(-1);
        sr=rate;
        grid=tablefx::Designer::grid(sr);
        lead=2*grid;
        pull();
        if(loaded) controlBlock();
        // The first reading, if the first block is a full one.
        for(auto* g:{&scan,&pitch,&peak}) { g->kept=g->motion; g->block(); }
        asked=desired(pw::segmentStart(1,std::max(1,maxBlock)),std::max(1,maxBlock));
        for(auto* g:{&scan,&pitch,&peak}) g->motion=g->kept;
        now=0; next=-1; ordered=0;
        designer.build(asked,sr,slot[0].kernel);
        // Size every kernel now: nothing allocates on the audio thread later.
        for(auto& k:slot) { if(&k!=slot) k.kernel=slot[0].kernel; k.state=Free; }
        slots=slot[0].kernel.count;
        const int need=tablefx::Designer::half(sr)+2*hop;
        int size=1;
        while(size<need) size<<=1;
        mask=size-1;
        for(auto& v:voice) {
            v.past.resize(size_t(size+hop));
            v.spectra.resize(size_t(slots*bins));
        }
        clear();
        startThread();
    }
    void clear() {
        for(auto& v:voice) {
            std::fill(v.past.begin(),v.past.end(),0.f);
            std::fill(v.spectra.begin(),v.spectra.end(),C{});
            for(auto& t:v.tail) t.fill(0.f);
            v.frame.fill(0.f);
        }
        write=fill=ring=0;
        clock=0;
        snap=true;
    }
    // Clears the audio state only. The kernel for the settled controls is taken at
    // once if the worker has it (see bypassedBlock), else it fades in when ready.
    bool reset() override {
        clear();
        place(desired());
        adopt();
        return true;
    }
    // Plays the newest ordered kernel at once, without a fade. Live, one that is not
    // ready yet fades in later.
    void adopt() {
        if(next>=0) { slot[now].state=Free; now=next; next=-1; }
        while(ordered>0 && (waits() ? await(order[0]) : slot[order[0]].state.load(std::memory_order_acquire)==Ready)) {
            slot[now].state=Free;
            now=take(0);
        }
        for(int i=0;i<ordered;++i) slot[order[i]].due=0;
    }
    void bypassedBlock() override {
        controlBlock();
        place(desired());
        // Keep only the newest finished kernel, so that the queue never fills up.
        while(ordered>1 && slot[order[0]].state.load(std::memory_order_acquire)==Ready) slot[take(0)].state=Free;
    }
    void run() override {
        while(!threadShouldExit()) {
            wait(20);
            for(;;) {
                Slot* job=nullptr;          // the oldest order
                for(auto& k:slot) if(k.state.load(std::memory_order_acquire)==Ordered && (!job || k.serial<job->serial)) job=&k;
                if(!job || threadShouldExit()) break;
                designer.build(job->design,sr,job->kernel);
                job->design.owner.reset();   // designer.built keeps the bank alive and frees it on this thread
                job->state.store(Ready,std::memory_order_release);
            }
        }
    }
    // An offline render waits for the worker, so that it is exact; live audio never does.
    bool waits() const { return offline; }
    bool await(int k) {
        while(slot[k].state.load(std::memory_order_acquire)!=Ready) { notify(); juce::Thread::yield(); }
        return true;
    }
    int take(int i) {
        const int k=order[i];
        for(--ordered;i<ordered;++i) order[i]=order[i+1];
        return k;
    }
    // Orders a kernel if the design changed. Skipped while every slot is busy; the
    // next reading tries again.
    void place(const tablefx::Design& d) {
        if(d==asked) return;
        int k=-1;
        for(int i=0;i<int(std::size(slot));++i) if(i!=now && i!=next && slot[i].state.load(std::memory_order_acquire)==Free) k=i;
        if(k<0) return;
        asked=d;
        slot[k].design=d;
        slot[k].due=clock+lead;
        slot[k].serial=++serial;
        order[ordered++]=k;
        slot[k].state.store(Ordered,std::memory_order_release);
        notify();
    }
    // Called on the grid, before the sample at `clock`.
    void refresh(const tablefx::Design& d) {
        if(next>=0) {                       // the last fade has ended
            slot[now].state=Free;
            now=next; next=-1;
            for(auto& v:voice) v.tail[0]=v.tail[1];
        }
        place(d);
        // Live, a late kernel starts on the next grid point, and one that was
        // overtaken by a newer finished one is dropped.
        while(ordered>0 && slot[order[0]].due<=clock) {
            if(waits()) await(order[0]);
            if(slot[order[0]].state.load(std::memory_order_acquire)!=Ready) break;
            if(next>=0) slot[next].state=Free;
            next=take(0);
        }
        faded=0;
        if(next>=0) for(int ch=0;ch<2;++ch) tail(ch,next,1);
    }
    void tail(int ch,int which,int output) {
        auto& v=voice[ch];
        const auto& k=slot[which].kernel;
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
        std::copy_n(y.data()+hop,hop,v.tail[output].data());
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
        for(int ch=0;ch<2;++ch) {
            tail(ch,now,0);
            if(next>=0) tail(ch,next,1);
        }
    }
    float convolve(const Voice& v,const Kernel& k,int output) const {
        const float* x=v.past.data()+write;     // oldest of the last `hop` inputs
        const float* h=k.head.data();
        float s[8]{};
        for(int i=0;i<hop;i+=8) for(int j=0;j<8;++j) s[j]+=h[i+j]*x[i+j];
        return ((s[0]+s[4])+(s[1]+s[5]))+((s[2]+s[6])+(s[3]+s[7]))+v.tail[output][size_t(fill)];
    }
    void process(juce::AudioBuffer<float>& audio,juce::MidiBuffer&,double) override {
        const int n=audio.getNumSamples();
        if(!n) return;
        pull();
        controlBlock();
        const int whole=std::max(n,hostBlock);     // see ShaperTable::process
        pw::segments(n,[&](int at,int count) {
            amount.to(std::clamp(blend.value(at+count,whole)*.01,0.,1.),count,snap);
            level.to(tablefx::decibels(volume.value(at+count,whole)),count,snap);
            snap=false;
            for(int i=0;i<count;++i) {
                if(clock%grid==0) {
                    const auto d=desired(at+count,whole);
                    if(clock==0) { place(d); adopt(); }      // a fresh start: the first reading plays at once
                    else refresh(d);
                }
                tick(audio,at+i,float(amount.at(i)),float(level.at(i)));
            }
        });
    }
    void tick(juce::AudioBuffer<float>& audio,int i,float f,float g) {
        const float turn=next>=0?float(faded)/float(grid):0.f;
        const Kernel& a=slot[now].kernel;
        const Kernel& b=slot[next>=0?next:now].kernel;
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
            float y=convolve(v,a,0);
            float dry=v.past[size_t((newest-a.delay)&mask)];
            if(next>=0) {
                y+=turn*(convolve(v,b,1)-y);
                dry+=turn*(v.past[size_t((newest-b.delay)&mask)]-dry);
            }
            z=f>=1?g*y:dry+f*(g*y-dry);
        }
        write=(write+1)&mask;
        ++faded;
        ++clock;
        if(++fill==hop) { fill=0; finishHop(); }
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
    std::shared_ptr<const tablefx::Overview> userShape;
    juce::SpinLock gate;
    Settings requested{};
    bool dirty=false,ready=false;
    bool unity=true,preparedUnity=true;     // unity: no impulse loaded, the stage is a pure delay
    unsigned serial=0;
    Buffer prepared, delayLine, chunk;
    float late[2][2*stage]{},dryRing[2][stage]{};
    tablefx::Section shelf[2];
    tablefx::Direct toneState[2][2];
    double toneNow=1e9;
    int pos=0,head=0,ringPos=0;
    int tap=0,oldTap=0;
    tablefx::Crossfade move;                // between two delay taps
    int filled=0;                           // valid samples in delayLine since reset
    float unityMix=1;
    double sr=48000.0;
    tablefx::Glide time,feedback,colour,blend,volume;
    tablefx::Line loopGain,amount,level;
    bool snap=true;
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
        time.bind(*this,delay); feedback.bind(*this,fb); colour.bind(*this,tone);
        blend.bind(*this,wet); volume.bind(*this,trim);
    }
    std::atomic<bool> loaded{false};
    void stateLoaded() override { loaded=true; }
    ~Convolver() override { stopThread(-1); }
    int latency() const override { return stage; }
    bool synced() const { return hosttext::index(p(sync),2)==1; }
    void loadFile(juce::File file) override {
        std::shared_ptr<Clip> next;
        std::shared_ptr<const tablefx::Overview> shape;
        if(file!=juce::File{}) {
            next=tablefx::read(file,384000*12,12);
            if(!next) return;
            shape=tablefx::overview(*next);
        }
        const juce::SpinLock::ScopedLockType lock(gate);
        user.swap(next);
        userShape.swap(shape);
        dirty=true;
        ready=false;
        ++serial;
    }
    // Message thread only. Outline of the selected source; null for the unity impulse.
    std::shared_ptr<const tablefx::Overview> outline() const {
        if(const int k=int(p(model));k>0) {
            static std::array<std::shared_ptr<const tablefx::Overview>,4> rooms;
            auto& o=rooms[size_t(k%4)];
            if(!o) o=tablefx::overview(*room(k%4));
            return o;
        }
        const juce::SpinLock::ScopedLockType lock(gate);
        return userShape;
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
    // A loaded state takes effect without motion. Returns true then.
    bool controlBlock() {
        const bool initial=loaded.exchange(false);
        for(auto* g:{&time,&feedback,&colour,&blend,&volume}) g->block(initial);
        return initial;
    }
    double tapSeconds=0;                    // of the tap in use or fading in
    int samples(double seconds) const { return std::clamp(int(std::lround(std::clamp(seconds,0.0,16.0)*sr)),0,delayLine.getNumSamples()-2); }
    double secondsAt(double bpm,int sample,int n) const {
        constexpr double divisions[]={4,6,8,12,16,24,32};
        return synced() ? p(steps)*240.0/(std::max(1.0,bpm)*divisions[hosttext::index(p(denom),7)]) : .001*time.value(sample,n);
    }
    // Coefficients at the end of the segment that stops after `end` of n samples.
    void aim(int end,int n,int length) {
        loopGain.to(feedback.fine(end,n)*.01,length,snap);
        amount.to(std::clamp(blend.fine(end,n)*.01,0.,1.),length,snap);
        level.to(tablefx::decibels(volume.value(end,n)),length,snap);
        setTone(colour.fine(end,n)*.01);    // steps at the segment border
        snap=false;
    }
    // A low and a high shelf with opposite gains, up to 20 dB each.
    void setTone(double t) {
        if(t==toneNow) return;
        toneNow=t;
        const float db=20.f*float(t);
        shelf[0].shelf(false,122.,double(.354f),-double(db),sr);
        shelf[1].shelf(true,4000.,double(.354f),double(db),sr);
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
        move.length=.05*sr;
        toneNow=1e9;
        tap=oldTap=samples(tapSeconds);
        clear();
        startThread();
    }
    void clear() {
        for(auto& c:late) std::fill_n(c,2*stage,0.f);
        for(auto& c:dryRing) std::fill_n(c,stage,0.f);
        for(auto& c:toneState) for(auto& t:c) t={};
        pos=head=ringPos=filled=0;
        move.on=false;
        snap=true;
    }
    // Clears the audio state only: the controls keep their motion (see Engine::reset).
    bool reset() override {
        conv.reset();
        if(!synced()) tapSeconds=.001*time.held();
        tap=oldTap=samples(tapSeconds);
        clear();
        return true;
    }
    void bypassedBlock() override { controlBlock(); }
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
        if(controlBlock()) { snap=true; move.on=false; }
        const int whole=std::max(n,hostBlock);     // see ShaperTable::process
        pw::segments(n,[&](int at,int count) {
            const bool first=snap;          // a fresh start: the first segment's delay, unfaded
            aim(at+count,whole,count);
            if(move.finished()) move.on=false;
            if(!move.on) {
                const double seconds=secondsAt(bpm,at+count,whole);
                const int wanted=samples(seconds);
                tapSeconds=seconds;
                if(first) tap=oldTap=wanted;
                if(wanted!=tap) { oldTap=tap; tap=wanted; move.start(); }
            }
            render(b,at,count);
            if(move.on) move.pos+=count;
        });
    }
    void render(Buffer& b,int at,int count) {
        const int length=delayLine.getNumSamples();
        constexpr int wrap=2*stage-1;
        for(int i=0;i<count;++i) {
            const float g=float(loopGain.at(i+1));
            if(filled<length) ++filled;
            for(int ch=0;ch<2;++ch) {
                auto* line=delayLine.getWritePointer(ch);
                const float x=b.getSample(ch,at+i);
                // late[] holds the stage output; 65 samples back closes the loop.
                line[pos]=(std::isfinite(x)?x:0.f)+g*late[ch][(head+i-stage-1)&wrap];
                auto read=[&](int d) { if(d>=filled) return 0.f; int a=pos-d; if(a<0) a+=length; return line[a]; };
                float v=read(tap);
                if(move.on) v=tablefx::mix(read(oldTap),v,float(move.at(i+1)));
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
            const double w=amount.at(i),v=level.at(i);
            for(int ch=0;ch<2;++ch) {
                double y=late[ch][(head+i-stage)&wrap];
                y=float(toneState[ch][0].tick(y,shelf[0]));       // single precision between the stages
                y=float(toneState[ch][1].tick(y,shelf[1]));
                float& z=b.getWritePointer(ch)[at+i];
                const float dry=dryRing[ch][ringPos];
                dryRing[ch][ringPos]=std::isfinite(z)?z:0.f;
                z=float(double(dry)+w*(v*y-double(dry)));
            }
            ringPos=(ringPos+1)&(stage-1);
        }
        head=(head+count)&wrap;
    }
};
