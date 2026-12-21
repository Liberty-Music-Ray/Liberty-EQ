#include "controller.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#if SMTG_OS_WINDOWS
 #include "ui/ui_win.h"
#endif

#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/base/ustring.h"
#include "pluginterfaces/vst/ivstmessage.h"

using namespace Steinberg;
using namespace Steinberg::Vst;
namespace eq = liberty::eq;

namespace Liberty { namespace Eq {

namespace {

UnitID unitForId (int id)
{
    if (id >= 100 && id < 100 + eq::kBands * 10) return (UnitID) (1 + (id - 100) / 10);
    if (id >= 300 && id < 300 + eq::kDynSlots * 10) return (UnitID) (20 + (id - 300) / 10);
    return (UnitID) 40;
}

bool isUiOnly (int id) { return id >= eq::globalId (eq::gpDispRange) && id <= eq::globalId (eq::gpAnaSpeed); }

class EqParam : public Parameter
{
public:
    EqParam (const eq::ParamSpec& s) : Parameter (makeInfo (s)), spec_ (s) {}

    void toString (ParamValue v, String128 out) const SMTG_OVERRIDE
    {
        UString (out, 128).fromAscii (eq::formatPlain (spec_, eq::plainFromNorm (spec_, v)).c_str());
    }
    bool fromString (const TChar* text, ParamValue& v) const SMTG_OVERRIDE
    {
        char ascii[128] = {};
        UString128 w (text);
        w.toAscii (ascii, 128);
        double plain = 0;
        if (!eq::parsePlain (spec_, ascii, plain)) return false;
        v = eq::normFromPlain (spec_, plain);
        return true;
    }
    ParamValue toPlain (ParamValue n) const SMTG_OVERRIDE { return eq::plainFromNorm (spec_, n); }
    ParamValue toNormalized (ParamValue p) const SMTG_OVERRIDE { return eq::normFromPlain (spec_, p); }

private:
    static ParameterInfo makeInfo (const eq::ParamSpec& s)
    {
        ParameterInfo info {};
        info.id = (ParamID) s.id;
        UString (info.title, 128).fromAscii (s.title.c_str());
        UString (info.shortTitle, 128).fromAscii (s.name.c_str());
        info.units[0] = 0;
        info.unitId = unitForId (s.id);
        info.defaultNormalizedValue = eq::defaultNorm (s);
        info.flags = 0;
        switch (s.kind)
        {
            case eq::Kind::Toggle: info.stepCount = 1; info.flags |= ParameterInfo::kIsList; break;
            case eq::Kind::List: info.stepCount = s.steps - 1; info.flags |= ParameterInfo::kIsList; break;
            case eq::Kind::Int: info.stepCount = s.steps - 1; break;
            default: info.stepCount = 0; break;
        }
        if (s.automatable) info.flags |= ParameterInfo::kCanAutomate;
        if (s.id == eq::globalId (eq::gpBypass)) info.flags |= ParameterInfo::kIsBypass;
        return info;
    }
    eq::ParamSpec spec_;
};

} // namespace

tresult PLUGIN_API EqController::initialize (FUnknown* context)
{
    tresult r = EditControllerEx1::initialize (context);
    if (r != kResultOk) return r;

    // Build rule from the Live 12 tests: never expose more than 128 automatable parameters.
    int automatable = 0;
    for (const auto& s : eq::allSpecs()) if (s.automatable) ++automatable;
    if (automatable > 128) return kResultFalse;

    for (int b = 0; b < eq::kBands; ++b)
    {
        String128 name {};
        char buf[32];
        std::snprintf (buf, sizeof buf, "Band %d", b + 1);
        UString (name, 128).fromAscii (buf);
        addUnit (new Unit (name, (UnitID) (1 + b), kRootUnitId));
    }
    for (int d = 0; d < eq::kDynSlots; ++d)
    {
        String128 name {};
        char buf[32];
        std::snprintf (buf, sizeof buf, "Dynamic %d", d + 1);
        UString (name, 128).fromAscii (buf);
        addUnit (new Unit (name, (UnitID) (20 + d), kRootUnitId));
    }
    {
        String128 name {};
        UString (name, 128).fromAscii ("Global");
        addUnit (new Unit (name, (UnitID) 40, kRootUnitId));
    }
    for (const auto& s : eq::allSpecs()) parameters.addParameter (new EqParam (s));
    hist_.reset ({ snapshot(), presetName_ });
    ab_.reset (hist_.current());
    return kResultOk;
}

tresult PLUGIN_API EqController::setComponentState (IBStream* state)
{
    if (!state) return kResultFalse;
    int32 magic = 0, version = 0, count = 0;
    if (state->read (&magic, sizeof (magic), nullptr) != kResultOk || magic != kStateMagic) return kResultFalse;
    if (state->read (&version, sizeof (version), nullptr) != kResultOk) return kResultFalse;
    if (state->read (&count, sizeof (count), nullptr) != kResultOk || count < 0 || count > 4096) return kResultFalse;
    for (int32 i = 0; i < count; ++i)
    {
        int32 id = 0;
        double v = 0;
        if (state->read (&id, sizeof (id), nullptr) != kResultOk) break;
        if (state->read (&v, sizeof (v), nullptr) != kResultOk) break;
        if (eq::indexOfId (id) >= 0) setParamNormalized ((ParamID) id, v);
    }
    hist_.rebase ({ snapshot(), presetName_ });
    return kResultOk;
}

tresult PLUGIN_API EqController::setState (IBStream* state)
{
    if (!state) return kResultFalse;
    int32 magic = 0, w = 0, h = 0;
    if (state->read (&magic, sizeof (magic), nullptr) != kResultOk || magic != kStateMagic) return kResultFalse;
    if (state->read (&w, sizeof (w), nullptr) != kResultOk || state->read (&h, sizeof (h), nullptr) != kResultOk) return kResultFalse;
    if (w >= 700 && w <= 4000 && h >= 420 && h <= 3000) { winW_ = w; winH_ = h; }
    return kResultOk;
}

tresult PLUGIN_API EqController::getState (IBStream* state)
{
    if (!state) return kResultFalse;
    const int32 magic = kStateMagic, w = winW_, h = winH_;
    state->write ((void*) &magic, sizeof (magic), nullptr);
    state->write ((void*) &w, sizeof (w), nullptr);
    state->write ((void*) &h, sizeof (h), nullptr);
    return kResultOk;
}

tresult PLUGIN_API EqController::notify (IMessage* message)
{
    if (!message) return kInvalidArgument;
    if (std::strcmp (message->getMessageID(), kInstanceMessage) == 0)
    {
        int64 id = 0;
        if (message->getAttributes()->getInt ("Id", id) == kResultOk)
        {
            shared_ = eq::SharedRegistry::instance().find ((uint32_t) id);
            if (shared_) shared_->phaseMode.store ((int) std::floor (eq::plainFromNorm (*eq::findSpec (eq::globalId (eq::gpPhase)),
                                                                                         getParamNormalized ((ParamID) eq::globalId (eq::gpPhase))) + 0.5));
        }
        return kResultOk;
    }
    return EditControllerEx1::notify (message);
}

tresult PLUGIN_API EqController::setParamNormalized (ParamID id, ParamValue value)
{
    const tresult r = EditControllerEx1::setParamNormalized (id, value);
    if ((int) id == eq::globalId (eq::gpPhase))
    {
        const int mode = (int) std::floor (eq::plainFromNorm (*eq::findSpec ((int) id), value) + 0.5);
        if (mode != lastPhase_)
        {
            lastPhase_ = mode;
            if (shared_) shared_->phaseMode.store (mode);
            // Tell the host the plugin delay changed, so it re-aligns the track.
            if (componentHandler) componentHandler->restartComponent (kLatencyChanged);
        }
    }
    return r;
}

IPlugView* PLUGIN_API EqController::createView (FIDString name)
{
#if SMTG_OS_WINDOWS
    if (name != nullptr && FIDStringsEqual (name, ViewType::kEditor)) return new EqView (this);
#else
    (void) name;
#endif
    return nullptr;
}

// ---- snapshots, undo, A/B, presets -----------------------------------------------------------

EqController::Snapshot EqController::snapshot()
{
    Snapshot s;
    for (const auto& spec : eq::allSpecs())
        if (!isUiOnly (spec.id)) s.push_back (getParamNormalized ((ParamID) spec.id));
    return s;
}

void EqController::applySnapshot (const Snapshot& s)
{
    size_t k = 0;
    for (const auto& spec : eq::allSpecs())
    {
        if (isUiOnly (spec.id)) continue;
        if (k >= s.size()) break;
        const double v = s[k++];
        if (std::fabs (getParamNormalized ((ParamID) spec.id) - v) > 1e-9)
        {
            beginEdit ((ParamID) spec.id);
            setParamNormalized ((ParamID) spec.id, v);
            performEdit ((ParamID) spec.id, v);
            endEdit ((ParamID) spec.id);
        }
    }
}

void EqController::commitUndoPoint()
{
    hist_.commit ({ snapshot(), presetName_ });
}

void EqController::restoreFromHistory()
{
    applySnapshot (hist_.current().values);
    presetName_ = hist_.current().name;
}

void EqController::undo() { if (hist_.undo()) restoreFromHistory(); }
void EqController::redo() { if (hist_.redo()) restoreFromHistory(); }
void EqController::seekHistory (int index) { if (hist_.seek (index)) restoreFromHistory(); }

void EqController::toggleAB()
{
    // Each side keeps its own settings and its own preset name.
    const liberty::eq::HistoryState next = ab_.swap ({ snapshot(), presetName_ });
    applySnapshot (next.values);
    presetName_ = next.name;
    hist_.rebase ({ snapshot(), presetName_ });
}

void EqController::applyPreset (const eq::Preset& p)
{
    Snapshot s;
    std::vector<double> plain;
    for (const auto& spec : eq::allSpecs())
    {
        if (isUiOnly (spec.id)) continue;
        double v = spec.def;
        for (const auto& kv : p.values) if (kv.first == spec.id) v = kv.second;
        s.push_back (eq::normFromPlain (spec, v));
    }
    applySnapshot (s);
    presetName_ = p.name;
    commitUndoPoint();
}

eq::Preset EqController::currentAsPreset (const std::string& name, const std::string& category)
{
    eq::Preset p;
    p.name = name;
    p.category = category;
    for (const auto& spec : eq::allSpecs())
    {
        if (isUiOnly (spec.id)) continue;
        p.values.push_back ({ spec.id, eq::plainFromNorm (spec, getParamNormalized ((ParamID) spec.id)) });
    }
    return p;
}

}} // namespace Liberty::Eq
