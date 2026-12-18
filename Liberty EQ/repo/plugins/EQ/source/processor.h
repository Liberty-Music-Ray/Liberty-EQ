#pragma once

#include <memory>
#include <vector>

#include "dsp/engine.h"
#include "eq_params.h"
#include "ids.h"
#include "shared_state.h"

namespace Liberty { namespace Eq {

class EqProcessor : public Steinberg::Vst::AudioEffect
{
public:
    EqProcessor();
    ~EqProcessor() override;

    static Steinberg::FUnknown* createInstance (void*)
    {
        return static_cast<Steinberg::Vst::IAudioProcessor*> (new EqProcessor);
    }

    Steinberg::tresult PLUGIN_API initialize (Steinberg::FUnknown* context) override;
    Steinberg::tresult PLUGIN_API connect (Steinberg::Vst::IConnectionPoint* other) override;
    Steinberg::tresult PLUGIN_API setBusArrangements (Steinberg::Vst::SpeakerArrangement* inputs, Steinberg::int32 numIns,
                                                      Steinberg::Vst::SpeakerArrangement* outputs, Steinberg::int32 numOuts) override;
    Steinberg::tresult PLUGIN_API setupProcessing (Steinberg::Vst::ProcessSetup& setup) override;
    Steinberg::tresult PLUGIN_API setActive (Steinberg::TBool state) override;
    Steinberg::tresult PLUGIN_API canProcessSampleSize (Steinberg::int32 symbolicSampleSize) override;
    Steinberg::tresult PLUGIN_API process (Steinberg::Vst::ProcessData& data) override;
    Steinberg::tresult PLUGIN_API setState (Steinberg::IBStream* state) override;
    Steinberg::tresult PLUGIN_API getState (Steinberg::IBStream* state) override;
    Steinberg::uint32 PLUGIN_API getLatencySamples() override;

private:
    void applyNormalised (int specIndex, double normalised);
    void sendInstanceMessage();

    liberty::eq::EqEngine engine;
    liberty::eq::Settings settings;
    std::vector<double> norm;
    std::shared_ptr<liberty::eq::SharedState> shared;
    double sampleRate = 48000.0;
    bool prepared = false;
    double inPeak = 0, outPeak = 0, sLR = 0, sLL = 0, sRR = 0;
};

}} // namespace Liberty::Eq
