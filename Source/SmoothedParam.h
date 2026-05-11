#pragma once

// SmoothedParam — thread-safe parameter smoothing wrapper.
// Reference: Morph Source/SmoothedParam.h
//
// WHY: juce::SmoothedValue has several internal members (target, current value,
//      step count) that can be observed in an inconsistent state when one
//      thread calls setTargetValue() while another calls getNextValue().
//      Cross-thread access to SmoothedValue is therefore not safe by itself.
//
// HOW: Keep an atomic `target` for cross-thread writes. Only the audio thread
//      touches the internal juce::SmoothedValue. The audio thread reads the
//      atomic target once per block (`syncTarget`), then advances the smoother
//      per sample (`getNext`).
//
// USAGE:
//   Message thread : myParam.setTarget(newValue);
//   Audio thread   : myParam.syncTarget(); float v = myParam.getNext();
//   prepareToPlay  : myParam.reset(sampleRate, rampSeconds);
//   Init / restore : myParam.snap(value);        // no ramp
//
// Never call setTargetValue() on the smoother directly from a non-audio
// thread — always go through setTarget() so the cross-thread channel is the
// std::atomic.

#include <JuceHeader.h>
#include <atomic>

struct SmoothedParam
{
    // Cross-thread target value. Message thread writes, audio thread reads.
    std::atomic<float> target { 0.0f };

    // Audio-thread-only smoother. Never read or written from other threads.
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> smoother;

    // Cached copy of the last target the audio thread observed — lets us avoid
    // restarting the ramp when nothing changed since the last block.
    float cachedTarget = 0.0f;

    /** Message thread: publish a new target (lock-free). */
    void setTarget (float v) noexcept
    {
        target.store (v, std::memory_order_relaxed);
    }

    /** Audio thread: call once per block to pick up the latest target. */
    void syncTarget() noexcept
    {
        const float t = target.load (std::memory_order_relaxed);
        if (t != cachedTarget)
        {
            smoother.setTargetValue (t);
            cachedTarget = t;
        }
    }

    /** Audio thread: per-sample smoothed value. */
    float getNext() noexcept           { return smoother.getNextValue(); }

    /** Audio thread: current value without advancing. */
    float getCurrent() const noexcept  { return smoother.getCurrentValue(); }

    /** Audio thread: true if still ramping toward target. */
    bool  isSmoothing() const noexcept { return smoother.isSmoothing(); }

    /** Any thread: the most recent target that was published. */
    float getTarget() const noexcept   { return target.load (std::memory_order_relaxed); }

    /** prepareToPlay setup: choose ramp duration (typical 5–20 ms). */
    void reset (double sampleRate, double rampSeconds)
    {
        smoother.reset (sampleRate, rampSeconds);
    }

    /**
     * Snap to a value with no ramp. Safe at construction / restore time when
     * the audio thread is not running. Updates the atomic so a subsequent
     * audio-thread sync sees the same value.
     */
    void snap (float v)
    {
        smoother.setCurrentAndTargetValue (v);
        cachedTarget = v;
        target.store (v, std::memory_order_relaxed);
    }
};
