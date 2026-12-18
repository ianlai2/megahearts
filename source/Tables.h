#pragma once
#include "Engine.h"
#include <juce_dsp/juce_dsp.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <complex>
#include <array>
#include <algorithm>
#include <cmath>
#include <memory>
#include <atomic>
#include <cstring>

namespace tablefx {
using Buffer = juce::AudioBuffer<float>;
using C = std::complex<float>;
constexpr int N = 2048;
constexpr float pi = juce::MathConstants<float>::pi;
inline float mix(float a, float b, float f) { return a + f*(b-a); }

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

// Frame data is immutable once the audio thread has accepted it.
struct Frame {
    std::array<float,N> wave{};
    std::array<float,N+1> integral{};
    std::array<C,N/2+1> bins{};
    void finish(juce::dsp::FFT& fft) {
        std::array<C,N> a,b;
        for (int i=0;i<N;++i) {
            integral[i+1] = integral[i]+wave[i];
            a[i] = wave[i];
        }
        fft.perform(a.data(),b.data(),false);
        float peak = 0.00001f;
        for(int i=1;i<=N/2;++i) peak=std::max(peak,std::abs(b[i]));
        for(int i=1;i<=N/2;++i) bins[i]=b[i]/peak;
        bins[0]=bins[1];
    }
    float point(float x) const {
        const int k=int(x);
        return mix(wave[k],wave[std::min(k+1,N-1)],x-k);
    }
    float area(float x) const {
        int k=int(x);
        return integral[k]+(x-k)*wave[std::min(k,N-1)];
    }
    float lookup(float x, float w) const {
        if (w<0.5f) return point(x);
        float a=std::max(x+.5f-w,0.f),b=std::min(x+.5f+w,float(N));
        return mix(point(x),(area(b)-area(a))/(b-a),std::min(1.f,w-.5f));
    }
};
using Bank = std::vector<Frame>;
struct Tables : Engine {
    Bank built[3];
    std::shared_ptr<const Bank> external, pending;
    mutable juce::SpinLock gate;
    bool queued=false;
    int table;
    explicit Tables(bool shape) {
        table = shape ? choice("Transfer","Table",{"File / Silk","Folds","Steps","Silk"})
                      : choice("Spectrum","Table",{"File / Vowels","Comb","Hollow","Vowels"});
        juce::dsp::FFT fft(11);
        for(int k=0;k<3;++k) {
            built[k].resize(33);
            for(int i=0;i<=32;++i) {
                float f=i/32.f;
                auto& frame=built[k][i];
                if (shape) {
                    for (int j=0;j<N;++j) {
                        float x=2.f*j/(N-1)-1.f;
                        float drive=.01f+16*f*f;
                        int levels=2+int(31*(1-f)*(1-f));
                        frame.wave[j]=k==0 ? std::tanh(x*drive)/std::tanh(drive) :
                                      k==1 ? std::sin(pi*x*(.5f+5*f)) : std::round(x*levels)/levels;
                    }
                } else {
                    // Synthesize an impulse-like frame from an analytic spectral envelope.
                    std::array<C,N> bins{},data;
                    float sum=0;
                    for (int h=1;h<=320;++h) {
                        auto bell = [h](float centre,float width) {
                            float x=(h-centre)/width; return std::exp(-.5f*x*x);
                        };
                        float a = k==0 ? .13f+.88f*bell(2+9*f,1.6f)+.8f*bell(22-12*f,2.3f)+.58f*bell(23+19*f,3) :
                                  k==1 ? .06f+.94f*std::pow(std::abs(std::cos(pi*h/(3+13*f))),4.f) :
                                  .04f+(1-.995f*bell(5+28*f,5))*(.57f+.43f*std::cos(.45f*h));
                        a/=1+std::pow(h/55.f,2.f);
                        bins[h]=std::polar(a,.1f*h*std::sin(.1f*h+f));
                        bins[N-h]=std::conj(bins[h]);
                        sum+=2*a;
                    }
                    fft.perform(bins.data(),data.data(),true);
                    for(int j=0;j<N;++j) frame.wave[j]=data[j].real()*N/sum;
                }
                frame.finish(fft);
            }
        }
    }
    void loadFile(juce::File file) override {
        Bank fresh;
        if(file!=juce::File{}) {
            auto clip=read(file,N*256,90);
            if (!clip) return;
            auto& b=clip->sound;
            int n=b.getNumSamples();
            int count=std::max(1,n/N);
            fresh.resize(count);
            juce::dsp::FFT fft(11);
            for (int f=0;f<count;++f) {
                auto& x=fresh[f];
                for (int j=0;j<N;++j) {
                    int ix=n<N ? j*n/N : f*N+j;
                    x.wave[j]=.5f*(b.getSample(0,ix)+b.getSample(b.getNumChannels()-1,ix));
                }
                x.finish(fft);
            }
        }
        std::shared_ptr<const Bank> publication;
        if(!fresh.empty()) publication=std::make_shared<Bank>(std::move(fresh));
        const juce::SpinLock::ScopedLockType lock(gate);
        publication.swap(pending);
        queued=true;
    }
    // UI thread only. Retain the snapshot while drawing to keep the old
    // bank valid across file changes. Audio only swaps owning handles.
    std::shared_ptr<const Bank> importedBank() const {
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
    const Bank& select() const {
        int k=int(p(table));
        if (k==0 && external) return *external;
        return built[k%3];
    }
};
}

struct ShaperTable final : tablefx::Tables {
    int frame,drive,bias,smooth,phase,edge,dc,wet,trim;
    int capacity=1;
    juce::dsp::Oversampling<float> os{2,2,juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple,true,true};
    juce::dsp::DryWetMixer<float> mixer{512};
    juce::SmoothedValue<float> scan, amp, offset, rotate, blur, out;
    float pole=0, low[2]{};
    ShaperTable() : Tables(true) {
        frame=add("Transfer","Frame",1,256,1,1);
        drive=add("Transfer","Drive",-6.02f,20,0,.01f,"dB");
        bias=add("Transfer","Bias",-100,100,0,.01f,"%");
        smooth=add("Transfer","Smooth",.05f,20,.05f,.01f,"%",1);
        phase=add("Transfer","Phase",-180,180,0,.1f,"deg");
        edge=choice("Transfer","Loop mode",{"Hold","Mirror","Repeat"});
        dc=choice("Transfer","DC filter",{"Off","On"},1);
        wet=add("Transfer","Mix",0,100,100,.01f,"%");
        trim=add("Transfer","Output",-36,12,0,.01f,"dB");
    }
    int latency() const override { return int(std::round(os.getLatencyInSamples())); }
    void ramp(bool initial) {
        auto set=[initial](juce::SmoothedValue<float>& v,float x){
            if(initial) v.setCurrentAndTargetValue(x); else v.setTargetValue(x);
        };
        set(scan,(p(frame)-1)/255.f); set(amp,juce::Decibels::decibelsToGain(p(drive)));
        set(offset,p(bias)*.01f); set(rotate,p(phase)/360.f);
        set(blur,p(smooth)*tablefx::N*.005f);
        set(out,juce::Decibels::decibelsToGain(p(trim)));
        mixer.setWetMixProportion(std::clamp(.01f*p(wet),0.f,1.f));
    }
    void prepare(double rate,int maxBlock) override {
        capacity=maxBlock;
        os.initProcessing(size_t(maxBlock));
        os.reset();
        for(auto* s : {&scan,&amp,&offset,&rotate,&blur,&out}) s->reset(rate*4,.008);
        ramp(true);
        mixer.prepare({rate,juce::uint32(maxBlock),2});
        mixer.setWetLatency(float(latency()));
        mixer.reset();
        pole=float(1-std::exp(-2*tablefx::pi*12/(rate*4)));
        low[0]=low[1]=0;
    }
    void process(juce::AudioBuffer<float>& audio,juce::MidiBuffer&,double) override {
        if(!audio.getNumSamples()) return;
        pull();
        ramp(false);
        juce::dsp::AudioBlock<float> block(audio);
        for(int at=0;at<audio.getNumSamples();at+=capacity)
            processSlice(block.getSubBlock(size_t(at),size_t(std::min(capacity,audio.getNumSamples()-at))));
    }
    void processSlice(juce::dsp::AudioBlock<float> block) {
        auto& bank=select();
        int mode=int(p(edge)); bool filter=p(dc)>.5f;
        mixer.pushDrySamples(block);
        auto high=os.processSamplesUp(block);
        for(size_t i=0;i<high.getNumSamples();++i) {
            float f=std::clamp(scan.getNextValue(),0.f,1.f)*float(bank.size()-1);
            auto& a=bank[size_t(f)];
            auto& b=bank[std::min(size_t(f)+1,bank.size()-1)];
            float gain=amp.getNextValue(),off=offset.getNextValue(),shift=rotate.getNextValue();
            float w=blur.getNextValue(),v=out.getNextValue();
            for(int ch=0;ch<2;++ch) {
                auto& x=high.getChannelPointer(ch)[i];
                float u=.5f*(1+off+gain*x);
                if(!std::isfinite(u)) u=.5f;
                if(mode==0) u=std::clamp(u,0.f,1.f);
                if(mode==2) u-=std::floor(u);
                if(mode==1) u=1-std::abs(1-(u-2*std::floor(.5f*u)));
                u+=shift;
                if (u>1 || u<0) u-=std::floor(u);
                float j=std::clamp(u,0.f,1.f)*(tablefx::N-1);
                float z=tablefx::mix(a.lookup(j,w),b.lookup(j,w),f-int(f));
                low[ch]+=pole*(z-low[ch]);
                x=v*(filter?z-low[ch]:z);
            }
        }
        os.processSamplesDown(block);
        mixer.mixWetSamples(block);
    }
};

struct FilterTable final : tablefx::Tables {
    using C=tablefx::C;
    static constexpr int hop=128, L=1024, centre=256;
    using Vector=std::array<C,L>;
    int frame, cutoff, resonance, wet, mode, trim;
    juce::dsp::FFT fft{10};
    Vector spectrum{}, next{}, x{}, y{}, tmp{}, fir{}, freq{};
    float input[2][L]{}, output[2][hop]{};
    juce::SmoothedValue<float> blend,volume;
    int fill=0;
    double sr=48000;
    std::array<float,5> last{};
    bool designNeeded=true;
    FilterTable() : Tables(false) {
        frame=add("Spectrum","Frame",1,256,1,1);
        cutoff=add("Spectrum","Cutoff",20,20500,440,.1f,"Hz",640);
        resonance=add("Spectrum","Resonance",25,400,100,.1f,"%",100);
        mode=choice("Spectrum","Phase",{"Minimum","Linear","Original","Raw"});
        wet=add("Spectrum","Mix",0,100,100,.01f,"%");
        trim=add("Spectrum","Output",-36,18,0,.01f,"dB");
    }
    int latency() const override { return hop+centre; }
    void prepare(double rate,int) override {
        sr=rate; fill=0; designNeeded=true;
        for(auto& ch:input) std::fill_n(ch,L,0.f);
        for(auto& ch:output) std::fill_n(ch,hop,0.f);
        blend.reset(sr,.01); volume.reset(sr,.01);
        blend.setCurrentAndTargetValue(p(wet)*.01f);
        volume.setCurrentAndTargetValue(juce::Decibels::decibelsToGain(p(trim)));
    }
    // Convert the selected frame to a causal FIR. The synthesized magnitude at
    // FFT bin k is sampled at wavetable harmonic k * (sampleRate / L) * 24/fc.
    void design() {
        auto& bank=select();
        float t=std::clamp((last[1]-1)/255.f,0.f,1.f)*float(bank.size()-1);
        auto& a=bank[size_t(t)];
        auto& b=bank[std::min(size_t(t)+1,bank.size()-1)];
        t-=std::floor(t);
        float fc=last[2],amount=last[3]*.01f;
        int ph=int(last[4]);
        fir.fill(C{});
        if(ph==3) {
            float speed=tablefx::N*fc/float(24*sr);
            float sum=0;
            for(int j=0;j<=2*centre;++j) {
                float pos=(j-centre)*speed;
                if (std::abs(pos)>=tablefx::N*.5f) continue;
                if (pos<0) pos+=tablefx::N;
                pos=std::min(pos,float(tablefx::N-1));
                float q=tablefx::mix(a.point(pos),b.point(pos),t);
                fir[j]=q;
                sum+=std::abs(q);
            }
            for(auto& tap:fir) tap*=1.5f/std::max(sum,1e-6f);
        } else {
            for(int k=0;k<=L/2;++k) {
                float h=float(k*sr*24/(L*fc));
                int lo=std::min(int(h),tablefx::N/2-1);
                auto sample=[&](const tablefx::Frame& f) {
                    return h>=tablefx::N/2 ? C{} : f.bins[lo]+(h-lo)*(f.bins[lo+1]-f.bins[lo]);
                };
                auto za=sample(a),zb=sample(b);
                float mag=tablefx::mix(std::abs(za),std::abs(zb),t);
                float v=std::clamp(std::pow(std::max(.006f,1.65f*mag),amount),.001f,3.f);
                if (ph==0) freq[k]=std::log(v);
                if (ph==1) freq[k]=v;
                if (ph==2) freq[k]=std::polar(v,std::arg(za+t*(zb-za)));
                if(k==0 || k==L/2) freq[k]=freq[k].real();
                else freq[L-k]=std::conj(freq[k]);
            }
            fft.perform(freq.data(),tmp.data(),true);
            if(ph==0) {
                // Causal real-cepstrum lifter for minimum phase.
                for(int j=1;j<L/2;++j) tmp[j]*=2.f;
                std::fill(tmp.begin()+L/2+1,tmp.end(),C{});
                fft.perform(tmp.data(),freq.data(),false);
                for(auto& z:freq) z=std::exp(z);
                fft.perform(freq.data(),tmp.data(),true);
            }
            for(int j=ph==0?0:-centre;j<=centre;++j) {
                float w=.5f+.5f*std::cos(tablefx::pi*j/centre);
                fir[j+centre]=w*tmp[(j+L)%L].real();
            }
        }
        fft.perform(fir.data(),next.data(),false);
    }
    void render() {
        bool loaded=pull();
        std::array<float,5> values{p(table),p(frame),p(cutoff),p(resonance),p(mode)};
        bool changed=loaded || last!=values || designNeeded;
        if(changed) {
            last=values;
            design();
            if(designNeeded) spectrum=next;
            designNeeded=false;
        }
        for(int ch=0;ch<2;++ch) {
            for(int i=0;i<L;++i) x[i]=input[ch][i];
            fft.perform(x.data(),freq.data(),false);
            for(int i=0;i<L;++i) tmp[i]=freq[i]*spectrum[i];
            fft.perform(tmp.data(),y.data(),true);
            if(changed) {
                for(int i=0;i<L;++i) tmp[i]=freq[i]*next[i];
                fft.perform(tmp.data(),x.data(),true);
            }
            for(int i=0;i<hop;++i) {
                int j=L-hop+i;
                output[ch][i]=changed ? tablefx::mix(y[j].real(),x[j].real(),(i+1.f)/hop) : y[j].real();
            }
            std::memmove(input[ch],input[ch]+hop,sizeof(float)*(L-hop));
        }
        if(changed) spectrum=next;
    }
    void process(juce::AudioBuffer<float>& audio,juce::MidiBuffer&,double) override {
        blend.setTargetValue(.01f*p(wet));
        volume.setTargetValue(juce::Decibels::decibelsToGain(p(trim)));
        for(int i=0;i<audio.getNumSamples();++i) {
            float f=blend.getNextValue(),v=volume.getNextValue();
            for(int ch=0;ch<2;++ch) {
                auto& z=audio.getWritePointer(ch)[i];
                input[ch][L-hop+fill]=z;
                z=tablefx::mix(input[ch][L-hop+fill-latency()],v*output[ch][fill],f);
            }
            if(++fill==hop) { render(); fill=0; }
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
    static constexpr int feedbackDelay=256;
    Conv conv{Conv::NonUniform{512}};
    int model, start,end,fadeIn,fadeOut,stretch,reverse,wet,fb,tone,delay,sync,steps,denom,trim;
    std::shared_ptr<Clip> user;
    juce::SpinLock gate;
    Settings requested{};
    bool dirty=false,ready=false;
    unsigned serial=0;
    Buffer prepared, dry, delayLine;
    float history[2][feedbackDelay]{},lp[2]{};
    int pos=0,head=0;
    double sr=48000.0;
    juce::SmoothedValue<float> pre,feedback,colour,blend,volume;
    Convolver() : juce::Thread("Imprint IR worker") {
        wet=add("Space","Mix",0,100,100,.01f,"%");
        fb=add("Space","Feedback",-100,100,0,.01f,"%");
        tone=add("Space","Tone",-100,100,0,.01f,"%");
        delay=add("Space","Delay time",0,2000,0,.01f,"ms",125);
        sync=choice("Space","Sync mode",{"Time","Tempo"});
        steps=add("Space","Delay steps",0,64,0,1);
        denom=choice("Space","Division",{"4","4t","8","8t","16","16t","32"},4);
        trim=add("Space","Output",-36,12,0,.01f,"dB");
        model=choice("Impulse","Source",{"File / Unity","Chamber","Hall","Plate","Room"});
        start=add("Impulse","Start",0,99.99f,0,.01f,"%");
        end=add("Impulse","End",.01f,100,100,.01f,"%");
        fadeIn=add("Impulse","Fade in",0,100,0,.01f,"%");
        fadeOut=add("Impulse","Fade out",0,100,0,.01f,"%");
        stretch=add("Impulse","Stretch",25,400,100,.01f,"%");
        reverse=choice("Impulse","Reverse",{"Off","On"});
    }
    ~Convolver() override { stopThread(-1); }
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
    Buffer construct(Settings s,std::shared_ptr<Clip> source) const {
        if(!source && s[0]==0) {
            Buffer unity(1,1);
            unity.setSample(0,0,1.f);
            return unity;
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
            auto response=construct(s,std::move(source));
            {
                const juce::SpinLock::ScopedLockType lock(gate);
                if(generation!=serial) continue;
                std::swap(prepared,response);
                ready=true;
            }
        }
    }
    void install(Buffer&& b) {
        conv.loadImpulseResponse(std::move(b),sr,Conv::Stereo::yes,Conv::Trim::no,Conv::Normalise::no);
    }
    void update(double bpm,bool initial) {
        auto set=[initial](juce::SmoothedValue<float>& v,float t) {
            if(initial) v.setCurrentAndTargetValue(t); else v.setTargetValue(t);
        };
        constexpr double divisions[]={4,6,8,12,16,24,32};
        double seconds=p(sync)>.5f ? p(steps)*240.0/(std::max(1.0,bpm)*divisions[int(p(denom))]) : .001*p(delay);
        set(pre,float(std::clamp(seconds,0.0,16.0)*sr));
        set(feedback,p(fb)*.0095f);
        set(colour,p(tone)*.01f);
        set(blend,p(wet)*.01f);
        set(volume,juce::Decibels::decibelsToGain(p(trim)));
    }
    void prepare(double rate,int maxBlock) override {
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
        install(construct(s,std::move(source)));
        conv.prepare({sr,juce::uint32(std::max(feedbackDelay,maxBlock)),2});
        conv.reset();
        dry.setSize(2,feedbackDelay);
        delayLine.setSize(2,int(sr*16)+4);
        delayLine.clear();
        for(auto& c:history) std::fill_n(c,feedbackDelay,0.f);
        lp[0]=lp[1]=0;
        pos=head=0;
        for(auto* x:{&pre,&feedback,&colour,&volume,&blend}) x->reset(sr,.015);
        update(120,true);
        startThread();
    }
    void process(Buffer& b,juce::MidiBuffer&,double bpm) override {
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
                    ready=false;
                }
            }
        }
        update(bpm,false);
        float alpha=float(1-std::exp(-2*tablefx::pi*1200/sr));
        const int length=delayLine.getNumSamples();
        juce::dsp::AudioBlock<float> full(b);
        for(int at=0;at<b.getNumSamples();at+=feedbackDelay) {
            int count=std::min(feedbackDelay,b.getNumSamples()-at);
            for(int i=0;i<count;++i) {
                float d=pre.getNextValue(), f=feedback.getNextValue();
                int a=pos-int(d);
                if(a<0) a+=length;
                for(int ch=0;ch<2;++ch) {
                    auto* dl=delayLine.getWritePointer(ch);
                    auto& x=b.getWritePointer(ch)[at+i];
                    dry.setSample(ch,i,x);
                    dl[pos]=x+f*history[ch][(head+i)%feedbackDelay];
                    x=tablefx::mix(dl[a],dl[a?a-1:length-1],d-int(d));
                }
                if(++pos==length) pos=0;
            }
            auto block=full.getSubBlock(size_t(at),size_t(count));
            conv.process(juce::dsp::ProcessContextReplacing<float>(block));
            for(int i=0;i<count;++i) {
                float t=colour.getNextValue(),w=blend.getNextValue(),v=volume.getNextValue();
                for(int ch=0;ch<2;++ch) {
                    auto& x=b.getWritePointer(ch)[at+i];
                    lp[ch]+=alpha*(x-lp[ch]);
                    x+=t*(x-lp[ch]);
                    history[ch][head]=std::tanh(x);
                    x=tablefx::mix(dry.getSample(ch,i),v*x,w);
                }
                if(++head==feedbackDelay) head=0;
            }
        }
    }
};
