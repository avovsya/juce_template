#pragma once

// VarParsingHelpers — robust juce::var parsing that survives XML round-trips.
// Reference: Morph Source/VarParsingHelpers.h
//
// =====================================================================
// THE BUG (the #1 source of device-parameter bugs in our codebase)
// =====================================================================
//
// juce::ValueTree saves to XML by converting every property to a string.
// When the file is read back, the string is NOT converted back to its
// original numeric type. So `state.setProperty(id, 3, nullptr)` writes
// `<thing prop="3"/>`, and after loading you get a var whose toString()
// is "3" but whose `isInt()` returns FALSE.
//
// Classic broken pattern (FAILS after restore):
//     int idx;
//     if (value.isInt())                   // false after XML round-trip!
//         idx = (int) value;
//
// Correct pattern:
//     int idx = VarParsingHelpers::parseIntValue (value, 0);
//
// USE THESE HELPERS EVERYWHERE you read juce::var that originated from a
// ValueTree property or a setParameter() call. Do not duplicate the logic
// in device-specific code — centralising it lets us fix the bug once.

#include <juce_core/juce_core.h>
#include <cmath>

namespace VarParsingHelpers
{
    /** Parse a 64-bit integer with fallback. Accepts native int, double, or string. */
    inline int64_t parseInt64Value (const juce::var& value, int64_t fallback)
    {
        if (value.isInt() || value.isInt64())
            return static_cast<int64_t> (value);

        if (value.isDouble())
            return static_cast<int64_t> (static_cast<double> (value));

        const juce::String text = value.toString().trim();
        if (text.containsOnly ("0123456789-"))
            return static_cast<int64_t> (text.getLargeIntValue());

        if (text.containsOnly ("0123456789.-"))
            return static_cast<int64_t> (text.getDoubleValue());

        return fallback;
    }

    /** Parse an int with fallback. */
    inline int parseIntValue (const juce::var& value, int fallback)
    {
        if (value.isInt() || value.isInt64())
            return static_cast<int> (value);

        if (value.isDouble())
            return static_cast<int> (static_cast<double> (value));

        const juce::String text = value.toString().trim();
        if (text.containsOnly ("0123456789-"))
            return text.getIntValue();

        if (text.containsOnly ("0123456789.-"))
            return static_cast<int> (text.getDoubleValue());

        return fallback;
    }

    /** Parse a Choice parameter index (no clamping). */
    inline int parseChoiceIndex (const juce::var& value, int fallback)
    {
        if (value.isInt() || value.isInt64())
            return static_cast<int> (value);

        const juce::String text = value.toString().trim();
        if (text.containsOnly ("0123456789-"))
            return text.getIntValue();

        return fallback;
    }

    /** Parse a Choice parameter index, clamped to [minValue, maxValue]. */
    inline int parseChoiceIndex (const juce::var& value,
                                 int minValue,
                                 int maxValue,
                                 int fallback)
    {
        if (value.isInt() || value.isInt64())
            return juce::jlimit (minValue, maxValue, static_cast<int> (value));

        if (value.isDouble())
            return juce::jlimit (minValue, maxValue,
                                 juce::roundToInt (static_cast<double> (value)));

        const juce::String text = value.toString().trim();
        if (text.containsOnly ("0123456789-"))
            return juce::jlimit (minValue, maxValue, text.getIntValue());

        if (text.containsOnly ("0123456789.-"))
            return juce::jlimit (minValue, maxValue,
                                 juce::roundToInt (text.getDoubleValue()));

        return fallback;
    }

    /** Parse a Choice index by name OR index, clamped to [minValue, maxValue]. */
    inline int parseChoiceIndex (const juce::var& value,
                                 int minValue,
                                 int maxValue,
                                 const juce::StringArray& choices,
                                 int fallback)
    {
        if (value.isInt() || value.isInt64())
            return juce::jlimit (minValue, maxValue, static_cast<int> (value));

        if (value.isDouble())
            return juce::jlimit (minValue, maxValue,
                                 juce::roundToInt (static_cast<double> (value)));

        const juce::String text = value.toString().trim();
        if (text.containsOnly ("0123456789-"))
            return juce::jlimit (minValue, maxValue, text.getIntValue());

        const int idx = choices.indexOf (text);
        if (idx >= 0)
            return juce::jlimit (minValue, maxValue, idx);

        return fallback;
    }

    /** Try to parse a float. Returns true on success. */
    inline bool tryParseFloatValue (const juce::var& value, float& outValue)
    {
        if (value.isDouble() || value.isInt() || value.isInt64())
        {
            outValue = static_cast<float> (value);
            return true;
        }

        if (value.isBool())
        {
            outValue = static_cast<bool> (value) ? 1.0f : 0.0f;
            return true;
        }

        const juce::String text = value.toString().trim();
        if (text.isNotEmpty() && text.containsOnly ("0123456789.-+"))
        {
            outValue = text.getFloatValue();
            return true;
        }

        return false;
    }

    /** Parse a float with fallback. */
    inline float parseFloatValue (const juce::var& value, float fallback)
    {
        float parsed = fallback;
        return tryParseFloatValue (value, parsed) ? parsed : fallback;
    }

    /** Parse a bool, accepting native bool, numeric, or "true"/"false"/"on"/"off". */
    inline bool parseBoolValue (const juce::var& value, bool fallback)
    {
        if (value.isBool())
            return static_cast<bool> (value);

        if (value.isInt() || value.isInt64() || value.isDouble())
            return std::abs (parseFloatValue (value, fallback ? 1.0f : 0.0f)) >= 0.5f;

        const juce::String text = value.toString().trim().toLowerCase();
        if (text == "true" || text == "on" || text == "yes")
            return true;
        if (text == "false" || text == "off" || text == "no")
            return false;
        if (text.containsOnly ("0123456789.-"))
            return std::abs (text.getFloatValue()) >= 0.5f;

        return fallback;
    }
} // namespace VarParsingHelpers
