// visrender: create a Prism Works editor offscreen, apply parameters, feed a
// test signal and save a PNG snapshot of the whole editor.
//
// Usage:
//   visrender <device> --list
//   visrender <device> [--out DIR] [--cases FILE] [--case "LINE"]...
//   visrender all [--out ROOT]            (default case for every device)
//
// <device> is an index 0-9 or a name (Contour, Imprint, Drift, Ember, Prism,
// Divide, Orbit, Fold, Vertex, Relay), case-insensitive.
// Default --out is outputs/screenshots/<Device> (relative to the current dir).
//
// A case line is whitespace-separated: the first token is the case name (the
// PNG file name), then key=value tokens:
//   pN=value          parameter N in plain units (choice: option index)
//   nN=value          parameter N normalised 0..1
//   group/label=value parameter by name, spaces removed, case-insensitive,
//                     e.g. saturation/drive=80
//   page=N            editor page, 0-based: the group's place in creation order, which
//                     for Divide, Orbit and Relay is not its row in the left list
//   audio=none|sine|noise|impulse|note|chord   test signal (default sine;
//                     note/chord send MIDI for Orbit, default for Orbit=chord)
//   hz=F amp=A secs=S signal frequency, amplitude, seconds (220, 0.5, 1)
//   rate=R            sample rate (48000)
//   file=PATH         WAV for Imprint/Prism/Orbit/Fold
//   click=TEXT        press the editor button whose text is TEXT
//                     (use _ for spaces), e.g. click=Spectrum
//   side=1            keep the aux buses and play noise on the sidechain input
//   scale=K           snapshot scale (1)
//   size=WxH          resize the editor window first (default 1016x690)
//   act=ACTION        input, applied in order after the editor opens (repeatable):
//                     move:x:y  click:x:y[:m]  dclick:x:y[:m]  rclick:x:y[:m]
//                     drag:x1:y1:x2:y2[:m[:steps]]  wheel:x:y:dy[:m]
//                     key:name[:m] (return, escape, delete, left, up, f1, a ...)
//                     button:Text_With_Underscores
//                     menu:N   queue item id N for the next menu that opens
//                              (every menu prints its items and the pick; 0 = dismiss)
//                     type:Text_With_Underscores   type into the open value
//                              field and press Return
//                     feed:TYPE[:HZ]  play 1 s more audio, then refresh the meters
//                     drop:PATH  drop a .pwp patch or .wav file on the editor
//                     m = letters s shift, c ctrl, a alt, r right button, m middle button.
//                     Coordinates are window pixels (scale them if you use size=).
//   dump=1            print every host parameter after the actions:
//                     case, pN, name, normalised value, display text
// Lines starting with # are ignored. A FILE of "-" reads stdin.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <iostream>
#include <map>

juce::AudioProcessor* buildDevice(int);
const char* pwDeviceName(int);
void pwSetPage(juce::AudioProcessor*, int);
void pwSetFile(juce::AudioProcessor*, const juce::String&);
void pwSetDefaultPreset(const juce::String&);
void pwSetProfileFolder(const juce::String&);
void pwSetMenuHook(std::function<int(const juce::PopupMenu&)>);
#include <deque>
static std::deque<int> menuAnswers;   // queued by act=menu:N, used by the next menus

using juce::String;

static int findDevice(String s)
{
    if (s.containsOnly("0123456789")) return juce::jlimit(-1, 9, s.getIntValue());
    for (int i = 0; i < 10; ++i)
        if (s.equalsIgnoreCase(pwDeviceName(i))) return i;
    return -1;
}

static String key(const String& name) { return name.removeCharacters(" \t").toLowerCase(); }

static void list(int id)
{
    std::unique_ptr<juce::AudioProcessor> p(buildDevice(id));
    auto& params = p->getParameters();
    for (int i = 0; i < params.size(); ++i) {
        auto* r = dynamic_cast<juce::RangedAudioParameter*>(params[i]);
        auto range = r ? r->getNormalisableRange() : juce::NormalisableRange<float>();
        std::cout << "p" << i << "\t" << params[i]->getName(200) << "\t[" << range.start << " .. " << range.end
                  << "]\tdefault " << (r ? r->convertFrom0to1(r->getDefaultValue()) : 0.f)
                  << "\t" << params[i]->getLabel() << "\n";
    }
}

static void feed(juce::AudioProcessor& p, const juce::StringPairArray& o, int id)
{
    const double rate = o.getValue("rate", "48000").getDoubleValue();
    String audio = o.getValue("audio", id == 6 ? "chord" : "sine");
    const float hz = o.getValue("hz", "220").getFloatValue(), amp = o.getValue("amp", "0.5").getFloatValue();
    const int total = int(rate * o.getValue("secs", "1").getDoubleValue()), block = 512;
    juce::AudioBuffer<float> buf(std::max({ 2, p.getTotalNumInputChannels(), p.getTotalNumOutputChannels() }), block);
    const bool side = o.getValue("side", "0") != "0";
    juce::Random rng(1);
    juce::MidiBuffer midi;
    for (int at = 0; at < total; at += block) {
        midi.clear();
        if (at == 0 && (audio == "note" || audio == "chord")) {
            midi.addEvent(juce::MidiMessage::noteOn(1, 60, 0.8f), 0);
            if (audio == "chord") {
                midi.addEvent(juce::MidiMessage::noteOn(1, 64, 0.8f), 0);
                midi.addEvent(juce::MidiMessage::noteOn(1, 67, 0.8f), 0);
            }
        }
        for (int i = 0; i < block; ++i) {
            const double t = (at + i) / rate;
            float v = 0;
            if (audio == "sine") v = amp * float(std::sin(juce::MathConstants<double>::twoPi * hz * t));
            else if (audio == "noise") v = amp * (rng.nextFloat() * 2 - 1);
            else if (audio == "impulse") v = (at + i) % int(rate / 4) == 0 ? amp : 0.f;
            buf.setSample(0, i, v);
            buf.setSample(1, i, v);
            if (side) for (int c = p.getMainBusNumInputChannels(); c < p.getTotalNumInputChannels(); ++c) buf.setSample(c, i, amp * (rng.nextFloat() * 2 - 1));
        }
        p.processBlock(buf, midi);
    }
}

// Depth-first search below a component (the editor wraps a scaled panel).
template <class T> static T* findChild(juce::Component& root, std::function<bool(T&)> ok)
{
    for (auto* c : root.getChildren()) {
        if (auto* t = dynamic_cast<T*>(c)) if (ok(*t)) return t;
        if (auto* deeper = findChild<T>(*c, ok)) return deeper;
    }
    return nullptr;
}

// Synthetic mouse and keyboard input, sent straight to the component under the
// point (as a real peer would), so editor behaviour can be tested offscreen.
struct Input {
    juce::Component& root;
    juce::Component* down = nullptr;
    juce::Point<float> downPos;
    juce::Time downTime;
    std::function<void(const String&, float)> play;   // act=feed:TYPE:HZ
    explicit Input(juce::Component& r) : root(r) {}
    static juce::ModifierKeys mods(const String& m, bool button, bool right = false)
    {
        int f = 0;
        if (m.containsChar('s')) f |= juce::ModifierKeys::shiftModifier;
        if (m.containsChar('c')) f |= juce::ModifierKeys::ctrlModifier;
        if (m.containsChar('a')) f |= juce::ModifierKeys::altModifier;
        if (button && m.containsChar('m')) f |= juce::ModifierKeys::middleButtonModifier;
        else if (button) f |= (right || m.containsChar('r')) ? juce::ModifierKeys::rightButtonModifier : juce::ModifierKeys::leftButtonModifier;
        return juce::ModifierKeys(f);
    }
    juce::Component* at(juce::Point<float> p)
    {
        auto* c = root.getComponentAt(p.roundToInt());
        return c ? c : &root;
    }
    juce::MouseEvent event(juce::Component* c, juce::Point<float> p, juce::ModifierKeys m, int clicks, bool dragged)
    {
        auto local = c->getLocalPoint(&root, p);
        auto localDown = c->getLocalPoint(&root, downPos);
        return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), local, m, 1.f, 0.f, 0.f, 0.f, 0.f,
                                c, c, juce::Time::getCurrentTime(), localDown, downTime, clicks, dragged);
    }
    void press(juce::Point<float> p, const String& m, int clicks, bool right)
    {
        down = at(p); downPos = p; downTime = juce::Time::getCurrentTime();
        if (std::getenv("VR_DEBUG")) std::cerr << "press " << typeid(*down).name() << " root " << root.getBounds().toString() << " child " << (root.getNumChildComponents() ? root.getChildComponent(0)->getBounds().toString() : juce::String("none")) << " local " << down->getLocalPoint(&root, p).toString() << "\n";
        down->mouseDown(event(down, p, mods(m, true, right), clicks, false));
    }
    void release(juce::Point<float> p, const String& m, int clicks, bool dragged, bool right)
    {
        if (!down) return;
        down->mouseUp(event(down, p, mods(m, false, right), clicks, dragged));
        if (clicks == 2) down->mouseDoubleClick(event(down, p, mods(m, false, right), 2, false));
        down = nullptr;
    }
    static int keyCode(const String& k)
    {
        static const std::map<String, int> names {
            { "return", juce::KeyPress::returnKey }, { "escape", juce::KeyPress::escapeKey }, { "delete", juce::KeyPress::deleteKey },
            { "backspace", juce::KeyPress::backspaceKey }, { "space", juce::KeyPress::spaceKey }, { "tab", juce::KeyPress::tabKey },
            { "left", juce::KeyPress::leftKey }, { "right", juce::KeyPress::rightKey }, { "up", juce::KeyPress::upKey },
            { "down", juce::KeyPress::downKey }, { "home", juce::KeyPress::homeKey }, { "end", juce::KeyPress::endKey },
            { "pageup", juce::KeyPress::pageUpKey }, { "pagedown", juce::KeyPress::pageDownKey } };
        auto l = k.toLowerCase();
        if (names.count(l)) return names.at(l);
        if (l.length() >= 2 && l[0] == 'f' && l.substring(1).containsOnly("0123456789")) return juce::KeyPress::F1Key + l.substring(1).getIntValue() - 1;
        return k.length() == 1 ? int(k[0]) : -1;
    }
    // act=move:x:y | click:x:y[:m] | dclick:x:y[:m] | rclick:x:y[:m] | drag:x1:y1:x2:y2[:m[:steps]]
    //     | wheel:x:y:dy[:m] | key:name[:m] | button:Text_With_Underscores
    // m = any of s (shift) c (ctrl) a (alt) r (right button); coordinates in editor pixels.
    bool run(const String& a)
    {
        if (a.startsWithIgnoreCase("feed:")) {
            auto t = juce::StringArray::fromTokens(a, ":", "");
            play(t[1], t.size() > 2 ? t[2].getFloatValue() : 220.f);
            return true;
        }
        if (a.startsWithIgnoreCase("menu:")) { menuAnswers.push_back(a.fromFirstOccurrenceOf(":", false, false).getIntValue()); return true; }
        if (a.startsWithIgnoreCase("drop:")) {   // drop a .pwp or .wav file on the panel
            auto path = juce::File::getCurrentWorkingDirectory().getChildFile(a.fromFirstOccurrenceOf(":", false, false)).getFullPathName();
            auto* c = findChild<juce::Component>(root, [](juce::Component& x) { return dynamic_cast<juce::FileDragAndDropTarget*>(&x) != nullptr; });
            auto* d = dynamic_cast<juce::FileDragAndDropTarget*>(c);
            if (!d || !d->isInterestedInFileDrag({ path })) return false;
            d->filesDropped({ path }, 0, 0);
            return true;
        }
        if (a.startsWithIgnoreCase("type:")) {
            String text = a.fromFirstOccurrenceOf(":", false, false).replaceCharacter('_', ' ');
            auto* t = findChild<juce::TextEditor>(root, [](juce::TextEditor& x) { return x.isVisible(); });
            if (!t) return false;
            t->setText(text, false);
            if (t->onReturnKey) t->onReturnKey();
            return true;
        }
        auto f = juce::StringArray::fromTokens(a, ":", "");
        auto num = [&](int i) { return f[i].getFloatValue(); };
        auto type = f[0].toLowerCase();
        if (type == "move" && f.size() >= 3) {
            juce::Point<float> p(num(1), num(2));
            auto* c = at(p);
            c->mouseMove(event(c, p, mods(f[3], false), 0, false));
            return true;
        }
        if ((type == "click" || type == "dclick" || type == "rclick") && f.size() >= 3) {
            juce::Point<float> p(num(1), num(2));
            bool right = type == "rclick";
            press(p, f[3], 1, right); release(p, f[3], 1, false, right);
            if (type == "dclick") { press(p, f[3], 2, false); release(p, f[3], 2, false, false); }
            return true;
        }
        if (type == "drag" && f.size() >= 5) {
            juce::Point<float> p1(num(1), num(2)), p2(num(3), num(4));
            int steps = f.size() > 6 ? juce::jmax(1, f[6].getIntValue()) : 20;
            press(p1, f[5], 1, false);
            for (int i = 1; i <= steps; ++i) {
                auto p = p1 + (p2 - p1) * (float(i) / float(steps));
                down->mouseDrag(event(down, p, mods(f[5], true), 1, true));
            }
            release(p2, f[5], 1, true, false);
            return true;
        }
        if (type == "wheel" && f.size() >= 4) {
            juce::Point<float> p(num(1), num(2));
            auto* c = at(p);
            juce::MouseWheelDetails w { 0.f, num(3), false, false, false };
            c->mouseWheelMove(event(c, p, mods(f[4], false), 0, false), w);
            return true;
        }
        if (type == "key" && f.size() >= 2) {
            int code = keyCode(f[1]);
            if (code < 0) return false;
            juce::KeyPress k(code, mods(f[2], false), f[1].length() == 1 ? f[1][0] : 0);
            // Offscreen nothing has focus, so start at the panel, as after a click.
            juce::Component* from = juce::Component::getCurrentlyFocusedComponent();
            if (!from) from = root.getNumChildComponents() ? root.getChildComponent(0) : &root;
            for (juce::Component* c = from; c != nullptr; c = c->getParentComponent())
                if (c->keyPressed(k)) return true;
            return true;
        }
        if (type == "button" && f.size() >= 2) {
            String text = a.fromFirstOccurrenceOf(":", false, false).replaceCharacter('_', ' ');
            auto* b = findChild<juce::TextButton>(root, [&](juce::TextButton& x) { return x.getButtonText().equalsIgnoreCase(text) && x.onClick; });
            if (b) b->onClick();
            return b != nullptr;
        }
        return false;
    }
};

static bool render(int id, const String& line, const juce::File& outDir)
{
    auto tokens = juce::StringArray::fromTokens(line, " \t", "\"");
    tokens.removeEmptyStrings();
    if (tokens.isEmpty() || tokens[0].startsWith("#")) return true;
    String name = tokens[0];
    juce::StringPairArray o;
    std::map<String, float> plain, norm;
    std::unique_ptr<juce::AudioProcessor> p(buildDevice(id));
    auto& params = p->getParameters();
    std::map<String, int> byName;
    for (int i = 0; i < params.size(); ++i) byName[key(params[i]->getName(200))] = i;
    juce::StringArray acts;
    for (int t = 1; t < tokens.size(); ++t) {
        String k = tokens[t].upToFirstOccurrenceOf("=", false, false), v = tokens[t].fromFirstOccurrenceOf("=", false, false).unquoted();
        if (k.equalsIgnoreCase("act")) acts.add(v);
        else o.set(k.toLowerCase(), v);
    }
    const double rate = o.getValue("rate", "48000").getDoubleValue();
    if (o.getValue("side", "0") != "0") p->setRateAndBufferSizeDetails(rate, 512);   // keep the aux buses
    else p->setPlayConfigDetails(id == 6 ? 0 : 2, 2, rate, 512);
    p->prepareToPlay(rate, 512);
    for (auto& k : o.getAllKeys()) {
        int index = -1;
        bool normalised = false;
        if ((k.startsWith("p") || k.startsWith("n")) && k.length() > 1 && k.substring(1).containsOnly("0123456789")) {
            index = k.substring(1).getIntValue();
            normalised = k.startsWith("n");
        } else if (byName.count(key(k))) index = byName[key(k)];
        else if (k.contains("/")) { std::cerr << name << ": unknown parameter " << k << "\n"; return false; }
        if (index < 0 || k == "page" || k == "secs" || k == "side") continue;
        if (index >= params.size()) { std::cerr << name << ": parameter " << index << " out of range\n"; return false; }
        auto* r = dynamic_cast<juce::RangedAudioParameter*>(params[index]);
        float v = o[k].getFloatValue();
        params[index]->setValueNotifyingHost(normalised || !r ? v : r->convertTo0to1(v));
    }
    if (o.containsKey("file")) pwSetFile(p.get(), juce::File::getCurrentWorkingDirectory().getChildFile(o["file"]).getFullPathName());
    feed(*p, o, id);
    if (o.containsKey("page")) pwSetPage(p.get(), o["page"].getIntValue());
    std::unique_ptr<juce::AudioProcessorEditor> ed(p->createEditorIfNeeded());
    if (!ed) { std::cerr << name << ": no editor\n"; return false; }
    ed->setVisible(true);   // needed for hit-testing; nothing goes on the desktop
    if (o.containsKey("click")) {
        String text = o["click"].replaceCharacter('_', ' ');
        auto* b = findChild<juce::TextButton>(*ed, [&](juce::TextButton& x) { return x.getButtonText().equalsIgnoreCase(text) && x.onClick; });
        if (b) b->onClick();
        if (!b) { std::cerr << name << ": no button '" << text << "'\n"; return false; }
    }
    if (o.containsKey("size")) ed->setSize(o["size"].upToFirstOccurrenceOf("x", false, true).getIntValue(), o["size"].fromFirstOccurrenceOf("x", false, true).getIntValue());
    auto* timer = dynamic_cast<juce::Timer*>(ed.get());
    if (!timer)
        if (auto* c = findChild<juce::Component>(*ed, [](juce::Component& x) { return dynamic_cast<juce::Timer*>(&x) != nullptr; }))
            timer = dynamic_cast<juce::Timer*>(c);
    if (timer) {
        timer->stopTimer();
        for (int i = 0; i < 60; ++i) timer->timerCallback();
    }
    Input input(*ed);
    input.play = [&](const String& type, float hz) {
        auto f = o; f.set("audio", type); f.set("hz", String(hz));
        feed(*p, f, id);
        if (timer) for (int i = 0; i < 80; ++i) timer->timerCallback();
    };
    for (auto& a : acts)
        if (!input.run(a)) { std::cerr << name << ": bad act '" << a << "'\n"; return false; }
    if (timer && !acts.isEmpty()) timer->timerCallback();
    if (o.getValue("dump", "0") != "0")
        for (int i = 0; i < params.size(); ++i)
            std::cout << name << "\tp" << i << "\t" << params[i]->getName(200) << "\t" << params[i]->getValue()
                      << "\t" << params[i]->getCurrentValueAsText() << "\n";
    auto image = ed->createComponentSnapshot(ed->getLocalBounds(), true, o.getValue("scale", "1").getFloatValue());
    outDir.createDirectory();
    auto file = outDir.getChildFile(name + ".png");
    file.deleteFile();
    juce::FileOutputStream os(file);
    juce::PNGImageFormat png;
    if (!os.openedOk() || !png.writeImageToStream(image, os)) { std::cerr << name << ": cannot write " << file.getFullPathName() << "\n"; return false; }
    std::cout << file.getFullPathName() << "\n";
    ed.reset();
    return true;
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    pwSetDefaultPreset("-");   // never render the user's own default preset
    // Reference profiles go to PW_PROFILE_DIR, or a temporary folder: never the user's own.
    pwSetProfileFolder(std::getenv("PW_PROFILE_DIR") ? juce::String(std::getenv("PW_PROFILE_DIR"))
                                                    : juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("pw-visrender-profiles").getFullPathName());
    pwSetMenuHook([](const juce::PopupMenu& m) {
        String items;
        for (juce::PopupMenu::MenuItemIterator it(m); it.next();) {
            auto& item = it.getItem();
            if (item.itemID != 0) items << " " << item.itemID << "=" << item.text.quoted();
        }
        int pick = 0;
        if (!menuAnswers.empty()) { pick = menuAnswers.front(); menuAnswers.pop_front(); }
        std::cout << "menu:" << items << "  -> picked " << pick << "\n";
        return pick;
    });
    juce::StringArray args;
    for (int i = 1; i < argc; ++i) args.add(String::fromUTF8(argv[i]));
    if (args.isEmpty()) { std::cerr << "usage: visrender <device|all> [--list] [--out DIR] [--cases FILE] [--case LINE]...\n"; return 2; }
    String out;
    juce::StringArray cases;
    bool listOnly = false;
    for (int i = 1; i < args.size(); ++i) {
        if (args[i] == "--list") listOnly = true;
        else if (args[i] == "--out" && i + 1 < args.size()) out = args[++i];
        else if (args[i] == "--case" && i + 1 < args.size()) cases.add(args[++i]);
        else if (args[i] == "--cases" && i + 1 < args.size()) {
            String f = args[++i], text;
            if (f == "-") { std::string s, all; while (std::getline(std::cin, s)) all += s + "\n"; text = String(all); }
            else text = juce::File::getCurrentWorkingDirectory().getChildFile(f).loadFileAsString();
            cases.addLines(text);
        } else { std::cerr << "unknown argument " << args[i] << "\n"; return 2; }
    }
    auto cwd = juce::File::getCurrentWorkingDirectory();
    if (args[0].equalsIgnoreCase("all")) {
        auto root = out.isEmpty() ? cwd.getChildFile("outputs/screenshots") : cwd.getChildFile(out);
        bool ok = true;
        for (int id = 0; id < 10; ++id) ok &= render(id, "default", root.getChildFile(pwDeviceName(id)));
        return ok ? 0 : 1;
    }
    int id = findDevice(args[0]);
    if (id < 0) { std::cerr << "unknown device " << args[0] << "\n"; return 2; }
    if (listOnly) { list(id); return 0; }
    if (cases.isEmpty()) cases.add("default");
    auto dir = out.isEmpty() ? cwd.getChildFile("outputs/screenshots").getChildFile(pwDeviceName(id)) : cwd.getChildFile(out);
    bool ok = true;
    for (auto& c : cases) ok &= render(id, c, dir);
    return ok ? 0 : 1;
}
