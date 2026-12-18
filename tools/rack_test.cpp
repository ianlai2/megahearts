#include "Rack.h"
#include <cstdio>
#include <random>
int main() {
    juce::MidiBuffer m;
    for (bool bands : {true,false}) {
        Rack a(bands);
        std::mt19937 rng(112);
        printf("mode %d params %zu\n",bands,a.controls.size());
        if (bands) {
        for(int solo : {0,2,3,4}) {
            if(solo) a.controls[a.lanes[solo].status].initial=3;
            juce::AudioBuffer<float> b(2,48000);
            b.clear();b.setSample(0,1024,1.f);b.setSample(1,1024,1.f);
            a.prepare(48000,48000);a.process(b,m,120);
            auto fname=std::string("work/rack_test_")+std::to_string(solo)+".bin";
            auto out=fopen(fname.c_str(),"wb");
            fwrite(b.getReadPointer(0),sizeof(float),48000,out);
            fclose(out);
            if(solo) a.controls[a.lanes[solo].status].initial=1;
        }}
        for(int sr:{44100,48000,96000}) {
            a.prepare(sr,512);
            juce::AudioBuffer<float> b(2,511);
            b.clear();b.setSample(0,0,1.f);b.setSample(1,0,.3f);
            double energy=0,peak=0,error=0;
            for(int j=0;j<40;++j) {
                a.process(b,m,120);
                for(int i=0;i<511;++i) {
                    double v=b.getSample(0,i);
                    energy+=v*v;
                    peak=std::max(peak,std::abs(v));
                    error=std::max(error,std::abs(.3*v-b.getSample(1,i)));
                }
                b.clear();
            }
            printf("rate %d unity impulse energy %.10g peak %.9g channel error %.10g\n",sr,energy,peak,error);
            if(std::abs(energy-1)>.0002||error>1e-4) return 1;
        }
        juce::AudioBuffer<float> b(2,257);
        for(int type=1;type<=26;++type) {
            a.controls[a.lanes[0].type[0]].initial=float(type);
            a.prepare(48000,512);
            double energy=0;
            for(int j=0;j<160;++j){
                for(int i=0;i<257;++i){b.setSample(0,i,.75f*std::sin(.11f*i));b.setSample(1,i,.8f*std::cos(.32f*i));}
                a.process(b,m,120);
                for(int i=0;i<257;++i) {
                    float v=b.getSample(0,i);
                    if(!std::isfinite(v)) return 2;
                    energy+=v*v;
                }
            }
            printf("type %d energy %.8g, ",type,energy);
        }
        printf("\n");
        for(int n=0;n<2000;++n){
            if(n%4==0) for(auto& p:a.controls) {
                float val=std::uniform_real_distribution<float>(p.lo,p.hi)(rng);
                p.initial=p.options.isEmpty()?val:std::round(val);
            }
            for(int i=0;i<257;++i){b.setSample(0,i,.33f*std::sin(.14f*i));b.setSample(1,i,.62f*std::cos(.12f*i));}
            a.process(b,m,120);
            for(int j=0;j<2;++j)for(int i=0;i<257;++i)if(!std::isfinite(b.getSample(j,i))) return 3;
        }
        printf("random test passed\n");
    }
}
