// statetest: host state save/restore checks for all ten Prism Works devices.
//   statetest            run everything, exit 1 on any failure
// 1. Every device: random host values -> getStateInformation -> fresh instance ->
//    setStateInformation -> identical values and identical full state (hidden too).
// 2. Relay "Lane 1 gain" = 0.25 normalised survives save/restore.
// 3. The same state with its parameter entries in reverse order is accepted.
// 4. A state with a duplicate ID, a missing ID or an unknown ID is rejected
//    (the fresh instance keeps its defaults).
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <iostream>

juce::AudioProcessor* buildDevice(int);
const char* pwDeviceName(int);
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
    std::cout << (failures ? "RESULT FAIL " : "RESULT PASS ") << failures << " failure(s)\n";
    return failures ? 1 : 0;
}
