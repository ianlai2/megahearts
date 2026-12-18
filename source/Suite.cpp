#include "Filters.h"
#include "Ember.h"
#include "Orbit.h"
#include "Tables.h"
#include "Rack.h"
#include "Visuals.h"

namespace pw {
using namespace juce;
using S=String;
using State=AudioProcessorValueTreeState;
const char* names[]={"Contour","Imprint","Drift","Ember","Prism","Divide","Orbit","Fold","Vertex","Relay"};
const char* descriptions[]={"31-BAND GRAPHIC EQ","STEREO CONVOLUTION","PHASE DISPERSION","DYNAMIC SATURATION","WAVETABLE FILTER","MULTIBAND RACK","POLYPHONIC SYNTH","WAVETABLE SHAPER","PARAMETRIC EQ","SERIAL / PARALLEL RACK"};
const uint32 inks[]={0xff53dfc0,0xff92baff,0xffb39bff,0xffff9467,0xffbeef75,0xff51d9ed,0xffffac73,0xffff82ad,0xff6cbaff,0xffe3d379};
std::unique_ptr<Engine> makeDevice(int i){
    switch(i){
    case 0:return std::make_unique<Equalizer>(true);
    case 1:return std::make_unique<Convolver>();
    case 2:return std::make_unique<Drift>();
    case 3:return std::make_unique<Ember>();
    case 4:return std::make_unique<FilterTable>();
    case 5:return std::make_unique<Rack>(true);
    case 6:return std::make_unique<Orbit>();
    case 7:return std::make_unique<ShaperTable>();
    case 8:return std::make_unique<Equalizer>(false);
    default:return std::make_unique<Rack>(false);
    }
}
// A parameter whose host text is computed from the normalised value.
template<class P> struct NormText final : P {
    std::function<S(double,int)> text;
    template<class... A> explicit NormText(std::function<S(double,int)> t,A&&... a):P(std::forward<A>(a)...),text(std::move(t)){}
    String getText(float v,int n)const override{return text(double(v),n);}
};
// A float parameter that reports a fixed number of discrete steps to the host
// while keeping its own curve and text.
template<class P> struct Stepped final : P {
    int steps;
    std::function<S(double,int)> text;
    template<class... A> explicit Stepped(int n,std::function<S(double,int)> t,A&&... a):P(std::forward<A>(a)...),steps(n),text(std::move(t)){}
    bool isDiscrete()const override{return true;}
    int getNumSteps()const override{return steps;}
    String getText(float v,int n)const override{return text?text(double(v),n):S(this->convertFrom0to1(v),2);}
};
S paramID(const Engine::Control& c,int i){return c.id.isNotEmpty()?c.id:"p"+S(i);}
std::unique_ptr<RangedAudioParameter> makeParameter(const Engine::Control& c,int i){
    ParameterID id{paramID(c,i),1};
    auto name=c.hostName.isNotEmpty()?c.hostName:c.group+" / "+c.label;
    auto toText=c.toText;auto fromText=c.fromText;
    if(c.boolean){
        auto labels=c.options.size()==2?c.options:StringArray{"Off","On"};
        auto attrs=AudioParameterBoolAttributes().withLabel(c.unit)
            .withStringFromValueFunction([toText,labels](bool b,int n){return toText?toText(b?1.f:0.f,n):labels[b?1:0];})
            .withValueFromStringFunction([fromText,labels](const S& t){return fromText?fromText(t)>=.5f:t.trim().equalsIgnoreCase(labels[1]);});
        if(c.normText)return std::make_unique<NormText<AudioParameterBool>>(c.normText,id,name,c.initial>=.5f,attrs);
        return std::make_unique<AudioParameterBool>(id,name,c.initial>=.5f,attrs);
    }
    if(c.options.size()){
        auto attrs=AudioParameterChoiceAttributes().withLabel(c.unit);
        if(toText)attrs=attrs.withStringFromValueFunction([toText](int v,int n){return toText(float(v),n);});
        if(fromText)attrs=attrs.withValueFromStringFunction([fromText](const S& t){return int(std::lround(fromText(t)));});
        return std::make_unique<AudioParameterChoice>(id,name,c.options,int(c.initial),attrs);
    }
    NormalisableRange<float> range(c.lo,c.hi,c.step);
    if(c.toNorm&&c.fromNorm){
        auto to=c.toNorm,from=c.fromNorm;
        range=NormalisableRange<float>(c.lo,c.hi,[from](float,float,float t){return from(t);},[to](float,float,float x){return to(x);});
        range.interval=c.step;
    }else{
        if(c.centre!=0 && c.centre>c.lo && c.centre<c.hi)range.setSkewForCentre(c.centre);
        if(c.unit=="Hz"&&c.lo>=20&&c.hi>=1000){
            range=NormalisableRange<float>(c.lo,c.hi,
                [](float a,float b,float t){return a*std::pow(b/a,t);},
                [](float a,float b,float x){return std::log(x/a)/std::log(b/a);});
            range.interval=c.step;
        }
    }
    auto attrs=AudioParameterFloatAttributes().withLabel(c.unit);
    if(toText)attrs=attrs.withStringFromValueFunction([toText](float v,int n){return toText(v,n);});
    if(fromText)attrs=attrs.withValueFromStringFunction([fromText](const S& t){return fromText(t);});
    if(c.hostSteps>1)return std::make_unique<Stepped<AudioParameterFloat>>(c.hostSteps,c.normText,id,name,range,c.initial,attrs);
    if(c.normText)return std::make_unique<NormText<AudioParameterFloat>>(c.normText,id,name,range,c.initial,attrs);
    return std::make_unique<AudioParameterFloat>(id,name,range,c.initial,attrs);
}
State::ParameterLayout layout(Engine& e){
    State::ParameterLayout l;
    int i=0;
    bool ownBypass=false;
    for(auto& c:e.controls){
        if(!c.hidden)l.add(makeParameter(c,i));
        ownBypass|=c.bypass&&!c.hidden;
        ++i;
    }
    // Every reference device ends its host list with "Bypass" (unless placed
    // earlier) and a "MIDI" parameter that shows no text.
    if(!ownBypass)l.add(std::make_unique<NormText<AudioParameterBool>>([](double v,int){return S(v>.5?"On":"Off");},ParameterID{"bypass",1},"Bypass",false));
    l.add(std::make_unique<AudioParameterFloat>(ParameterID{"midi",1},"MIDI",NormalisableRange<float>(0,1),0.f,
        AudioParameterFloatAttributes().withStringFromValueFunction([](float,int){return S();})));
    return l;
}
// A parameter that is not exposed to the host. Keeps p() working through a
// plain-value atomic that follows every setValueNotifyingHost call.
struct Hidden final : AudioProcessorParameter::Listener {
    std::unique_ptr<RangedAudioParameter> param;
    std::atomic<float> raw{0};
    explicit Hidden(std::unique_ptr<RangedAudioParameter> p):param(std::move(p)){
        raw.store(param->convertFrom0to1(param->getValue()));param->addListener(this);
    }
    ~Hidden()override{param->removeListener(this);}
    void parameterValueChanged(int,float v)override{raw.store(param->convertFrom0to1(v));}
    void parameterGestureChanged(int,bool)override{}
};
struct Processor final : AudioProcessor {
    int id;
    std::unique_ptr<Engine> eng;
    State state;
    static constexpr int fftN=4096;
    std::array<std::atomic<float>,fftN> audio{};
    std::atomic<int> head{0};
    std::atomic<float> meter[4]{};
    std::atomic<double> rate{48000};
    CriticalSection fileLock;
    S wave;
    int page=0;
    std::vector<std::unique_ptr<Hidden>> hidden;
    AudioProcessorParameter* bypassParam=nullptr;
    AudioBuffer<float> bypassDelay;
    int bypassPos=0;
    static BusesProperties io(int i){
        BusesProperties b;
        if(i!=6)b.addBus(true,"Input",AudioChannelSet::stereo(),true);
        b.addBus(false,"Output",AudioChannelSet::stereo(),true);
        return b;
    }
    Processor(int i):AudioProcessor(io(i)),id(i),eng(makeDevice(id)),state(*this,nullptr,Identifier(names[id]),layout(*eng)){
        int k=0;
        for(auto& c:eng->controls){
            if(c.hidden){
                hidden.push_back(std::make_unique<Hidden>(makeParameter(c,k)));
                c.parameter=hidden.back()->param.get();c.raw=&hidden.back()->raw;
            }else{c.parameter=state.getParameter(paramID(c,k));c.raw=state.getRawParameterValue(paramID(c,k));}
            if(c.bypass&&!c.hidden)bypassParam=c.parameter;
            ++k;
        }
        if(!bypassParam)bypassParam=state.getParameter("bypass");
        for(auto& sample:audio)sample.store(0);
        for(auto& m:meter)m.store(0);
    }
    bool supportsFile()const{return id==1||id==4||id==6||id==7;}
    S fileName(){ScopedLock guard(fileLock);return wave;}
    void setFile(S path){
        if(!supportsFile())return;
        ScopedLock guard(fileLock);
        wave=path;
        File f;
        if(File::isAbsolutePath(path)&&path.endsWithIgnoreCase(".wav"))f=File(path);
        eng->loadFile(f.existsAsFile()?f:File());
    }
    const S getName() const override{return S("PW ")+names[id];}
    bool acceptsMidi()const override{return id==6;}
    bool producesMidi()const override{return false;}
    double getTailLengthSeconds()const override{return id==1?30.:id==5||id==9||id==6?15.:2.;}
    int getNumPrograms() override{return 1;}
    int getCurrentProgram() override{return 0;}
    void setCurrentProgram(int)override{}
    const S getProgramName(int)override{return "Current";}
    void changeProgramName(int,const S&)override{}
    void prepareToPlay(double sr,int n)override{
        rate=sr;eng->viewRate.store(sr);eng->prepare(sr,std::max(n,1));setLatencySamples(eng->latency());
        bypassDelay.setSize(2,eng->latency()+1);bypassDelay.clear();bypassPos=0;
    }
    AudioProcessorParameter* getBypassParameter()const override{return bypassParam;}
    // Bypass keeps the reported latency, so switching it never shifts the audio.
    void processBlockBypassed(Buffer& b,MidiBuffer& midi)override{
        midi.clear();
        if(id==6||b.getNumChannels()<2){b.clear();return;}
        int size=bypassDelay.getNumSamples();
        if(size<=1)return;
        for(int i=0;i<b.getNumSamples();i++){
            for(int c=0;c<2;c++){
                bypassDelay.setSample(c,bypassPos,b.getSample(c,i));
                b.setSample(c,i,bypassDelay.getSample(c,(bypassPos+1)%size));
            }
            bypassPos=(bypassPos+1)%size;
        }
    }
    bool isBusesLayoutSupported(const BusesLayout& b)const override{
        return b.getMainOutputChannelSet()==AudioChannelSet::stereo() && (id==6||b.getMainInputChannelSet()==AudioChannelSet::stereo());
    }
    void releaseResources()override{}
    void processBlock(Buffer& b,MidiBuffer& midi)override{
        ScopedNoDenormals guard;
        int n=b.getNumSamples();
        if(!n||b.getNumChannels()<2){b.clear();return;}
        double bpm=120;
        if(auto* ph=getPlayHead())if(auto pos=ph->getPosition())if(auto tempo=pos->getBpm())bpm=std::clamp(*tempo,10.,999.);
        if(id==6)b.clear();
        auto peak=[&](int slot,float v){
            meter[slot].store(std::max(v,float(meter[slot].load()*exp(-n*4./rate.load()))));
        };
        for(int c=0;c<2;c++)peak(c,b.getMagnitude(c,0,n));
        eng->process(b,midi,bpm);
        midi.clear();
        for(int c=0;c<2;c++){
            auto* samples=b.getWritePointer(c);
            for(int i=0;i<n;i++)if(!std::isfinite(samples[i]))samples[i]=0;
            peak(2+c,b.getMagnitude(c,0,n));
        }
        int w=head.load();
        for(int j=0;j<n;j++){
            audio[w].store(.5f*(b.getSample(0,j)+b.getSample(1,j)),std::memory_order_relaxed);
            w=(w+1)%fftN;
        }
        head.store(w);
    }
    bool hasEditor()const override{return true;}
    AudioProcessorEditor* createEditor()override;
    ValueTree snapshot(){
        auto v=state.copyState();
        v.setProperty("sourceWav",fileName(),nullptr);
        if(!hidden.empty()){
            ValueTree h("HIDDEN");int k=0;
            for(auto& c:eng->controls){
                if(c.hidden)h.appendChild(ValueTree("PARAM",{{"id",paramID(c,k)},{"value",c.parameter->getValue()}}),nullptr);
                ++k;
            }
            v.appendChild(h,nullptr);
        }
        return v;
    }
    bool apply(ValueTree v){
        if(!v.isValid()||!v.hasType(state.state.getType()))return false;
        auto copy=v.createCopy();
        auto h=copy.getChildWithName("HIDDEN");
        if(h.isValid())copy.removeChild(h,nullptr);
        // Match saved parameters by ID, not position: the state tree may list them in
        // any order. Reject a state with a duplicate, missing, unknown or non-finite entry.
        StringArray hostIDs;int k=0;
        for(auto* param:getParameters())if(auto* w=dynamic_cast<AudioProcessorParameterWithID*>(param))hostIDs.add(w->paramID);
        if(copy.getNumChildren()!=hostIDs.size())return false;
        StringArray seen;
        for(int i=0;i<copy.getNumChildren();i++){
            auto a=copy.getChild(i);
            auto pid=a["id"].toString();
            if(!a.hasProperty("value")||!std::isfinite(float(a["value"]))||!hostIDs.contains(pid)||seen.contains(pid))return false;
            seen.add(pid);
        }
        state.replaceState(copy);
        k=0;
        for(auto& c:eng->controls){
            if(c.hidden){
                auto saved=h.getChildWithProperty("id",paramID(c,k));
                float norm=saved.isValid()?float(saved["value"]):c.parameter->getDefaultValue();
                c.parameter->setValueNotifyingHost(std::isfinite(norm)?jlimit(0.f,1.f,norm):c.parameter->getDefaultValue());
            }
            ++k;
        }
        setFile(v["sourceWav"].toString());
        return true;
    }
    void getStateInformation(MemoryBlock& m)override{MemoryOutputStream os(m,false);snapshot().writeToStream(os);}
    void setStateInformation(const void* d,int n)override{if(n>0)apply(ValueTree::readFromData(d,size_t(n)));}
};
// Test hook (work/visrender): when set, editor menus return this item id at once.
std::function<int(const PopupMenu&)> pwMenuHook;
#include "Editor.h"
}
juce::AudioProcessor* buildDevice(int i){return new pw::Processor(i);}
// Test hooks for offline tools (work/visrender). Not used by the plugins.
const char* pwDeviceName(int i){return i>=0&&i<10?pw::names[i]:nullptr;}
void pwSetPage(juce::AudioProcessor* p,int page){if(auto* d=dynamic_cast<pw::Processor*>(p))d->page=page;}
void pwSetMenuHook(std::function<int(const juce::PopupMenu&)> hook){pw::pwMenuHook=std::move(hook);}
void pwSetFile(juce::AudioProcessor* p,const juce::String& path){if(auto* d=dynamic_cast<pw::Processor*>(p))d->setFile(path);}


