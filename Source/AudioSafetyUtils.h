#pragma once

// AudioSafetyUtils — NaN / inf sanitization helpers.
// Reference: Morph Source/AudioSafetyUtils.h
//
// WHY: One denormalised filter coefficient or a divide-by-zero in a DSP block
//      can poison the entire signal chain with NaN/inf for the rest of the
//      session. Sanitize at all FX input and output boundaries, and at all
//      feedback nodes (delay, reverb), so a single rogue sample cannot
//      propagate.
//
// THREE TIERS:
//   1. sanitize(float)            — sample-by-sample, cheapest.
//   2. sanitizeBuffer(buffer)     — whole-buffer sweep, use at chain boundaries.
//   3. sanitizeFeedback(x, last)  — feedback loops: gracefully decay instead
//                                   of cutting to zero (sounds less abrupt
//                                   if a transient NaN appears mid-tail).

#include <cmath>
#include <JuceHeader.h>

namespace AudioSafety
{
    // Tier 1: single-sample sanitization.
    inline float sanitize (float x) noexcept
    {
        return std::isfinite (x) ? x : 0.0f;
    }

    // Tier 2: whole-buffer sweep (multi-channel safe).
    inline void sanitizeBuffer (juce::AudioBuffer<float>& buf) noexcept
    {
        for (int ch = 0; ch < buf.getNumChannels(); ++ch)
        {
            auto* data = buf.getWritePointer (ch);
            for (int i = 0; i < buf.getNumSamples(); ++i)
                if (! std::isfinite (data[i]))
                    data[i] = 0.0f;
        }
    }

    // Tier 3: feedback-safe sanitization. Decays the last good sample by 5%
    // when NaN/inf appears so audible tails do not cut hard to silence.
    inline float sanitizeFeedback (float x, float& lastGood) noexcept
    {
        if (std::isfinite (x))
        {
            lastGood = x;
            return x;
        }

        lastGood *= 0.95f; // graceful decay rather than hard cut
        return lastGood;
    }
} // namespace AudioSafety
