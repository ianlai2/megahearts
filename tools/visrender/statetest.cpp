// statetest: host state save/restore checks for all ten Prism Works devices.
//   statetest            run everything, exit 1 on any failure
// 1. Every device: random host values -> getStateInformation -> fresh instance ->
//    setStateInformation -> identical values and identical full state (hidden too).
// 2. Relay "Lane 1 gain" = 0.25 normalised survives save/restore.
// 3. The same state with its parameter entries in reverse order is accepted.
// 4. A state with a duplicate ID, a missing ID or an unknown ID is rejected
//    (the fresh instance keeps its defaults).
// 5. Patches that still list the removed "midi" parameter load.
// 6. Automation slots and MIDI CC bindings: assign, follow both ways, learn, save, clear.
// 7. Default preset file applies to new instances; a broken one is ignored.
// 9. Macro names: host title, save/restore, clear. 10. The host's Bypass parameter gives the
//    input back exactly, delayed by the reported latency, also after settings that change it.
// 8. Buses: names, mono layouts, aux channels and latency-matched bypass.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <iostream>

juce::AudioProcessor* buildDevice(int);
const char* pwDeviceName(int);
void pwSetDefaultPreset(const juce::String&);
void pwRenameMacro(juce::AudioProcessor*, int, const juce::String&);
int pwMapping(juce::AudioProcessor*, const juce::String&, int, int);
float pwControl(juce::AudioProcessor*, int, float);
juce::String pwControlName(juce::AudioProcessor*, int);
juce::String pwControlID(juce::AudioProcessor*, int);
float pwControlPlain(juce::AudioProcessor*, int);
juce::String pwRackGroup(juce::AudioProcessor*, const juce::String&);
int pwOrbitFrames(juce::AudioProcessor*);
void pwSetFile(juce::AudioProcessor*, const juce::String&);
using juce::String;

static int failures = 0;
static void check(bool ok, const String& what)
{
    std::cout << (ok ? "PASS  " : "FAIL  ") << what << "\n";
    if (!ok) ++failures;
}
static juce::MemoryBlock save(juce::AudioProcessor& p) { juce::MemoryBlock m; p.getStateInformation(m); return m; }
static juce::ValueTree tree(const juce::MemoryBlock& m) { return juce::ValueTree::readFromData(m.getData(), m.getSize()); }
static juce::MemoryBlock bytes(const juce::ValueTree& v) { juce::MemoryBlock m; juce::MemoryOutputStream os(m, false); v.writeToStream(os); return m; }
static std::unique_ptr<juce::AudioProcessor> fresh(int id)
{
    std::unique_ptr<juce::AudioProcessor> p(buildDevice(id));
    p->setPlayConfigDetails(id == 6 ? 0 : 2, 2, 48000, 512);
    p->prepareToPlay(48000, 512);
    return p;
}
static bool sameValues(juce::AudioProcessor& a, juce::AudioProcessor& b)
{
    auto& pa = a.getParameters(); auto& pb = b.getParameters();
    if (pa.size() != pb.size()) return false;
    for (int i = 0; i < pa.size(); ++i)
        if (std::abs(pa[i]->getValue() - pb[i]->getValue()) > 1e-6f) {
            std::cout << "      p" << i << " " << pa[i]->getName(100) << ": " << pa[i]->getValue() << " vs " << pb[i]->getValue() << "\n";
            return false;
        }
    return true;
}
static bool atDefaults(juce::AudioProcessor& p)
{
    for (auto* q : p.getParameters())
        if (std::abs(q->getValue() - q->getDefaultValue()) > 1e-6f) return false;
    return true;
}
static int findParam(juce::AudioProcessor& p, std::function<bool(const String&)> match)
{
    auto& ps = p.getParameters();
    for (int i = 0; i < ps.size(); ++i) if (match(ps[i]->getName(200))) return i;
    return -1;
}
static juce::ValueTree withoutHidden(juce::ValueTree v)
{
    v = v.createCopy();
    auto h = v.getChildWithName("HIDDEN");
    if (h.isValid()) v.removeChild(h, nullptr);
    return v;
}

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    pwSetDefaultPreset("-");
    juce::Random rng(7);
    for (int id = 0; id < 10; ++id) {
        auto a = fresh(id);
        for (auto* q : a->getParameters()) {
            if (q == a->getBypassParameter()) continue;
            float r = rng.nextFloat();
            // Boolean and stepped parameters snap on restore, so give them a legal value.
            if (q->isBoolean()) r = r < .5f ? 0.f : 1.f;
            else if (q->isDiscrete() && q->getNumSteps() > 1 && q->getNumSteps() < 100000) {
                float n = float(q->getNumSteps() - 1);
                r = std::round(r * n) / n;
            }
            q->setValueNotifyingHost(r);
        }
        auto m = save(*a);
        auto b = fresh(id);
        b->setStateInformation(m.getData(), int(m.getSize()));
        check(sameValues(*a, *b), String(pwDeviceName(id)) + ": all " + String(a->getParameters().size()) + " host values survive save/restore");
        check(tree(save(*a)).isEquivalentTo(tree(save(*b))), String(pwDeviceName(id)) + ": full state (hidden controls included) identical after restore");

        // The same settings as a preset file, loaded as the default preset. Orbit's Bend Range
        // is allowed to differ: presets treat it separately (Orbit::patchBend).
        auto file = juce::File::createTempFile(".pwp");
        file.replaceWithText(tree(m).toXmlString());
        pwSetDefaultPreset(file.getFullPathName());
        auto c = fresh(id);
        pwSetDefaultPreset("-"); file.deleteFile();
        bool same = true;
        for (int i = 0; i < a->getParameters().size(); ++i) {
            auto *x = a->getParameters()[i], *y = c->getParameters()[i];
            if (!(id == 6 && x->getName(100) == "Bend Range")) same &= std::abs(x->getValue() - y->getValue()) < 1e-6f;
        }
        auto was = tree(m).getChildWithName("HIDDEN"), now = tree(save(*c)).getChildWithName("HIDDEN");
        same &= was.getNumChildren() == now.getNumChildren();
        for (int i = 0; same && i < was.getNumChildren(); ++i)
            same &= was.getChild(i)["id"] == now.getChild(i)["id"] && std::abs(float(was.getChild(i)["value"]) - float(now.getChild(i)["value"])) < 1e-6f;
        check(same, String(pwDeviceName(id)) + ": the same settings load from a preset file, " + String(was.getNumChildren()) + " hidden values included");
    }

    {   // Contour patches from when the band range was +/-30 dB keep their gains in dB
        auto a = fresh(0);
        auto v = tree(save(*a));
        auto h = v.getChildWithName("HIDDEN");
        const int first = h.getNumChildren() - 62;   // the 2 x 31 band gains come last
        h.getChild(first).setProperty("value", .6f, nullptr);       // +6 dB
        h.getChild(first + 1).setProperty("value", .1f, nullptr);   // -24 dB, now limited to -16
        check(v.hasProperty("bandRange"), "Contour: state names its band range");
        v.removeProperty("bandRange", nullptr);
        auto bb = bytes(v); a->setStateInformation(bb.getData(), int(bb.getSize()));
        auto g = tree(save(*a)).getChildWithName("HIDDEN");
        const float six = float(g.getChild(first)["value"]), low = float(g.getChild(first + 1)["value"]);
        check(std::abs(six - .6875f) < 1e-4f && low == 0.f, "Contour: old +/-30 dB patch keeps +6 dB (" + String(six, 4) + ") and limits -24 dB (" + String(low, 4) + ")");
    }

    {   // A latency that changes while playing reaches the host, and Bypass follows it
        struct Watch final : juce::AudioProcessorListener {
            int changes = 0;
            void audioProcessorParameterChanged(juce::AudioProcessor*, int, float) override {}
            void audioProcessorChanged(juce::AudioProcessor*, const ChangeDetails& d) override { changes += d.latencyChanged ? 1 : 0; }
        };
        for (auto [id, control] : { std::pair<int, const char*>{4, "Phase"}, {8, "Oversample"} }) {
            auto p = fresh(id);
            p->setPlayConfigDetails(2, 2, 48000, 256); p->prepareToPlay(48000, 256);
            Watch watch; p->addListener(&watch);
            juce::AudioProcessorParameter* q = nullptr;
            for (auto* x : p->getParameters()) if (x->getName(64) == control) q = x;
            const int before = p->getLatencySamples();
            auto play = [&](int blocks, std::vector<float>* out, std::vector<float>* in) {
                juce::Random noise(3);
                for (int b = 0; b < blocks; ++b) {
                    juce::AudioBuffer<float> buf(2, 256); juce::MidiBuffer midi;
                    for (int i = 0; i < 256; ++i) { const float v = noise.nextFloat() - .5f; buf.setSample(0, i, v); buf.setSample(1, i, v); if (in) in->push_back(v); }
                    p->processBlock(buf, midi);
                    if (out) for (int i = 0; i < 256; ++i) out->push_back(buf.getSample(0, i));
                }
            };
            play(4, nullptr, nullptr);
            const int quiet = watch.changes;
            q->setValueNotifyingHost(id == 4 ? 1.f / 3.f : 0.f);   // Linear; oversampling off
            play(4, nullptr, nullptr);
            const int after = p->getLatencySamples();
            p->getBypassParameter()->setValueNotifyingHost(1.f);
            std::vector<float> out, in; play(20, &out, &in);
            bool same = true;
            for (size_t i = size_t(after) + 512; i < out.size(); ++i) same &= out[i] == in[i - size_t(after)];
            check(quiet == 0 && watch.changes == 1 && after != before, String(pwDeviceName(id)) + ": latency change while playing is reported (" + String(before) + " to " + String(after) + ")");
            check(same, String(pwDeviceName(id)) + ": Bypass uses the new latency");
            p->removeListener(&watch);
        }
    }

    {   // Orbit patches from before 19 Dec: no Blend, and other ranges for the hidden controls.
        // Put 0.5 into every hidden value, take the Blend entries out, and compare the first
        // lane's cutoff in Hz: the old range was 20 Hz to 20 kHz, so 0.5 was 632 Hz.
        auto a = fresh(6);
        auto v = tree(save(*a));
        auto h = v.getChildWithName("HIDDEN");
        int cut = -1, blends = 0;
        for (int k = 0; k < h.getNumChildren() + 200; ++k) {
            const String what = pwControlName(a.get(), k);
            if (what == "Lane 1/Cutoff") cut = k;
        }
        for (int k = h.getNumChildren() + 200; --k >= 0;)
            if (pwControlName(a.get(), k).endsWith("/Blend")) {
                auto e = h.getChildWithProperty("id", pwControlID(a.get(), k));
                if (e.isValid()) { h.removeChild(e, nullptr); ++blends; }
            }
        auto e = h.getChildWithProperty("id", pwControlID(a.get(), cut));
        e.setProperty("value", .5f, nullptr);
        auto bb = bytes(v); a->setStateInformation(bb.getData(), int(bb.getSize()));
        const float hz = pwControlPlain(a.get(), cut);
        check(cut >= 0 && blends > 0 && std::abs(hz - 632.5f) < 2.f, "Orbit: an old patch keeps its lane cutoff in Hz (" + String(hz, 1) + ", " + String(blends) + " Blend entries removed)");
        auto again = save(*a); auto b = fresh(6); b->setStateInformation(again.getData(), int(again.getSize()));
        check(std::abs(pwControlPlain(b.get(), cut) - hz) < .1f, "Orbit: saving and loading again does not convert twice");
    }

    for (int id : { 5, 9 }) {   // Slot group names are text: they travel in the state's EXTRA child
        const String n = String(pwDeviceName(id)) + ": ";
        auto a = fresh(id), b = fresh(id);
        check(!tree(save(*a)).getChildWithName("EXTRA").isValid() && pwRackGroup(a.get(), {}) == "-", n + "no EXTRA without groups");
        const String name = String::fromUTF8("W\xc3\xa4rme & <Glue>");
        pwRackGroup(a.get(), name);
        auto m = save(*a); b->setStateInformation(m.getData(), int(m.getSize()));
        check(pwRackGroup(b.get(), {}) == name && tree(save(*b)).isEquivalentTo(tree(m)), n + "a group's name survives save/restore");
        auto file = juce::File::createTempFile(".pwp"); file.replaceWithText(tree(m).toXmlString());
        pwSetDefaultPreset(file.getFullPathName()); auto c = fresh(id); pwSetDefaultPreset("-"); file.deleteFile();
        check(pwRackGroup(c.get(), {}) == name, n + "a group's name survives a preset file");
        auto v = tree(m); v.removeChild(v.getChildWithName("EXTRA"), nullptr); auto bb = bytes(v);
        b->setStateInformation(bb.getData(), int(bb.getSize()));
        check(pwRackGroup(b.get(), {}).isEmpty(), n + "a state without names clears the old name");
    }

    for (const char* type : { ".flac", ".wav" }) {   // Orbit imports FLAC as well as WAV, and a state brings the file back
        auto f = juce::File::createTempFile(type);
        {
            juce::AudioBuffer<float> b(2, 4800);
            for (int j = 0; j < 4800; ++j) b.setSample(0, j, .5f * std::sin(j * .0654f)), b.setSample(1, j, .25f * std::sin(j * .0327f));
            std::unique_ptr<juce::AudioFormat> fmt;
            if (String(type) == ".flac") fmt = std::make_unique<juce::FlacAudioFormat>(); else fmt = std::make_unique<juce::WavAudioFormat>();
            std::unique_ptr<juce::OutputStream> os(f.createOutputStream().release());
            std::unique_ptr<juce::AudioFormatWriter> w(fmt->createWriterFor(os.get(), 48000, 2, 24, {}, 0));
            if (w) { os.release(); w->writeFromAudioSampleBuffer(b, 0, 4800); }
        }
        auto a = fresh(6);
        pwSetFile(a.get(), f.getFullPathName());
        const int loaded = pwOrbitFrames(a.get());
        auto m = save(*a); auto b = fresh(6); b->setStateInformation(m.getData(), int(m.getSize()));
        check(loaded == 4800 && pwOrbitFrames(b.get()) == 4800 && tree(save(*b))["sourceWav"].toString() == f.getFullPathName(),
              String("Orbit: a ") + type + " file loads and comes back with the state (" + String(loaded) + " frames)");
        f.deleteFile();
    }

    const int relay = 9;
    auto a = fresh(relay);
    int gain = findParam(*a, [](const String& n) { auto l = n.toLowerCase(); return l.contains("lane 1") && l.contains("gain"); });
    check(gain >= 0, "Relay: a 'Lane 1 ... Gain' host parameter exists (" + (gain >= 0 ? a->getParameters()[gain]->getName(200) : String("none")) + ")");
    if (gain < 0) return 1;
    a->getParameters()[gain]->setValueNotifyingHost(0.25f);
    auto m = save(*a);
    auto b = fresh(relay);
    b->setStateInformation(m.getData(), int(m.getSize()));
    check(std::abs(b->getParameters()[gain]->getValue() - 0.25f) < 1e-6f, "Relay: Lane 1 gain 0.25 restored into a fresh instance (got " + String(b->getParameters()[gain]->getValue()) + ")");

    auto v = tree(m);
    auto hidden = v.getChildWithName("HIDDEN");
    auto host = withoutHidden(v);
    juce::ValueTree reversed(v.getType());
    reversed.copyPropertiesFrom(v, nullptr);
    for (int i = host.getNumChildren(); --i >= 0;) reversed.appendChild(host.getChild(i).createCopy(), nullptr);
    if (hidden.isValid()) reversed.appendChild(hidden.createCopy(), nullptr);
    auto r = bytes(reversed);
    auto c = fresh(relay);
    c->setStateInformation(r.getData(), int(r.getSize()));
    check(std::abs(c->getParameters()[gain]->getValue() - 0.25f) < 1e-6f && sameValues(*b, *c), "Relay: state with parameter entries in reverse order accepted");

    auto rejected = [&](juce::ValueTree bad, const String& what) {
        auto d = fresh(relay);
        auto bb = bytes(bad);
        d->setStateInformation(bb.getData(), int(bb.getSize()));
        check(atDefaults(*d), "Relay: " + what + " rejected (instance keeps defaults)");
    };
    auto gainId = host.getChild(0)["id"].toString();
    for (int i = 0; i < host.getNumChildren(); ++i)
        if (host.getChild(i)["id"].toString() == dynamic_cast<juce::AudioProcessorParameterWithID*>(a->getParameters()[gain])->paramID) gainId = host.getChild(i)["id"].toString();
    {   // duplicate: replace another entry with a second copy of the gain entry
        auto bad = v.createCopy();
        int other = -1, g = -1;
        for (int i = 0; i < bad.getNumChildren(); ++i) {
            if (!bad.getChild(i).hasType("PARAM")) continue;
            if (bad.getChild(i)["id"].toString() == gainId) g = i; else if (other < 0) other = i;
        }
        bad.removeChild(other, nullptr);
        auto dup = bad.getChild(g > other ? g - 1 : g).createCopy();
        dup.setProperty("value", 0.9, nullptr);
        bad.addChild(dup, 0, nullptr);
        rejected(bad, "duplicate parameter ID");
    }
    {   // missing: drop one entry
        auto bad = v.createCopy();
        for (int i = 0; i < bad.getNumChildren(); ++i) if (bad.getChild(i).hasType("PARAM")) { bad.removeChild(i, nullptr); break; }
        rejected(bad, "missing parameter ID");
    }
    {   // unknown: rename one entry's ID
        auto bad = v.createCopy();
        for (int i = 0; i < bad.getNumChildren(); ++i) if (bad.getChild(i).hasType("PARAM")) { bad.getChild(i).setProperty("id", "no_such_id", nullptr); break; }
        rejected(bad, "unknown parameter ID");
    }
    {
        auto old = v.createCopy();
        old.appendChild(juce::ValueTree("PARAM", { { "id", "midi" }, { "value", 0.0 } }), nullptr);
        auto d = fresh(relay); auto bb = bytes(old);
        d->setStateInformation(bb.getData(), int(bb.getSize()));
        check(sameValues(*a, *d), "Relay: patch with the old midi entry loads");
    }
    auto sendCC = [](juce::AudioProcessor& p, int cc, int value) {
        juce::AudioBuffer<float> buf(std::max(p.getTotalNumInputChannels(), p.getTotalNumOutputChannels()), 512);
        buf.clear();
        juce::MidiBuffer midi; midi.addEvent(juce::MidiMessage::controllerEvent(1, cc, value), 10);
        p.processBlock(buf, midi);
    };
    for (int id : { 5, 6, 9 }) {
        const String n = String(pwDeviceName(id)) + ": ";
        auto p = fresh(id);
        const int k = pwMapping(p.get(), "find", 0, 1), host = pwMapping(p.get(), "find", 0, 0), k2 = pwMapping(p.get(), "find", k + 1, 1);
        const int s3 = findParam(*p, [](const String& t) { return t.startsWith("Automation slot 3 "); });
        auto* slot = p->getParameters()[s3];
        const float before = pwControl(p.get(), k, -1);
        check(pwMapping(p.get(), "assign", k, 3) == 1 && pwMapping(p.get(), "slot", k, 0) == 3, n + "hidden control assigned to slot 3");
        check(std::abs(pwControl(p.get(), k, -1) - before) < 1e-6f && std::abs(slot->getValue() - before) < 1e-6f, n + "assigning does not move the control");
        check(pwMapping(p.get(), "assign", k2, 3) == 0, n + "occupied slot refused");
        check(pwMapping(p.get(), "assign", host, 4) == 0, n + "host parameter refused");
        slot->setValueNotifyingHost(1.f);
        check(pwControl(p.get(), k, -1) == 1.f, n + "slot moves the control");
        pwControl(p.get(), k, 0.f);
        check(slot->getValue() == 0.f, n + "control moves the slot");
        pwMapping(p.get(), "learn", k2, 0);
        sendCC(*p, 21, 127);
        check(pwMapping(p.get(), "cc", k2, 0) == 21 && pwControl(p.get(), k2, -1) == 1.f, n + "CC 21 learned and applied");
        sendCC(*p, 22, 0);
        check(pwControl(p.get(), k2, -1) == 1.f, n + "other controllers ignored");
        auto st = save(*p); auto q = fresh(id);
        q->setStateInformation(st.getData(), int(st.getSize()));
        check(pwMapping(q.get(), "slot", k, 0) == 3 && pwMapping(q.get(), "cc", k2, 0) == 21 && tree(save(*q)).isEquivalentTo(tree(st)), n + "mappings survive save/restore");
        sendCC(*q, 21, 0);
        check(pwControl(q.get(), k2, -1) == 0.f, n + "restored CC binding works");
        auto plain = tree(st); plain.removeChild(plain.getChildWithName("MAPPINGS"), nullptr);
        auto bb = bytes(plain); q->setStateInformation(bb.getData(), int(bb.getSize()));
        check(pwMapping(q.get(), "slot", k, 0) == 0 && pwMapping(q.get(), "cc", k2, 0) == -1, n + "patch without mappings clears them");
    }
    for (int id : { 5, 6, 9 }) {
        const String n = String(pwDeviceName(id)) + ": ";
        auto p = fresh(id), q = fresh(id);
        const int host = findParam(*p, [](const String& t) { return t == "Macro 2"; });
        int k = -1;
        for (int i = 0; i < 400 && k < 0; ++i) { if (pwMapping(p.get(), "cc", i, 0) == -1) { pwRenameMacro(p.get(), i, "Growl"); if (p->getParameters()[host]->getName(100) == "Growl") k = i; } }
        auto st = save(*p); q->setStateInformation(st.getData(), int(st.getSize()));
        check(k >= 0 && q->getParameters()[host]->getName(100) == "Growl" && sameValues(*p, *q), n + "macro name reaches the host and survives save/restore");
        auto plain = tree(st); plain.removeChild(plain.getChildWithName("MACROS"), nullptr); auto bb = bytes(plain);
        q->setStateInformation(bb.getData(), int(bb.getSize()));
        check(q->getParameters()[host]->getName(100) == "Macro 2", n + "patch without names restores Macro 2");
    }
    {
        auto file = juce::File::createTempFile(".pwp");
        file.replaceWithText(v.toXmlString());
        pwSetDefaultPreset(file.getFullPathName());
        check(sameValues(*a, *fresh(relay)), "Relay: default preset applies to a new instance");
        file.replaceWithText("not a patch");
        check(atDefaults(*fresh(relay)), "Relay: broken default preset ignored");
        pwSetDefaultPreset("-"); file.deleteFile();
    }
    using Set = juce::AudioChannelSet;
    for (int id = 0; id < 10; ++id) {
        const String n = String(pwDeviceName(id)) + ": ";
        const bool side = id == 0 || id == 5 || id == 8 || id == 9;
        std::unique_ptr<juce::AudioProcessor> p(buildDevice(id));
        const int ins = p->getBusCount(true), outs = p->getBusCount(false);
        check(ins == (id == 6 ? 0 : side ? 2 : 1) && outs == (id == 5 ? 6 : 1) && p->getBus(false, 0)->getName() == "Out"
              && (id == 6 || p->getBus(true, 0)->getName() == "In"), n + "bus count and names");
        if (id == 6) continue;
        // Full default layout with noise on the sidechain against the plain stereo layout.
        auto run = [&](juce::AudioProcessor& q, bool bypass, bool mono, bool noise) {
            q.prepareToPlay(48000, 256);
            juce::Random r(3), r2(4);
            const int total = std::max(q.getTotalNumInputChannels(), q.getTotalNumOutputChannels());
            const int mainIn = q.getMainBusNumInputChannels(), mainOut = q.getMainBusNumOutputChannels();
            std::vector<float> out; float spill = 0;
            for (int b = 0; b < 40; ++b) {
                juce::AudioBuffer<float> buf(total, 256); buf.clear();
                for (int i = 0; i < 256; ++i) {
                    float x = r.nextFloat() * .2f - .1f, y = mono ? x : r.nextFloat() * .2f - .1f;
                    buf.setSample(0, i, x); if (mainIn > 1) buf.setSample(1, i, y);
                    if (noise) for (int c = mainIn; c < q.getTotalNumInputChannels(); ++c) buf.setSample(c, i, r2.nextFloat());
                }
                juce::MidiBuffer midi;
                if (bypass) q.processBlockBypassed(buf, midi); else q.processBlock(buf, midi);
                for (int i = 0; i < 256; ++i) out.push_back(buf.getSample(0, i));
                if (mainOut > 1) for (int i = 0; i < 256; ++i) out.push_back(buf.getSample(1, i));
                for (int c = mainOut; c < total; ++c) spill = std::max(spill, buf.getMagnitude(c, 0, 256));
            }
            return std::make_pair(out, spill);
        };
        auto plain = std::unique_ptr<juce::AudioProcessor>(buildDevice(id));
        auto lay = plain->getBusesLayout();
        for (int i = 1; i < lay.inputBuses.size(); ++i) lay.inputBuses.getReference(i) = Set::disabled();
        for (int i = 1; i < lay.outputBuses.size(); ++i) lay.outputBuses.getReference(i) = Set::disabled();
        check(plain->setBusesLayout(lay), n + "aux buses may be disconnected");
        for (bool bypass : { false, true }) {
            auto x = run(*p, bypass, false, true), y = run(*plain, bypass, false, false);
            check(x.first == y.first && x.second == 0.f, n + (bypass ? "bypassed" : "processed") + " main output ignores the aux buses, unused channels silent");
        }
        {
            auto q = std::unique_ptr<juce::AudioProcessor>(buildDevice(id));
            q->setPlayConfigDetails(2, 2, 48000, 256); q->prepareToPlay(48000, 256);
            juce::Random set(5), r(6);
            for (auto* x : q->getParameters()) if (x != q->getBypassParameter() && !x->isBoolean()) x->setValueNotifyingHost(.2f + .6f * set.nextFloat());
            { juce::AudioBuffer<float> quiet(2, 256); quiet.clear(); juce::MidiBuffer none; q->processBlock(quiet, none); q->prepareToPlay(48000, 256); }   // settle the controls
            q->getBypassParameter()->setValueNotifyingHost(1.f);
            const int lat = q->getLatencySamples();
            std::vector<float> in, got; float wet = 0;
            for (int b = 0; b < 40; ++b) {
                if (b == 20) q->getBypassParameter()->setValueNotifyingHost(.5f);   // exactly 0.5 is off, as in the references
                if (b == 22) q->getBypassParameter()->setValueNotifyingHost(1.f);
                juce::AudioBuffer<float> buf(2, 256); juce::MidiBuffer midi;
                for (int i = 0; i < 256; ++i) { float x = r.nextFloat() * .2f - .1f; buf.setSample(0, i, x); buf.setSample(1, i, -x); in.push_back(x); }
                q->processBlock(buf, midi);
                for (int i = 0; i < 256; ++i) got.push_back(buf.getSample(0, i));
            }
            // Blocks 0-19 dry, 20-21 processed, 22: first 64 of 256 samples processed, then the
            // dry signal restarts with `lat` zeros. Processed audio equals a fresh instance.
            auto freshOne = std::unique_ptr<juce::AudioProcessor>(buildDevice(id));
            freshOne->setPlayConfigDetails(2, 2, 48000, 256); freshOne->prepareToPlay(48000, 256);   // before the settings: Divide limits its splits in the order they move
            juce::Random again(5);
            for (auto* x : freshOne->getParameters()) if (x != freshOne->getBypassParameter() && !x->isBoolean()) x->setValueNotifyingHost(.2f + .6f * again.nextFloat());
            { juce::AudioBuffer<float> quiet(2, 256); quiet.clear(); juce::MidiBuffer none; freshOne->processBlock(quiet, none); freshOne->prepareToPlay(48000, 256); }   // settle the controls
            std::vector<float> clean;
            for (int b = 20; b < 23; ++b) {
                const int len = b < 22 ? 256 : 64;
                juce::AudioBuffer<float> buf(2, len); juce::MidiBuffer midi;
                for (int i = 0; i < len; ++i) { buf.setSample(0, i, in[size_t(b * 256 + i)]); buf.setSample(1, i, -in[size_t(b * 256 + i)]); }
                freshOne->processBlock(buf, midi);
                for (int i = 0; i < len; ++i) clean.push_back(buf.getSample(0, i));
            }
            bool same = true, restart = true;
            const int on = 22 * 256 + 64;
            for (int i = 0; i < int(in.size()); ++i) {
                if (i < 20 * 256) same &= got[size_t(i)] == (i < lat ? 0.f : in[size_t(i - lat)]);
                else if (i < on) { const float c = clean[size_t(i - 20 * 256)]; restart &= got[size_t(i)] == c; wet = std::max(wet, std::abs(c - in[size_t(i - lat)])); }
                else same &= got[size_t(i)] == (i < on + lat ? 0.f : in[size_t(i - lat)]);
            }
            if (!same || wet <= 1e-4f) std::cout << "      same " << same << ", wet difference " << wet << "\n";
            check(same && wet > 1e-4f, n + "Bypass gives the input at the reported latency (" + String(lat) + "), switched as on the references");
            check(restart, n + "leaving Bypass equals a fresh instance");
            const double t0 = juce::Time::getMillisecondCounterHiRes();
            q->getBypassParameter()->setValueNotifyingHost(0.f);
            { juce::AudioBuffer<float> buf(2, 256); buf.clear(); juce::MidiBuffer midi; q->processBlock(buf, midi); }
            std::cout << "      " << n << "first block after Bypass took " << String(juce::Time::getMillisecondCounterHiRes() - t0, 2) << " ms\n";
        }
        auto monoIn = std::unique_ptr<juce::AudioProcessor>(buildDevice(id));
        auto ml = monoIn->getBusesLayout(); ml.inputBuses.getReference(0) = Set::mono();
        bool ok = monoIn->setBusesLayout(ml);
        auto two = std::unique_ptr<juce::AudioProcessor>(buildDevice(id));
        check(ok && run(*monoIn, false, true, true).first == run(*two, false, true, true).first, n + "mono in, stereo out equals the same signal on both inputs");
        auto monoBoth = std::unique_ptr<juce::AudioProcessor>(buildDevice(id));
        ml.outputBuses.getReference(0) = Set::mono(); ok = monoBoth->setBusesLayout(ml);
        auto m1 = run(*monoBoth, false, true, true).first; auto m2 = run(*two, false, true, true).first;
        bool same = ok && m1.size() * 2 == m2.size();
        for (size_t b = 0; same && b < 40; ++b) for (size_t i = 0; i < 256; ++i) same &= m1[b * 256 + i] == m2[b * 512 + i];
        check(same, n + "mono in and out equals the left channel");
    }
    std::cout << (failures ? "RESULT FAIL " : "RESULT PASS ") << failures << " failure(s)\n";
    return failures ? 1 : 0;
}
