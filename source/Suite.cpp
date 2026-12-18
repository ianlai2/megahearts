#include "Filters.h"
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
S paramID(int i){return "p"+S(i);}
State::ParameterLayout layout(Engine& e){
    State::ParameterLayout l;
    int i=0;
    for(auto& c:e.controls){
        ParameterID id{paramID(i++),1};
        auto name=c.group+" / "+c.label;
        if(c.options.size())l.add(std::make_unique<AudioParameterChoice>(id,name,c.options,int(c.initial)));
        else{
            NormalisableRange<float> range(c.lo,c.hi,c.step);
            if(c.centre!=0 && c.centre>c.lo && c.centre<c.hi)range.setSkewForCentre(c.centre);
            if(c.unit=="Hz"&&c.lo>=20&&c.hi>=1000){
                range=NormalisableRange<float>(c.lo,c.hi,
                    [](float a,float b,float t){return a*std::pow(b/a,t);},
                    [](float a,float b,float x){return std::log(x/a)/std::log(b/a);});
                range.interval=c.step;
            }
            auto attrs=AudioParameterFloatAttributes().withLabel(c.unit);
            l.add(std::make_unique<AudioParameterFloat>(id,name,range,c.initial,attrs));
        }
    }
    return l;
}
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
    static BusesProperties io(int i){
        BusesProperties b;
        if(i!=6)b.addBus(true,"Input",AudioChannelSet::stereo(),true);
        b.addBus(false,"Output",AudioChannelSet::stereo(),true);
        return b;
    }
    Processor(int i):AudioProcessor(io(i)),id(i),eng(makeDevice(id)),state(*this,nullptr,Identifier(names[id]),layout(*eng)){
        int k=0;
        for(auto& c:eng->controls){
            c.parameter=state.getParameter(paramID(k));c.raw=state.getRawParameterValue(paramID(k++));
        }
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
        rate=sr;eng->prepare(sr,std::max(n,1));setLatencySamples(eng->latency());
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
        return v;
    }
    bool apply(ValueTree v){
        if(!v.isValid()||!v.hasType(state.state.getType())||v.getNumChildren()!=int(eng->controls.size()))return false;
        for(int i=0;i<v.getNumChildren();i++){
            auto a=v.getChild(i);
            if(!a.hasProperty("value")||!std::isfinite(float(a["value"]))||a["id"].toString()!=paramID(i))return false;
        }
        state.replaceState(v.createCopy());
        setFile(v["sourceWav"].toString());
        return true;
    }
    void getStateInformation(MemoryBlock& m)override{MemoryOutputStream os(m,false);snapshot().writeToStream(os);}
    void setStateInformation(const void* d,int n)override{if(n>0)apply(ValueTree::readFromData(d,size_t(n)));}
};
#include "Editor.h"
}
juce::AudioProcessor* buildDevice(int i){return new pw::Processor(i);}
// Test hooks for offline tools (work/visrender). Not used by the plugins.
const char* pwDeviceName(int i){return i>=0&&i<10?pw::names[i]:nullptr;}
void pwSetPage(juce::AudioProcessor* p,int page){if(auto* d=dynamic_cast<pw::Processor*>(p))d->page=page;}
void pwSetFile(juce::AudioProcessor* p,const juce::String& path){if(auto* d=dynamic_cast<pw::Processor*>(p))d->setFile(path);}


