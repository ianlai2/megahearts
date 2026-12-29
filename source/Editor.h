// Included inside namespace pw in Suite.cpp
struct Panel final : Component, Timer, ListBoxModel, FileDragAndDropTarget {
    Processor& dev;
    Engine& e;
    Colour accent,fg{0xffecf0f6},muted{0xff96a5b5},dark{0xff101419},tile{0xff20262e};
    StringArray pages;                   // control groups in creation order; dev.page indexes this
    std::vector<int> order;              // list row -> page: the editor's own order
    std::vector<StringArray> picks;      // option names of controls that are choices on a 0..1 range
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
    bool sculpt=false,pencil=false,rubbing=false,grabbing=false;
    Point<int> penAt;
    int addShape=1;                      // Vertex: type for new filters (0 = chosen by position)
    int matchAmount=100,matchDetail=2;   // Contour Match: percent; 0 broad, 1 medium, 2 every band
    bool matchInvert=false;
    // Visible range of the EQ graphs: pan and zoom on the axis labels.
    float viewLo=20,viewHi=20000,viewDb=0,viewZoom=1;
    int axisDrag=0;                      // 1 frequency, 2 gain, 3 both (middle button)
    std::array<float,3> axisStart{};
    float brush=1.5f;                    // sculpt brush width (bands, standard deviation)
    int deleteStage=0;                   // Contour two-step Delete with one channel edited
    Point<int> downAt;
    Rectangle<int> rubber;
    TextButton* tool=nullptr;
    int analyzerMode=0;                  // 0 exact, 1 third-octave bars, 2 octave bars
    float falloff=1.6f;                  // dB per timer tick (25 Hz)
    std::unique_ptr<TextEditor> entry;   // value typed from the context menu
    int entryFor=-1;
    int nameFor=-1;                      // macro being renamed in the entry field
    int envDrag=-1,envSet=0;             // Orbit envelope point 0-2, and which of the two envelopes
    std::array<float,4> envStart{};
    float envScale=1;
    bool keysOpen=false;                 // Orbit keyboard over the plot
    int keysLow=36,keyHeld=-1;
#if defined(PW_ORBIT_INPUT)
    pwvis::OrbitMouse orbitMouse;        // owned by Codex, defined in VisualOrbit.h
#endif
    static constexpr int N=Processor::fftN;
    dsp::FFT fft{12};
    dsp::WindowingFunction<float> window{N,dsp::WindowingFunction<float>::hann};
    std::array<float,N*2> scratch{};
    std::array<float,N/2> levels{},reference{},sideLevels{};
    int refSource=0;                     // 0 held spectrum, 1 live sidechain
    explicit Panel(Processor& proc):dev(proc),e(*proc.eng),accent(inks[proc.id]){
        setSize(1016,690);
        for(auto& c:e.controls){
            if(!rackHidesGroup(c.group))pages.addIfNotAlreadyThere(c.group);
            StringArray names;
            if(c.options.isEmpty()&&!c.boolean&&c.normText&&c.hostSteps>=2&&c.hostSteps<=16)
                for(int i=0;i<c.hostSteps;i++)names.add(c.normText(double(i)/(c.hostSteps-1),64));
            picks.push_back(names);
        }
        for(int i=0;i<pages.size();i++)order.push_back(i);
        if(dev.id==5||dev.id==6||dev.id==9)
            std::stable_sort(order.begin(),order.end(),[this](int a,int b){return pageRank(pages[a])<pageRank(pages[b]);});
        nav.setModel(this);nav.setRowHeight(30);nav.setColour(ListBox::backgroundColourId,Colour(0xff161b21));
        nav.getVerticalScrollBar().setColour(ScrollBar::thumbColourId,accent.withAlpha(.6f));
        nav.setBounds(12,109,162,536);addAndMakeVisible(nav);
        nav.updateContent();choose(dev.page<0?order[0]:dev.page);
        levels.fill(-100);sideLevels.fill(-110);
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
                if(!split()){remember();set(equaliser().linkIx(),0);}
                which^=1;channel->setButtonText(which?"Edit B":"Edit A");
                if(dev.id==0)choose(1+4*which);
            });
            button("Reference",280,72,84,[this]{referenceMenu(Desktop::getMousePosition());});
            button("Clear ref",369,72,84,[this]{refOn=false;refSource=0;hint={};});
            if(dev.id==0){
                button("Match",458,72,76,[this]{matchMenu(Desktop::getMousePosition());});
                tool=button("Select",539,72,84,[this]{
                    if(sculpt)sculpt=false;else if(pencil){pencil=false;sculpt=true;}else pencil=true;
                    tool->setButtonText(sculpt?"Sculpt":pencil?"Pencil":"Select");sel.clear();
                    hint=sculpt?"Sculpt: drag to paint bands, scroll for brush size":pencil?"Pencil: draw the curve freehand":"Select: drag bands, drag empty space to select";repaint();});
            }
            if(dev.id==8)tool=button("Add: Peak",458,72,130,[this]{addMenu(Desktop::getMousePosition());});
        }else if(dev.id!=2){
            scope=button("Spectrum",838,72,96,[this]{spectrum=!spectrum;scope->setButtonText(spectrum?"Device":"Spectrum");});
        }
        setWantsKeyboardFocus(true);
        installPresetUI();
        installTableBrowser();
        startTimerHz(25);
    }
    ~Panel()override{stopTimer();nav.setModel(nullptr);finish();}
    // Presets.h and EditorInput.h are members of Panel, owned by Codex (issue #4).
    #include "EditorInput.h"
    #include "Presets.h"
    // Owned by mh-vqa-rack: Divide and Relay lane buttons, slots and modulation.
    #include "EditorSlots.h"
    #include "EditorModulation.h"
    #include "EditorFilters.h"
    // Owned by mh-tables-2: browser for tables and impulses (Imprint, Prism, Fold).
    #include "TableBrowser.h"
    // Sources first, then lanes or bands, mixing, macros, modulators and automation.
    // Groups that are not listed (lanes, bands) keep their own order in the middle.
    static int pageRank(const S& page){
        static const char* before[]={"Generator","Sample","Cross mod","Voice","Crossover","Routing"};
        static const char* after[]={"Mixer","Macros","Envelopes","LFO","ENV","MIDI","Pitch","Matrix","Automation"};
        for(int i=0;i<6;i++)if(page.startsWith(before[i]))return i;
        for(int i=0;i<9;i++)if(page.startsWith(after[i]))return 7+i;
        return 6;
    }
    // Controls with a few named options are drawn as a box that opens a menu, also when
    // the host sees them as a stepped 0..1 parameter.
    const StringArray& items(int k)const{auto& c=e.controls[size_t(k)];return c.options.size()?c.options:picks[size_t(k)];}
    int itemIndex(int k)const{
        auto& c=e.controls[size_t(k)];if(c.options.size())return int(e.p(k));
        const int n=picks[size_t(k)].size();return jlimit(0,n-1,int(std::floor(c.parameter->getValue()*float(n-1)+.5f)));
    }
    void setItem(int k,int i){
        const int n=items(k).size();i=jlimit(0,n-1,i);
        set(k,e.controls[size_t(k)].options.size()?float(i):float(i)/float(n-1));
    }
    bool isEQ()const{return dev.id==0||dev.id==8;}
    // Contour and Vertex: controls are addressed by name, see the layout notes in Filters.h.
    Equalizer& equaliser()const{return static_cast<Equalizer&>(e);}
    bool split()const{return isEQ()&&!equaliser().linked();}   // channels are edited separately
    int field(int j,Equalizer::Field f)const{return Equalizer::ctl(j,f);}
    float bandFreq(int j)const{return float(dev.id==0?Equalizer::thirdOctave(j):Equalizer::bandHz(e.p(field(j,Equalizer::Freq)),e.p(Equalizer::Offset)));}
    void remember(){record(dev.snapshot());}
    void record(ValueTree before){
        if(back.size()>=50)back.erase(back.begin());
        back.push_back(before);forward.clear();hint={};
    }
    void travel(std::vector<ValueTree>& from,std::vector<ValueTree>& to){
        if(from.empty())return;
        to.push_back(dev.snapshot());dev.apply(from.back());from.pop_back();rackTick();hint={};
    }
    bool isInterestedInFileDrag(const StringArray& paths)override{
        return paths.size()==1&&(((dev.supportsFile()||isEQ())&&paths[0].endsWithIgnoreCase(".wav"))||(dev.supportsFile()&&paths[0].endsWithIgnoreCase(".flac"))||paths[0].endsWithIgnoreCase(".pwp"));
    }
    void filesDropped(const StringArray& paths,int,int)override{if(isInterestedInFileDrag(paths))read(File(paths[0]));}
    void read(File f){
        if(!f.existsAsFile())return;
        if(f.hasFileExtension("wav")&&isEQ()){referenceFrom(f);repaint();return;}
        if(f.hasFileExtension("wav;flac")&&dev.supportsFile()){
            AudioFormatManager manager;manager.registerBasicFormats();
            std::unique_ptr<AudioFormatReader> r(manager.createReaderFor(f));
            if(!r||r->lengthInSamples<1||r->sampleRate<8000||r->sampleRate>384000){hint="Unsupported audio file";return;}
            remember();dev.setFile(f.getFullPathName());hint="Loaded "+f.getFileName();return;
        }
        if(f.getSize()>4000000){hint="Patch too large";return;}
        // Only a patch that loads becomes an undo step; a rejected one keeps Redo.
        auto before=dev.snapshot();
        bool ok=dev.apply(dev.presetTree(ValueTree::fromXml(f.loadFileAsString()),true));
        if(ok)record(before);
        hint=ok?"Loaded "+f.getFileName():"Incompatible patch for "+dev.getName();repaint();
    }
    void file(int kind){
        chooser=std::make_unique<FileChooser>(kind==0?(isEQ()?"Reference from WAV":"Import audio"):kind==1?"Load patch":"Save patch",File{},kind==0?(isEQ()?"*.wav":"*.wav;*.flac"):"*.pwp");
        int flags=FileBrowserComponent::canSelectFiles|(kind==2?FileBrowserComponent::saveMode|FileBrowserComponent::warnAboutOverwriting:FileBrowserComponent::openMode);
        chooser->launchAsync(flags,[self=Component::SafePointer<Panel>(this),kind](const FileChooser& ch){
            if(!self)return;
            auto f=ch.getResult();if(f==File{})return;
            if(kind!=2)self->read(f);
            else self->hint=f.withFileExtension(".pwp").replaceWithText(self->dev.presetTree(self->dev.snapshot(),false).toXmlString())?"Saved "+f.getFileName():"Unable to save patch";
        });
    }
    // Divide and Relay: the host list has reserved "Unused" parameters and both wheels twice,
    // as the references do. The editor leaves out the reserved ones and the second pair,
    // and Drift's parameter without a function, which is there only to match the host list.
    bool spare(const Engine::Control& c)const{
        return c.id=="please_ignore"||isRack()&&(c.label.startsWith("Unused")||c.hostName.startsWith("MIDI > "));
    }
    void choose(int index){
        dev.page=jlimit(0,pages.size()-1,index);
        current.clear();
        for(int k=0;k<int(e.controls.size());k++)if(e.controls[k].group==pages[dev.page]&&!spare(e.controls[k]))current.push_back(k);
#if defined(PW_ORBIT_INPUT)
        if(dev.id==6)orbitMouse.filter(*this);
#endif
        rackPage();
        if(dev.id==0 && dev.page>0){which=dev.page>=5;if(channel)channel->setButtonText(which?"Edit B":"Edit A");}
        const int row=int(std::find(order.begin(),order.end(),dev.page)-order.begin());
        nav.selectRow(row);nav.scrollToEnsureRowIsOnscreen(row);repaint();
    }
    int getNumRows()override{return pages.size();}
    void selectedRowsChanged(int row)override{if(isPositiveAndBelow(row,int(order.size()))&&dev.page!=order[size_t(row)]){if(filterList)filterList->setVisible(false);choose(order[size_t(row)]);}}
    void text(Graphics& g,S str,Rectangle<int> r,float size,Colour col,int align=Justification::centredLeft,bool bold=false){
        g.setColour(col);g.setFont(Font(FontOptions(size,bold?Font::bold:Font::plain)));
        g.drawFittedText(str,r,align,1,.78f);
    }
    void paintListBoxItem(int row,Graphics& g,int w,int h,bool sel)override{
        if(row>=pages.size())return;
        if(sel){g.setColour(accent.withAlpha(.13f));g.fillRoundedRectangle(0,1,float(w),float(h-2),5);g.setColour(accent);g.fillRect(0,5,3,h-10);}
        text(g,S(row+1).paddedLeft('0',2),{10,0,24,h},12,sel?accent:muted);
        text(g,pages[order[size_t(row)]],{36,0,w-41,h},14,sel?accent:fg,Justification::centredLeft,sel);
    }
    void timerCallback()override{
        rackTick();
        refreshPresetUI();
        int w=dev.head.load();
        for(int j=0;j<N;j++)scratch[j]=dev.audio[(w+j)%N].load(std::memory_order_relaxed);
        analyse(levels);
        if(isEQ()&&dev.sideActive){
            w=dev.sideHead.load();
            for(int j=0;j<N;j++)scratch[j]=dev.sideAudio[size_t((w+j)%N)].load(std::memory_order_relaxed);
            analyse(sideLevels);
        }else for(auto& v:sideLevels)v=std::max(v-falloff,-110.f);
        if(refOn&&refSource==1)reference=sideLevels;
        repaint();
    }
    void analyse(std::array<float,N/2>& into){
        window.multiplyWithWindowingTable(scratch.data(),N);fft.performFrequencyOnlyForwardTransform(scratch.data(),true);
        for(int j=0;j<N/2;j++)into[j]=std::max(into[j]-falloff,Decibels::gainToDecibels(2*scratch[j]/N,-110.f));
    }
    // Contour and Vertex: where the reference spectrum comes from.
    void hold(const std::array<float,N/2>& from,S done,S silent){
        if(*std::max_element(from.begin(),from.end())<-80){hint=silent;return;}
        reference=from;refOn=true;refSource=0;hint=done;profile=-1;
    }
    void referenceMenu(Point<int> screen){
        PopupMenu m;
        m.addItem(1,"Capture input");m.addItem(2,"Capture sidechain",dev.sideActive);
        m.addItem(3,"Live sidechain",true,refOn&&refSource==1);m.addItem(4,"From WAV file...");
        PopupMenu factory;
        for(int k=0;k<profileCount;k++)factory.addItem(10+k,profileNames[k],true,refOn&&refSource==0&&profile==k);
        m.addSubMenu("Factory profile",factory);
        PopupMenu user;const auto files=userProfiles();
        for(int i=0;i<files.size();i++)user.addItem(100+i,files[i].getFileNameWithoutExtension(),true,refOn&&refSource==0&&profile==100+i);
        if(files.isEmpty())user.addItem(99,"No profiles saved yet",false);
        user.addSeparator();user.addItem(6,"Save current reference",refOn&&refSource==0);user.addItem(7,"Show profiles folder");
        m.addSubMenu("User profile",user);
        m.addSeparator();m.addItem(5,"Off",true,!refOn);
        popup(m,screen,[this,files](int id){
            if(id>=10&&id<10+profileCount){const float slope=profileSlopes[id-10];holdProfile([slope](double f){return float(slope*std::log2(f/1000.));},profileNames[id-10]);profile=id-10;}
            if(id>=100&&id-100<files.size())loadProfile(files[id-100],id);
            if(id==6)saveProfile();
            if(id==7){profileFolder().createDirectory();profileFolder().startAsProcess();}
            if(id==1)hold(levels,"Reference spectrum held","Feed audio through the EQ to capture a reference");
            if(id==2)hold(sideLevels,"Sidechain spectrum held","No audio on the sidechain input");
            if(id==3){refOn=true;refSource=1;hint="Reference follows the sidechain input";}
            if(id==4)file(0);
            if(id==5){refOn=false;refSource=0;hint={};}
            repaint();
        });
    }
    // Reference profiles (K6/V14). Factory profiles are plain slopes in dB per octave, per
    // analyzer bin: white noise is flat, pink noise falls 3 dB per octave, brown noise 6.
    // User profiles are text files of frequency and level pairs, shared by Contour and Vertex.
    // Match uses only the shape, so a profile is placed at the input's level when audio
    // plays, or with 1 kHz at -45 dB when it does not.
    static constexpr int profileCount=4;
    static constexpr float profileSlopes[profileCount]{0.f,-3.f,-4.5f,-6.f};
    static constexpr const char* profileNames[profileCount]{"White noise (flat)","Pink noise (-3 dB/oct)","Tilt (-4.5 dB/oct)","Brown noise (-6 dB/oct)"};
    int profile=-1;   // the profile last held: 0..3 factory, 100+ user, -1 other
    File profileFolder()const{
        return pwProfileFolder.isNotEmpty()?File(pwProfileFolder)
            :File::getSpecialLocation(File::userApplicationDataDirectory).getChildFile("Prism Works").getChildFile("Reference profiles");
    }
    Array<File> userProfiles()const{
        auto files=profileFolder().findChildFiles(File::findFiles,false,"*.pwref");
        files.sort();files.removeRange(50,files.size());
        return files;
    }
    void holdProfile(std::function<float(double)> curve,S name){
        const double binHz=dev.rate.load()/N;
        std::array<float,N/2> held{};
        for(int j=0;j<N/2;j++)held[size_t(j)]=curve(std::max(20.,j*binHz));
        double offset=-45.-curve(1000.);
        if(*std::max_element(levels.begin(),levels.end())>=-80){   // match the input's power, 100 Hz to 10 kHz
            double want=0,have=0;
            for(int j=std::max(1,int(100/binHz));j<=std::min(N/2-1,int(10000/binHz));j++){want+=std::pow(10.,levels[size_t(j)]*.1);have+=std::pow(10.,held[size_t(j)]*.1);}
            if(want>0&&have>0)offset=10*std::log10(want/have);
        }
        for(auto& v:held)v=jlimit(-110.f,20.f,float(v+offset));
        hold(held,"Reference: "+name,"Profile is empty");
    }
    void loadProfile(File f,int id){
        std::vector<std::pair<double,float>> points;
        for(auto line:StringArray::fromLines(f.loadFileAsString().substring(0,200000))){
            line=line.trim();if(line.isEmpty()||line.startsWith("#"))continue;
            auto parts=StringArray::fromTokens(line," \t,;",{});parts.removeEmptyStrings();
            if(parts.size()<2)continue;
            const double hz=parts[0].getDoubleValue();const float db=parts[1].getFloatValue();
            if(hz>0&&hz<=100000&&std::isfinite(db)&&(points.empty()||hz>points.back().first))points.push_back({hz,db});
        }
        if(points.size()<2){hint="Not a reference profile: "+f.getFileName();return;}
        holdProfile([points](double hz){   // straight lines between the points on a log frequency scale
            if(hz<=points.front().first)return points.front().second;
            if(hz>=points.back().first)return points.back().second;
            size_t i=1;while(points[i].first<hz)++i;
            const double t=std::log(hz/points[i-1].first)/std::log(points[i].first/points[i-1].first);
            return float(points[i-1].second+t*(points[i].second-points[i-1].second));
        },f.getFileNameWithoutExtension());
        profile=id;
    }
    // Writes the held reference as 240 points, 20 Hz to 20 kHz, each the power average of a
    // 1/24-octave band. The file is named "Profile n"; rename it in the profiles folder.
    void saveProfile(){
        if(!refOn||refSource!=0){hint="Hold a reference first";return;}
        auto folder=profileFolder();
        if(folder.createDirectory().failed()){hint="Unable to create the profiles folder";return;}
        int n=1;while(folder.getChildFile("Profile "+S(n)+".pwref").exists())++n;
        const auto f=folder.getChildFile("Profile "+S(n)+".pwref");
        const double binHz=dev.rate.load()/N;
        S text="# Prism Works reference profile: frequency in Hz, level in dB\n";
        for(int i=0;i<240;i++){
            const double hz=20*std::pow(1000.,i/239.);
            const int lo=std::max(1,int(std::ceil(hz*std::exp2(-1/48.)/binHz))),hi=std::min(N/2-1,int(std::floor(hz*std::exp2(1/48.)/binHz)));
            double p=0;int count=0;
            if(lo<=hi)for(int j=lo;j<=hi;j++){p+=std::pow(10.,reference[size_t(j)]*.1);++count;}
            else{const double x=hz/binHz;const int j=std::min(N/2-2,int(x));p=std::pow(10.,(reference[size_t(j)]+(x-j)*(reference[size_t(j+1)]-reference[size_t(j)]))*.1);count=1;}
            text<<String(hz,1)<<" "<<String(10*std::log10(p/count+1e-30),2)<<"\n";
        }
        hint=f.replaceWithText(text)?"Saved "+f.getFileNameWithoutExtension()+" in the profiles folder":"Unable to save the profile";
        if(f.existsAsFile())profile=100+userProfiles().indexOf(f);
    }
    // Average power spectrum of the first 60 seconds, in the analyzer's own scale.
    void referenceFrom(File f){
        AudioFormatManager manager;manager.registerBasicFormats();
        std::unique_ptr<AudioFormatReader> r(manager.createReaderFor(f));
        if(!r||r->lengthInSamples<N||r->numChannels<1||r->sampleRate<8000||r->sampleRate>384000){hint="Unsupported WAV";return;}
        const double rate=dev.rate.load(),perBin=rate/N;
        std::vector<double> sum(N/2,0.);int frames=0;
        const int64 last=std::min<int64>(r->lengthInSamples,int64(60*r->sampleRate))-N;
        AudioBuffer<float> block(int(r->numChannels),N);
        for(int64 at=0;at<=last;at+=N){
            if(!r->read(&block,0,N,at,true,true))break;
            for(int j=0;j<N;j++){float v=0;for(int c=0;c<block.getNumChannels();c++)v+=block.getSample(c,j);scratch[size_t(j)]=v/float(block.getNumChannels());}
            window.multiplyWithWindowingTable(scratch.data(),N);fft.performFrequencyOnlyForwardTransform(scratch.data(),true);
            for(int j=0;j<N/2;j++)sum[size_t(j)]+=std::pow(2.*scratch[size_t(j)]/N,2.);
            ++frames;
        }
        if(!frames){hint="Unsupported WAV";return;}
        std::array<float,N/2> held{};
        for(int j=0;j<N/2;j++){ // the file's bins, read at this session's bin frequencies
            const double x=j*perBin*N/r->sampleRate;const int i=int(x);
            const double p=i+1<N/2?sum[size_t(i)]+(sum[size_t(i+1)]-sum[size_t(i)])*(x-i):0.;
            held[size_t(j)]=Decibels::gainToDecibels(float(std::sqrt(p/frames)),-110.f);
        }
        hold(held,"Reference from "+f.getFileName(),"That file is silent");
    }
    float hz(float frac)const{return viewLo*std::pow(viewHi/viewLo,frac);}
    float norm(float freq)const{return std::log(freq/viewLo)/std::log(viewHi/viewLo);}
    int graphWidth()const{return plot.getWidth()-(isEQ()?54:28);}   // the EQs keep the gain labels clear
    float xAt(float freq)const{return plot.getX()+14+norm(freq)*graphWidth();}
    float dbPixels()const{return (dev.id==0?4.4f:2.8f)*viewZoom;}
    float yAt(float db)const{return plot.getCentreY()-(db-viewDb)*dbPixels();}
    float fracAt(int x)const{return jlimit(0.f,1.f,(x-plot.getX()-14)/float(graphWidth()));}
    float dbAt(int y)const{return viewDb+(plot.getCentreY()-y)/dbPixels();}
    // The frequency labels (bottom) and gain labels (right) are the axes: drag to pan,
    // scroll to zoom at the pointer, double-click to reset. Middle-drag pans both.
    int axisAt(Point<int> p)const{
        if(!isEQ()||!plot.contains(p))return 0;
        if(p.y>=plot.getBottom()-20)return 1;
        return p.x>=plot.getRight()-32&&handleAt(p)<0?2:0;
    }
    void showRange(float lo,float span){ // span = hi/lo, kept inside 20 Hz-20 kHz
        span=jlimit(4.f,1000.f,span);lo=jlimit(20.f,20000.f/span,lo);viewLo=lo;viewHi=lo*span;
    }
    void dragAxis(Point<int> p){
        if(axisDrag&1)showRange(axisStart[0]*std::pow(axisStart[1]/axisStart[0],-float(p.x-downAt.x)/float(graphWidth())),axisStart[1]/axisStart[0]);
        if(axisDrag&2)viewDb=jlimit(-30.f,30.f,axisStart[2]+float(p.y-downAt.y)/dbPixels());
        repaint();
    }
    void zoomAxis(int axis,Point<int> p,float amount){
        if(axis==1){
            float at=fracAt(p.x),f=hz(at),span=jlimit(4.f,1000.f,std::pow(viewHi/viewLo,std::exp2(-amount)));
            showRange(f/std::pow(span,at),span);
        }else{
            float d=dbAt(p.y);viewZoom=jlimit(.5f,8.f,viewZoom*std::exp2(amount));
            viewDb=jlimit(-30.f,30.f,d-(plot.getCentreY()-p.y)/dbPixels());
        }
        repaint();
    }
    // Analyzer level at frequency f, linearly interpolated between FFT bins so the
    // low end (few bins per pixel column) draws as a curve, not a staircase.
    // In a bar mode every frequency in a band shows the band's highest bin.
    float spectrumAt(const std::array<float,N/2>& a,float f)const{
        const float perHz=N/float(dev.rate.load());
        if(analyzerMode>0){
            const float k=analyzerMode==1?3.f:1.f;
            const float centre=1000.f*std::exp2(std::round(std::log2(f/1000.f)*k)/k);
            const int lo=int(std::ceil(centre*std::exp2(-.5f/k)*perHz)),hi=int(std::floor(centre*std::exp2(.5f/k)*perHz));
            if(lo>=1&&hi>=lo&&lo<N/2)return *std::max_element(a.begin()+lo,a.begin()+jmin(hi,N/2-1)+1);
            f=centre;
        }
        float x=jlimit(1.f,float(N/2-2),f*perHz);
        int i=int(x);float t=x-float(i);
        return a[size_t(i)]+(a[size_t(i+1)]-a[size_t(i)])*t;
    }
    bool analyzerShown()const{return isEQ()||dev.id==2||spectrum;}
    void analyzerMenu(Point<int> screen){
        PopupMenu menu;
        menu.addSectionHeader("Analyzer");
        menu.addItem(1,"Exact",true,analyzerMode==0);menu.addItem(2,"1/3 octave bars",true,analyzerMode==1);
        menu.addItem(3,"Octave bars",true,analyzerMode==2);
        menu.addSectionHeader("Falloff");
        menu.addItem(4,"Slow",true,falloff<1);menu.addItem(5,"Medium",true,falloff>=1&&falloff<3);menu.addItem(6,"Fast",true,falloff>=3);
        popup(menu,screen,[this](int id){
            if(id>=1&&id<=3)analyzerMode=id-1;
            if(id>=4&&id<=6)falloff=id==4?.6f:id==5?1.6f:5.f;
            repaint();
        });
    }
    int bin(float f)const{return jlimit(1,N/2-1,int(.5+f*N/dev.rate.load()));}
    void matchMenu(Point<int> screen){
        PopupMenu m;m.addItem(1,"Match now");
        m.addSectionHeader("Amount");for(int i=0;i<4;i++)m.addItem(2+i,S(25*(i+1))+" %",true,matchAmount==25*(i+1));
        m.addSectionHeader("Detail");const char* detail[]={"Broad","Medium","Every band"};
        for(int i=0;i<3;i++)m.addItem(6+i,detail[i],true,matchDetail==i);
        m.addSeparator();m.addItem(9,"Invert",true,matchInvert);
        popup(m,screen,[this](int id){
            if(id==1){match();repaint();return;}
            if(id>=2&&id<=5)matchAmount=25*(id-1);
            if(id>=6&&id<=8)matchDetail=id-6;
            if(id==9)matchInvert=!matchInvert;
            if(id>0)hint="Match: "+S(matchAmount)+" %, "+(matchDetail==0?"broad":matchDetail==1?"medium":"every band")+(matchInvert?", inverted":"");
        });
    }
    void match(){
        if(!refOn||*std::max_element(levels.begin(),levels.end())<-80){hint="Capture a reference, then play the target audio";return;}
        // The analyzer shows the output, which already contains the current curve. Take that
        // curve out of every bin, so the result is measured from the input and a second Match
        // changes nothing. Levels are averaged over a sixth of an octave: one bin of a
        // noise-like signal varies by several dB.
        const float depth=e.p(Equalizer::Depth)*.01f*e.p(Equalizer::CMix);
        if(std::abs(depth)<.01f){hint="Raise Depth and Mix before matching";return;}
        remember();double sum=0;int count=0;float diff[31]{};bool valid[31]{};
        auto& eq=static_cast<Equalizer&>(e);double rate=dev.rate.load();
        const double binHz=rate/N;if(eq.use2x(rate))rate*=2;
        const auto chain=eq.design(split()?which:0,rate);
        for(int i=0;i<31;i++){
            const int lo=std::max(1,int(std::ceil(centres[i]*.944/binHz))),hi=std::min(N/2-1,int(std::floor(centres[i]*1.059/binHz)));
            const int from=lo<=hi?lo:bin(centres[i]),to=lo<=hi?hi:from;
            double want=0,have=0;
            for(int j=from;j<=to;j++){want+=std::pow(10.,reference[j]*.1);have+=std::pow(10.,(levels[j]-chain.db(j*binHz,rate))*.1);}
            want=10*std::log10(want/(to-from+1)+1e-30);have=10*std::log10(have/(to-from+1)+1e-30);
            valid[i]=want>-80&&have>-80;
            if(valid[i]){diff[i]=float(want-have);sum+=diff[i];++count;}
        }
        const float mean=float(sum/std::max(1,count)),width=matchDetail==0?3.f:1.2f;
        for(int i=0;i<31;i++)if(valid[i]){
            float v=0,w=0;
            for(int k=0;k<31;k++)if(valid[k]){
                float a=matchDetail==2?(k==i?1.f:0.f):std::exp(-.5f*(k-i)*(k-i)/(width*width));
                v+=a*(diff[k]-mean);w+=a;
            }
            v=v/w*matchAmount*.01f*(matchInvert?-1.f:1.f);
            set(gainControl(i),std::clamp(v/depth,-12.f,12.f));
        }
        hint="Matched active bands to held reference within 12 dB";
    }
    // Vertex: type of the next filter added on the 0 dB line.
    void addMenu(Point<int> screen){
        auto& shapes=e.controls[size_t(field(0,Equalizer::Shape))].options;PopupMenu m;
        m.addItem(100,"By position",true,addShape==0);
        for(int i=1;i<shapes.size();i++)m.addItem(i,shapes[i],true,addShape==i);
        popup(m,screen,[this](int id){
            if(id<=0)return;
            addShape=id==100?0:id;
            tool->setButtonText("Add: "+(addShape?e.controls[size_t(field(0,Equalizer::Shape))].options[addShape]:S("By position")));
        });
    }
    static int shapeFor(float f){return f<40?5:f<150?2:f>12000?6:f>5000?3:1;}
    // Relay: chips between the lane columns toggle series / parallel.
    Rectangle<int> linkChip(int n)const{return {plot.getX()+109+100*n,plot.getY()+149,22,15};}
    int linkAt(Point<int> p)const{
        if(dev.id==9&&!spectrum)for(int n=0;n<6;n++)if(linkChip(n).expanded(3).contains(p))return n;
        return -1;
    }
    void paintLinks(Graphics& g){
        auto& r=static_cast<const Rack&>(e);
        for(int n=0;n<6;n++){
            auto c=linkChip(n).toFloat();bool par=e.p(r.lanes[n].link)>.5f;
            g.setColour(par?accent:tile);g.fillRoundedRectangle(c,4);
            g.setColour(par?dark:muted);if(!par)g.drawRoundedRectangle(c.reduced(.5f),4,1);
            float x=c.getCentreX(),y=c.getCentreY();
            if(par){g.drawLine(x-5,y-2.5f,x+5,y-2.5f,1.6f);g.drawLine(x-5,y+2.5f,x+5,y+2.5f,1.6f);}
            else g.drawLine(x-5,y,x+5,y,1.6f);
        }
    }
    void graph(Graphics& g){
        Graphics::ScopedSaveState save(g);g.reduceClipRegion(plot);g.setColour(dark);g.fillRect(plot);
        if(keysOpen){paintKeys(g);return;}
        if(!isEQ()&&dev.id!=2&&!spectrum){
            if(paintModulator(g))return;
            drawVisual(g,plot,dev.id,e,accent,dev.page);if(dev.id==9)paintLinks(g);
            paintLaneStrip(g);return;
        }
        int bottom=plot.getBottom();
        const bool close=viewHi/viewLo<20;
        for(int decade:{10,100,1000,10000})for(int m=1;m<10;m++){
            int f=decade*m;
            if((!close&&m!=1&&m!=2&&m!=5)||f<viewLo*.999f||f>viewHi*1.001f)continue;
            int x=int(xAt(float(f)));g.setColour(Colour(0xff242932));g.drawVerticalLine(x,float(plot.getY()),float(bottom-20));
            text(g,f<1000?S(f):S(f/1000)+"k",{x-15,bottom-19,30,17},11,muted,Justification::centred);
        }
        if(isEQ()){
            // Contour's bands end at 16 dB, so its axis does too.
            const int top=dev.id==0?16:60;int step=dev.id==0?16:48;
            for(int v:dev.id==0?std::array<int,6>{8,4,2,1,1,1}:std::array<int,6>{24,12,6,3,2,1})if(v*dbPixels()>=24)step=v;
            for(int d=-(top/step)*step;d<=top;d+=step){
                int y=int(yAt(float(d)));if(y<plot.getY()+8||y>bottom-28)continue;
                g.setColour(Colour(0xff1c2128));g.drawHorizontalLine(y,float(plot.getX()),float(plot.getRight()-30));
                text(g,d>0?"+"+S(d):S(d),{plot.getRight()-30,y-8,28,16},11,muted,Justification::centredRight);
            }
        }
        auto line=[&](auto fn,Colour col,float width,bool fill){
            Path p;for(int j=0;j<=480;j++){
                auto f=hz(j/480.f);float x=xAt(f),y=jlimit(float(plot.getY()+1),float(bottom-20),float(fn(f)));
                if(!j)p.startNewSubPath(x,y);else p.lineTo(x,y);
            }
            g.setColour(col);g.strokePath(p,PathStrokeType(width));
            if(fill){p.lineTo(xAt(hz(1)),float(bottom-19));p.lineTo(xAt(hz(0)),float(bottom-19));p.closeSubPath();
                g.setGradientFill(ColourGradient(col.withAlpha(.24f),0,float(plot.getY()),col.withAlpha(.02f),0,float(bottom),false));g.fillPath(p);}
        };
        line([&](float f){return plot.getY()+12-spectrumAt(levels,f)*1.9f;},spectrum?accent:muted.withAlpha(.55f),1.3f,true);
        if(refOn)line([&](float f){return plot.getY()+12-spectrumAt(reference,f)*1.9f;},Colour(0xffe09b73),1,false);
        if(isEQ()){
            auto& eq=static_cast<Equalizer&>(e);double rate=dev.rate.load();if(eq.use2x(rate))rate*=2;
            g.setColour(muted.withAlpha(.45f));g.drawHorizontalLine(int(yAt(0)),float(plot.getX()),float(plot.getRight()-30));
            for(int c=int(split());c>=0;c--){
                auto chain=eq.design(c,rate);
                line([&](float f){return yAt(float(chain.db(f,rate)));},c?Colour(0xffffbd70):accent,1.8f,false);
            }
            for(int j=0;j<(dev.id==0?31:Equalizer::bands);j++){
                if(!bandShown(j))continue;
                const auto at=handle(j);const float x=at.x,y=at.y;
                if(x<plot.getX()||x>plot.getRight()||y<plot.getY()||y>bottom-20)continue; // outside the zoomed view
                float r=dev.id==0?3.5f:6.f;
                bool on=selected(j);
                if(on)r+=1.5f;
                g.setColour(on?(which&&split()?Colour(0xffffbd70):accent):dark);g.fillEllipse(x-r,y-r,2*r,2*r);
                g.setColour((dev.id==8?equaliser().channelOf(j)==2:which&&split())?Colour(0xffffbd70):accent);
                if(dev.id==8&&e.p(field(j,Equalizer::Enabled))<.5f)g.setColour(muted);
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
            text(g,"GROUP DELAY    "+S(delay(e.p(1)),2)+" ms at centre",plot.reduced(14,6).removeFromTop(22),13,fg,
                xAt(e.p(1))<plot.getX()+260?Justification::centredRight:Justification::centredLeft);   // away from the line
        }
    }
    Rectangle<int> cell(int slot)const{
        if(Rectangle<int> r;rackCell(slot,r))return r;
        int n=int(current.size());int cols=n<=6?n:(n+1)/2;
        int w=740/cols,h=n<=6?265:132;
        return Rectangle<int>(194+(slot%cols)*w,363+(slot/cols)*h,w-4,h-4);
    }
    // The host text of Vertex's "Enabled" is empty, as on the reference; show the option name here.
    S display(int k){
        auto& c=e.controls[size_t(k)];S t=controlText(e,k);
        return t.isEmpty()&&c.options.size()?c.options[int(e.p(k))]:t;
    }
    void paint(Graphics& g)override{
        g.fillAll(Colour(0xff161b21));g.setColour(Colour(0xff11151a));g.fillRect(0,0,getWidth(),67);
        g.setColour(accent);
        for(int k=0;k<4;k++)g.drawLine(21.f+6*k,42.f,28.f+6*k,22.f+4*(3-k),3.f);
        text(g,names[dev.id],{65,8,147,48},29,fg,Justification::centredLeft,true);
        text(g,descriptions[dev.id],{214,12,212,42},14,accent,Justification::centredLeft,true);
        text(g,"PRISM   /   WORKS",{21,72,140,28},13,muted,Justification::centredLeft,true);
        if(dev.supportsFile()){
            S wave=dev.fileName();
            text(g,wave.isEmpty()?"Drop a WAV here":(File(wave).existsAsFile()?"":"Missing   /   ")+File(wave).getFileName(),{TableBrowser::offered(dev.id)?446:356,72,TableBrowser::offered(dev.id)?380:468,28},14,muted);
        }else if(isEQ()){
            text(g,!split()?"LINKED":equaliser().midSide()?"A   MID       B   SIDE":"A   LEFT       B   RIGHT",{572,72,358,28},13,muted,Justification::centredRight);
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
            text(g,dev.controlName(idx),r.withHeight(small?37:55),small?14.f:16.f,fg,Justification::centred,true);
            if(items(idx).isEmpty()){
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
        paintRack(g);
        for(int k=0;k<4;k++){
            int x=956+(k%2)*17,y=k<2?137:416;
            float db=Decibels::gainToDecibels(dev.meter[k].load(),-60.f);
            int level=int(jlimit(0.f,1.f,(db+60)/60)*210);
            g.setColour(dark);g.fillRect(x,y,11,210);g.setColour(db>0?Colour(0xffff6969):accent);g.fillRect(x,y+210-level,11,level);
            if(!(k%2))text(g,k?"OUT":"IN",{942,y-27,56,22},12,muted,Justification::centred,true);
        }
        g.setColour(Colour(0xff282f38));g.fillRect(16,649,984,1);
        S footer="Drag vertically    /    Shift for fine control    /    Double-click to reset";
        if(dev.id==0)footer=sculpt?"Drag to paint bands    /    Scroll for brush size    /    Reference then Match":pencil?"Draw the curve    /    Drag or scroll the axis labels to pan and zoom"
            :"Drag a band or a selection    /    Shift for fine    /    Delete resets    /    Reference then Match";
        if(dev.id==8)footer="Click the 0 dB line to add    /    Shift fine    /    Alt Q    /    Ctrl slope    /    Scroll Q    /    Delete removes";
        if(hint.isNotEmpty())footer=hint;
        if(hover>=0)footer=e.controls[hover].group+"    /    "+dev.controlName(hover)+"     "+display(hover);
        text(g,footer,{20,651,dev.id==6?660:705,36},14,muted);
        if(dev.id==6)paintKeysIcon(g);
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
        splitDrag=-1;envDrag=-1;
        if(keyHeld>=0)pressKey(-1,{});
        drag=-1;band=-1;grabbing=false;axisDrag=0;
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
            if(!bandShown(j))continue;
            float d=handle(j).getDistanceFrom({float(x),float(y)});
            if(d<best){best=d;found=j;}
        }
        return found;
    }
    // Graph tools -----------------------------------------------------------
    int gainControl(int j)const{return dev.id==0?Equalizer::cell(split()?which:0,j):field(j,Equalizer::Gain);}
    bool bandShown(int j)const{return dev.id==0||e.p(field(j,Equalizer::Shape))>0;}
    int bandCount()const{return dev.id==0?31:Equalizer::bands;}
    Point<float> handle(int j)const{
        return {xAt(bandFreq(j)),yAt(e.p(gainControl(j)))};
    }
    int handleAt(Point<int> p)const{
        int found=-1;float best=dev.id==0?14.f:18.f;
        for(int j=0;j<bandCount();j++)if(bandShown(j)){
            auto h=handle(j);
            if(!plot.withTrimmedBottom(20).toFloat().contains(h))continue;
            float d=h.getDistanceFrom(p.toFloat());
            if(d<best){best=d;found=j;}
        }
        return found;
    }
    bool selected(int j)const{return std::find(sel.begin(),sel.end(),j)!=sel.end();}
    void startGrab(){
        grab.clear();
        for(int j:sel){
            auto v=[&](Equalizer::Field f){return dev.id==0?0.f:e.p(field(j,f));};
            grab.push_back({v(Equalizer::Freq),e.p(gainControl(j)),v(Equalizer::Q),v(Equalizer::Slope)});
        }
        grabbing=true;
    }
    // Shift is fine (1/10). Vertex: Alt drags Q, Ctrl drags slope; a cut or notch
    // maps vertical movement to Q. Cut filters snap Q to the flat (Butterworth) setting, and
    // use it at 6 dB/oct. Q runs 0..1 on a logarithmic scale: one octave of Q is log10(2)/3.
    void dragGroup(const MouseEvent& ev){
        float fine=ev.mods.isShiftDown()?.1f:1.f;
        float ddb=(dbAt(ev.y)-dbAt(downAt.y))*fine;
        float octaves=float(ev.x-downAt.x)/float(graphWidth())*std::log2(viewHi/viewLo)*fine;
        for(size_t i=0;i<sel.size()&&i<grab.size();i++){
            auto& g0=grab[i];int j=sel[i];
            if(dev.id==0){set(gainControl(j),g0[1]+ddb);continue;}
            const int shape=int(e.p(field(j,Equalizer::Shape)));const bool cut=shape==5||shape==6;
            constexpr float octave=.100343f,flat=.449828f;
            float q=g0[2];bool setQ=false;
            if(ev.mods.isCtrlDown())set(field(j,Equalizer::Slope),float(jlimit(0,7,int(std::lround(g0[3]-float(ev.y-downAt.y)*fine/30.f)))));
            else if(ev.mods.isAltDown()){q=g0[2]-octave*float(ev.y-downAt.y)*fine/60.f;setQ=true;}
            else{
                set(field(j,Equalizer::Freq),g0[0]*std::exp2(octaves));
                if(shape>=4){q=g0[2]+octave*ddb/6.f;setQ=true;}
                else set(gainControl(j),g0[1]+ddb);
            }
            if(cut&&e.p(field(j,Equalizer::Slope))<.5f){q=flat;setQ=true;}
            else if(cut&&setQ&&std::abs(q-flat)<.1f*octave)q=flat;
            if(setQ)set(field(j,Equalizer::Q),jlimit(0.f,1.f,q));
        }
    }
    float bandAt(int x)const{return 10.f*std::log10(hz(fracAt(x))/20.f);} // fractional Contour band
    void drawPencil(Point<int> p){
        float a=bandAt(penAt.x),b=bandAt(p.x),da=dbAt(penAt.y),db=dbAt(p.y);
        int last=jlimit(0,30,int(std::lround(b)));
        for(int j=int(std::ceil(std::min(a,b)));j<=int(std::floor(std::max(a,b)));j++)
            if(j>=0&&j<31&&std::abs(b-a)>1e-4f)set(gainControl(j),da+(db-da)*(j-a)/(b-a));
        set(gainControl(last),db);penAt=p;
    }
    void paintBrush(const MouseEvent& ev){
        float mid=bandAt(ev.x),target=dbAt(ev.y);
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
        if(dev.id==8){for(int j:sel)set(field(j,Equalizer::Shape),0);sel.clear();hint="Filters removed";}
        else{
            bool copied=false;
            if(split()&&deleteStage==0)for(int j:sel){
                int other=Equalizer::cell(1-which,j);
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
        if(dev.id==0&&pencil){remember();band=0;penAt=downAt;drawPencil(downAt);return;}
        int h=handleAt(ev.getPosition());
        if(h<0&&dev.id==8&&std::abs(ev.y-yAt(0))<=12.f){
            for(int i=0;i<Equalizer::bands;i++)if(!bandShown(i)){
                remember();h=i;const float f=hz(fracAt(ev.x));
                set(field(i,Equalizer::Shape),float(addShape?addShape:shapeFor(f)));set(field(i,Equalizer::Freq),f/std::exp2(e.p(Equalizer::Offset)/12.f));
                set(field(i,Equalizer::Enabled),1);setItem(field(i,Equalizer::Channel),split()?which+1:0);break;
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
    void controlMenu(int k,Point<int> screen,bool typed=true){
        auto& c=e.controls[k];
        PopupMenu menu;
        menu.addSectionHeader(dev.controlName(k)+"  "+display(k));
        if(typed)menu.addItem(1,"Enter value...");
        menu.addItem(2,"Reset to default");
        if(dev.macro(k))menu.addItem(3,"Rename...");
        appendModulationMenu(menu,k);
        appendMappingMenu(menu,k);
        popup(menu,screen,[this,k](int id){
            if(handleMappingMenu(k,id))return;
            if(handleModulationMenu(k,id))return;
            if(id==1)beginEntry(k);
            if(id==3)beginName(k);
            if(id==2){remember();set(k,e.controls[k].initial);}
        });
    }
    void beginEntry(int k,Rectangle<int> box={}){
        if(box.isEmpty()&&filterList&&filterList->isVisible())box=filterList->entryBounds(k);
        int slot=-1;
        for(int i=0;i<int(current.size());i++)if(current[i]==k)slot=i;
        if(slot<0&&box.isEmpty())return;
        auto r=slot<0?box:cell(slot);bool small=r.getHeight()<150;
        entry=std::make_unique<TextEditor>();entryFor=k;
        entry->setBounds(box.isEmpty()?r.withTop(r.getBottom()-(small?36:60)).reduced(10,4):box);
        entry->setJustification(Justification::centred);
        entry->setFont(Font(FontOptions(small||!box.isEmpty()?15.f:18.f)));
        entry->setColour(TextEditor::backgroundColourId,dark);entry->setColour(TextEditor::textColourId,fg);
        entry->setColour(TextEditor::outlineColourId,accent);entry->setColour(TextEditor::focusedOutlineColourId,accent);
        entry->setText(display(k),false);entry->selectAll();
        entry->onReturnKey=[this]{commitEntry();};
        entry->onEscapeKey=[this]{closeEntry();};
        entry->onFocusLost=[this]{closeEntry();};
        addAndMakeVisible(*entry);entry->grabKeyboardFocus();
    }
    // Macro names: click the label, type, Return. An empty name restores "Macro n".
    void beginName(int k){
        beginEntry(k);
        if(!entry)return;
        nameFor=k;
        for(int i=0;i<int(current.size());i++)if(current[size_t(i)]==k){auto r=cell(i);entry->setBounds(r.withHeight(r.getHeight()<150?33:48).reduced(8,4));}
        entry->setInputRestrictions(32);entry->setText(dev.controlName(k),false);entry->selectAll();
    }
    // Orbit: drag the envelope points. Geometry matches the envelope drawing in
    // VisualOrbit.h: attack peak, end of decay, start of release.
    int envControl(int set,const char* part)const{
        const S label=(set?"Mod ":"Amp ")+S(part);
        for(size_t k=0;k<e.controls.size();k++)if(e.controls[k].group=="Envelopes"&&e.controls[k].label==label)return int(k);
        return -1;
    }
    std::array<float,4> envValues(int set)const{
        std::array<float,4> v{};int i=0;
        for(auto* part:{"attack","decay","sustain","release"}){const int k=envControl(set,part);v[size_t(i++)]=k<0?0.f:e.p(k);}
        return v;
    }
    float envPixels(const std::array<float,4>& v)const{return 338.f/(v[0]+(v[2]>=1?0.f:v[1])+v[3]+250.f);}
    Point<float> envPoint(int set,int i)const{
        const auto v=envValues(set);const float k=envPixels(v),left=float(plot.getX()+(set||pages[dev.page]=="Voice"?384:18));
        const float d=v[2]>=1?0.f:v[1],level=float(plot.getY())+161-120*v[2];
        return i==0?Point<float>(left+v[0]*k,float(plot.getY()+41)):i==1?Point<float>(left+(v[0]+d)*k,level):Point<float>(left+338-v[3]*k,level);
    }
    bool envDown(const MouseEvent& ev){
        if(dev.id!=6||spectrum||keysOpen||ev.mods.isPopupMenu()||envControl(0,"attack")<0)return false;
        const bool both=pages[dev.page]=="Envelopes";
        if(!both&&pages[dev.page]!="Voice")return false;
        float best=11;
        for(int s=0;s<(both?2:1);s++)for(int i=0;i<3;i++){
            const float d=envPoint(s,i).getDistanceFrom(ev.position);
            if(d<best){best=d;envDrag=i;envSet=s;}
        }
        if(envDrag<0)return false;
        remember();downAt=ev.getPosition();envStart=envValues(envSet);envScale=envPixels(envStart);return true;
    }
    void envMove(const MouseEvent& ev){
        const float fine=ev.mods.isShiftDown()?.1f:1.f;
        const float ms=float(ev.x-downAt.x)*fine/envScale,level=-float(ev.y-downAt.y)*fine/120.f;
        // At full sustain the attack and decay points sit on top of each other: then
        // the one handle sets attack sideways and sustain downwards.
        const bool merged=envStart[2]>=1;
        if(envDrag==0||(envDrag==1&&merged))set(envControl(envSet,"attack"),envStart[0]+ms);
        if(envDrag==1&&!merged)set(envControl(envSet,"decay"),envStart[1]+ms);
        if(envDrag==2)set(envControl(envSet,"release"),envStart[3]-ms);
        if(envDrag>0||merged)set(envControl(envSet,"sustain"),envStart[2]+level);
        const auto v=envValues(envSet);
        hint="A "+display(envControl(envSet,"attack"))+"    /    D "+display(envControl(envSet,"decay"))+"    /    S "+S(v[2]*100,0)+" %    /    R "+display(envControl(envSet,"release"));
        repaint();
    }
    // Orbit: five-octave keyboard, opened from the icon in the status bar. Lower on a
    // key is louder; drag to slide between keys; scroll to shift by an octave.
    static constexpr int keyWidth=21;
    Rectangle<int> keysIcon()const{return {692,658,30,20};}
    static bool black(int note){const int n=note%12;return n==1||n==3||n==6||n==8||n==10;}
    Rectangle<int> keyArea(int note)const{
        int x=plot.getX()+2;for(int n=keysLow;n<note;n++)if(!black(n))x+=keyWidth;
        return black(note)?Rectangle<int>(x-6,plot.getY()+26,12,104):Rectangle<int>(x,plot.getY()+26,keyWidth-1,plot.getHeight()-30);
    }
    int keyAt(Point<int> p)const{
        for(int pass=1;pass>=0;pass--)for(int n=keysLow;n<keysLow+60;n++)if(black(n)==(pass==1)&&keyArea(n).contains(p))return n;
        return -1;
    }
    void pressKey(int note,Point<int> p){
        if(note==keyHeld)return;
        if(keyHeld>=0)dev.keys.noteOff(1,keyHeld,0.f);
        keyHeld=note;
        if(note>=0){auto r=keyArea(note);dev.keys.noteOn(1,note,jlimit(.1f,1.f,float(p.y-r.getY())/float(r.getHeight())));}
        repaint();
    }
    static S noteName(int n){static const char* names12[]={"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};return names12[n%12]+S(n/12-1);}
    void paintKeys(Graphics& g){
        text(g,"KEYBOARD   /   "+noteName(keysLow)+" - "+noteName(keysLow+59),{plot.getX()+12,plot.getY()+3,300,20},13,fg,Justification::centredLeft,true);
        text(g,"Scroll shifts octaves",{plot.getRight()-260,plot.getY()+3,248,20},12,muted,Justification::centredRight);
        for(int pass=0;pass<2;pass++)for(int n=keysLow;n<keysLow+60;n++)if(black(n)==(pass==1)){
            auto r=keyArea(n);const bool on=dev.keys.isNoteOnForChannels(0xffff,n);
            g.setColour(on?accent:pass?dark:Colour(0xffd5dbe2));g.fillRoundedRectangle(r.toFloat(),3);
            if(pass){g.setColour(on?accent:Colour(0xff3d4650));g.drawRoundedRectangle(r.toFloat().reduced(.5f),3,1);}
            else if(n%12==0)text(g,noteName(n),r.removeFromBottom(18),11,dark,Justification::centred);
        }
    }
    void paintKeysIcon(Graphics& g){
        auto r=keysIcon();g.setColour(keysOpen?accent:muted);g.drawRoundedRectangle(r.toFloat().reduced(.5f),3,1.2f);
        for(int i=1;i<4;i++){const int x=r.getX()+i*r.getWidth()/4;g.drawVerticalLine(x,float(r.getY()+11),float(r.getBottom()-1));g.fillRect(x-2,r.getY()+1,5,10);}
    }
    bool keysDown(const MouseEvent& ev){
        if(dev.id!=6)return false;
        if(keysIcon().expanded(3).contains(ev.getPosition())){keysOpen=!keysOpen;hint={};repaint();return true;}
        if(!keysOpen||!plot.contains(ev.getPosition()))return false;
        pressKey(keyAt(ev.getPosition()),ev.getPosition());return true;
    }
    // Parse with the parameter's own text-to-value, so typed text and display agree.
    void commitEntry(){
        if(!entry||entryFor<0)return;
        auto& c=e.controls[entryFor];auto* p=c.parameter;
        auto text=entry->getText().trim();
        if(nameFor==entryFor){
            if(text!=dev.controlName(nameFor)){remember();dev.renameMacro(nameFor,text==c.label?S():text);}
            closeEntry();return;
        }
        if(text.isNotEmpty()&&text!=display(entryFor)){
            double n=-1;
            if(auto& list=picks[size_t(entryFor)];list.size()){
                int i=list.indexOf(text,true);
                for(int j=0;i<0&&j<list.size();j++)if(list[j].startsWithIgnoreCase(text))i=j;
                if(i>=0)n=double(i)/(list.size()-1);
            }else if(c.normText&&!c.fromText)n=pwtext::invert(c.normText,text);
            else if(text.containsAnyOf("0123456789")||text.startsWith("<")||c.options.contains(text,true)||c.boolean)
                n=double(p->getValueForText(text));
            if(n<0)hint="Could not read \""+text+"\"";
            else{remember();p->beginChangeGesture();p->setValueNotifyingHost(jlimit(0.f,1.f,float(n)));p->endChangeGesture();}
        }
        closeEntry();
    }
    void closeEntry(){
        if(!entry)return;
        auto old=std::move(entry);entryFor=nameFor=-1;
        old->onFocusLost=nullptr;removeChildComponent(old.get());
        MessageManager::callAsync([o=std::shared_ptr<TextEditor>(old.release())]{});
        repaint();
    }
    bool keyPressed(const KeyPress& key)override{
        if(tableBrowser&&tableBrowser->isVisible()&&tableBrowser->keyPressed(key))return true;
        if(modKey(key))return true;
        if(presetKey(key))return true;
        auto mods=key.getModifiers();
        auto code=CharacterFunctions::toUpperCase(juce_wchar(key.getKeyCode()));
        if(mods.isCommandDown()&&!mods.isShiftDown()&&code=='Z'){travel(back,forward);hint="Undo";repaint();return true;}
        if(mods.isCommandDown()&&(code=='Y'||(mods.isShiftDown()&&code=='Z'))){travel(forward,back);hint="Redo";repaint();return true;}
        if(isEQ()&&(key.isKeyCode(KeyPress::deleteKey)||key.isKeyCode(KeyPress::backspaceKey))&&!sel.empty()){deleteSelected();return true;}
        if(filterList&&filterList->isVisible()&&key.isKeyCode(KeyPress::escapeKey)){filterList->setVisible(false);return true;}
        if(isEQ()&&key.isKeyCode(KeyPress::escapeKey)&&!sel.empty()){sel.clear();repaint();return true;}
        if(isEQ()&&key.isKeyCode(KeyPress::tabKey)&&split()){
            which^=1;deleteStage=0;if(channel)channel->setButtonText(which?"Edit B":"Edit A");
            if(dev.id==0)choose(1+4*which);
            repaint();return true;
        }
        return false;
    }
    void mouseDown(const MouseEvent& ev)override{
        finish();closeEntry();grabKeyboardFocus();if(rackDown(ev)||keysDown(ev))return;
#if defined(PW_ORBIT_INPUT)
        if(dev.id==6&&!keysOpen&&!spectrum&&orbitMouse.down(*this,ev))return;
#endif
        if(envDown(ev))return;
        int k=find(ev.getPosition());
        if(k>=0&&dev.macro(k)&&!ev.mods.isPopupMenu())for(int i=0;i<int(current.size());i++)
            if(current[size_t(i)]==k&&ev.y<cell(i).getY()+(cell(i).getHeight()<150?34:50)){beginName(k);return;}
        if(k>=0&&ev.mods.isPopupMenu()){controlMenu(k,ev.getScreenPosition());return;}
        if(k>=0){
            auto& c=e.controls[k];
            if(auto& list=items(k);list.size()){
                PopupMenu menu;
                for(int j=0;j<list.size();j++)menu.addItem(j+1,list[j],true,j==itemIndex(k));
                popup(menu,ev.getScreenPosition(),[this,k](int id){if(id>0){remember();setItem(k,id-1);}});
            }else{remember();drag=k;startVal=c.parameter->getValue();c.parameter->beginChangeGesture();}
        }else if(plot.contains(ev.getPosition())&&canDragSplits()&&!ev.mods.isPopupMenu()&&nearestSplit(ev.x)>=0){
            remember();splitDrag=nearestSplit(ev.x);
            e.controls[static_cast<const Rack&>(e).crossover[splitDrag]].parameter->beginChangeGesture();
            dragSplit(ev.x);
        }else if(linkAt(ev.getPosition())>=0&&!ev.mods.isPopupMenu()){
            int link=static_cast<const Rack&>(e).lanes[linkAt(ev.getPosition())].link;
            remember();set(link,e.p(link)>.5f?0.f:1.f);repaint();
        }else if((axisAt(ev.getPosition())&&!ev.mods.isPopupMenu())||(isEQ()&&plot.contains(ev.getPosition())&&ev.mods.isMiddleButtonDown())){
            axisDrag=ev.mods.isMiddleButtonDown()?3:axisAt(ev.getPosition());downAt=ev.getPosition();axisStart={viewLo,viewHi,viewDb};
        }else if(plot.contains(ev.getPosition())&&isEQ()&&ev.mods.isPopupMenu()){
            // On a handle: Vertex opens the filter list, Contour a field to type the gain.
            const int j=sculpt||pencil?-1:handleAt(ev.getPosition());
            if(j<0)analyzerMenu(ev.getScreenPosition());
            else if(dev.id==8){sel={j};choose(1+j);openFilters(j);}
            else{
                sel={j};const auto h=handle(j).roundToInt();
                beginEntry(gainControl(j),Rectangle<int>(h.x-46,h.y<plot.getCentreY()?h.y+12:h.y-40,92,28).constrainedWithin(plot.reduced(4)));
                hint="Gain at "+e.controls[size_t(gainControl(j))].label;repaint();
            }
        }else if(plot.contains(ev.getPosition())&&ev.mods.isPopupMenu()&&analyzerShown())analyzerMenu(ev.getScreenPosition());
        else if(plot.contains(ev.getPosition())&&isEQ()&&!ev.mods.isPopupMenu())graphDown(ev);
        else if(plot.contains(ev.getPosition())&&dev.id==2){remember();band=0;mouseDrag(ev);}
    }
    void mouseDrag(const MouseEvent& ev)override{
#if defined(PW_ORBIT_INPUT)
        if(dev.id==6&&orbitMouse.drag(*this,ev))return;
#endif
        if(rackDrag(ev))return;
        if(envDrag>=0){envMove(ev);return;}
        if(keyHeld>=0){pressKey(keyAt(ev.getPosition()),ev.getPosition());return;}
        if(splitDrag>=0){dragSplit(ev.x);return;}
        if(axisDrag){dragAxis(ev.getPosition());return;}
        if(drag>=0){
            auto* p=e.controls[drag].parameter;
            p->setValueNotifyingHost(jlimit(0.f,1.f,startVal-ev.getDistanceFromDragStartY()/(ev.mods.isShiftDown()?2000.f:180.f)));
        }else if(rubbing||grabbing)graphDrag(ev);
        else if(band>=0){
            if(dev.id==2)set(1,hz(fracAt(ev.x)));
            else if(dev.id==0&&sculpt)paintBrush(ev);
            else if(dev.id==0&&pencil)drawPencil(ev.getPosition());
        }
    }
    void mouseUp(const MouseEvent& ev)override{
#if defined(PW_ORBIT_INPUT)
        if(dev.id==6&&orbitMouse.up(*this,ev))return;
#endif
        rackUp(ev);finish();
    }
    void mouseDoubleClick(const MouseEvent& ev)override{
        if(modDouble(ev))return;
        int k=find(ev.getPosition());
        if(k>=0){remember();set(k,e.controls[k].initial);}
        else if(int axis=axisAt(ev.getPosition())){
            if(axis==1){viewLo=20;viewHi=20000;}else{viewDb=0;viewZoom=1;}
            repaint();
        }
    }
    void mouseWheelMove(const MouseEvent& ev,const MouseWheelDetails& wheel)override{
        if(keysOpen&&plot.contains(ev.getPosition())){pressKey(-1,{});keysLow=jlimit(0,60,keysLow+(wheel.deltaY>0?12:-12));repaint();return;}
        int k=find(ev.getPosition());
        if(int axis=axisAt(ev.getPosition())){zoomAxis(axis,ev.getPosition(),wheel.deltaY);return;}
        if(plot.contains(ev.getPosition())&&dev.id==0&&sculpt){
            brush=jlimit(.5f,8.f,brush*std::exp2(wheel.deltaY));hint="Brush size "+S(brush,1)+" bands";repaint();return;
        }
        if(plot.contains(ev.getPosition())&&dev.id==8){int i=nearest(ev.x,ev.y);if(i>=0)k=field(i,Equalizer::Q);}
        if(k>=0){
            remember();auto& c=e.controls[k];auto* p=c.parameter;
            if(items(k).size())setItem(k,itemIndex(k)+(wheel.deltaY>0?1:-1));
            else if(c.step==1)set(k,e.p(k)+(wheel.deltaY>0?1.f:-1.f));
            else set(k,p->convertFrom0to1(jlimit(0.f,1.f,p->getValue()+wheel.deltaY*(ev.mods.isShiftDown()?.01f:.15f))));
        }
    }
};
// Host window: the panel is drawn at its design size and scaled to fit, with a fixed
// aspect ratio. The size is kept in the host session (not in undo steps or patches).
struct Window final : AudioProcessorEditor {
    Processor& dev;
    Panel panel;
    explicit Window(Processor& p):AudioProcessorEditor(p),dev(p),panel(p){
        addAndMakeVisible(panel);
        const float k=dev.uiScale.load();   // read first: setting the limits resizes the window
        setResizable(true,true);
        setResizeLimits(610,414,2540,1725);
        if(auto* limit=getConstrainer())limit->setFixedAspectRatio(1016./690.);
        setSize(int(std::lround(1016*k)),int(std::lround(690*k)));
    }
    void resized()override{
        float k=float(getWidth())/1016.f;
        panel.setTransform(AffineTransform::scale(k));
        dev.uiScale=k;
    }
};
AudioProcessorEditor* Processor::createEditor(){return new Window(*this);}
