#include "controller.h"
#include "ids.h"
#include "processor.h"

#include "public.sdk/source/main/pluginfactory.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"

using namespace Steinberg;
using namespace Steinberg::Vst;

// Called by the platform entry point when the library loads and unloads.
bool InitModule () { return true; }
bool DeinitModule () { return true; }

BEGIN_FACTORY_DEF ("Liberty Music Ray", "https://hyperfollow.com/LibertyMusicRay", "")

    DEF_CLASS2 (INLINE_UID_FROM_FUID (Liberty::Eq::kProcessorUID),
                PClassInfo::kManyInstances,
                kVstAudioEffectClass,
                Liberty::Eq::kPluginName,
                Vst::kDistributable,
                PlugType::kFxEQ,
                Liberty::Eq::kPluginVersion,
                kVstVersionString,
                Liberty::Eq::EqProcessor::createInstance)

    DEF_CLASS2 (INLINE_UID_FROM_FUID (Liberty::Eq::kControllerUID),
                PClassInfo::kManyInstances,
                kVstComponentControllerClass,
                "Liberty EQ Controller",
                0,
                "",
                Liberty::Eq::kPluginVersion,
                kVstVersionString,
                Liberty::Eq::EqController::createInstance)

END_FACTORY
