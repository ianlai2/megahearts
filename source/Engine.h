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
    // Sample rate of the last prepare(); safe to read from the editor (paint) thread.
    std::atomic<double> viewRate{48000.};
    virtual ~Engine()=default;
    virtual void prepare(double rate,int maxBlock)=0;
    virtual void process(juce::AudioBuffer<float>& stereo,juce::MidiBuffer& midi,double bpm)=0;
    virtual int latency() const { return 0; }
    virtual void loadFile(juce::File) {}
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
}
