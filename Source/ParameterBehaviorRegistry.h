#pragma once

// ParameterBehaviorRegistry — typed metadata for parameter IDs.
// Reference: Morph Source/ParameterBehaviorRegistry.h/.cpp
//
// WHY: We must not decide "is this a frequency? a time? discrete?" by
//      grepping the parameter ID with string heuristics (`.contains("freq")`).
//      Heuristics drift, collide, and silently misclassify. Instead, each
//      parameter gets a TYPED entry here. UI (skew curve, formatter) and
//      routing (smoothing policy, boundary-critical apply) both query the
//      registry — no other source of truth is allowed.
//
// HOW LOOKUP WORKS (two-level):
//   1. If a device-specific entry exists (deviceType + parameterKey), use it.
//   2. Otherwise fall back to a generic entry (deviceType = nullptr).
//
// SKEW PRESETS (matches our other docs):
//   0.25 — logarithmic for frequencies (filter cutoff, oscillator pitch)
//   0.30 — logarithmic for times (envelope attack/decay/release)
//   1.00 — linear (mix / depth / pan)
//   3.80 — dB-style perceptual taper (volume faders)

#include <JuceHeader.h>
#include "ParameterFormatter.h"

class ParameterBehaviorRegistry
{
public:
    struct Behavior
    {
        bool                          hasFormatConfig    = false;
        ParameterFormatter::UnitType  formatType         = ParameterFormatter::UnitType::None;
        float                         defaultSkew        = 1.0f;
        bool                          isDiscrete         = false;
        bool                          isBoundaryCritical = false;
    };

    /**
     * Look up the typed behavior for `parameterId` on a given device type.
     * If no entry matches, returns a default-constructed Behavior (linear,
     * UnitType::None, not discrete, not boundary-critical).
     *
     * Pass an empty deviceType to query the generic table only.
     */
    static Behavior getBehaviorForParameter (const juce::String& parameterId,
                                             const juce::String& deviceType = {});
};
