// Include inside pw::Panel. Presets use the same ValueTree as host recall.
struct PatchLibrary final : Component, ListBoxModel {
    Panel& panel;
    struct Patch { File file; S name,author,description,tags; };
    File base, user, factory, selected;
    StringArray favorites, locations;
    Array<File> folders;
    Array<int> history;
    int pos=-1, folder=2;
    std::vector<Patch> rows, catalog;
    int cachedFolder=-1;
    ListBox list;
    TextEditor query, title, author, description, tags, sub;
    TextButton browseUser{"User"}, browseFav{"Favorites"}, browseFactory{"Factory"},
               prev{"Back"}, next{"Forward"}, add{"+ Location"}, up{"Up"}, close{"Close"},
               create{"Create subfolder"}, save{"Save preset"}, applyMeta{"Apply details"};
    ComboBox source;
    Label status;
    bool editing=false, saving=false, indexed=false;
    std::unique_ptr<FileChooser> chooser;
    explicit PatchLibrary(Panel& p):panel(p) {
        base=File::getSpecialLocation(File::userApplicationDataDirectory)
                  .getChildFile("Prism Works").getChildFile(names[p.dev.id]);
        user=base.getChildFile("User"); factory=base.getChildFile("Factory");
        auto lines=[&](S n){return StringArray::fromLines(base.getChildFile(n).loadFileAsString());};
        favorites=lines("Favorites.txt"); locations=lines("Locations.txt");
        favorites.removeEmptyStrings(); locations.removeEmptyStrings();
        auto button=[&](TextButton& b,int x,int y,int w,std::function<void()> fn){
            addAndMakeVisible(b); b.setBounds(x,y,w,30); b.onClick=std::move(fn);
            b.setColour(TextButton::buttonColourId,panel.tile);
            b.setColour(TextButton::textColourOffId,panel.fg);
        };
        button(prev,18,14,61,[this]{navigate(-1);});
        button(next,85,14,74,[this]{navigate(1);});
        button(browseFav,179,14,90,[this]{go(0);});
        button(browseFactory,275,14,83,[this]{go(1);});
        button(browseUser,364,14,68,[this]{go(2);});
        button(add,438,14,95,[this]{addLocation();});
        button(close,892,14,82,[this]{dismiss();});
        button(up,18,56,61,[this]{parentFolder();});
        button(create,697,353,148,[this]{makeFolder();});
        button(applyMeta,808,464,166,[this]{store(false);});
        button(save,808,464,166,[this]{store(true);});
        addAndMakeVisible(source); source.setBounds(85,56,346,30);
        source.onChange=[this]{if(source.getSelectedId()>0)go(source.getSelectedId()-1);};
        auto field=[&](TextEditor& f,int x,int y,int w,S hint,int max){
            addAndMakeVisible(f); f.setBounds(x,y,w,31);
            f.setJustification(Justification::centredLeft);
            f.setTextToShowWhenEmpty(hint,panel.muted); f.setInputRestrictions(max);
            f.setColour(TextEditor::backgroundColourId,panel.tile);
            f.setColour(TextEditor::textColourId,panel.fg);
            f.setColour(TextEditor::focusedOutlineColourId,panel.accent);
            f.onEscapeKey=[this]{dismiss();};
        };
        field(query,447,56,527,"Search name, \"exact phrase\", by:author or #tag",256);
        field(title,195,115,779,"Preset name",100);
        field(author,195,165,779,"Author",120);
        field(description,195,215,779,"Description",1024);
        field(tags,195,265,779,"Tags separated by spaces",256);
        field(sub,195,353,490,"New folder name",80);
        query.onTextChange=[this]{if(!editing&&isVisible())scan();};
        query.onReturnKey=[this]{scan();if(!rows.empty())load(0,true);};
        sub.onReturnKey=[this]{makeFolder();};
        title.onReturnKey=[this]{store(saving);};
        addAndMakeVisible(list); list.setModel(this); list.setBounds(18,101,956,424);
        list.setWantsKeyboardFocus(false); list.setRowHeight(48); list.setColour(ListBox::backgroundColourId,panel.dark);
        addAndMakeVisible(status); status.setBounds(16,533,956,30);
        status.setColour(Label::textColourId,panel.muted);
        setWantsKeyboardFocus(true); setOpaque(true); setBounds(12,68,992,575);
    }
    ~PatchLibrary() override {list.setModel(nullptr);}
    void say(S s){status.setText(s,dontSendNotification);}
    void paint(Graphics& g) override {
        g.fillAll(panel.dark); g.setColour(panel.accent); g.fillRect(0,0,getWidth(),2);
        if(!editing)return;
        panel.text(g,saving?"SAVE PRESET":"PRESET DETAILS",{18,14,380,30},16,panel.accent,Justification::centredLeft,true);
        int y=115;
        for(auto s:{"Name","Author","Description","Tags"}){
            panel.text(g,s,{22,y,165,31},15,panel.fg); y+=50;
        }
        if(saving) panel.text(g,"New subfolder",{22,353,165,31},15,panel.fg);
    }
    void show(bool edit,bool write){
        editing=edit; saving=write;cachedFolder=-1;
        for(auto* b:{&prev,&next,&browseFav,&browseFactory,&browseUser,&add}) b->setVisible(!edit);
        source.setVisible(!edit||write); up.setVisible(!edit||write);
        query.setVisible(!edit); list.setVisible(!edit);
        for(auto* f:{&title,&author,&description,&tags})f->setVisible(edit);
        save.setVisible(write); create.setVisible(write); sub.setVisible(write);
        applyMeta.setVisible(edit&&!write);
        if(edit){
            auto v=panel.dev.state.state;
            title.setText(v.getProperty("presetName","Untitled").toString(),false);
            author.setText(v["presetAuthor"].toString(),false);
            description.setText(v["presetDescription"].toString(),false);
            tags.setText(v["presetTags"].toString(),false);
            sub.clear();
        }
        if(write) folder=2;
        rebuildFolders(); scan();
        if(!edit&&history.isEmpty()){history.add(folder);pos=0;}
        setVisible(true); toFront(true);
        if(edit){title.grabKeyboardFocus();title.selectAll();} else grabKeyboardFocus();
        repaint();
    }
    void dismiss(){if(editing){indexed=false;cachedFolder=-1;}editing=saving=false;setVisible(false);panel.grabKeyboardFocus();panel.repaint();}
    bool writable(File f) const {
        if(f!=user&&!f.isAChildOf(user))return false;
        for(;;){
            if(f.isSymbolicLink())return false;
            if(f==user)return true;
            f=f.getParentDirectory();
        }
    }
    void rebuildFolders(){
        const auto old=folders[folder];
        folders.clear();source.clear(dontSendNotification);
        auto item=[&](File dir,S label){
            folders.add(dir);source.addItem(label,folders.size());
            if(saving&&!writable(dir))source.setItemEnabled(folders.size(),false);
        };
        item(File{},"Favorites");item(factory,"Factory");item(user,"User");
        for(auto& path:locations)if(File::isAbsolutePath(path))item(File(path),File(path).getFileName());
        const int roots=folders.size();
        for(int i=1;i<roots;++i) {
            auto root=folders[i];
            if(!root.isDirectory())continue;
            auto children=root.findChildFiles(File::findDirectories,true,"*",File::FollowSymlinks::no);
            children.sort();
            for(auto& f:children)if(!folders.contains(f))item(f,root.getFileName()+" / "+f.getRelativePathFrom(root));
        }
        if(old!=File{}&&folders.contains(old))folder=folders.indexOf(old);
        folder=jlimit(0,folders.size()-1,folder);
        if(saving&&!writable(folders[folder]))folder=2;
        source.setSelectedId(folder+1,dontSendNotification);
    }
    void go(int n,bool push=true){
        if(n<0||n>=folders.size()||(saving&&!writable(folders[n])))return;
        folder=n;source.setSelectedId(n+1,dontSendNotification);
        if(push&&!editing&&(pos<0||history[pos]!=n)){
            history.removeRange(pos+1,history.size()-pos-1);history.add(n);pos=history.size()-1;
        }
        scan();
    }
    void navigate(int d){if(isPositiveAndBelow(pos+d,history.size())){pos+=d;go(history[pos],false);}}
    void parentFolder(){go(folders.indexOf(folders[folder].getParentDirectory()));}
    void addLocation(){
        chooser=std::make_unique<FileChooser>("Add a preset folder",user);
        chooser->launchAsync(FileBrowserComponent::openMode|FileBrowserComponent::canSelectDirectories,
            [self=Component::SafePointer<PatchLibrary>(this)](const FileChooser& c){
                if(!self)return;
                File f=c.getResult();if(!f.isDirectory())return;
                if(!self->folders.contains(f)){
                    self->locations.addIfNotAlreadyThere(f.getFullPathName());
                    self->persist("Locations.txt",self->locations);
                    self->rebuildFolders();
                }
                self->go(self->folders.indexOf(f));
            });
    }
    void persist(S name,const StringArray& a){
        if(base.createDirectory().failed()||!base.getChildFile(name).replaceWithText(a.joinIntoString("\n")))
            say("Could not save "+name);
    }
    static bool safeName(const S& s){
        return s.isNotEmpty()&&s!="."&&s!=".."&&!s.endsWithChar('.')&&File::createLegalFileName(s)==s
            &&!s.containsAnyOf("\\/:*?\"<>|");
    }
    void makeFolder(){
        const auto s=sub.getText().trim();auto root=folders[folder];
        if(!saving||!safeName(s)||!writable(root)){say("Choose a User folder and enter a valid folder name.");return;}
        auto child=root.getChildFile(s);
        if(!writable(child)||child.createDirectory().failed()){say("Cannot create that folder.");return;}
        rebuildFolders();go(folders.indexOf(child));sub.clear();
    }
    bool matches(const Patch& p) const {
        auto words=StringArray::fromTokens(query.getText()," \t","\"");
        const S all=p.name+" "+p.author+" "+p.description+" "+p.tags;
        for(auto w:words){
            w=w.removeCharacters("\"");
            if(w.startsWithIgnoreCase("by:")){if(!p.author.containsIgnoreCase(w.substring(3)))return false;}
            else if(w.startsWithChar('#')){
                auto t=StringArray::fromTokens(p.tags.removeCharacters("#")," ,\t","");
                if(!t.contains(w.substring(1),true))return false;
            }else if(!all.containsIgnoreCase(w))return false;
        }
        return true;
    }
    void scan(){
        up.setEnabled(folder>2&&folders.contains(folders[folder].getParentDirectory()));
        if(editing){say(saving?"Save to User or one of its subfolders.":"Details are saved with the patch.");return;}
        indexed=true; rows.clear();
        if(cachedFolder!=folder){
            cachedFolder=folder;catalog.clear();
            Array<File> files;
            if(folder==0){for(auto& f:favorites)if(File::isAbsolutePath(f))files.add(File(f));}
            else files=folders[folder].findChildFiles(File::findFiles,false,"*.pwp",File::FollowSymlinks::no);
            files.sort();
            for(auto& f:files){
                if(!f.existsAsFile()||f.getSize()>4000000)continue;
                auto v=ValueTree::fromXml(f.loadFileAsString());
                if(!v.isValid()||!v.hasType(panel.dev.state.state.getType()))continue;
                Patch p{f,v.getProperty("presetName",f.getFileNameWithoutExtension()).toString(),
                    v["presetAuthor"].toString(),v["presetDescription"].toString(),v["presetTags"].toString()};
                catalog.push_back(std::move(p));
            }
        }
        for(const auto& p:catalog)if(matches(p))rows.push_back(p);

        prev.setEnabled(pos>0);next.setEnabled(pos+1<history.size());
        list.deselectAllRows();list.updateContent();
        for(int i=0;i<int(rows.size());++i)if(rows[i].file==selected)list.selectRow(i);
        list.repaint();
        say(rows.empty()?"No matching presets. Choose another folder or save a User preset."
            :"Click to load, double-click to close. Right-click for default settings.");
    }
    int getNumRows() override{return int(rows.size());}
    void paintListBoxItem(int i,Graphics& g,int w,int h,bool active)override{
        if(!isPositiveAndBelow(i,getNumRows()))return;
        const auto& r=rows[size_t(i)];
        if(active)g.fillAll(panel.accent.withAlpha(.12f));
        panel.text(g,r.name,{14,1,365,24},16,active?panel.accent:panel.fg,Justification::centredLeft,true);
        panel.text(g,r.author,{393,1,240,24},14,panel.muted);
        panel.text(g,r.tags,{644,1,w-708,24},13,panel.accent);
        panel.text(g,r.description,{14,23,w-78,21},13,panel.muted);
        const bool fav=favorites.contains(r.file.getFullPathName());
        panel.text(g,S::charToString(fav?0x2665:0x2661),{w-48,0,44,h},23,fav?panel.accent:panel.muted,Justification::centred);
        g.setColour(panel.tile);g.fillRect(0,h-1,w,1);
    }
    void listBoxItemClicked(int i,const MouseEvent& ev) override{
        if(!isPositiveAndBelow(i,getNumRows()))return;
        auto f=rows[size_t(i)].file;
        if(ev.mods.isPopupMenu()){
            PopupMenu m;m.addItem(1,"Set as default");m.addItem(2,"Restore factory default");
            panel.popup(m,ev.getScreenPosition(),[this,f](int id){
                if(!id)return;
                auto dest=base.getChildFile("Default.pwp");
                if(id==2){say(dest.deleteFile()?"Factory default restored":"Cannot reset default");return;}
                if(id!=1||!f.existsAsFile()||f.getSize()>4000000)return;
                auto xml=f.loadFileAsString();
                auto state=ValueTree::fromXml(xml);
                if(!state.hasType(panel.dev.state.state.getType())){say("Incompatible preset");return;}
                if(panel.dev.id==6){
                    static_cast<const Orbit&>(panel.e).patchBend(state,false);
                    xml=state.toXmlString();
                }
                say(base.createDirectory().wasOk()&&dest.replaceWithText(xml)?"Default saved for new instances":"Cannot set default");
            });return;
        }
        if(ev.getEventRelativeTo(&list).x>=list.getWidth()-65){
            S path=f.getFullPathName();
            if(favorites.contains(path))favorites.removeString(path);else favorites.add(path);
            persist("Favorites.txt",favorites);cachedFolder=-1;scan();return;
        }
        if(ev.getNumberOfClicks()<2||selected!=f)load(i,false);
        grabKeyboardFocus();
    }
    void listBoxItemDoubleClicked(int i,const MouseEvent& ev)override{
        if(!ev.mods.isPopupMenu()&&ev.getEventRelativeTo(&list).x<list.getWidth()-65&&
            isPositiveAndBelow(i,getNumRows())&&rows[size_t(i)].file==selected)dismiss();
    }
    void load(int i,bool hide){
        if(!isPositiveAndBelow(i,getNumRows()))return;
        auto p=rows[size_t(i)];
        if(!p.file.existsAsFile()||p.file.getSize()>4000000){say("Preset unavailable");return;}
        auto before=panel.dev.snapshot(), v=ValueTree::fromXml(p.file.loadFileAsString());
        if(panel.dev.id==6)static_cast<const Orbit&>(panel.e).patchBend(v,true);
        if(!panel.dev.apply(v)){say("Incompatible preset");return;}
        panel.record(before);selected=p.file;
        panel.dev.state.state.setProperty("presetName",p.name,nullptr);
        list.selectRow(i);list.scrollToEnsureRowIsOnscreen(i);
        say("Loaded "+p.name);panel.refreshPresetUI();
        if(hide)dismiss();
    }
    void step(int d){
        if(!indexed){rebuildFolders();scan();}
        if(rows.empty()){if(!isVisible())show(false,false);return;}
        int current=-1;
        for(int i=0;i<getNumRows();++i)if(rows[size_t(i)].file==selected)current=i;
        if(current==-1)current=d>0?-1:0;
        load((current+d+getNumRows())%getNumRows(),false);
    }
    void store(bool write,bool overwrite=false){
        const S name=title.getText().trim();
        if(name.isEmpty()||(write&&!safeName(name))){say("Enter a valid preset name.");return;}
        auto before=panel.dev.snapshot(), patch=before.createCopy();
        patch.setProperty("presetName",name,nullptr);
        patch.setProperty("presetAuthor",author.getText().trim(),nullptr);
        patch.setProperty("presetDescription",description.getText().trim(),nullptr);
        patch.setProperty("presetTags",tags.getText().trim(),nullptr);
        if(write){
            if(panel.dev.id==6)static_cast<const Orbit&>(panel.e).patchBend(patch,false);
            auto dir=folders[folder];
            if(!writable(dir)||dir.createDirectory().failed()){say("Select a writable User folder.");return;}
            auto f=dir.getChildFile(name+".pwp");
            if(f.isSymbolicLink()){say("Choose another name.");return;}
            if(f.exists()&&!overwrite){
                PopupMenu m;m.addItem(1,"Replace "+f.getFileName());m.addItem(2,"Cancel");
                panel.popup(m,save.localPointToGlobal(Point<int>{0,0}),[this,f](int id){
                    if(id==1&&folders[folder].getChildFile(title.getText().trim()+".pwp")==f)store(true,true);
                });return;
            }
            if(!f.replaceWithText(patch.toXmlString())){say("Could not write this preset.");return;}
            selected=f;indexed=false;query.setText({},false);
        }
        if(!before.isEquivalentTo(patch)){
            panel.record(before);
            for(auto key:{"presetName","presetAuthor","presetDescription","presetTags"})
                panel.dev.state.state.setProperty(key,patch[key],nullptr);
        }
        panel.hint=(write?"Saved ":"Updated ")+name;
        panel.refreshPresetUI();dismiss();
    }
};
struct PresetStrip final : Component {
    Panel& panel;
    explicit PresetStrip(Panel& p):panel(p){}
    void paint(Graphics& g)override{
        auto v=panel.dev.state.state;
        g.fillAll(Colour(0xff11151a));
        panel.text(g,v.getProperty("presetName","Init").toString(),{26,4,165,20},15,panel.fg,Justification::centred,true);
        const auto author=v["presetAuthor"].toString(),desc=v["presetDescription"].toString();
        panel.text(g,author.isEmpty()?S(names[panel.dev.id]):author,{26,23,165,17},12,panel.accent,Justification::centred);
        panel.text(g,desc.isEmpty()?S("Edit details"):desc.substring(0,28),{26,39,165,16},11,panel.muted,Justification::centred);
        panel.text(g,"<",{0,0,25,58},20,panel.fg,Justification::centred);
        panel.text(g,">",{193,0,25,58},20,panel.fg,Justification::centred);
    }
    void mouseDown(const MouseEvent& ev)override{
        auto& lib=panel.library();
        if(ev.x<26||ev.x>=193){if(!lib.editing)lib.step(ev.x<26?-1:1);}
        else lib.show(true,false);
    }
};
std::unique_ptr<PatchLibrary> patches;
std::unique_ptr<PresetStrip> patchStrip;
PatchLibrary& library(){
    if(!patches){patches=std::make_unique<PatchLibrary>(*this);addChildComponent(*patches);}
    return *patches;
}
void installPresetUI(){
    patchStrip=std::make_unique<PresetStrip>(*this);addAndMakeVisible(*patchStrip);
    patchStrip->setBounds(210,4,218,58);
    for(auto* b:buttons){
        auto caption=b->getButtonText();
        if(caption=="Load"){
            b->setButtonText("Browse");
            b->onClick=[this]{closeEntry();auto& l=library();if(l.isVisible()&&!l.editing)l.dismiss();else l.show(false,false);};
        }else if(caption=="Save"){
            b->onClick=[this]{closeEntry();library().show(true,true);};
        }else if(caption=="Reset"){
            b->setButtonText("New");
            b->onClick=[this]{
                closeEntry();if(patches){patches->dismiss();patches->selected=File{};}
                auto before=dev.snapshot();
                ValueTree init(before.getType());
                for(auto* p:dev.getParameters())if(auto* r=dynamic_cast<RangedAudioParameter*>(p))
                    init.appendChild(ValueTree("PARAM",{{"id",r->paramID},{"value",r->convertFrom0to1(r->getDefaultValue())}}),nullptr);
                if(dev.id==6)static_cast<const Orbit&>(e).patchBend(init,true);
                if(dev.apply(init)){record(before);hint="Initial settings";refreshPresetUI();}
                else hint="Could not initialize preset";
            };
        }
    }
}
void refreshPresetUI(){
    if(patchStrip)patchStrip->repaint();
#if defined(PW_MAPPING_API) && PW_MAPPING_API
    if(pendingMidiControl>=0&&dev.learningControl()!=pendingMidiControl){
        const int cc=dev.midiCC(pendingMidiControl);
        hint=cc>=0?"Bound MIDI CC "+S(cc)+" to "+e.controls[size_t(pendingMidiControl)].label:S("MIDI learn stopped");
        pendingMidiControl=-1;
    }
#endif
}
bool presetKey(const KeyPress& key){
    if(!patches||!patches->isVisible())return false;
    if(key.isKeyCode(KeyPress::escapeKey)){patches->dismiss();return true;}
    if(!patches->editing){
        if(key.isKeyCode(KeyPress::upKey)||key.isKeyCode(KeyPress::leftKey)){patches->step(-1);return true;}
        if(key.isKeyCode(KeyPress::downKey)||key.isKeyCode(KeyPress::rightKey)){patches->step(1);return true;}
        if(key.isKeyCode(KeyPress::returnKey)){patches->load(patches->list.getSelectedRow(),true);return true;}
    }
    return false;
}

