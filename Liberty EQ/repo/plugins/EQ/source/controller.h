#pragma once

#include <memory>
#include <string>
#include <vector>

#include "eq_params.h"
#include "history.h"
#include "ids.h"
#include "presets.h"
#include "public.sdk/source/vst/vsteditcontroller.h"
#include "shared_state.h"

namespace Liberty { namespace Eq {

class EqController : public Steinberg::Vst::EditControllerEx1
{
public:
    EqController() = default;

    static Steinberg::FUnknown* createInstance (void*)
    {
        return static_cast<Steinberg::Vst::IEditController*> (new EqController);
    }

    Steinberg::tresult PLUGIN_API initialize (Steinberg::FUnknown* context) override;
    Steinberg::tresult PLUGIN_API setComponentState (Steinberg::IBStream* state) override;
    Steinberg::tresult PLUGIN_API setState (Steinberg::IBStream* state) override;
    Steinberg::tresult PLUGIN_API getState (Steinberg::IBStream* state) override;
    Steinberg::tresult PLUGIN_API notify (Steinberg::Vst::IMessage* message) override;
    Steinberg::tresult PLUGIN_API setParamNormalized (Steinberg::Vst::ParamID id, Steinberg::Vst::ParamValue value) override;
    Steinberg::IPlugView* PLUGIN_API createView (Steinberg::FIDString name) override;

    // ---- services used by the window ------------------------------------------------------
    std::shared_ptr<liberty::eq::SharedState> sharedState() const { return shared_; }

    // A whole-gesture edit from the window.
    void uiBegin (int id) { beginEdit ((Steinberg::Vst::ParamID) id); }
    void uiSet (int id, double normalised)
    {
        setParamNormalized ((Steinberg::Vst::ParamID) id, normalised);
        performEdit ((Steinberg::Vst::ParamID) id, normalised);
    }
    void uiEnd (int id) { endEdit ((Steinberg::Vst::ParamID) id); }

    using Snapshot = std::vector<double>;
    Snapshot snapshot();
    void applySnapshot (const Snapshot& s);

    void commitUndoPoint();     // call after a change is finished
    bool canUndo() const { return hist_.canUndo(); }
    bool canRedo() const { return hist_.canRedo(); }
    void undo();
    void redo();
    int historySize() const { return hist_.size(); }
    int historyPos() const { return hist_.position(); }
    void seekHistory (int index);   // jump to any saved step

    int activeSlot() const { return ab_.slot(); }
    void toggleAB();            // switches between the A and B settings

    void applyPreset (const liberty::eq::Preset& p);
    liberty::eq::Preset currentAsPreset (const std::string& name, const std::string& category);
    const std::string& presetName() const { return presetName_; }
    void setPresetName (const std::string& n) { presetName_ = n; }

    int windowWidth() const { return winW_; }
    int windowHeight() const { return winH_; }
    void setWindowSize (int w, int h) { winW_ = w; winH_ = h; }

private:
    std::shared_ptr<liberty::eq::SharedState> shared_;
    void restoreFromHistory();
    liberty::eq::History hist_;
    liberty::eq::AbSlots ab_;
    int lastPhase_ = 0;
    std::string presetName_ = "Init";
    int winW_ = 1100, winH_ = 680;
};

}} // namespace Liberty::Eq
