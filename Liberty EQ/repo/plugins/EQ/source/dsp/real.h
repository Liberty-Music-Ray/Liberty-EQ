#pragma once
// The "realised" form of the EQ: biquad sections per band, ready for either the
// time-domain path (zero latency) or the linear-phase kernel builder.
#include "biquad.h"
#include "../eq_params.h"

namespace liberty { namespace eq {

struct BandReal
{
    bool active = false;
    int mode = smStereo;   // smStereo: A coefficients used on both channels
    int nA = 0, nB = 0;
    dsp::Coef a[kMaxSections];
    dsp::Coef b[kMaxSections];
    double mixA = 1, mixB = 1; // 0..1 blend of band output with its input
};

struct Realization
{
    BandReal band[kBands];
};

}} // namespace liberty::eq
