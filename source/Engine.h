#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <array>
#include <memory>
#include <cmath>
#include <vector>
#include <atomic>
#include <algorithm>
#include <functional>
#include <cstdio>
struct Engine {
    using S = juce::String;
    struct Control {
        S group, label, unit;
        float lo,hi,initial,step,centre;
        juce::StringArray options;
        // Optional host identity overrides. Unset = the original behaviour:
        // host name "group / label", ID "p<index>", float/choice parameter,
        // linear range (skewed by centre, or log for wide Hz ranges), JUCE text.
        S hostName;                                    // verbatim host name
        S id;                                          // explicit parameter ID string
        bool boolean=false;                            // AudioParameterBool (lo 0, hi 1); options = {off text, on text}
        bool bypass=false;                             // this boolean is the host's bypass switch (placed where
                                                       // added); if no control sets it, the suite appends "Bypass"
        bool hidden=false;                             // not a host parameter: internal state, saved in the
                                                       // plugin state, editable in our editor, not automatable
        std::function<float(float)> toNorm,fromNorm;   // plain -> 0..1 and 0..1 -> plain; set both or neither
        std::function<S(float,int)> toText;            // (plain value, max length) -> display text
        std::function<float(const S&)> fromText;       // display text -> plain value
        std::function<S(double,int)> normText;         // (normalised 0..1, max len) -> text; wins over toText.
                                                       // Use it to match a reference that formats from the
                                                       // normalised value (float and boolean controls)
        int hostSteps=0;                               // float controls: report this many discrete steps to the
                                                       // host (VST3 stepCount = hostSteps-1); 0 = continuous
        juce::RangedAudioParameter* parameter=nullptr; // set by the processor, host or hidden
        std::atomic<float>* raw=nullptr;               // plain value, read with p()
        std::atomic<float>* exact=nullptr;             // 0..1 value bit for bit as the host sent it, read with n()
    };
    std::vector<Control> controls;
    Control& at(int i) { return controls[size_t(i)]; }
    int add(S group,S label,float lo,float hi,float initial,float step=0.001f,S unit="",float centre=0) {
        controls.push_back({group,label,unit,lo,hi,initial,step,centre,{}});
        return int(controls.size())-1;
    }
    int choice(S group,S label,juce::StringArray items,int index=0) {
        int i=add(group,label,0,float(items.size()-1),float(index),1);
        controls[i].options=items;
        return i;
    }
    float p(int i) const noexcept { const auto& c=controls[size_t(i)]; return c.raw ? c.raw->load(std::memory_order_relaxed):c.initial; }
    // The 0..1 value of a control. The plain value is rounded to single precision and can
    // lose the last bit, which a feedback loop multiplies; host controls keep the original.
    float n(int i) const noexcept {
        const auto& c=controls[size_t(i)];
        if(c.exact) return c.exact->load(std::memory_order_relaxed);
        if(c.toNorm) return c.toNorm(p(i));
        return c.hi>c.lo ? float((double(p(i))-double(c.lo))/(double(c.hi)-double(c.lo))) : 0.f;
    }
    // Sample rate of the last prepare(); safe to read from the editor (paint) thread.
    std::atomic<double> viewRate{48000.};
    // Extra buses, set by the processor for the duration of each process() call.
    // sidechain: the "Aux #1" input (Contour, Divide, Vertex, Relay), null when the
    // host has not connected it. auxOut: Divide's five stereo aux outputs as
    // L1,R1,L2,R2,...; already cleared, null when the host has not enabled them.
    // Both have the same length as the stereo buffer.
    std::array<const float*,2> sidechain{};
    std::array<float*,10> auxOut{};
    virtual ~Engine()=default;
    virtual void prepare(double rate,int maxBlock)=0;
    virtual void process(juce::AudioBuffer<float>& stereo,juce::MidiBuffer& midi,double bpm)=0;
    virtual int latency() const { return 0; }
    virtual void loadFile(juce::File) {}
    // True while the host renders faster than real time: an engine may wait for its worker.
    // Set before prepare() and before each block.
    bool offline=false;
    // State that no control can hold, such as names: a tree of type "EXTRA", or an invalid one
    // when there is nothing to save. loadExtraState() gets it back just before stateLoaded(),
    // and an invalid tree when the state has none.
    virtual juce::ValueTree extraState() const { return {}; }
    virtual void loadExtraState(const juce::ValueTree&) {}
    // Called right before a state or patch changes the controls; stateLoaded() always follows,
    // on the same thread.
    virtual void stateLoading() {}
    // Called after a state or patch has been applied, when every control holds its loaded
    // value. May come from any thread while audio runs: only set an atomic flag here.
    virtual void stateLoaded() {}
    // Host bypass, as measured on the references: the audio state (filters, delays, envelopes,
    // tail sleep) starts from zero when Bypass goes off, but the controls keep moving while
    // bypassed. So a control changed during bypass is already settled, and one that changes in
    // the block that leaves Bypass ramps from its old value.
    // reset(): clear the audio state, keep the control motion. Called on the audio thread.
    // Return true if done without allocating; by default the suite calls prepare() instead.
    virtual bool reset() { return false; }
    // One host block passed in bypass, without process(): move every control's motion to its
    // current value (Motion::block). No audio.
    virtual void bypassedBlock() {}
    // Samples in the whole host block while process() gets only its first part (the segment in
    // which Bypass switches on), else 0. Controls move across the whole block.
    int hostBlock=0;
};
// Display text for control k, used by the editor knobs and by every visual readout,
// so the two can never disagree. Uses the control's toText when set (the same
// function the host sees), else the suite's default rounding, then the unit.
inline juce::String controlText(const Engine& e,int k){
    const auto& c=e.controls[size_t(k)];
    const float v=e.p(k);
    if(c.normText&&c.parameter)return c.normText(double(c.parameter->getValue()),64);
    juce::String val;
    if(c.toText)return c.toText(v,64);   // toText owns the whole string, unit included
    if(c.boolean)val=c.options.size()==2?c.options[v>=.5f?1:0]:juce::String(v>=.5f?"On":"Off");
    else if(!c.options.isEmpty())return c.options[juce::jlimit(0,c.options.size()-1,int(v))];
    else val=juce::String(v,c.step>=1?0:c.step>=.1f||std::abs(v)>=100?1:std::abs(v)<1?3:2);
    return val+(c.unit.isEmpty()?juce::String():" "+c.unit);
}
// Display-string helpers matching the reference devices' host text: number, narrow
// no-break space (U+202F), unit. Measured black-box with work/fat_params.py.
namespace pwtext {
inline juce::String nb(){return juce::String::fromUTF8("\xe2\x80\xaf");}
inline juce::String fixed(double v,int decimals){char b[64];std::snprintf(b,sizeof b,"%.*f",decimals,v);return b;}
// Percent: rounded half-up to one decimal first; below 10 shows that decimal,
// else rounds half-to-even to a whole number (so 10.5 reads 10, 11.5 reads 12).
inline juce::String percent(double v){
    double r=std::floor(v*10.+.5)/10.;
    return (std::abs(r)<10?fixed(r,1):fixed(std::nearbyint(r),0))+nb()+"%";
}
// Hertz: one decimal below 100 Hz, whole Hz below 1 kHz, else kHz with two decimals.
inline juce::String hertz(double v){
    if(v<100)return fixed(v,1)+nb()+"Hz";
    if(v<1000)return fixed(v,0)+nb()+"Hz";
    return fixed(v/1000.,2)+nb()+"kHz";
}
// Stereo side: "<C>" at exactly 0, else "N % L" (negative) or "N % R".
inline juce::String side(double v){
    if(v==0)return "<C>";
    return fixed(std::nearbyint(std::abs(v)),0)+nb()+"%"+nb()+(v<0?"L":"R");
}
// Text -> number for the formats above ("1.15 kHz", "52 %", "30 % L", "<C>").
inline float parse(const juce::String& t){
    auto s=t.trim();
    if(s.startsWith("<"))return 0;
    double v=s.getDoubleValue();
    if(s.containsIgnoreCase("khz"))v*=1000;
    if(s.endsWithIgnoreCase("L"))v=-std::abs(v);
    return float(v);
}
// Number in a display text, in base units (kHz -> Hz, s -> ms; "L" = negative; "C" = 0).
inline bool number(const juce::String& t,double& v){
    auto s=t.replace(nb()," ").replace(juce::String::fromUTF8("\xe2\x88\x92"),"-").trim(); // U+2212 minus
    if(s.equalsIgnoreCase("c")||s.equalsIgnoreCase("<c>")){v=0;return true;}
    if(s.startsWithIgnoreCase("-inf")){v=-1e30;return true;}
    if(s.startsWithIgnoreCase("inf")||s.startsWithIgnoreCase("+inf")){v=1e30;return true;}
    int i=0;while(i<s.length()&&!juce::String("+-.0123456789").containsChar(s[i]))i++;
    if(i>=s.length()||!s.substring(i).containsAnyOf("0123456789"))return false;
    auto tail=s.substring(i);v=tail.getDoubleValue();
    auto unit=tail.trimCharactersAtStart("+-.0123456789 ").toLowerCase();
    if(unit.startsWith("k"))v*=1000;
    else if(unit.startsWith("s")&&!unit.startsWith("st")&&!unit.startsWith("sem"))v*=1000;
    if(unit=="l"||unit.endsWith(" l"))v=-std::abs(v);
    return true;
}
// Normalised value whose display text matches a typed text: an exact text match, else
// the closest number. For controls that define only normText (value -> text). Returns
// the roundest value inside the matching range, or -1 if the text can't be read.
inline double invert(const std::function<juce::String(double,int)>& show,const juce::String& typed){
    auto want=typed.replace(nb()," ").trim();
    double target=0;const bool numeric=number(want,target);
    auto score=[&](double t){
        auto s=show(t,128).replace(nb()," ").trim();double v=0;
        if(s.equalsIgnoreCase(want))return -1.;
        return numeric&&number(s,v)?std::abs(v-target):1e300;
    };
    constexpr int n=4096;
    int best=-1;double err=1e299;
    for(int i=0;i<=n;i++){double e=score(double(i)/n);if(e<err){err=e;best=i;if(e<0)break;}}
    if(best<0)return -1;
    int first=best,last=best;
    while(last<n&&score(double(last+1)/n)<=err)++last;
    const double lo=std::max(0.,double(first)/n-1./n),hi=std::min(1.,double(last)/n+1./n);
    double a=1,b=0;
    for(int i=0;i<=400;i++){double t=lo+(hi-lo)*i/400;if(score(t)<=err){a=std::min(a,t);b=std::max(b,t);}}
    const double mid=a<=b?(a+b)*.5:double(best)/n;
    for(int d=0;d<=7;d++){double k=std::pow(10.,d),r=std::round(mid*k)/k;if(r>=0&&r<=1&&score(r)<=err)return r;}
    return mid;
}
}
