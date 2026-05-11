#pragma once

// TimestampedAudioCommand — a sample-accurate command targeted at the audio thread.
// Reference: Morph Source/PluginProcessor.h (TimestampedAudioCommand struct).
//
// =====================================================================
// WHY A COMMAND QUEUE?
// =====================================================================
//
// The message thread (UI / DAW automation) frequently wants to mutate things
// that affect audio: parameter values, routing tables, scene state, ...
//
// Naive approach: take a lock and modify the audio thread's data structures
// directly. Problems:
//   • Audio thread may block waiting for the lock → glitches / dropouts.
//   • Mutations are applied wherever the audio thread happens to be in a
//     block — quantised behaviour (e.g. "switch at next bar") is impossible.
//   • Several mutations can interleave inconsistently.
//
// Better approach: package each intent as a small POD command stamped with
// (tick, sampleOffset), push it on a lock-free SPSC FIFO, and have the
// audio thread drain commands whose timestamp is due. This gives:
//   • Audio thread never blocks on UI.
//   • Sample-accurate ordering relative to MIDI / transport.
//   • A single canonical apply path → easier to reason about.
//
// =====================================================================
// LAYOUT NOTES
// =====================================================================
//
// • Use POD types only (no juce::String, no std::vector). The producer
//   builds the command on the message thread, then memcpy's it into the
//   FIFO ring buffer. The audio thread reads it back; no allocations.
// • For string IDs (e.g. fader IDs), use a fixed-size char buffer. 64 bytes
//   covers our worst-case ID. If you need more, define a sidecar pool.
// • Keep this header standalone (no heavy includes) so it can be used in
//   multiple translation units without bloating compile time.

#include <cstdint>
#include <cstring>
#include <juce_core/juce_core.h>

enum class AudioCommandType : uint8_t
{
    None        = 0,
    ParamSet    = 1, // set a SmoothedParam target (faderId + value)
    SceneSwitch = 2  // switch to a named scene at the given tick
};

struct TimestampedAudioCommand
{
    AudioCommandType type        = AudioCommandType::None;

    // Tick on the global transport clock at which this command becomes due.
    // The audio thread compares this against its current tick at processBlock
    // start to decide whether to apply it this block.
    int64_t          tick        = 0;

    // Sample offset within the block where the command should be applied.
    // Audio thread can split processing at this offset for sample-accurate
    // timing (e.g. quantised scene switches).
    int              sampleOffset = 0;

    // For ParamSet — the SmoothedParam target value.
    float            value       = 0.0f;

    // For ParamSet / SceneSwitch — a fixed-size identifier (POD).
    // 63 chars + null terminator is enough for our fader / scene IDs.
    char             faderId[64] {};

    /** Helper: stamp a fader ID safely, truncating if necessary. */
    void setFaderId (const juce::String& id) noexcept
    {
        const auto utf8 = id.toRawUTF8();
        std::strncpy (faderId, utf8, sizeof (faderId) - 1);
        faderId[sizeof (faderId) - 1] = '\0';
    }
};

static_assert (std::is_trivially_copyable<TimestampedAudioCommand>::value,
               "TimestampedAudioCommand must be trivially copyable for FIFO use");
