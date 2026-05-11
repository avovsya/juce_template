#pragma once

// AudioCommandQueue — single-producer single-consumer FIFO of TimestampedAudioCommand.
// Reference: Morph Source/PluginProcessor.h (audioCommandFifo + audioCommandBuffer).
//
// =====================================================================
// THREADING CONTRACT (do not violate)
// =====================================================================
//
//   PRODUCER (single thread, usually the message thread) → enqueue()
//   CONSUMER (single thread, the audio thread)           → drainDue()
//
// If you ever need multiple producers (e.g. UI thread AND a background
// timer thread), serialise the producers behind a juce::SpinLock before
// they call enqueue(). The FIFO itself is NOT multi-producer safe — it
// relies on a single writer and a single reader to use the AbstractFifo
// index pair correctly.
//
// =====================================================================
// HOW JUCE'S AbstractFifo WORKS
// =====================================================================
//
// We hold a fixed-size ring buffer of 128 commands. AbstractFifo<128>
// tracks read/write positions atomically. Writing:
//   1. prepareToWrite(1, start1, size1, start2, size2)
//   2. copy command into start1 (or split across start2 if wrapping)
//   3. finishedWrite(numWritten)
// Reading is symmetric with prepareToRead / finishedRead.
//
// We size the buffer to 128 because audio blocks are short and we want to
// absorb bursts (a slider sweep can generate many param updates per UI
// tick). If you regularly hit "full" you can grow the buffer to 256/512.

#include "TimestampedCommand.h"
#include <JuceHeader.h>
#include <array>
#include <functional>

class AudioCommandQueue
{
public:
    static constexpr int kCapacity = 128;

    /** Producer: enqueue a command. Returns false if the FIFO is full. */
    bool enqueue (const TimestampedAudioCommand& cmd) noexcept
    {
        int start1, size1, start2, size2;
        fifo.prepareToWrite (1, start1, size1, start2, size2);

        if (size1 + size2 < 1)
            return false; // full → caller may retry next block or drop

        if (size1 > 0)
            buffer[(size_t) start1] = cmd;
        else
            buffer[(size_t) start2] = cmd;

        fifo.finishedWrite (1);
        return true;
    }

    /**
     * Consumer: pull off every command whose tick is <= currentTick.
     * The callback is invoked once per command, in FIFO order.
     *
     * Note: this routine assumes commands are produced in roughly
     * non-decreasing tick order. If you need to reorder by tick, sort the
     * drained commands before applying.
     */
    template <typename Callback>
    void drainDue (int64_t currentTick, Callback&& applyFn) noexcept
    {
        int start1, size1, start2, size2;
        fifo.prepareToRead (kCapacity, start1, size1, start2, size2);

        int consumed = 0;

        auto processRange = [&] (int start, int size)
        {
            for (int i = 0; i < size; ++i)
            {
                auto& cmd = buffer[(size_t) (start + i)];
                if (cmd.tick > currentTick)
                    return false; // not yet due; stop consuming
                applyFn (cmd);
                ++consumed;
            }
            return true;
        };

        if (! processRange (start1, size1))
        {
            fifo.finishedRead (consumed);
            return;
        }
        processRange (start2, size2);

        fifo.finishedRead (consumed);
    }

    /** True if the FIFO holds no pending commands. */
    bool isEmpty() const noexcept
    {
        return fifo.getNumReady() == 0;
    }

    int  getNumReady() const noexcept { return fifo.getNumReady();  }
    int  getFreeSpace() const noexcept { return fifo.getFreeSpace(); }

private:
    juce::AbstractFifo                                 fifo { kCapacity };
    std::array<TimestampedAudioCommand, kCapacity>     buffer {};
};
