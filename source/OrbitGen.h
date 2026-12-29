#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstring>
#include <vector>

// Generators for Orbit, measured against Phase Plant as a black box (audio in and
// out, saved state). Method and residuals: OrbitGen-QA.md.
//
// SampleBank::build() allocates: call it off the audio thread (loadFile).
// Everything that renders is allocation-free, lock-free and does no file access.
namespace orbitgen {

// Note frequency and phase increment with the reference's single-precision rounding.
// `note` is the MIDI note plus all pitch offsets in semitones.
inline float noteHz(float note) {
    const float octave=note*(1.f/12.f)-5.75f, whole=std::floor(octave+.5f), part=octave-whole;
    constexpr float c[8]{1.f,.6931471805599453f,.2402265069591007f,.05550410866482158f,.009618129107628477f,
                         .0013333558146428443f,.00015403530393381608f,1.5252733804059841e-05f};
    float power=c[7];
    for(int i=6;i>=0;--i) { const float term=power*part; power=term+c[i]; }
    return 440.f*std::ldexp(power,int(whole));
}
// Phase increment in cycles per sample. The sampler multiplies by the reciprocal of the rate;
// the wavetable divides. Both were checked: the other rounding breaks the held-out null.
inline float phaseStep(float hz,double sampleRate) { return hz*(1.f/float(sampleRate)); }
inline float wavetableStep(float hz,double sampleRate) { return hz/float(sampleRate); }

// Kilohearts sample and wavetable files can carry a gain in a FLAC application block
// ("MsHk", version 1, one float). Multiply the decoded audio by it. Needs the file's first bytes.
inline float fileGain(const unsigned char* bytes,size_t size) {
    if(size<4 || std::memcmp(bytes,"fLaC",4)!=0) return 1;
    for(size_t at=4;at+4<=size;) {
        const size_t length=size_t(bytes[at+1])<<16|size_t(bytes[at+2])<<8|bytes[at+3];
        if((bytes[at]&127)==2 && length>=12 && at+16<=size && std::memcmp(bytes+at+4,"MsHk\1\0\0\0",8)==0) {
            float gain; std::memcpy(&gain,bytes+at+12,4);
            return std::isfinite(gain)?gain:1.f;
        }
        if(bytes[at]&128) break;
        at+=4+length;
    }
    return 1;
}

// Windowed sinc, Hann window that reaches zero at +-half.
inline double hannSinc(double x,double half,double cutoff=1) {
    constexpr double pi=3.14159265358979323846;
    if(std::abs(x)>=half) return 0;
    const double a=pi*x*cutoff;
    return (.5+.5*std::cos(pi*x/half))*(std::abs(a)<1e-12?1:std::sin(a)/a);
}

// The 24-point reader shared by all sample playback: 512 phases, each row sums to 1.
struct Reader {
    static constexpr int points=24, phases=512;
    std::array<std::array<float,points>,phases> row{};
    Reader() {
        for(int p=0;p<phases;++p) {
            double w[points], sum=0;
            for(int k=0;k<points;++k) sum+=w[k]=hannSinc(double(p)/phases-(k-11),12);
            for(int k=0;k<points;++k) row[size_t(p)][size_t(k)]=float(w[k]/sum);
        }
    }
    static const Reader& get() { static const Reader reader; return reader; }
};

// One sample, stored as band-limited copies at four levels per octave.
class SampleBank {
public:
    static constexpr int guard=32, maxLevels=40;
    int frames=0, channels=0, levels=0;
    double fileRate=0;

    void build(const float* const* source,int numChannels,int numFrames,double rate) {
        Reader::get();
        frames=std::max(0,numFrames); channels=frames?std::clamp(numChannels,1,2):0; fileRate=rate; levels=0;
        for(auto& c:data) for(auto& level:c) level={};
        if(!channels) return;
        while(levels<maxLevels && (levels<4 || frames*relativeRate(levels)>=8.)) ++levels;
        for(int c=0;c<channels;++c) {
            for(int k=0;k<std::min(4,levels);++k) data[c][k]=firstOctave(source[c],k);
            for(int k=4;k<levels;++k) data[c][k]=halve(data[c][k-4],length(k));
        }
    }

    // Level samples per file sample.
    static double relativeRate(int k) { return double(1.25f*float(std::exp2(-.25*k))); }

    // Value at `position` (in file samples) when playing `step` file samples per output sample.
    void read(double position,double step,float& left,float& right) const {
        left=right=0;
        if(!levels) return;
        const double place=step>1?4*std::log2(step):0.;
        const int low=std::min(int(place),levels-1), high=std::min(low+1,levels-1);
        const float mix=low==high?0.f:float(place-low);
        float out[2]{};
        for(int part=0;part<(mix>0?2:1);++part) {
            const int k=part?high:low;
            const double at=position*relativeRate(k), whole=std::floor(at);
            if(!(whole>-double(guard) && whole<double(length(k)+12))) continue;
            const auto& row=Reader::get().row[size_t(std::min(Reader::phases-1,int(float(at-whole)*Reader::phases)))];
            const int first=int(whole)-11+guard, size=int(data[0][k].size());
            const int from=std::max(0,-first), to=std::min(Reader::points,size-first);
            const float gain=part?mix:1.f-mix;
            for(int c=0;c<channels;++c) {
                const float* d=data[c][k].data();
                float sum=0;
                for(int i=from;i<to;++i) sum+=row[size_t(i)]*d[first+i];
                out[c]+=gain*sum;
            }
        }
        left=out[0]; right=channels>1?out[1]:out[0];
    }

private:
    std::array<std::array<std::vector<float>,maxLevels>,2> data;

    int length(int k) const { return int(std::floor(frames*1.25*std::exp2(-.25*k)+.5))+4; }
    static constexpr int firstHalf[4]{64,16,18,22};

    // Upsample 2x with the level's cutoff, then resample to the level's rate.
    std::vector<float> firstOctave(const float* in,int k) const {
        const int half=firstHalf[k], pad=64;
        const double cutoff=std::exp2(-.25*k);
        std::vector<double> even(size_t(2*half+1)), odd(size_t(2*half));
        for(int i=-half;i<=half;++i) even[size_t(i+half)]=cutoff*hannSinc(i,half,cutoff);
        for(int i=-half;i<half;++i) odd[size_t(i+half)]=cutoff*hannSinc(i+.5,half,cutoff);
        std::vector<float> twice(size_t(2*(frames+2*pad)));
        for(int i=0;i<frames+2*pad;++i) {
            double a=0, b=0;
            const int n=i-pad;
            for(int j=std::max(0,n-half);j<=std::min(frames-1,n+half);++j) a+=in[j]*even[size_t(n-j+half)];
            for(int j=std::max(0,n+1-half);j<=std::min(frames-1,n+half);++j) b+=in[j]*odd[size_t(n-j+half)];
            twice[size_t(2*i)]=float(a); twice[size_t(2*i+1)]=float(b);
        }
        // The measured ratio of level 2 is one single-precision step (2^-24) short.
        const double stride=2/relativeRate(k)*(k==2?1-0x1p-24:1.);
        std::vector<float> out(size_t(guard+length(k)));
        const auto& reader=Reader::get();
        for(int i=-guard;i<length(k);++i) {
            const double at=i*stride, whole=std::floor(at);
            const auto& row=reader.row[size_t(std::min(Reader::phases-1,int((at-whole)*Reader::phases)))];
            const int first=int(whole)-11+2*pad;
            double sum=0;
            for(int j=0;j<Reader::points;++j) {
                const int s=first+j;
                if(s>=0 && s<int(twice.size())) sum+=double(row[size_t(j)])*twice[size_t(s)];
            }
            out[size_t(i+guard)]=float(sum);
        }
        return out;
    }
    static std::vector<float> halve(const std::vector<float>& in,int size) {
        constexpr int half=48;
        double w[2*half+1];
        for(int i=-half;i<=half;++i) w[i+half]=.4*hannSinc(i,half,.4);
        std::vector<float> out(size_t(guard+size));
        for(int i=-guard;i<size;++i) {
            const int centre=2*i+guard;
            double sum=0;
            for(int j=std::max(0,centre-half);j<=std::min(int(in.size())-1,centre+half);++j) sum+=in[size_t(j)]*w[j-centre+half];
            out[size_t(i+guard)]=float(sum);
        }
        return out;
    }
};

enum class Loop { off, infinite, sustain, pingPong, reverse };

struct SamplerSettings {
    float start=0, loopStart=0, loopLength=1, crossfade=0;  // start and loop: share of the sample; crossfade: share of the loop
    Loop loop=Loop::off;
    float rootHz=261.6255653f; // noteHz(base pitch); a loop is never shorter than one cycle of it
};

// One playing copy of the sample.
struct SamplerVoice {
    double cycles=0;       // root-note cycles since note on: adding float steps keeps it exact
    double releasedAt=-1;  // the same at note off
    void start(double phaseCycles) { cycles=phaseCycles; releasedAt=-1; }

    // Renders one output sample, then moves on by `cycleStep` = phaseStep(note frequency).
    // Returns false once the sample has ended.
    bool render(const SampleBank& bank,const SamplerSettings& set,float cycleStep,bool held,float& left,float& right) {
        left=right=0;
        const double n=bank.frames;
        if(n<1) return false;
        if(!held && releasedAt<0) releasedAt=cycles;
        const double perCycle=bank.fileRate/double(set.rootHz), step=double(cycleStep)*perCycle;
        const double begin=double(set.start)*n, line=begin+cycles*perCycle;
        cycles+=double(cycleStep);
        const double a=double(set.loopStart)*n, size=std::min(std::max(double(set.loopLength)*n,perCycle),n-a), end=a+size;
        if(set.loop==Loop::off || size<1) {
            bank.read(line,step,left,right);
            return line>-32 && line<n+32*std::max(1.,step);
        }
        // No fade reads outside the sample, so each turning point has its own limit.
        const double wanted=double(set.crossfade)*size, after=n-end;
        const auto blend=[&](double from,double to,double t) {
            float l=0,r=0;
            bank.read(from,step,left,right); bank.read(to,step,l,r);
            const float w=float(t*t*(3-2*t));
            left+=w*(l-left); right+=w*(r-right);
        };
        if(set.loop==Loop::infinite || set.loop==Loop::sustain) {
            const double fade=std::min(wanted,a);
            double turns=std::max(0.,std::floor((line-a)/size));
            bool leaving=false;
            if(set.loop==Loop::sustain && releasedAt>=0) {
                const double last=std::max(0.,std::floor((begin+releasedAt*perCycle-a)/size))+1;
                leaving=turns>=last; turns=std::min(turns,last);
            }
            const double at=line-turns*size, t=fade>0?(at-(end-fade))/fade:0;
            if(t>0 && !leaving) blend(at,at-size,std::min(1.,t)); else bank.read(at,step,left,right);
            return at<n+32*std::max(1.,step);
        }
        // A turn at the loop end fades into the mirrored read, centred on the turning point.
        const double endFade=std::min(wanted,set.loop==Loop::reverse?after:2*after), past=line-end;
        const auto turnAtEnd=[&](double at) { blend(end+at,end-at,at/endFade+.5); };
        if(set.loop==Loop::pingPong) {
            const double startFade=std::min(wanted,2*a), lap=std::fmod(line-a,2*size);
            const double fromEnd=lap-size, fromStart=fromEnd>0?lap-2*size:lap;
            if(past<0 && fromEnd<-.5*endFade) bank.read(line,step,left,right);
            else if(std::abs(fromEnd)<.5*endFade) turnAtEnd(fromEnd);
            else if(std::abs(fromStart)<.5*startFade) blend(a-fromStart,a+fromStart,fromStart/startFade+.5);
            else bank.read(fromEnd<0?a+lap:end-fromEnd,step,left,right);
            return true;
        }
        // Reverse: forwards to the loop end, then backwards passes only. A later pass starts
        // `endFade` samples beyond the loop end and fades in while the one before it fades out.
        const double fade=endFade, since=past-(size-.5*fade);
        if(past<-.5*endFade) bank.read(line,step,left,right);
        else if(past<.5*endFade) turnAtEnd(past);
        else if(since<0) bank.read(end-past,step,left,right);
        else {
            const double at=std::fmod(since,size), to=end+fade-at;
            if(at<fade) blend((since<size?a+.5*fade:a+fade)-at,to,at/fade); else bank.read(to,step,left,right);
        }
        return true;
    }
};

// A wavetable: frames of 2048 samples, each stored as band-limited copies at eight levels per
// octave. Level k holds the harmonics below 1024*2^(-k/8).
class WavetableBank {
public:
    static constexpr int frameSize=2048, levels=82, points=24, phases=4096;
    int frames=0;

    // Allocates about 170 kB per frame. `source` holds count*2048 samples, already times fileGain().
    void build(const float* source,int count) {
        kernel(); frames=std::max(0,count); size_t total=0;
        for(int k=0;k<levels;++k) { offset[size_t(k)]=total; total+=size_t(size(k)+points); }
        perFrame=total; data.assign(total*size_t(frames),0.f);
        std::vector<std::complex<double>> spectrum, part;
        for(int f=0;f<frames;++f) {
            spectrum.assign(size_t(frameSize),{});
            for(int i=0;i<frameSize;++i) spectrum[size_t(i)]=double(source[size_t(f)*frameSize+size_t(i)])/frameSize;
            transform(spectrum,-1);
            for(int k=0;k<levels;++k) {
                const int n=size(k), top=std::min(int(std::floor(1024*std::exp2(-k/8.))),n/2);
                part.assign(size_t(n),{});
                for(int h=0;h<top;++h) {
                    part[size_t(h)]=spectrum[size_t(h)];
                    if(h) part[size_t(n-h)]=std::conj(spectrum[size_t(h)]);
                }
                transform(part,1);
                float* to=data.data()+size_t(f)*perFrame+offset[size_t(k)];
                for(int i=0;i<n+points;++i) to[i]=float(part[size_t((i-11+3*points*n)%n)].real());
            }
        }
    }
    // position: 0..1, one cycle. Reads one frame at one level.
    float read(int frame,int level,float position) const {
        const int n=size(level);
        const float at=position*float(n);
        const int whole=std::min(int(at),n-1), phase=std::min(int((at-float(whole))*float(phases)),phases-1);
        const float* from=data.data()+size_t(frame)*perFrame+offset[size_t(level)]+whole;
        const float* w=kernel().data()+size_t(phase)*points;
        float sum=0;
        for(int i=0;i<points;++i) sum+=from[i]*w[i];
        return sum;
    }

private:
    size_t perFrame=0;
    std::array<size_t,size_t(levels)> offset{};
    std::vector<float> data;
    static constexpr int size(int level) { return level<2?4096:std::max(4,2048>>((level-2)/8)); }
    static const std::vector<float>& kernel() {
        static const std::vector<float> table=[] {
            std::vector<float> t(size_t(phases)*points);
            for(int p=0;p<phases;++p) {
                double w[points], sum=0;
                for(int k=0;k<points;++k) sum+=w[k]=hannSinc(double(p)/phases-(k-11),12);
                for(int k=0;k<points;++k) t[size_t(p)*points+size_t(k)]=float(w[k]/sum);
            }
            return t;
        }();
        return table;
    }
    static void transform(std::vector<std::complex<double>>& a,int sign) {
        const size_t n=a.size();
        for(size_t i=1,j=0;i<n;++i) {
            size_t bit=n>>1;
            for(;j&bit;bit>>=1) j^=bit;
            j^=bit;
            if(i<j) std::swap(a[i],a[j]);
        }
        for(size_t length=2;length<=n;length<<=1) for(size_t k=0;k<length/2;++k) {
            const std::complex<double> turn=std::polar(1.,sign*2*3.14159265358979323846*double(k)/double(length));
            for(size_t i=k;i<n;i+=length) {
                const std::complex<double> odd=a[i+length/2]*turn;
                a[i+length/2]=a[i]-odd; a[i]+=odd;
            }
        }
    }
};

// One playing copy of a wavetable. Controls are taken once per 64 samples, counted from note on.
struct WavetableVoice {
    static constexpr int block=64;
    // phaseCycles: -0.5..0.5. The reference rounds it as a 0..1 host value.
    void start(float phaseCycles) {
        const float normal=std::clamp(phaseCycles+.5f,0.f,1.f);
        base=0; offset=normal-.5f; count=0; started=false;
    }

    // frame: 0..frames-1, may be fractional. cycleStep = wavetableStep(note frequency, sampleRate).
    // phaseModCycles: audio-rate phase modulation in cycles, added at the read position (not part of the reference).
    float render(const WavetableBank& bank,float frame,float cycleStep,double sampleRate,float bandLimit=22050.f,float phaseModCycles=0.f) {
        if(bank.frames<1) return 0;
        if(count==0) {
            step=cycleStep;
            const float wanted=std::clamp(frame,0.f,float(bank.frames-1));
            if(!started) last=from=wanted; else from=to;
            // A control that stands still settles on a whole frame; while it moves it reads between frames.
            to=wanted==last?std::floor(wanted+.5f):wanted;
            last=wanted; started=true;
            const double limit=std::min(double(std::max(bandLimit,2000.f)),.5*sampleRate);
            int exponent; const double m=2*std::frexp(1024*std::abs(double(step))*sampleRate/limit+1e-30,&exponent);
            // Level 81 keeps no harmonics: a tone above the band limit fades to silence (not measured).
            const double position=std::clamp(8*(exponent-1+(2-m/3)*m-5./3),0.,double(WavetableBank::levels-1));
            level=std::min(int(position),WavetableBank::levels-2); blend=float(position-level);
        }
        const float raw=float(base+double(offset)+double(count)*double(step));
        float at=raw-std::floor(raw);
        if(phaseModCycles!=0.f) { const float moved=at+phaseModCycles; at=moved-std::floor(moved); }
        const float position=from+(to-from)*float(count+1)*(1.f/block);
        const int first=std::min(int(position),bank.frames-1);
        const float mix=position-float(first);
        float out=read(bank,first,at);
        if(mix>0 && first+1<bank.frames) out+=mix*(read(bank,first+1,at)-out);
        if(++count==block) { base+=block*double(step); base-=std::floor(base); count=0; }
        return out;
    }

private:
    double base=0;
    float offset=0, step=0, from=0, to=0, last=0, blend=0;
    int count=0, level=0;
    bool started=false;
    float read(const WavetableBank& bank,int frame,float at) const {
        const float low=bank.read(frame,level,at);
        return blend>0?low+blend*(bank.read(frame,level+1,at)-low):low;
    }
};

} // namespace orbitgen
