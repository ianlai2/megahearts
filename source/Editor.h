// Included inside namespace pw in Suite.cpp
struct Panel final : AudioProcessorEditor, Timer, ListBoxModel, FileDragAndDropTarget {
    Processor& dev;
    Engine& e;
    Colour accent,fg{0xffecf0f6},muted{0xff96a5b5},dark{0xff101419},tile{0xff20262e};
    StringArray pages;
    std::vector<int> current;
    ListBox nav;
    OwnedArray<TextButton> buttons;
    TextButton *ab=nullptr,*scope=nullptr,*channel=nullptr;
    std::unique_ptr<FileChooser> chooser;
    ValueTree other;
    std::vector<ValueTree> back,forward;
    bool bank=false,spectrum=false,refOn=false;
    Rectangle<int> plot{194,109,740,202};
    int drag=-1,hover=-1,band=-1,which=0;
    float startVal=0;
    S hint;
    int splitDrag=-1;                    // Divide: split line being dragged (0-3)
    // Graph tools for Contour (31 fixed bands) and Vertex (up to 32 filters).
    std::vector<int> sel;                // selected bands
    std::vector<std::array<float,4>> grab; // start values per selected band: Hz, gain, Q, slope
    bool sculpt=false,rubbing=false,grabbing=false;
    float brush=1.5f;                    // sculpt brush width (bands, standard deviation)
    int deleteStage=0;                   // Contour two-step Delete with one channel edited
    Point<int> downAt;
    Rectangle<int> rubber;
    TextButton* tool=nullptr;
    std::unique_ptr<TextEditor> entry;   // value typed from the context menu
    int entryFor=-1;
    static constexpr int N=Processor::fftN;
    dsp::FFT fft{12};
    dsp::WindowingFunction<float> window{N,dsp::WindowingFunction<float>::hann};
    std::array<float,N*2> scratch{};
    std::array<float,N/2> levels{},reference{};
    explicit Panel(Processor& proc):AudioProcessorEditor(proc),dev(proc),e(*proc.eng),accent(inks[proc.id]){
        setSize(1016,690);
        for(auto& c:e.controls)pages.addIfNotAlreadyThere(c.group);
        nav.setModel(this);nav.setRowHeight(30);nav.setColour(ListBox::backgroundColourId,Colour(0xff161b21));
        nav.setBounds(12,109,162,536);addAndMakeVisible(nav);
        nav.updateContent();choose(dev.page);
        levels.fill(-100);
        auto button=[&](S name,int x,int y,int w,std::function<void()> action){
            auto* b=buttons.add(new TextButton(name));addAndMakeVisible(b);b->setBounds(x,y,w,28);
            b->setColour(TextButton::buttonColourId,tile);b->setColour(TextButton::textColourOffId,fg);
            b->onClick=action;
            return b;
        };
        button("Undo",438,20,62,[this]{travel(back,forward);});
        button("Redo",504,20,62,[this]{travel(forward,back);});
        ab=button("A  /  B",578,20,72,[this]{
            auto now=dev.snapshot();if(other.isValid())dev.apply(other);other=now;bank=!bank;
            ab->setButtonText(bank?"B  /  A":"A  /  B");back.clear();forward.clear();
        });
        ab->setColour(TextButton::textColourOffId,accent);
        button("Copy across",654,20,108,[this]{other=dev.snapshot();hint="Copied settings to the other bank";});
        button("Reset",774,20,67,[this]{
            remember();for(auto& c:e.controls){auto* p=c.parameter;p->beginChangeGesture();p->setValueNotifyingHost(p->getDefaultValue());p->endChangeGesture();}
            dev.setFile({});hint="Factory settings";});
        button("Load",853,20,68,[this]{file(1);});
        button("Save",925,20,68,[this]{file(2);});
        if(dev.supportsFile()){
            button("Open WAV",194,72,92,[this]{file(0);});
            button("Clear",290,72,54,[this]{remember();dev.setFile({});hint={};});
        }
        if(isEQ()){
            channel=button("Edit A",194,72,80,[this]{
                if(e.p(0)==0){remember();set(0,1);}
                which^=1;channel->setButtonText(which?"Edit B":"Edit A");
                if(dev.id==0)choose(1+4*which);
            });
            button("Capture",280,72,84,[this]{
                if(*std::max_element(levels.begin(),levels.end())<-80){hint="Feed audio through the EQ to capture a reference";return;}
                reference=levels;refOn=true;hint="Reference spectrum held";});
            button("Clear ref",369,72,84,[this]{refOn=false;hint={};});
            if(dev.id==0){
                button("Match",458,72,76,[this]{match();});
                tool=button("Select",539,72,84,[this]{sculpt=!sculpt;tool->setButtonText(sculpt?"Sculpt":"Select");
                    sel.clear();hint=sculpt?"Sculpt: drag to paint bands, scroll for brush size":"Select: drag bands, drag empty space to select";repaint();});
            }
        }else if(dev.id!=2){
            scope=button("Spectrum",838,72,96,[this]{spectrum=!spectrum;scope->setButtonText(spectrum?"Device":"Spectrum");});
        }
        setWantsKeyboardFocus(true);
        startTimerHz(25);
    }
    ~Panel()override{stopTimer();nav.setModel(nullptr);finish();}
    bool isEQ()const{return dev.id==0||dev.id==8;}
    void remember(){
        if(back.size()>=50)back.erase(back.begin());
        back.push_back(dev.snapshot());forward.clear();hint={};
    }
    void travel(std::vector<ValueTree>& from,std::vector<ValueTree>& to){
        if(from.empty())return;
        to.push_back(dev.snapshot());dev.apply(from.back());from.pop_back();hint={};
    }
    bool isInterestedInFileDrag(const StringArray& paths)override{
        return paths.size()==1&&((dev.supportsFile()&&paths[0].endsWithIgnoreCase(".wav"))||paths[0].endsWithIgnoreCase(".pwp"));
    }
    void filesDropped(const StringArray& paths,int,int)override{if(isInterestedInFileDrag(paths))read(File(paths[0]));}
    void read(File f){
        if(!f.existsAsFile())return;
        if(f.hasFileExtension("wav")&&dev.supportsFile()){
            AudioFormatManager manager;manager.registerBasicFormats();
            std::unique_ptr<AudioFormatReader> r(manager.createReaderFor(f));
            if(!r||r->lengthInSamples<1||r->sampleRate<8000||r->sampleRate>384000){hint="Unsupported WAV";return;}
            remember();dev.setFile(f.getFullPathName());hint="Loaded "+f.getFileName();return;
        }
        if(f.getSize()>4000000){hint="Patch too large";return;}
        auto v=ValueTree::fromXml(f.loadFileAsString());remember();
        hint=dev.apply(v)?"Loaded "+f.getFileName():"Incompatible patch for "+dev.getName();
    }
    void file(int kind){
        chooser=std::make_unique<FileChooser>(kind==0?"Import WAV":kind==1?"Load patch":"Save patch",File{},kind==0?"*.wav":"*.pwp");
        int flags=FileBrowserComponent::canSelectFiles|(kind==2?FileBrowserComponent::saveMode|FileBrowserComponent::warnAboutOverwriting:FileBrowserComponent::openMode);
        chooser->launchAsync(flags,[self=Component::SafePointer<Panel>(this),kind](const FileChooser& ch){
            if(!self)return;
            auto f=ch.getResult();if(f==File{})return;
            if(kind!=2)self->read(f);
            else self->hint=f.withFileExtension(".pwp").replaceWithText(self->dev.snapshot().toXmlString())?"Saved "+f.getFileName():"Unable to save patch";
        });
    }
    void choose(int index){
        dev.page=jlimit(0,pages.size()-1,index);
        current.clear();
        for(int k=0;k<int(e.controls.size());k++)if(e.controls[k].group==pages[dev.page])current.push_back(k);
        if(dev.id==0 && dev.page>0){which=dev.page>=5;if(channel)channel->setButtonText(which?"Edit B":"Edit A");}
        nav.selectRow(dev.page);nav.scrollToEnsureRowIsOnscreen(dev.page);repaint();
    }
    int getNumRows()override{return pages.size();}
    void selectedRowsChanged(int row)override{if(row>=0&&dev.page!=row)choose(row);}
    void text(Graphics& g,S str,Rectangle<int> r,float size,Colour col,int align=Justification::centredLeft,bool bold=false){
        g.setColour(col);g.setFont(Font(FontOptions(size,bold?Font::bold:Font::plain)));
        g.drawFittedText(str,r,align,1,.78f);
    }
    void paintListBoxItem(int row,Graphics& g,int w,int h,bool sel)override{
        if(row>=pages.size())return;
        if(sel){g.setColour(accent.withAlpha(.13f));g.fillRoundedRectangle(0,1,float(w),float(h-2),5);g.setColour(accent);g.fillRect(0,5,3,h-10);}
        text(g,S(row+1).paddedLeft('0',2),{10,0,24,h},12,sel?accent:muted);
        text(g,pages[row],{36,0,w-41,h},14,sel?accent:fg,Justification::centredLeft,sel);
    }
    void timerCallback()override{
        int w=dev.head.load();
        for(int j=0;j<N;j++)scratch[j]=dev.audio[(w+j)%N].load(std::memory_order_relaxed);
        window.multiplyWithWindowingTable(scratch.data(),N);fft.performFrequencyOnlyForwardTransform(scratch.data(),true);
        for(int j=0;j<N/2;j++)levels[j]=std::max(levels[j]-1.6f,Decibels::gainToDecibels(2*scratch[j]/N,-110.f));
        repaint();
    }
    float hz(float frac)const{return 20*std::pow(1000.f,frac);}
    float norm(float freq)const{return std::log10(freq/20)/3;}
    float xAt(float freq)const{return plot.getX()+14+norm(freq)*(plot.getWidth()-28);}
    float yAt(float db)const{return plot.getCentreY()-db*(dev.id==0?4.65f:2.8f);}
    float fracAt(int x)const{return jlimit(0.f,1.f,(x-plot.getX()-14)/float(plot.getWidth()-28));}
    float dbAt(int y)const{return (plot.getCentreY()-y)/(dev.id==0?4.65f:2.8f);}
    // Analyzer level at frequency f, linearly interpolated between FFT bins so the
    // low end (few bins per pixel column) draws as a curve, not a staircase.
    float spectrumAt(const std::array<float,N/2>& a,float f)const{
        float x=jlimit(1.f,float(N/2-2),f*N/float(dev.rate.load()));
        int i=int(x);float t=x-float(i);
        return a[size_t(i)]+(a[size_t(i+1)]-a[size_t(i)])*t;
    }
    int bin(float f)const{return jlimit(1,N/2-1,int(.5+f*N/dev.rate.load()));}
    void match(){
        if(!refOn||*std::max_element(levels.begin(),levels.end())<-80){hint="Capture a reference, then play the target audio";return;}
        remember();double sum=0;int count=0;float diff[31]{};
        for(int i=0;i<31;i++){
            int j=bin(centres[i]);
            if(levels[j]>-80&&reference[j]>-80){diff[i]=reference[j]-levels[j];sum+=diff[i];++count;}
        }
        for(int i=0;i<31;i++){
            int j=bin(centres[i]);
            if(levels[j]>-80&&reference[j]>-80)set(4+(e.p(0)?31*which:0)+i,float(std::clamp(diff[i]-sum/std::max(1,count),-12.,12.)));
        }
        hint="Matched active bands to held reference within 12 dB";
    }
    void graph(Graphics& g){
        Graphics::ScopedSaveState save(g);g.reduceClipRegion(plot);g.setColour(dark);g.fillRect(plot);
        if(!isEQ()&&dev.id!=2&&!spectrum){
            drawVisual(g,plot,dev.id,e,accent,dev.page);return;
        }
        int bottom=plot.getBottom();
        for(int f:{20,50,100,200,500,1000,2000,5000,10000,20000}){
            int x=int(xAt(float(f)));g.setColour(Colour(0xff242932));g.drawVerticalLine(x,float(plot.getY()),float(bottom-20));
            text(g,f<1000?S(f):S(f/1000)+"k",{x-15,bottom-19,30,17},11,muted,Justification::centred);
        }
        auto line=[&](auto fn,Colour col,float width,bool fill){
            Path p;for(int j=0;j<=480;j++){
                auto f=hz(j/480.f);float x=xAt(f),y=jlimit(float(plot.getY()+1),float(bottom-20),float(fn(f)));
                if(!j)p.startNewSubPath(x,y);else p.lineTo(x,y);
            }
            g.setColour(col);g.strokePath(p,PathStrokeType(width));
            if(fill){p.lineTo(xAt(20000),float(bottom-19));p.lineTo(xAt(20),float(bottom-19));p.closeSubPath();
                g.setGradientFill(ColourGradient(col.withAlpha(.24f),0,float(plot.getY()),col.withAlpha(.02f),0,float(bottom),false));g.fillPath(p);}
        };
        line([&](float f){return plot.getY()+12-spectrumAt(levels,f)*1.9f;},spectrum?accent:muted.withAlpha(.55f),1.3f,true);
        if(refOn)line([&](float f){return plot.getY()+12-spectrumAt(reference,f)*1.9f;},Colour(0xffe09b73),1,false);
        if(isEQ()){
            auto& eq=static_cast<Equalizer&>(e);double rate=dev.rate.load();if(eq.use2x(rate))rate*=2;
            g.setColour(muted.withAlpha(.45f));g.drawHorizontalLine(plot.getCentreY(),float(plot.getX()),float(plot.getRight()));
            for(int c=int(e.p(0)>0);c>=0;c--){
                auto chain=eq.design(c,rate);
                line([&](float f){return yAt(float(chain.db(f,rate)));},c?Colour(0xffffbd70):accent,1.8f,false);
            }
            for(int j=0;j<(dev.id==0?31:Equalizer::bands);j++){
                int b=Equalizer::base(j);
                if(dev.id==8&&!e.p(b))continue;
                float x=xAt(dev.id==0?centres[j]:e.p(b+1)*std::exp2(e.p(3)/12.f));
                float y=yAt(dev.id==0?e.p(4+31*(e.p(0)?which:0)+j):e.p(b+2));
                float r=dev.id==0?3.5f:6.f;
                bool on=selected(j);
                if(on)r+=1.5f;
                g.setColour(on?(which&&e.p(0)?Colour(0xffffbd70):accent):dark);g.fillEllipse(x-r,y-r,2*r,2*r);
                g.setColour((dev.id==8?e.p(b+5)==2:which&&e.p(0))?Colour(0xffffbd70):accent);
                g.drawEllipse(x-r,y-r,2*r,2*r,1.8f);
                if(dev.id==8)text(g,S(j+1),{int(x)-13,int(y)-26,26,18},12,fg,Justification::centred);
            }
            if(rubbing){g.setColour(accent.withAlpha(.1f));g.fillRect(rubber);g.setColour(accent.withAlpha(.7f));g.drawRect(rubber,1);}
        }else if(dev.id==2){
            double rate=dev.rate.load();
            auto co=Coeff::make(7,e.p(1),e.p(2),0,rate);
            auto delay=[&](double f){
                double w=tau*f/rate;
                return -std::arg(co.eval(std::polar(1.,-w-.000001))/co.eval(std::polar(1.,-w+.000001)))*.5e6*e.p(0)*1000/rate;
            };
            double scale=std::max(.01,std::max(delay(e.p(1)),delay(20)));
            line([&](float f){return bottom-21-delay(f)*145./scale;},accent,2,true);
            g.setColour(accent);g.drawVerticalLine(int(xAt(e.p(1))),float(plot.getY()),float(bottom-20));
            text(g,"GROUP DELAY    "+S(delay(e.p(1)),2)+" ms at centre",plot.reduced(14,6).removeFromTop(22),13,fg);
        }
    }
    Rectangle<int> cell(int slot)const{
        int n=int(current.size());int cols=n<=6?n:(n+1)/2;
        int w=740/cols,h=n<=6?265:132;
        return Rectangle<int>(194+(slot%cols)*w,363+(slot/cols)*h,w-4,h-4);
    }
    S display(int k){return controlText(e,k);}
    void paint(Graphics& g)override{
        g.fillAll(Colour(0xff161b21));g.setColour(Colour(0xff11151a));g.fillRect(0,0,getWidth(),67);
        g.setColour(accent);
        for(int k=0;k<4;k++)g.drawLine(21.f+6*k,42.f,28.f+6*k,22.f+4*(3-k),3.f);
        text(g,names[dev.id],{65,8,147,48},29,fg,Justification::centredLeft,true);
        text(g,descriptions[dev.id],{214,12,212,42},14,accent,Justification::centredLeft,true);
        text(g,"PRISM   /   WORKS",{21,72,140,28},13,muted,Justification::centredLeft,true);
        if(dev.supportsFile()){
            S wave=dev.fileName();
            text(g,wave.isEmpty()?"Drop a WAV here":(File(wave).existsAsFile()?"":"Missing   /   ")+File(wave).getFileName(),{356,72,468,28},14,muted);
        }else if(isEQ()){
            text(g,e.p(0)==0?"LINKED":e.p(0)==1?"A   LEFT       B   RIGHT":"A   MID       B   SIDE",{572,72,358,28},13,muted,Justification::centredRight);
        }else text(g,dev.id==2?"GROUP DELAY   /   Drag to tune":"SIGNAL PATH",{194,72,470,28},13,muted);
        graph(g);
        text(g,pages[dev.page],{195,316,500,42},20,fg,Justification::centredLeft,true);
        text(g,S(current.size())+" CONTROLS",{710,316,220,42},12,muted,Justification::centredRight);
        for(int k=0;k<int(current.size());k++){
            int idx=current[k];auto& c=e.controls[idx];auto r=cell(k);auto centre=r.getCentre();
            bool hot=idx==hover||drag==idx;
            g.setColour(hot?Colour(0xff2b333d):tile);g.fillRoundedRectangle(r.toFloat(),7);
            float a=-2.42f,b=2.42f,t=a+(b-a)*c.parameter->getValue();
            bool small=r.getHeight()<150;
            text(g,c.label,r.withHeight(small?37:55),small?14.f:16.f,fg,Justification::centred,true);
            if(c.options.isEmpty()){
                float radius=small?26.f:jmin(63.f,float(r.getWidth())*.31f);
                float x=float(centre.x),y=float(centre.y)+3;
                auto arc=[&](float start,float end,Colour colour){
                    Path path;path.addCentredArc(x,y,radius,radius,0,start,end,true);g.setColour(colour);
                    g.strokePath(path,PathStrokeType(small?3.2f:4.6f,PathStrokeType::curved,PathStrokeType::rounded));
                };
                arc(a,b,Colour(0xff3d4650));arc(c.lo<0&&c.hi>0?a+(b-a)*c.parameter->convertTo0to1(0):a,t,accent);
                g.setColour(Colour(0xff141920));g.fillEllipse(x-radius+5,y-radius+5,2*radius-10,2*radius-10);
                g.setColour(accent);g.drawLine(x+sin(t)*radius*.39f,y-cos(t)*radius*.39f,x+sin(t)*(radius-7),y-cos(t)*(radius-7),2.6f);
                text(g,display(idx),r.withTop(r.getBottom()-(small?36:60)),small?15.f:18.f,accent,Justification::centred);
            }else{
                auto box=r.withSizeKeepingCentre(r.getWidth()-14,42);
                g.setColour(dark);g.fillRoundedRectangle(box.toFloat(),5);
                text(g,display(idx),box.reduced(4,0),15,accent,Justification::centred,true);
                int y=box.getBottom()+10;
                g.setColour(muted);g.drawLine(centre.x-4.f,float(y),float(centre.x),y+4.f,1.5f);g.drawLine(float(centre.x),y+4.f,centre.x+4.f,float(y),1.5f);
            }
        }
        for(int k=0;k<4;k++){
            int x=956+(k%2)*17,y=k<2?137:416;
            float db=Decibels::gainToDecibels(dev.meter[k].load(),-60.f);
            int level=int(jlimit(0.f,1.f,(db+60)/60)*210);
            g.setColour(dark);g.fillRect(x,y,11,210);g.setColour(db>0?Colour(0xffff6969):accent);g.fillRect(x,y+210-level,11,level);
            if(!(k%2))text(g,k?"OUT":"IN",{942,y-27,56,22},12,muted,Justification::centred,true);
        }
        g.setColour(Colour(0xff282f38));g.fillRect(16,649,984,1);
        S footer="Drag vertically    /    Shift for fine control    /    Double-click to reset";
        if(dev.id==0)footer=sculpt?"Drag to paint bands    /    Scroll for brush size    /    Capture then Match"
            :"Drag a band or a selection    /    Shift for fine    /    Delete resets    /    Capture then Match";
        if(dev.id==8)footer="Click the 0 dB line to add    /    Shift fine    /    Alt Q    /    Ctrl slope    /    Scroll Q    /    Delete removes";
        if(hint.isNotEmpty())footer=hint;
        if(hover>=0)footer=e.controls[hover].group+"    /    "+e.controls[hover].label+"     "+display(hover);
        text(g,footer,{20,651,705,36},14,muted);
        text(g,S(dev.rate.load()/1000,1)+" kHz     /     "+S(dev.getLatencySamples())+" samples",{728,651,263,36},13,muted,Justification::centredRight);
    }
    int find(Point<int> pos)const{
        for(int i=0;i<int(current.size());i++)if(cell(i).contains(pos))return current[i];
        return -1;
    }
    void set(int k,float value){
        auto* p=e.controls[k].parameter;auto val=p->convertTo0to1(jlimit(e.controls[k].lo,e.controls[k].hi,value));
        if(drag!=k)p->beginChangeGesture();
        p->setValueNotifyingHost(val);
        if(drag!=k)p->endChangeGesture();
    }
    void finish(){
        if(drag>=0)e.controls[drag].parameter->endChangeGesture();
        if(splitDrag>=0)e.controls[static_cast<const Rack&>(e).crossover[splitDrag]].parameter->endChangeGesture();
        splitDrag=-1;
        drag=-1;band=-1;grabbing=false;
        if(rubbing){rubbing=false;hint=sel.empty()?S():S(int(sel.size()))+" selected    /    drag to move, Delete to "+(dev.id==8?"remove":"reset");repaint();}
    }
    void mouseMove(const MouseEvent& ev)override{
        hover=find(ev.getPosition());
        bool overSplit=canDragSplits()&&plot.contains(ev.getPosition())&&nearestSplit(ev.x)>=0;
        setMouseCursor(overSplit?MouseCursor::LeftRightResizeCursor:MouseCursor::NormalCursor);
    }
    void mouseExit(const MouseEvent&)override{hover=-1;}
    int nearest(int x,int y){
        float best=18.f;int found=-1;
        for(int j=0;j<Equalizer::bands;j++){
            int b=Equalizer::base(j);
            if(e.p(b)==0)continue;
            float d=std::hypot(xAt(e.p(b+1)*std::exp2(e.p(3)/12.f))-x,yAt(e.p(b+2))-y);
            if(d<best){best=d;found=j;}
        }
        return found;
    }
    // Graph tools -----------------------------------------------------------
    int gainControl(int j)const{return dev.id==0?4+(e.p(0)?31*which:0)+j:Equalizer::base(j)+2;}
    bool bandShown(int j)const{return dev.id==0||e.p(Equalizer::base(j))>0;}
    int bandCount()const{return dev.id==0?31:Equalizer::bands;}
    Point<float> handle(int j)const{
        float f=dev.id==0?centres[j]:e.p(Equalizer::base(j)+1)*std::exp2(e.p(3)/12.f);
        return {xAt(f),yAt(e.p(gainControl(j)))};
    }
    int handleAt(Point<int> p)const{
        int found=-1;float best=dev.id==0?14.f:18.f;
        for(int j=0;j<bandCount();j++)if(bandShown(j)){
            float d=handle(j).getDistanceFrom(p.toFloat());
            if(d<best){best=d;found=j;}
        }
        return found;
    }
    bool selected(int j)const{return std::find(sel.begin(),sel.end(),j)!=sel.end();}
    void startGrab(){
        grab.clear();
        for(int j:sel){
            int b=dev.id==0?0:Equalizer::base(j);
            grab.push_back({dev.id==0?0.f:e.p(b+1),e.p(gainControl(j)),dev.id==0?0.f:e.p(b+3),dev.id==0?0.f:e.p(b+4)});
        }
        grabbing=true;
    }
    // Shift is fine (1/10). Vertex: Alt drags Q, Ctrl drags slope; a cut or notch
    // maps vertical movement to Q. Cut filters snap Q to 0.707, and at 6 dB/oct Q is 0.707.
    void dragGroup(const MouseEvent& ev){
        float fine=ev.mods.isShiftDown()?.1f:1.f;
        float ddb=(dbAt(ev.y)-dbAt(downAt.y))*fine;
        float octaves=float(ev.x-downAt.x)/float(plot.getWidth()-28)*3*std::log2(10.f)*fine;
        for(size_t i=0;i<sel.size()&&i<grab.size();i++){
            auto& g0=grab[i];int j=sel[i];
            if(dev.id==0){set(gainControl(j),g0[1]+ddb);continue;}
            int b=Equalizer::base(j);int shape=int(e.p(b));bool cut=shape==5||shape==6;
            float q=g0[2];bool setQ=false;
            if(ev.mods.isCtrlDown())set(b+4,float(jlimit(0,7,int(std::lround(g0[3]-float(ev.y-downAt.y)*fine/30.f)))));
            else if(ev.mods.isAltDown()){q=g0[2]*std::exp2(-float(ev.y-downAt.y)*fine/60.f);setQ=true;}
            else{
                set(b+1,g0[0]*std::exp2(octaves));
                if(shape>=4){q=g0[2]*std::exp2(ddb/6.f);setQ=true;}
                else set(b+2,g0[1]+ddb);
            }
            if(cut&&e.p(b+4)<.5f){q=.707f;setQ=true;}
            else if(cut&&setQ&&std::abs(std::log2(q/.707f))<.1f)q=.707f;
            if(setQ)set(b+3,q);
        }
    }
    void paintBrush(const MouseEvent& ev){
        float mid=fracAt(ev.x)*30.f,target=dbAt(ev.y);
        int from=jmax(0,int(std::ceil(mid-3*brush))),to=jmin(30,int(std::floor(mid+3*brush)));
        for(int j=from;j<=to;j++){
            float w=std::exp(-.5f*(j-mid)*(j-mid)/(brush*brush));
            int k=gainControl(j);set(k,e.p(k)+(target-e.p(k))*w);
        }
    }
    // Contour: with one channel edited, the first Delete copies the other channel's
    // values and a second Delete sets 0 dB. Vertex: Delete removes the filters.
    void deleteSelected(){
        if(sel.empty())return;
        remember();
        if(dev.id==8){for(int j:sel)set(Equalizer::base(j),0);sel.clear();hint="Filters removed";}
        else{
            bool split=e.p(0)>0,copied=false;
            if(split&&deleteStage==0)for(int j:sel){
                int other=4+31*(1-which)+j;
                if(std::abs(e.p(other)-e.p(gainControl(j)))>1e-4f){set(gainControl(j),e.p(other));copied=true;}
            }
            if(copied){deleteStage=1;hint="Copied the other channel. Delete again for 0 dB";}
            else{for(int j:sel)set(gainControl(j),0);deleteStage=0;hint="Bands reset to 0 dB";}
        }
        repaint();
    }
    void graphDown(const MouseEvent& ev){
        downAt=ev.getPosition();deleteStage=0;
        if(dev.id==0&&sculpt){remember();band=0;paintBrush(ev);return;}
        int h=handleAt(ev.getPosition());
        if(h<0&&dev.id==8&&std::abs(ev.y-yAt(0))<=12.f){
            for(int i=0;i<Equalizer::bands;i++)if(!e.p(Equalizer::base(i))){
                remember();h=i;int b=Equalizer::base(i);
                set(b,1);set(b+1,hz(fracAt(ev.x))/std::exp2(e.p(3)/12.f));set(b+5,e.p(0)?float(which+1):0.f);break;
            }
            if(h<0){hint="All bands in use";return;}
            sel={h};
        }else if(h<0){sel.clear();rubbing=true;rubber=Rectangle<int>(downAt,downAt);return;}
        else remember();
        if(!selected(h))sel={h};
        if(dev.id==8)choose(1+h);
        startGrab();
    }
    void graphDrag(const MouseEvent& ev){
        if(rubbing){
            rubber=Rectangle<int>(downAt,ev.getPosition());sel.clear();
            for(int j=0;j<bandCount();j++)if(bandShown(j)&&rubber.toFloat().expanded(1.f).contains(handle(j)))sel.push_back(j);
            repaint();
        }else if(grabbing)dragGroup(ev);
    }
    // Divide split lines in the plot. Geometry matches VisualRack.h: 20 Hz-20 kHz
    // over 656 px from x=52. Only splits between two enabled bands are shown.
    bool canDragSplits()const{return dev.id==5&&!spectrum;}
    float splitX(float hz)const{return plot.getX()+52.f+656.f*std::log10(hz/20.f)/3.f;}
    int nearestSplit(int x)const{
        auto& r=static_cast<const Rack&>(e);
        int found=-1;float best=9.f;
        for(int s=0;s<4;s++){
            bool higher=false;
            for(int b=s+2;b<=5;b++)higher|=r.bandOn(b);
            if(!r.bandOn(s+1)||!higher)continue;
            float d=std::abs(splitX(r.splitFrequency(s))-float(x));
            if(d<best){best=d;found=s;}
        }
        return found;
    }
    void dragSplit(int x){
        auto& r=static_cast<const Rack&>(e);
        float hz=20.f*std::pow(1000.f,(float(x)-plot.getX()-52.f)/656.f);
        // Store the neighbour-limited value itself, so knob and line agree and
        // splits cannot pass each other.
        float norm=jlimit(0.f,1.f,r.effectiveSplit(splitDrag,jlimit(0.f,1.f,Rack::splitNorm(jlimit(60.f,12000.f,hz)))));
        e.controls[r.crossover[splitDrag]].parameter->setValueNotifyingHost(norm);
    }
    // Every menu goes through here, so the offscreen test tool can pick an item
    // synchronously (pwMenuHook) instead of opening a real popup window.
    void popup(PopupMenu menu,Point<int> at,std::function<void(int)> done){
        if(pwMenuHook){done(pwMenuHook(menu));return;}
        menu.showMenuAsync(PopupMenu::Options().withTargetComponent(this).withTargetScreenArea({at.x,at.y,1,1}),
            [self=Component::SafePointer<Panel>(this),done](int id){if(self)done(id);});
    }
    // Right-click menu on a control: type a value, or reset it to its default.
    void controlMenu(int k,Point<int> screen){
        auto& c=e.controls[k];
        PopupMenu menu;
        menu.addSectionHeader(c.label+"  "+display(k));
        menu.addItem(1,"Enter value...");
        menu.addItem(2,"Reset to default");
        popup(menu,screen,[this,k](int id){
            if(id==1)beginEntry(k);
            if(id==2){remember();set(k,e.controls[k].initial);}
        });
    }
    void beginEntry(int k){
        int slot=-1;
        for(int i=0;i<int(current.size());i++)if(current[i]==k)slot=i;
        if(slot<0)return;
        auto r=cell(slot);bool small=r.getHeight()<150;
        entry=std::make_unique<TextEditor>();entryFor=k;
        entry->setBounds(r.withTop(r.getBottom()-(small?36:60)).reduced(10,4));
        entry->setJustification(Justification::centred);
        entry->setFont(Font(FontOptions(small?15.f:18.f)));
        entry->setColour(TextEditor::backgroundColourId,dark);entry->setColour(TextEditor::textColourId,fg);
        entry->setColour(TextEditor::outlineColourId,accent);entry->setColour(TextEditor::focusedOutlineColourId,accent);
        entry->setText(display(k),false);entry->selectAll();
        entry->onReturnKey=[this]{commitEntry();};
        entry->onEscapeKey=[this]{closeEntry();};
        entry->onFocusLost=[this]{closeEntry();};
        addAndMakeVisible(*entry);entry->grabKeyboardFocus();
    }
    // Parse with the parameter's own text-to-value, so typed text and display agree.
    void commitEntry(){
        if(!entry||entryFor<0)return;
        auto* p=e.controls[entryFor].parameter;
        auto text=entry->getText().trim();
        if(text.isNotEmpty()){remember();p->beginChangeGesture();p->setValueNotifyingHost(jlimit(0.f,1.f,p->getValueForText(text)));p->endChangeGesture();}
        closeEntry();
    }
    void closeEntry(){
        if(!entry)return;
        auto old=std::move(entry);entryFor=-1;
        old->onFocusLost=nullptr;removeChildComponent(old.get());
        MessageManager::callAsync([o=std::shared_ptr<TextEditor>(old.release())]{});
        repaint();
    }
    bool keyPressed(const KeyPress& key)override{
        auto mods=key.getModifiers();
        auto code=CharacterFunctions::toUpperCase(juce_wchar(key.getKeyCode()));
        if(mods.isCommandDown()&&!mods.isShiftDown()&&code=='Z'){travel(back,forward);hint="Undo";repaint();return true;}
        if(mods.isCommandDown()&&(code=='Y'||(mods.isShiftDown()&&code=='Z'))){travel(forward,back);hint="Redo";repaint();return true;}
        if(isEQ()&&(key.isKeyCode(KeyPress::deleteKey)||key.isKeyCode(KeyPress::backspaceKey))&&!sel.empty()){deleteSelected();return true;}
        if(isEQ()&&key.isKeyCode(KeyPress::escapeKey)&&!sel.empty()){sel.clear();repaint();return true;}
        if(isEQ()&&key.isKeyCode(KeyPress::tabKey)&&e.p(0)>0){
            which^=1;deleteStage=0;if(channel)channel->setButtonText(which?"Edit B":"Edit A");
            if(dev.id==0)choose(1+4*which);
            repaint();return true;
        }
        return false;
    }
    void mouseDown(const MouseEvent& ev)override{
        finish();closeEntry();grabKeyboardFocus();int k=find(ev.getPosition());
        if(k>=0&&ev.mods.isPopupMenu()){controlMenu(k,ev.getScreenPosition());return;}
        if(k>=0){
            auto& c=e.controls[k];
            if(c.options.size()){
                PopupMenu menu;
                for(int j=0;j<c.options.size();j++)menu.addItem(j+1,c.options[j],true,j==int(e.p(k)));
                popup(menu,ev.getScreenPosition(),[this,k](int id){if(id>0){remember();set(k,float(id-1));}});
            }else{remember();drag=k;startVal=c.parameter->getValue();c.parameter->beginChangeGesture();}
        }else if(plot.contains(ev.getPosition())&&canDragSplits()&&!ev.mods.isPopupMenu()&&nearestSplit(ev.x)>=0){
            remember();splitDrag=nearestSplit(ev.x);
            e.controls[static_cast<const Rack&>(e).crossover[splitDrag]].parameter->beginChangeGesture();
            dragSplit(ev.x);
        }else if(plot.contains(ev.getPosition())&&isEQ()&&ev.mods.isPopupMenu()&&dev.id==8){
            int j=handleAt(ev.getPosition());
            if(j>=0){remember();set(Equalizer::base(j),0);sel.clear();}
        }else if(plot.contains(ev.getPosition())&&isEQ()&&!ev.mods.isPopupMenu())graphDown(ev);
        else if(plot.contains(ev.getPosition())&&dev.id==2){remember();band=0;mouseDrag(ev);}
    }
    void mouseDrag(const MouseEvent& ev)override{
        if(splitDrag>=0){dragSplit(ev.x);return;}
        if(drag>=0){
            auto* p=e.controls[drag].parameter;
            p->setValueNotifyingHost(jlimit(0.f,1.f,startVal-ev.getDistanceFromDragStartY()/(ev.mods.isShiftDown()?2000.f:180.f)));
        }else if(rubbing||grabbing)graphDrag(ev);
        else if(band>=0){
            if(dev.id==2)set(1,hz(fracAt(ev.x)));
            else if(dev.id==0&&sculpt)paintBrush(ev);
        }
    }
    void mouseUp(const MouseEvent&)override{finish();}
    void mouseDoubleClick(const MouseEvent& ev)override{
        int k=find(ev.getPosition());
        if(k>=0){remember();set(k,e.controls[k].initial);}
    }
    void mouseWheelMove(const MouseEvent& ev,const MouseWheelDetails& wheel)override{
        int k=find(ev.getPosition());
        if(plot.contains(ev.getPosition())&&dev.id==0&&sculpt){
            brush=jlimit(.5f,8.f,brush*std::exp2(wheel.deltaY));hint="Brush size "+S(brush,1)+" bands";repaint();return;
        }
        if(plot.contains(ev.getPosition())&&dev.id==8){int i=nearest(ev.x,ev.y);if(i>=0)k=Equalizer::base(i)+3;}
        if(k>=0){
            remember();auto& c=e.controls[k];auto* p=c.parameter;
            if(c.options.size()||c.step==1)set(k,e.p(k)+(wheel.deltaY>0?1.f:-1.f));
            else set(k,p->convertFrom0to1(jlimit(0.f,1.f,p->getValue()+wheel.deltaY*(ev.mods.isShiftDown()?.01f:.15f))));
        }
    }
};
AudioProcessorEditor* Processor::createEditor(){return new Panel(*this);}
