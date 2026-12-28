// Include inside pw::Panel, after EditorFilters.h; call installTableBrowser() at the end of
// the constructor. Owned by mh-tables-2.
// Browser for impulses (Imprint) and tables (Prism, Fold). It lists the tables and impulses
// that the user already has installed, read in place at run time, and the user's own files.
// Nothing is bundled with the plugin and nothing from the installed library is copied.
struct TableBrowser final : Component, ListBoxModel {
    Panel& panel;
    struct Entry { File file; S name,where; };
    struct Folders final : ListBoxModel {
        TableBrowser& owner;
        explicit Folders(TableBrowser& o):owner(o) {}
        int getNumRows() override { return int(owner.folders.size()); }
        void paintListBoxItem(int i,Graphics& g,int w,int h,bool active) override {
            if(!isPositiveAndBelow(i,getNumRows())) return;
            const auto& f=owner.folders[size_t(i)];
            if(active) g.fillAll(owner.panel.accent.withAlpha(.12f));
            owner.panel.text(g,f.label,{10+14*f.depth,0,w-16-14*f.depth,h},14,
                             active?owner.panel.accent:f.depth?owner.panel.fg:owner.panel.muted,Justification::centredLeft,!f.depth);
        }
        void listBoxItemClicked(int i,const MouseEvent&) override { owner.open(i); owner.grabKeyboardFocus(); }
    };
    struct Folder { File dir; S label; int depth=0; bool deep=false; };   // deep: list everything below
    std::vector<Folder> folders;
    std::vector<Entry> catalog,rows;
    Folders folderModel{*this};
    ListBox places{"places",&folderModel},list;
    TextEditor query;
    TextButton add{"+ Folder"},import{"Import file"},forget{"Remove folder"},close{"Close"};
    Label status;
    File base,own,selected;
    StringArray locations;
    int current=-1;
    bool remembered=false;                 // one undo step per visit, however many files are tried
    std::unique_ptr<FileChooser> chooser;

    static bool offered(int id) { return id==1||id==4||id==7; }
    bool impulses() const { return panel.dev.id==1; }
    static bool readable(const File& f) { return f.hasFileExtension("wav;flac"); }
    // The folder of the user's own installation, or an invalid file if there is none.
    static File installation() {
        const auto root=SystemStats::getEnvironmentVariable("ProgramData",{});
        return File::isAbsolutePath(root)?File(root).getChildFile("Kilohearts"):File{};
    }
    File installed() const {
        const auto root=installation();
        if(root==File{}) return {};
        return root.getChildFile("dependencies").getChildFile(
            impulses()?"factory_samples/Impulse Responses":panel.dev.id==4?"factory_wavetables/Filters":"factory_wavetables/Waveshaping");
    }
    explicit TableBrowser(Panel& p):panel(p) {
        base=File::getSpecialLocation(File::userApplicationDataDirectory).getChildFile("Prism Works").getChildFile(names[p.dev.id]);
        own=base.getChildFile(impulses()?"Impulses":"Tables");
        locations=StringArray::fromLines(base.getChildFile("TableFolders.txt").loadFileAsString());
        locations.removeEmptyStrings();
        auto button=[&](TextButton& b,int x,int w,std::function<void()> fn) {
            addAndMakeVisible(b); b.setBounds(x,14,w,30); b.onClick=std::move(fn);
            b.setColour(TextButton::buttonColourId,panel.tile); b.setColour(TextButton::textColourOffId,panel.fg);
        };
        button(add,250,90,[this]{addFolder();});
        button(import,346,104,[this]{importFile();});
        button(forget,456,124,[this]{removeFolder();});
        button(close,892,82,[this]{dismiss();});
        addAndMakeVisible(query); query.setBounds(250,56,724,31); query.setInputRestrictions(128);
        query.setJustification(Justification::centredLeft);
        query.setTextToShowWhenEmpty(impulses()?"Search impulses":"Search tables",panel.muted);
        query.setColour(TextEditor::backgroundColourId,panel.tile); query.setColour(TextEditor::textColourId,panel.fg);
        query.setColour(TextEditor::focusedOutlineColourId,panel.accent);
        query.onEscapeKey=[this]{dismiss();};
        query.onReturnKey=[this]{if(!rows.empty())load(0);grabKeyboardFocus();};
        query.onTextChange=[this]{filter();};
        for(auto* l:{&places,&list}) {
            addAndMakeVisible(l); l->setWantsKeyboardFocus(false); l->setColour(ListBox::backgroundColourId,panel.dark);
            l->getVerticalScrollBar().setColour(ScrollBar::thumbColourId,panel.accent.withAlpha(.6f));
        }
        list.setModel(this);
        places.setBounds(12,56,226,470); places.setRowHeight(26);
        list.setBounds(250,97,724,429); list.setRowHeight(30);
        addAndMakeVisible(status); status.setBounds(12,533,962,30); status.setColour(Label::textColourId,panel.muted);
        setWantsKeyboardFocus(true); setOpaque(true); setBounds(12,68,992,575);
    }
    ~TableBrowser() override { list.setModel(nullptr); places.setModel(nullptr); }
    void say(const S& s) { status.setText(s,dontSendNotification); }
    void paint(Graphics& g) override {
        g.fillAll(panel.dark); g.setColour(panel.accent); g.fillRect(0,0,getWidth(),2);
        panel.text(g,impulses()?"IMPULSES":"TABLES",{18,14,200,30},16,panel.accent,Justification::centredLeft,true);
    }
    void show() {
        remembered=false;
        rebuild();
        // Start where the loaded file is, else at the installed library.
        const File loaded(File::isAbsolutePath(panel.dev.fileName())?File(panel.dev.fileName()):File{});
        selected=loaded;
        int at=0;
        for(int i=0;i<int(folders.size());++i) if(loaded!=File{}&&folders[size_t(i)].dir==loaded.getParentDirectory()) at=i;
        open(at);
        setVisible(true); toFront(true); grabKeyboardFocus();
    }
    void dismiss() { setVisible(false); panel.grabKeyboardFocus(); panel.repaint(); }
    void rebuild() {
        folders.clear();
        auto root=[&](const File& dir,const S& label) {
            folders.push_back({dir,label,0,true});
            if(!dir.isDirectory()) return;
            auto below=dir.findChildFiles(File::findDirectories,true,"*",File::FollowSymlinks::no);
            below.sort();
            for(auto& f:below) if(folders.size()<400) folders.push_back({f,f.getRelativePathFrom(dir),1,false});
        };
        if(const auto lib=installed();lib.isDirectory()) root(lib,"Installed library");
        root(own,"My files");
        for(auto& path:locations) if(File::isAbsolutePath(path)) root(File(path),File(path).getFileName());
        places.updateContent();
    }
    void open(int i) {
        if(!isPositiveAndBelow(i,int(folders.size()))) return;
        current=i; catalog.clear();
        const auto& f=folders[size_t(i)];
        if(f.dir.isDirectory()) {
            auto files=f.dir.findChildFiles(File::findFiles,f.deep,"*.wav;*.flac",File::FollowSymlinks::no);
            files.sort();
            for(auto& file:files) if(catalog.size()<5000)
                catalog.push_back({file,file.getFileNameWithoutExtension(),file.getParentDirectory()==f.dir?S{}:file.getParentDirectory().getRelativePathFrom(f.dir)});
        }
        places.selectRow(i,false,true);
        forget.setEnabled(f.depth==0&&locations.contains(f.dir.getFullPathName()));
        filter();
    }
    void filter() {
        const auto words=StringArray::fromTokens(query.getText()," \t","\"");
        rows.clear();
        for(const auto& e:catalog) {
            bool ok=true;
            for(auto w:words) ok&=(e.name+" "+e.where).containsIgnoreCase(w.removeCharacters("\""));
            if(ok) rows.push_back(e);
        }
        list.deselectAllRows(); list.updateContent();
        for(int i=0;i<int(rows.size());++i) if(rows[size_t(i)].file==selected) list.selectRow(i);
        list.repaint();
        say(rows.empty()?(catalog.empty()?"No files here. Use Import file, or + Folder to add one of yours.":"Nothing matches.")
            :S(int(rows.size()))+(rows.size()==1?" file":" files")+". Click to load, double-click to load and close, Up and Down to step.");
    }
    int getNumRows() override { return int(rows.size()); }
    void paintListBoxItem(int i,Graphics& g,int w,int h,bool active) override {
        if(!isPositiveAndBelow(i,getNumRows())) return;
        const auto& r=rows[size_t(i)];
        if(active) g.fillAll(panel.accent.withAlpha(.12f));
        panel.text(g,r.name,{14,0,w/2,h},15,active?panel.accent:panel.fg);
        panel.text(g,r.where,{w/2+20,0,w/2-40,h},13,panel.muted);
        g.setColour(panel.tile); g.fillRect(0,h-1,w,1);
    }
    void listBoxItemClicked(int i,const MouseEvent& ev) override {
        if(isPositiveAndBelow(i,getNumRows())&&(ev.getNumberOfClicks()<2||rows[size_t(i)].file!=selected)) load(i);
        grabKeyboardFocus();
    }
    void listBoxItemDoubleClicked(int i,const MouseEvent&) override {
        if(isPositiveAndBelow(i,getNumRows())&&rows[size_t(i)].file==selected) dismiss();
    }
    // Loads a file and makes it the source; the controls keep their values.
    bool use(const File& f) {
        AudioFormatManager manager; manager.registerBasicFormats();
        std::unique_ptr<AudioFormatReader> r(manager.createReaderFor(f));
        if(!r||r->lengthInSamples<1||r->sampleRate<8000||r->sampleRate>384000) { say("This file can't be read: "+f.getFileName()); return false; }
        if(!remembered) { panel.remember(); remembered=true; }
        panel.dev.setFile(f.getFullPathName());
        const int source=impulses()?static_cast<const Convolver&>(panel.e).model:static_cast<const tablefx::Tables&>(panel.e).table;
        if(panel.e.p(source)!=0) panel.set(source,0);
        selected=f; panel.hint="Loaded "+f.getFileName(); panel.repaint();
        return true;
    }
    void load(int i) {
        if(!isPositiveAndBelow(i,getNumRows())||!use(rows[size_t(i)].file)) return;
        list.selectRow(i); list.scrollToEnsureRowIsOnscreen(i);
        say("Loaded "+rows[size_t(i)].name);
    }
    void step(int d) {
        if(rows.empty()) return;
        int at=-1;
        for(int i=0;i<getNumRows();++i) if(rows[size_t(i)].file==selected) at=i;
        load(at<0?(d>0?0:getNumRows()-1):(at+d+getNumRows())%getNumRows());
    }
    bool keyPressed(const KeyPress& key) override {
        if(key.isKeyCode(KeyPress::escapeKey)) { dismiss(); return true; }
        if(key.isKeyCode(KeyPress::upKey)) { step(-1); return true; }
        if(key.isKeyCode(KeyPress::downKey)) { step(1); return true; }
        if(key.isKeyCode(KeyPress::returnKey)) { dismiss(); return true; }
        return false;
    }
    void persist() {
        if(base.createDirectory().failed()||!base.getChildFile("TableFolders.txt").replaceWithText(locations.joinIntoString("\n")))
            say("The list of folders could not be saved.");
    }
    void go(const File& dir) { for(int i=0;i<int(folders.size());++i) if(folders[size_t(i)].dir==dir) { open(i); return; } }
    void addFolder() {
        chooser=std::make_unique<FileChooser>("Add a folder with WAV or FLAC files",File{});
        chooser->launchAsync(FileBrowserComponent::openMode|FileBrowserComponent::canSelectDirectories,
            [self=Component::SafePointer<TableBrowser>(this)](const FileChooser& c) {
                if(!self||!c.getResult().isDirectory()) return;
                self->locations.addIfNotAlreadyThere(c.getResult().getFullPathName());
                self->persist(); self->rebuild(); self->go(c.getResult());
            });
    }
    // Only takes the folder off the list; its files stay where they are.
    void removeFolder() {
        if(!isPositiveAndBelow(current,int(folders.size()))) return;
        locations.removeString(folders[size_t(current)].dir.getFullPathName());
        persist(); rebuild(); open(0);
    }
    void importFile() {
        chooser=std::make_unique<FileChooser>("Copy a file into My files",File{},"*.wav;*.flac");
        chooser->launchAsync(FileBrowserComponent::openMode|FileBrowserComponent::canSelectFiles,
            [self=Component::SafePointer<TableBrowser>(this)](const FileChooser& c) { if(self&&c.getResult()!=File{}) self->take(c.getResult()); });
    }
    void take(const File& f) {
        if(!readable(f)||!f.existsAsFile()) { say("Only WAV and FLAC files can be imported."); return; }
        // Installed content is never copied: it is loaded from where it is.
        if(const auto root=installation();root!=File{}&&f.isAChildOf(root)) { use(f); return; }
        auto copy=own.getChildFile(f.getFileName());
        if(f!=copy) {
            if(own.createDirectory().failed()) { say("The folder My files could not be created."); return; }
            copy=own.getNonexistentChildFile(f.getFileNameWithoutExtension(),f.getFileExtension(),true);
            if(!f.copyFileTo(copy)) { say("The file could not be copied."); return; }
        }
        if(use(copy)) { rebuild(); query.setText({},false); go(own); }
    }
};
std::unique_ptr<TableBrowser> tableBrowser;
void installTableBrowser() {
    if(!TableBrowser::offered(dev.id)) return;
    auto* b=buttons.add(new TextButton(dev.id==1?"Impulses":"Tables"));
    addAndMakeVisible(b); b->setBounds(350,72,86,28);
    b->setColour(TextButton::buttonColourId,tile); b->setColour(TextButton::textColourOffId,fg);
    b->onClick=[this] {
        closeEntry();
        if(!tableBrowser) { tableBrowser=std::make_unique<TableBrowser>(*this); addChildComponent(*tableBrowser); }
        if(tableBrowser->isVisible()) tableBrowser->dismiss(); else tableBrowser->show();
    };
}
