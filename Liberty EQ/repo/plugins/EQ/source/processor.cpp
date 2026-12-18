#include "processor.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/vst/ivstmessage.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"

using namespace Steinberg;
using namespace Steinberg::Vst;
namespace eq = liberty::eq;

namespace Liberty { namespace Eq {

namespace {
struct Event
{
    int32 offset;
    int index;
    double value;
};
constexpr int kMaxEvents = 1024;
} // namespace

EqProcessor::EqProcessor()
{
    setControllerClass (kControllerUID);
    settings = eq::defaultSettings();
    const auto& specs = eq::allSpecs();
    norm.resize (specs.size());
    for (size_t i = 0; i < specs.size(); ++i) norm[i] = eq::defaultNorm (specs[i]);
    shared = eq::SharedRegistry::instance().create();
}

EqProcessor::~EqProcessor()
{
    shared.reset();
    eq::SharedRegistry::instance().purge();
}

tresult PLUGIN_API EqProcessor::initialize (FUnknown* context)
{
    tresult r = AudioEffect::initialize (context);
    if (r != kResultOk) return r;
    addAudioInput (STR16 ("Stereo In"), SpeakerArr::kStereo);
    addAudioInput (STR16 ("Sidechain"), SpeakerArr::kStereo, kAux, 0); // not active until the host connects it
    addAudioOutput (STR16 ("Stereo Out"), SpeakerArr::kStereo);
    return kResultOk;
}

tresult PLUGIN_API EqProcessor::connect (IConnectionPoint* other)
{
    tresult r = AudioEffect::connect (other);
    sendInstanceMessage();
    return r;
}

void EqProcessor::sendInstanceMessage()
{
    if (!shared) return;
    if (IPtr<IMessage> msg = owned (allocateMessage()))
    {
        msg->setMessageID (kInstanceMessage);
        msg->getAttributes()->setInt ("Id", (int64) shared->id);
        sendMessage (msg);
    }
}

tresult PLUGIN_API EqProcessor::setBusArrangements (SpeakerArrangement* inputs, int32 numIns, SpeakerArrangement* outputs, int32 numOuts)
{
    if (numIns < 1 || numOuts != 1) return kResultFalse;
    if (inputs[0] != SpeakerArr::kStereo || outputs[0] != SpeakerArr::kStereo) return kResultFalse;
    if (numIns > 1 && inputs[1] != SpeakerArr::kStereo && inputs[1] != SpeakerArr::kMono && inputs[1] != SpeakerArr::kEmpty) return kResultFalse;
    return AudioEffect::setBusArrangements (inputs, numIns, outputs, numOuts);
}

tresult PLUGIN_API EqProcessor::canProcessSampleSize (int32 symbolicSampleSize)
{
    return symbolicSampleSize == kSample32 ? kResultTrue : kResultFalse;
}

tresult PLUGIN_API EqProcessor::setupProcessing (ProcessSetup& setup)
{
    sampleRate = setup.sampleRate;
    shared->sampleRate.store (sampleRate);
    engine.prepare (sampleRate); // allocates, so it is done here and never in process()
    prepared = true;
    engine.setSettings (settings);
    shared->latencySamples.store (eq::EqEngine::latencyForMode (settings.g.phase, sampleRate));
    return AudioEffect::setupProcessing (setup);
}

tresult PLUGIN_API EqProcessor::setActive (TBool state)
{
    if (state && prepared)
    {
        engine.reset();
        engine.setSettings (settings);
    }
    return AudioEffect::setActive (state);
}

uint32 PLUGIN_API EqProcessor::getLatencySamples()
{
    return (uint32) eq::EqEngine::latencyForMode (shared->phaseMode.load(), sampleRate);
}

void EqProcessor::applyNormalised (int idx, double n)
{
    const auto& spec = eq::allSpecs()[(size_t) idx];
    norm[(size_t) idx] = eq::clamp01 (n);
    eq::applyPlain (settings, spec.id, eq::plainFromNorm (spec, n));
    if (spec.id == eq::globalId (eq::gpPhase)) shared->phaseMode.store (settings.g.phase);
}

tresult PLUGIN_API EqProcessor::process (ProcessData& data)
{
    // ---- parameter changes, kept with their sample positions --------------------------
    Event events[kMaxEvents];
    int nEvents = 0;
    bool changed = false;
    if (data.inputParameterChanges)
    {
        const int32 nq = data.inputParameterChanges->getParameterCount();
        for (int32 q = 0; q < nq; ++q)
        {
            IParamValueQueue* queue = data.inputParameterChanges->getParameterData (q);
            if (!queue) continue;
            const int idx = eq::indexOfId ((int) queue->getParameterId());
            if (idx < 0) continue;
            const int32 np = queue->getPointCount();
            for (int32 p = 0; p < np; ++p)
            {
                int32 off = 0;
                ParamValue v = 0;
                if (queue->getPoint (p, off, v) != kResultTrue) continue;
                if (nEvents < kMaxEvents)
                {
                    int k = nEvents++;
                    while (k > 0 && events[k - 1].offset > off) { events[k] = events[k - 1]; --k; }
                    events[k] = { off, idx, v };
                }
                else { applyNormalised (idx, v); changed = true; }
            }
        }
    }

    const int32 n = data.numSamples;
    if (n <= 0 || data.numInputs < 1 || data.numOutputs < 1)
    {
        for (int e = 0; e < nEvents; ++e) applyNormalised (events[e].index, events[e].value);
        if (nEvents || changed) engine.setSettings (settings);
        return kResultOk;
    }

    AudioBusBuffers& in = data.inputs[0];
    AudioBusBuffers& out = data.outputs[0];
    if (in.numChannels < 2 || out.numChannels < 2 || !in.channelBuffers32 || !out.channelBuffers32) return kResultOk;
    float* oL = out.channelBuffers32[0];
    float* oR = out.channelBuffers32[1];
    if (in.channelBuffers32[0] != oL) std::memcpy (oL, in.channelBuffers32[0], sizeof (float) * (size_t) n);
    if (in.channelBuffers32[1] != oR) std::memcpy (oR, in.channelBuffers32[1], sizeof (float) * (size_t) n);
    out.silenceFlags = 0;

    const float* scL = nullptr;
    const float* scR = nullptr;
    if (data.numInputs > 1 && data.inputs[1].numChannels > 0 && data.inputs[1].channelBuffers32)
    {
        scL = data.inputs[1].channelBuffers32[0];
        scR = data.inputs[1].numChannels > 1 ? data.inputs[1].channelBuffers32[1] : scL;
    }

    // ---- process in chunks between parameter events -----------------------------------
    int32 pos = 0;
    int e = 0;
    double pkIn = 0, pkOut = 0, lr = 0, ll = 0, rr = 0;
    while (pos < n)
    {
        bool dirty = changed;
        changed = false;
        while (e < nEvents && events[e].offset <= pos)
        {
            applyNormalised (events[e].index, events[e].value);
            ++e;
            dirty = true;
        }
        int32 next = e < nEvents ? std::min<int32> (events[e].offset, n) : n;
        next = std::min<int32> (next, pos + 1024);
        if (next <= pos) next = std::min<int32> (n, pos + 1);
        if (dirty) engine.setSettings (settings);
        const int32 len = next - pos;

        for (int32 i = pos; i < next; ++i)
        {
            shared->inRing.push (0.5f * (oL[i] + oR[i]));
            pkIn = std::max (pkIn, (double) std::max (std::fabs (oL[i]), std::fabs (oR[i])));
        }
        engine.process (oL + pos, oR + pos, len, scL ? scL + pos : nullptr, scR ? scR + pos : nullptr);
        for (int32 i = pos; i < next; ++i)
        {
            const double l = oL[i], r = oR[i];
            shared->outRing.push ((float) (0.5 * (l + r)));
            pkOut = std::max (pkOut, std::max (std::fabs (l), std::fabs (r)));
            lr += l * r; ll += l * l; rr += r * r;
        }
        pos = next;
    }

    // ---- meters for the window --------------------------------------------------------
    const double blockSec = n / sampleRate;
    const double decay = std::exp (-blockSec / 0.4);
    inPeak = std::max (pkIn, inPeak * decay);
    outPeak = std::max (pkOut, outPeak * decay);
    const double cd = std::exp (-blockSec / 0.3);
    sLR = sLR * cd + lr; sLL = sLL * cd + ll; sRR = sRR * cd + rr;
    const double den = std::sqrt (sLL * sRR);
    shared->inPeak.store ((float) inPeak);
    shared->outPeak.store ((float) outPeak);
    shared->correlation.store (den > 1e-12 ? (float) (sLR / den) : 0.0f);
    for (int d = 0; d < eq::kDynSlots; ++d) shared->dynOffsetDb[d].store (engine.dynOffsetDb[d].load());
    shared->autoGainDb.store (engine.autoGainDb.load());
    return kResultOk;
}

tresult PLUGIN_API EqProcessor::setState (IBStream* state)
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
        const int idx = eq::indexOfId (id);
        if (idx >= 0) applyNormalised (idx, v);
    }
    engine.setSettings (settings);
    return kResultOk;
}

tresult PLUGIN_API EqProcessor::getState (IBStream* state)
{
    if (!state) return kResultFalse;
    const int32 magic = kStateMagic, version = kStateVersion, count = (int32) norm.size();
    state->write ((void*) &magic, sizeof (magic), nullptr);
    state->write ((void*) &version, sizeof (version), nullptr);
    state->write ((void*) &count, sizeof (count), nullptr);
    const auto& specs = eq::allSpecs();
    for (size_t i = 0; i < specs.size(); ++i)
    {
        const int32 id = specs[i].id;
        const double v = norm[i];
        state->write ((void*) &id, sizeof (id), nullptr);
        state->write ((void*) &v, sizeof (v), nullptr);
    }
    return kResultOk;
}

}} // namespace Liberty::Eq
