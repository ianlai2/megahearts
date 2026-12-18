#pragma once
#include "Engine.h"
#include <complex>
namespace pw {
using Buffer=juce::AudioBuffer<float>;
constexpr double tau=juce::MathConstants<double>::twoPi;
struct Coeff {
    double a=1,b=0,c=0,d=0,e=0;
    std::complex<double> eval(std::complex<double> z)const{return (a+z*(b+z*c))/(1.+z*(d+z*e));}
    static Coeff make(int type,double hz,double q,double db,double sr){
        double w=tau*std::clamp(hz/sr,0.00001,.485), x=cos(w),s=sin(w),h=s/(2*q),A=pow(10.,db/40),t=A+1,r=A-1,k=2*sqrt(A)*h;
        auto norm=[](double a,double b,double c,double u,double v,double z){return Coeff{a/u,b/u,c/u,v/u,z/u};};
        switch(type){
        case 1:return norm(1+h*A,-2*x,1-h*A,1+h/A,-2*x,1-h/A);
        case 2:return norm(A*(t-r*x+k),2*A*(r-t*x),A*(t-r*x-k),t+r*x+k,-2*(r+t*x),t+r*x-k);
        case 3:return norm(A*(t+r*x+k),-2*A*(r+t*x),A*(t+r*x-k),t-r*x+k,2*(r-t*x),t-r*x-k);
        case 4:return norm(1,-2*x,1,1+h,-2*x,1-h);
        case 5:return norm((1+x)*.5,-1-x,(1+x)*.5,1+h,-2*x,1-h);
        case 6:return norm((1-x)*.5,1-x,(1-x)*.5,1+h,-2*x,1-h);
        case 7:return norm(1-h,-2*x,1+h,1+h,-2*x,1-h);
        case 8:case 9:{double f=tan(w*.5);return type==8?norm(1,-1,0,1+f,f-1,0):norm(f,f,0,1+f,f-1,0);}
        default:return {};
        }
    }
};
struct Section {
    double s1=0,s2=0;
    double tick(double in,const Coeff& f){
        double y=f.a*in+s1;s1=f.b*in-f.d*y+s2;s2=f.c*in-f.e*y;return y;
    }
};
struct Drift : Engine {
    Drift(){
        add("Phase","Amount",0,32,16,1);
        add("Phase","Frequency",20,20000,130.0f,.001f,"Hz",632.46f);
        add("Phase","Pinch",.5f,16,.5f,.001f,"",1.46875f);
    }
    Section ap[2][32]{};
    double sr=48000,fr=130,q=.5;
    int last=0;
    void prepare(double rate,int) override {sr=rate; fr=p(1);q=p(2);last=0;for(auto& row:ap)for(auto& x:row)x={};}
    void process(Buffer& buf,juce::MidiBuffer&,double)override{
        int count=int(p(0));
        for(auto& row:ap)for(int k=last;k<count;k++)row[k]={};
        last=count;
        for(int i=0;i<buf.getNumSamples();i++){
            double m=1.-exp(-250./sr);
            fr+=(p(1)-fr)*m; q+=(p(2)-q)*m;
            auto f=Coeff::make(7,fr,q,0,sr);
            for(int c=0;c<2;c++){
                double v=buf.getSample(c,i);
                for(int j=0;j<count;j++)v=ap[c][j].tick(v,f);
                buf.setSample(c,i,float(v));
            }
        }
    }
};
constexpr float centres[31]={20,25,31.5f,40,50,63,80,100,125,160,200,250,315,400,500,630,800,1000,1250,1600,2000,2500,3150,4000,5000,6300,8000,10000,12500,16000,20000};
struct Equalizer: Engine {
    bool graphic;
    static constexpr int bands=32, stride=6;
    static constexpr int base(int i){return 4+i*stride;}
    Equalizer(bool g):graphic(g){
        choice("Master","Mode",{"Linked","Left / Right","Mid / Side"});
        add("Master","Output",-30,30,0,.1f,"dB");add("Master","Mix",0,100,100,.1f,"%");
        if(g){
            add("Master","Depth",-150,150,100,.1f,"%");
            for(int ch=0;ch<2;ch++)for(int i=0;i<31;i++)
                add(S(ch?"B  /  ":"A  /  ")+S(i/8+1),S(centres[i])+" Hz",-18,18,0,.1f,"dB");
        }else{
            add("Master","Offset",-120,120,0,.01f,"st");
            for(int i=0;i<bands;i++){
                S name="Band "+S(i+1);
                choice(name,"Shape",{"Off","Peak","Low shelf","High shelf","Notch","Low cut","High cut"},i<4?1:0);
                add(name,"Frequency",20,20500,i<4?float(80*std::pow(5.,i)):1000.f,.01f,"Hz",632.46f);
                add(name,"Gain",-30,30,0,.1f,"dB");
                add(name,"Q",.1f,24,.707f,.001f,"",1.5f);
                choice(name,"Slope",{"6 dB/oct","12 dB/oct","18 dB/oct","24 dB/oct","36 dB/oct","48 dB/oct","72 dB/oct","96 dB/oct"},1);
                choice(name,"Channel",{"Both","A","B"});
            }
        }
        if(!graphic)choice("Master","Oversample",{"Off","2x","Auto"},2);
    }
    struct Chain {
        Coeff co[256];
        bool active[256]{};
        void set(int index,Coeff f){active[index]=true;co[index]=f;}
        double db(double hz,double rate)const{
            auto z=std::polar(1.,-tau*hz/rate);
            double mag=1;
            for(int k=0;k<256;k++)if(active[k])mag*=std::abs(co[k].eval(z));
            return 20*log10(std::max(mag,1.e-8));
        }
    };
    static constexpr double graphicQ=4.55;
    // Contour: find the peak-filter gains whose combined response hits every requested
    // band gain exactly at the band centres. Starts from the linear (1 dB) interaction
    // matrix and refines with chord-Newton steps, because adjacent bands overlap.
    static void solveGraphic(const double* target,double rate,double* out){
        int idx[31],n=0;
        bool any=false;
        for(int i=0;i<31;i++){
            out[i]=0;
            if(centres[i]<rate*.49){idx[n]=i;any|=std::abs(target[i])>1.e-6;++n;}
        }
        if(!any||!n)return;
        std::complex<double> z[31];
        for(int k=0;k<n;k++)z[k]=std::polar(1.,-tau*centres[idx[k]]/rate);
        auto resp=[&](int j,double g,int i){
            return 20*std::log10(std::max(1.e-12,std::abs(Coeff::make(1,centres[idx[j]],graphicQ,g,rate).eval(z[i]))));
        };
        double m[31][31];
        int perm[31];
        for(int i=0;i<n;i++){perm[i]=i;for(int j=0;j<n;j++)m[i][j]=resp(j,1.,i);}
        for(int k=0;k<n;k++){ // LU with partial pivoting
            int best=k;
            for(int i=k+1;i<n;i++)if(std::abs(m[i][k])>std::abs(m[best][k]))best=i;
            if(best!=k){std::swap(perm[k],perm[best]);for(int j=0;j<n;j++)std::swap(m[k][j],m[best][j]);}
            if(std::abs(m[k][k])<1.e-12)return;
            for(int i=k+1;i<n;i++){
                m[i][k]/=m[k][k];
                for(int j=k+1;j<n;j++)m[i][j]-=m[i][k]*m[k][j];
            }
        }
        auto solve=[&](const double* rhs,double* x){
            for(int i=0;i<n;i++){double v=rhs[perm[i]];for(int j=0;j<i;j++)v-=m[i][j]*x[j];x[i]=v;}
            for(int i=n-1;i>=0;i--){double v=x[i];for(int j=i+1;j<n;j++)v-=m[i][j]*x[j];x[i]=v/m[i][i];}
        };
        double g[31],r[31],d[31];
        for(int k=0;k<n;k++)r[k]=target[idx[k]];
        solve(r,g);
        for(int it=0;it<8;it++){
            double worst=0;
            for(int i=0;i<n;i++){
                r[i]=target[idx[i]];
                for(int j=0;j<n;j++)if(g[j]!=0)r[i]-=resp(j,g[j],i);
                worst=std::max(worst,std::abs(r[i]));
            }
            if(worst<1.e-5)break;
            solve(r,d);
            for(int k=0;k<n;k++)g[k]=std::clamp(g[k]+d[k],-60.,60.);
        }
        for(int k=0;k<n;k++)out[idx[k]]=g[k];
    }
    Chain design(int channel,double rate)const{
        Chain chain;
        int c=p(0)==0?0:channel;
        if(graphic){
            double target[31],db[31];
            for(int i=0;i<31;i++)target[i]=p(4+31*c+i)*p(3)*.01;
            solveGraphic(target,rate,db);
            for(int i=0;i<31;i++)
                if(std::abs(db[i])>.0001)
                    chain.set(i,Coeff::make(1,centres[i],graphicQ,db[i],rate));
        }else for(int i=0;i<bands;i++){
            int index=base(i),type=int(p(index)),ch=int(p(index+5)),n=int(p(index+4));
            if(!type || (p(0)!=0&&ch&&ch!=c+1))continue;
            double hz=p(index+1)*exp2(p(3)/12.),q=p(index+3),gain=p(index+2);
            if(type<=3 && gain==0)continue;
            constexpr int orders[]={1,2,3,4,6,8,12,16};
            const int order=orders[n];
            const bool odd=type>=5 && order%2;
            n=order/2;
            if(odd)chain.set(8*i+n,Coeff::make(type+3,hz,q,0,rate));
            if(type>=5&&n==0)continue;
            else{
                n=std::max(1,n);
                for(int j=0;j<n;j++){
                    double qj=q;
                    if(type>=5)qj=.5/cos((2*j+1+int(odd))*tau/(4*order))*(j==n-1?q/.707:1.);
                    if(type==2||type==3)qj=std::min(j==0?q:.707,2.);
                    chain.set(8*i+j,Coeff::make(type,hz,qj,gain/n,rate));
                }
            }
        }
        return chain;
    }
    Section filters[2][256]{};
    Chain chainCache[2]{};
    std::vector<float> cachedValues;
    double cachedRate=0;
    double sr=48000;
    int mode=-1;
    juce::dsp::Oversampling<float> oversampler{2,1,juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple,true,true};
    Buffer latencyLine;
    int write=0;
    int latency()const override{return graphic?0:int(std::round(oversampler.getLatencyInSamples()));}
    bool use2x(double rate)const{
        if(graphic)return false;
        float setting=p(base(bands));return setting==1 || (setting==2 && rate<=50000);
    }
    void prepare(double rate,int n) override{
        sr=rate;mode=-1;write=0;cachedRate=0;cachedValues.reserve(controls.size());
        if(!graphic){oversampler.initProcessing(size_t(n));oversampler.reset();latencyLine.setSize(2,1+latency());latencyLine.clear();}
    }
    void process(Buffer& buf,juce::MidiBuffer&,double) override{
        const int m=int(p(0));
        bool filtered=false;
        if(!graphic)for(int i=0;i<bands;i++)if(p(base(i))>=4||(p(base(i))>0&&p(base(i)+2)!=0)){filtered=true;break;}
        bool up=use2x(sr)&&filtered&&p(2)>0;
        juce::dsp::AudioBlock<float> native(buf);
        auto block=up?oversampler.processSamplesUp(native):native;
        double rate=up?2*sr:sr;
        if(mode!=m){mode=m;for(auto& row:filters)for(auto& f:row)f={};}
        const double gain=pow(10.,p(1)/20.),mix=p(2)*.01;
        // Designing (above all the Contour solve) is costly: redo it only when a control or the rate changes.
        bool changed=rate!=cachedRate||cachedValues.size()!=controls.size();
        if(!changed)for(size_t k=0;k<controls.size();k++)if(cachedValues[k]!=p(int(k))){changed=true;break;}
        if(changed){
            cachedRate=rate;cachedValues.resize(controls.size());
            for(size_t k=0;k<controls.size();k++)cachedValues[k]=p(int(k));
            chainCache[0]=design(0,rate);chainCache[1]=design(1,rate);
        }
        const Chain (&chain)[2]=chainCache;
        int ids[2][256],count[2]{};
        for(int c=0;c<2;c++)for(int k=0;k<256;k++){
            if(chain[c].active[k])ids[c][count[c]++]=k;
            else filters[c][k]={};
        }
        for(int i=0;i<int(block.getNumSamples());i++){
            double l=block.getSample(0,i),r=block.getSample(1,i);
            double y[2]={m==2?(l+r)*.5:l,m==2?(l-r)*.5:r};
            for(int c=0;c<2;c++)for(int j=0;j<count[c];j++){
                int k=ids[c][j];y[c]=filters[c][k].tick(y[c],chain[c].co[k]);
            }
            block.setSample(0,i,float(gain*(l+mix*((m==2?y[0]+y[1]:y[0])-l))));
            block.setSample(1,i,float(gain*(r+mix*((m==2?y[0]-y[1]:y[1])-r))));
        }
        if(up)oversampler.processSamplesDown(native);
        if(!graphic){
            for(int i=0;i<buf.getNumSamples();++i){
                int next=(write+1)%latencyLine.getNumSamples();
                for(int c=0;c<2;++c){
                    latencyLine.setSample(c,write,buf.getSample(c,i));
                    if(!up)buf.setSample(c,i,latencyLine.getSample(c,next));
                }
                write=next;
            }
        }
    }
};
}



