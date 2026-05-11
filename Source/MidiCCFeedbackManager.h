#pragma once

// MidiCCFeedbackManager — outbound CC stream that mirrors fader positions to
// motorized hardware controllers.
// Reference: Morph Source/MidiCCFeedbackManager.h/.cpp
//
// WHY (production version): a hardware fader controller like a FaderFox EC4
// with motorized faders wants its motors to follow the in-plugin values. The
// plugin sends outgoing CCs at ~30 Hz so the motors track. Without echo
// suppression, the controller's motor movement immediately echoes the CC back
// in, which races with our outgoing values and produces audible jitter.
//
// This file is a STUB: the full implementation in Morph integrates with the
// FaderRegistry's per-slot atomic state, the CC routing table, and a "virtual
// activation" tracker for touched faders. The template keeps the API minimal
// and documents the expected behaviour so the pattern is visible.

#include <JuceHeader.h>
#include <atomic>
#include <functional>

class MidiCCFeedbackManager
{
public:
    MidiCCFeedbackManager();
    ~MidiCCFeedbackManager();

    /** Turn periodic feedback on/off. Reads via std::atomic so safe from any thread. */
    void setEnabled (bool enabled) noexcept { enabledFlag.store (enabled, std::memory_order_relaxed); }
    bool isEnabled() const noexcept         { return enabledFlag.load (std::memory_order_relaxed); }

    /**
     * Call from a 30 Hz timer on the message thread. Walks the CC routing
     * table, reads current fader values, and emits outbound CC for any
     * value that changed since the last tick.
     */
    void tick();

    /** Sink used to enqueue the outbound CC message. */
    std::function<void (int channel, int ccNumber, int ccValue)> sendMidiCC;

private:
    std::atomic<bool> enabledFlag { false };
};
