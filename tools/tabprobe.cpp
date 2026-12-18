#include "../outputs/Source/Tables.h"
#include <iostream>
int main() {
  juce::ScopedJuceInitialiser_GUI gui;
  juce::MidiBuffer midi;
  auto path=juce::File::getCurrentWorkingDirectory().getChildFile("work/tabimp.wav");
  for(int which=0;which<3;++which){
    std::unique_ptr<Engine> e;
    if(which==0)e=std::make_unique<Convolver>();
    if(which==1)e=std::make_unique<FilterTable>();
    if(which==2)e=std::make_unique<ShaperTable>();
    for(int pass=0;pass<4;++pass) {
      e->loadFile(pass<2?juce::File{}:path);
      for(auto& c:e->controls) {
        if(c.label=="Mix") c.initial=pass==1?0:100;
        if(c.label=="Phase" && c.options.size()==4) c.initial=float(pass);
      }
      e->prepare(48000,63);
      float peak=0; int at=-1; double error=0;
      for(int j=0;j<200;++j) {
        juce::AudioBuffer<float> audio(2,127); audio.clear();
        if(!j) audio.setSample(0,0,1);
        if(pass==3 && j==120) e->loadFile({});
        e->process(audio,midi,120.);
        for(int k=0;k<127;++k) {
            auto v=audio.getSample(0,k);
            if(!std::isfinite(v))return 2;
            if(std::abs(v)>peak) { at=j*127+k; peak=std::abs(v); }
            error+=std::abs(v-(j*127+k==e->latency()?1:0));
        }
      }
      std::cout<<which<<" "<<pass<<" latency "<<e->latency()<<" peak "<<peak<<" at "<<at<<" delta "<<error<<std::endl;
    }
  }
}

