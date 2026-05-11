#pragma once

// DebugLogger — thread-safe file logger for diagnostic output.
// Reference: Morph Source/DebugLogger.h (logs to ~/MorphDebug-*.log).
//
// WHY: We frequently need lightweight debug breadcrumbs from real-time code
//      paths (audio thread, timer callbacks). std::cout is not thread-safe
//      and JUCE's DBG macro disappears in Release. A small, file-backed
//      logger lets us correlate behaviour across threads in Debug builds.
//
// THREAD SAFETY: A single std::mutex serialises writes. Do not call this on
//                a hot audio path more than a few times per block — it does
//                file I/O. It is acceptable from message thread, timer
//                callbacks, prepareToPlay, etc.
//
// OUTPUT: macOS → file per run under `<repo>/.template-debug-logs/`.
//         iOS   → os_log (visible in Console.app).
//
// COMPILE-OUT: DEBUG_LOG(msg) becomes a no-op in Release or when
//              TEMPLATE_ENABLE_DEBUG_LOG is defined to 0.

#include <JuceHeader.h>
#include <mutex>

#if JUCE_IOS
 #include <os/log.h>
#endif

class DebugLogger
{
public:
    static DebugLogger& getInstance()
    {
        static DebugLogger instance;
        return instance;
    }

    static juce::File getLogFilePath()
    {
       #if JUCE_IOS
        return juce::File();
       #else
        // One file per process, named with timestamp + uuid prefix so multiple
        // builds of the same plugin can coexist on disk.
        static juce::File runLogFile = []()
        {
            auto dir = getLogDirectoryPath();
            dir.createDirectory();

            auto timestamp = juce::Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S");
            auto runId     = juce::Uuid().toString().substring (0, 8);
            return dir.getChildFile ("TemplateDebug-" + timestamp + "-" + runId + ".log");
        }();

        return runLogFile;
       #endif
    }

    /** Append a line to the log. Safe from any thread. Never throws. */
    void log (const juce::String& message)
    {
        std::lock_guard<std::mutex> lock (mutex);

        try
        {
            auto timestamp = juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H:%M:%S");
            juce::String line = "[" + timestamp + "] " + message;

           #if JUCE_IOS
            os_log_with_type (OS_LOG_DEFAULT, OS_LOG_TYPE_DEFAULT,
                              "TemplateDebug: %{public}s", line.toRawUTF8());
           #else
            juce::File logFile = getLogFilePath();
            logFile.getParentDirectory().createDirectory();
            logFile.appendText (line + "\n", false, false);
           #endif
        }
        catch (...)
        {
            // Logging must never crash the host — swallow all exceptions.
        }
    }

    void clear()
    {
        std::lock_guard<std::mutex> lock (mutex);
        getLogFilePath().deleteFile();
    }

private:
    // Walk up from the executable to find a `.git` directory; place logs in a
    // sibling folder. Falls back to the user home directory.
    static juce::File getLogDirectoryPath()
    {
        auto exeDir = juce::File::getSpecialLocation (juce::File::currentExecutableFile)
                          .getParentDirectory();

        auto dir = exeDir;
        for (int depth = 0; depth < 16; ++depth)
        {
            if (dir.getChildFile (".git").exists())
                return dir.getChildFile (".template-debug-logs");

            auto parent = dir.getParentDirectory();
            if (parent == dir)
                break;
            dir = parent;
        }

        auto cwd = juce::File::getCurrentWorkingDirectory();
        if (cwd.getChildFile (".git").exists())
            return cwd.getChildFile (".template-debug-logs");

        return juce::File::getSpecialLocation (juce::File::userHomeDirectory)
                   .getChildFile (".template-debug-logs");
    }

    DebugLogger()  = default;
    ~DebugLogger() = default;

    std::mutex mutex;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DebugLogger)
};

// DEBUG_LOG macro — compiles to nothing in Release or when explicitly disabled.
#ifndef TEMPLATE_ENABLE_DEBUG_LOG
 #define TEMPLATE_ENABLE_DEBUG_LOG 1
#endif

#if defined (JUCE_DEBUG) && TEMPLATE_ENABLE_DEBUG_LOG
 #define DEBUG_LOG(msg) DebugLogger::getInstance().log (msg)
#else
 #define DEBUG_LOG(msg) ((void) 0)
#endif
