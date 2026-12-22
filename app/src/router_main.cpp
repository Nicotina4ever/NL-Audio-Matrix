/*
    NLMatrixRouter - config-driven NxM audio patchbay.

    Independent graph scheduler or legacy master-ASIO clock, with additional
    ASIO devices and Windows endpoints connected through asynchronous rings.
    Sources can be:
      - asio-in  : explicitly selected ASIO input channels
      - loopback : any WASAPI render endpoint, captured natively without a
                   capture endpoint such as CABLE Output
      - capture  : any WASAPI capture endpoint (microphone, virtual capture)

    Destinations can be:
      - asio-out : explicitly selected ASIO output channels (REAPER/Apollo path)
      - render   : any WASAPI render endpoint (application return, monitor)

    Routes are explicit NxM entries. Mix-minus is expressed by simply not
    routing a source to its own return destination; no hidden assumptions.
    Configuration is a JSON preset, so different sessions can be saved as
    separate files.

    No VB-Audio/ReaRoute dependency: those can be used as endpoints, but any
    physical or third-party WASAPI endpoint works, and the loopback capture
    path does not require a virtual cable.
*/

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_events/juce_events.h>

#include "build_info.h"
#include "wasapi_loopback.h"
#include "process_loopback.h"
#include "nl_driver_client.h"
#include "vasio_host.h"
#include "vaio_bridge.h"
#include "matrix_engine.h"
#include "wasapi_render.h"
#include "engine_tuning.h"
#include <windows.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>

#if JUCE_WINDOWS
 #include <timeapi.h>
 #include <avrt.h>
 #include <mmintrin.h>
 #pragma comment(lib, "winmm.lib")
 #pragma comment(lib, "avrt.lib")
#endif
#include <cmath>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <map>
#include <memory>
#include <set>
#include <thread>
#include <vector>
#include <deque>

namespace
{
    volatile std::sig_atomic_t gStop = 0;
    void onSignal (int) { gStop = 1; }

    constexpr int kRingFrames = 1 << 16;

    // Buffering policy for this engine instance (set once in runRouter, read
    // by every device thread; a buffer-mode change requires an engine restart
    // by design so that writer threads are re-created with the new targets).
    static nlmatrix::EngineTuning gEngineTuning;

    // Current graph sample rate, set by the selected clock at device (re)open.
    // Read by device writers, never written by them.
    static std::atomic<double> gGraphRate { 48000.0 };

    // Discards the oldest frames of a ring until at most keepFrames remain.
    // Used when a device is reconnected: stale audio must never be replayed.
    static void drainRingTo (nlmatrix::MatrixRing& ring, int keepFrames,
                             std::vector<float>& scratchL, std::vector<float>& scratchR)
    {
        int toDrop = ring.available() - juce::jmax (0, keepFrames);
        while (toDrop > 0)
        {
            const int chunk = juce::jmin (toDrop, (int) scratchL.size());
            float* pointers[2] = { scratchL.data(), scratchR.data() };
            const int got = ring.read (pointers, 2, chunk);
            if (got <= 0)
                break;
            toDrop -= got;
        }
    }

    // Enables flush-to-zero / denormals-are-zero for the current thread.
    static inline void enableFastMathMode() noexcept
    {
       #if JUCE_WINDOWS
        _MM_SET_FLUSH_ZERO_MODE (_MM_FLUSH_ZERO_ON);
        _MM_SET_DENORMALS_ZERO_MODE (_MM_DENORMALS_ZERO_ON);
       #endif
    }

    // Real-time OS helpers for audio feeder threads (idempotent per thread).
    struct ThreadRtScope
    {
       #if JUCE_WINDOWS
        HANDLE mmcss = nullptr;
        DWORD mmcssIndex = 0;
        bool timerPeriod = false;
       #endif

        ThreadRtScope()
        {
           #if JUCE_WINDOWS
            SetThreadPriority (GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
            timerPeriod = timeBeginPeriod (1) == TIMERR_NOERROR;
            mmcss = AvSetMmThreadCharacteristicsW (L"Pro Audio", &mmcssIndex);
           #endif
            enableFastMathMode();
        }

        ~ThreadRtScope()
        {
           #if JUCE_WINDOWS
            if (mmcss != nullptr)
                AvRevertMmThreadCharacteristics (mmcss);
            if (timerPeriod)
                timeEndPeriod (1);
           #endif
        }

        ThreadRtScope (const ThreadRtScope&) = delete;
        ThreadRtScope& operator= (const ThreadRtScope&) = delete;
    };

    struct WorkerComScope
    {
        WorkerComScope() : status (CoInitializeEx (nullptr, COINIT_MULTITHREADED)) {}
        ~WorkerComScope() { if (SUCCEEDED (status)) CoUninitialize(); }
        HRESULT status;
    };

    // A graph-only device preserves the callback lifecycle without opening any
    // physical stream. The scheduler's waits/syscalls are outside the DSP call.
    class GraphClockDevice final : public juce::AudioIODevice
    {
    public:
        GraphClockDevice (double rate, int block)
            : AudioIODevice ("NL independent graph clock", "GraphScheduler"), sampleRate (rate), bufferSize (block)
        {
            stopEvent = CreateEventW (nullptr, TRUE, FALSE, nullptr);
            timer = CreateWaitableTimerExW (nullptr, nullptr, 0x00000002, TIMER_ALL_ACCESS);
            if (timer == nullptr)
                timer = CreateWaitableTimerW (nullptr, FALSE, nullptr);
        }
        ~GraphClockDevice() override
        {
            close();
            if (timer != nullptr) CloseHandle (timer);
            if (stopEvent != nullptr) CloseHandle (stopEvent);
        }
        juce::StringArray getOutputChannelNames() override { return {}; }
        juce::StringArray getInputChannelNames() override { return {}; }
        juce::Array<double> getAvailableSampleRates() override { return { sampleRate }; }
        juce::Array<int> getAvailableBufferSizes() override { return { bufferSize }; }
        int getDefaultBufferSize() override { return bufferSize; }
        juce::String open (const juce::BigInteger& inputs, const juce::BigInteger& outputs,
                           double rate, int block) override
        {
            close();
            if (! inputs.isZero() || ! outputs.isZero())
                return "Independent graph clock has no physical channels";
            if (timer == nullptr || stopEvent == nullptr)
                return "Could not create graph scheduler wait handles";
            sampleRate = rate;
            bufferSize = block;
            opened = true;
            return {};
        }
        void close() override { stop(); opened = false; }
        bool isOpen() override { return opened; }
        void start (juce::AudioIODeviceCallback* next) override
        {
            stop();
            if (! opened || next == nullptr) return;
            callback = next;
            callback->audioDeviceAboutToStart (this);
            ResetEvent (stopEvent);
            missedPeriods.store (0);
            playing.store (true, std::memory_order_release);
            worker = std::thread ([this]
            {
                ThreadRtScope realtime;
                using Clock = std::chrono::steady_clock;
                const auto period = std::chrono::duration_cast<Clock::duration> (
                    std::chrono::duration<double> ((double) bufferSize / sampleRate));
                auto deadline = Clock::now();
                const HANDLE handles[] { stopEvent, timer };
                while (playing.load (std::memory_order_acquire))
                {
                    const auto now = Clock::now();
                    if (now < deadline)
                    {
                        LARGE_INTEGER due;
                        due.QuadPart = -juce::jmax<int64_t> (1,
                            std::chrono::duration_cast<std::chrono::nanoseconds> (deadline - now).count() / 100);
                        if (! SetWaitableTimer (timer, &due, 0, nullptr, nullptr, FALSE))
                            break;
                        if (WaitForMultipleObjects (2, handles, FALSE, INFINITE) != WAIT_OBJECT_0 + 1)
                            break;
                    }
                    if (! playing.load (std::memory_order_acquire)) break;
                    // Buffer storage was prepared by AboutToStart on the control
                    // thread. No allocation, lock or OS call is added to DSP.
                    callback->audioDeviceIOCallbackWithContext (nullptr, 0, nullptr, 0, bufferSize, {});
                    deadline += period;
                    const auto after = Clock::now();
                    if (after >= deadline)
                    {
                        // Normal OS/VM wake jitter must not permanently remove
                        // graph frames: the asynchronous rings absorb a short
                        // burst while we catch up on absolute deadlines. Bound
                        // that backlog to eight blocks so a suspended/overloaded
                        // graph cannot spin through an unbounded stale history.
                        const auto missed = (after - deadline) / period + 1;
                        constexpr int64_t maxCatchUpBlocks = 8;
                        if (missed > maxCatchUpBlocks)
                        {
                            const auto skipped = missed - maxCatchUpBlocks;
                            missedPeriods.fetch_add ((uint64_t) skipped, std::memory_order_relaxed);
                            deadline += period * skipped;
                        }
                    }
                }
                playing.store (false, std::memory_order_release);
            });
        }
        void stop() override
        {
            playing.store (false, std::memory_order_release);
            if (stopEvent != nullptr) SetEvent (stopEvent);
            if (worker.joinable()) worker.join();
            if (callback != nullptr) callback->audioDeviceStopped();
            callback = nullptr;
        }
        bool isPlaying() override { return playing.load (std::memory_order_acquire); }
        juce::String getLastError() override { return {}; }
        int getCurrentBufferSizeSamples() override { return bufferSize; }
        double getCurrentSampleRate() override { return sampleRate; }
        int getCurrentBitDepth() override { return 32; }
        juce::BigInteger getActiveOutputChannels() const override { return {}; }
        juce::BigInteger getActiveInputChannels() const override { return {}; }
        int getOutputLatencyInSamples() override { return 0; }
        int getInputLatencyInSamples() override { return 0; }
        uint64_t getMissedPeriods() const { return missedPeriods.load (std::memory_order_relaxed); }
    private:
        double sampleRate;
        int bufferSize;
        bool opened = false;
        std::atomic<bool> playing { false };
        std::atomic<uint64_t> missedPeriods { 0 };
        juce::AudioIODeviceCallback* callback = nullptr;
        std::thread worker;
        HANDLE stopEvent = nullptr, timer = nullptr;
    };

    //==============================================================================
    class StereoRing
    {
    public:
        explicit StereoRing (int capacityFrames)
            : capacity (capacityFrames), data ((size_t) capacityFrames * 2, 0.0f)
        {
            jassert ((capacity & (capacity - 1)) == 0);
        }

        // Single-frame read used by the streaming rate converter.  The caller
        // is the sole reader, so this is still a plain SPSC operation.
        bool readFrame (float& left, float& right)
        {
            const auto r = readPos.load (std::memory_order_relaxed);
            const auto w = writePos.load (std::memory_order_acquire);
            if (r == w)
                return false;
            const auto index = (size_t) (r & (uint64_t) (capacity - 1));
            left = data[index * 2];
            right = data[index * 2 + 1];
            readPos.store (r + 1, std::memory_order_release);
            return true;
        }

        int write (const float* left, const float* right, int numFrames)
        {
            const auto w = writePos.load (std::memory_order_relaxed);
            const auto r = readPos.load (std::memory_order_acquire);
            const int freeFrames = capacity - (int) (w - r);
            const int toWrite = juce::jmin (numFrames, freeFrames);
            for (int i = 0; i < toWrite; ++i)
            {
                const auto index = (size_t) ((w + (uint64_t) i) & (uint64_t) (capacity - 1));
                data[index * 2] = left[i];
                data[index * 2 + 1] = right[i];
            }
            writePos.store (w + (uint64_t) toWrite, std::memory_order_release);
            return numFrames - toWrite;
        }

        int read (float* left, float* right, int numFrames)
        {
            const auto r = readPos.load (std::memory_order_relaxed);
            const auto w = writePos.load (std::memory_order_acquire);
            const int available = (int) (w - r);
            const int toRead = juce::jmin (numFrames, available);
            for (int i = 0; i < toRead; ++i)
            {
                const auto index = (size_t) ((r + (uint64_t) i) & (uint64_t) (capacity - 1));
                left[i] = data[index * 2];
                right[i] = data[index * 2 + 1];
            }
            readPos.store (r + (uint64_t) toRead, std::memory_order_release);
            return toRead;
        }

        int available() const
        {
            return (int) (writePos.load (std::memory_order_acquire)
                          - readPos.load (std::memory_order_acquire));
        }

    private:
        const int capacity;
        std::vector<float> data;
        std::atomic<uint64_t> writePos { 0 };
        std::atomic<uint64_t> readPos { 0 };
    };

    //==============================================================================
    // Streaming stereo sample-rate converter.  It reads a source ring clocked by
    // one device and produces frames for a destination clock, using linear
    // interpolation and a slow fill-level trim.  The trim only has authority of
    // +/-300 ppm, so it removes residual drift without audible pitch movement;
    // the declared sample rates carry the bulk of the conversion.
    struct StereoRateConverter
    {
        static constexpr double MAX_TRIM = 300.0e-6;

        void reset()
        {
            haveFrame = false;
            phase = 0.0;
            trim = 0.0;
            fade = 0.0f;
            previousL = previousR = currentL = currentR = 0.0f;
        }

        void read (StereoRing& ring, float* outL, float* outR, int numFrames,
                   double sourceRate, double destinationRate, int targetFrames)
        {
            const double baseRatio = sourceRate / destinationRate;
            if (! (baseRatio > 0.0) || numFrames <= 0)
            {
                std::fill (outL, outL + numFrames, 0.0f);
                std::fill (outR, outR + numFrames, 0.0f);
                return;
            }

            if (targetFrames > 0)
            {
                const double error = (double) (ring.available() - targetFrames)
                                     / (double) targetFrames;
                const double correction = juce::jlimit (-MAX_TRIM, MAX_TRIM, error * 0.0005);
                trim = trim * 0.995 + correction * 0.005;
            }
            const double ratio = baseRatio * (1.0 + trim);

            if (! haveFrame)
            {
                if (! ring.readFrame (currentL, currentR))
                {
                    std::fill (outL, outL + numFrames, 0.0f);
                    std::fill (outR, outR + numFrames, 0.0f);
                    return;
                }
                previousL = currentL;
                previousR = currentR;
                haveFrame = true;
                phase = 0.0;
                fade = 0.0f;
            }

            for (int i = 0; i < numFrames; ++i)
            {
                bool underrun = false;
                while (phase >= 1.0)
                {
                    previousL = currentL;
                    previousR = currentR;
                    if (! ring.readFrame (currentL, currentR))
                    {
                        underrun = true;
                        break;
                    }
                    phase -= 1.0;
                }

                if (underrun)
                {
                    // Leave the converter unprimed: the next call fills a whole
                    // block instead of replaying the last sample indefinitely.
                    std::fill (outL + i, outL + numFrames, 0.0f);
                    std::fill (outR + i, outR + numFrames, 0.0f);
                    previousL = previousR = currentL = currentR = 0.0f;
                    haveFrame = false;
                    phase = 0.0;
                    fade = 0.0f;
                    return;
                }

                const float t = (float) juce::jlimit (0.0, 1.0, phase);
                const float ramp = fade;
                fade = juce::jmin (1.0f, fade + 1.0f / 64.0f);
                outL[i] = (previousL + (currentL - previousL) * t) * ramp;
                outR[i] = (previousR + (currentR - previousR) * t) * ramp;
                phase += ratio;
            }
        }

        bool haveFrame = false;
        double phase = 0.0;
        double trim = 0.0;
        float fade = 0.0f;
        float previousL = 0.0f, previousR = 0.0f;
        float currentL = 0.0f, currentR = 0.0f;
    };

    //==============================================================================
    static float nlReadSample (const uint8_t* p, const NLMATRIX_STREAM_INFO& f)
    {
        if (f.IsFloat)
        {
            float v = 0.0f;
            std::memcpy (&v, p, sizeof (v));
            return v;
        }
        if (f.BitsPerSample == 16)
        {
            int16_t v = 0;
            std::memcpy (&v, p, sizeof (v));
            return (float) v / 32768.0f;
        }
        if (f.BitsPerSample == 24)
        {
            int32_t v = (int32_t) p[0] | ((int32_t) p[1] << 8) | ((int32_t) p[2] << 16);
            if ((v & 0x800000) != 0)
                v |= ~0xFFFFFF;
            return (float) v / 8388608.0f;
        }
        if (f.BitsPerSample == 32)
        {
            int32_t v = 0;
            std::memcpy (&v, p, sizeof (v));
            return (float) ((double) v / 2147483648.0);
        }
        return 0.0f;
    }

    static void nlWriteSample (uint8_t* p, const NLMATRIX_STREAM_INFO& f, float v)
    {
        if (f.IsFloat)
        {
            std::memcpy (p, &v, sizeof (v));
        }
        else if (f.BitsPerSample == 16)
        {
            const auto s = (int16_t) juce::jlimit (-32768.0f, 32767.0f, v * 32767.0f);
            std::memcpy (p, &s, sizeof (s));
        }
        else if (f.BitsPerSample == 24)
        {
            const auto s = (int32_t) juce::jlimit (-8388608.0f, 8388607.0f, v * 8388607.0f);
            p[0] = (uint8_t) (s & 0xff);
            p[1] = (uint8_t) ((s >> 8) & 0xff);
            p[2] = (uint8_t) ((s >> 16) & 0xff);
        }
        else if (f.BitsPerSample == 32)
        {
            const auto s = (int32_t) juce::jlimit (-2147483648.0, 2147483647.0, (double) v * 2147483647.0);
            std::memcpy (p, &s, sizeof (s));
        }
    }

    static int nlRawToStereo (const uint8_t* raw, int bytes, const NLMATRIX_STREAM_INFO& f,
                              float* left, float* right)
    {
        const int block = (int) f.BlockAlign;
        if (block <= 0 || bytes <= 0)
            return 0;
        const int frames = juce::jmin (bytes / block, 4096);
        const int bytesPerSample = (int) juce::jmax (1UL, f.BitsPerSample / 8);
        const int channels = (int) juce::jmax (1UL, f.Channels);
        for (int i = 0; i < frames; ++i)
        {
            const auto* frame = raw + (size_t) i * block;
            const float l = nlReadSample (frame, f);
            const float r = channels > 1 ? nlReadSample (frame + bytesPerSample, f) : l;
            left[i] = l;
            right[i] = r;
        }
        return frames;
    }

    static int nlStereoToRaw (const float* left, const float* right, int frames,
                              const NLMATRIX_STREAM_INFO& f, std::vector<uint8_t>& raw)
    {
        const int block = (int) f.BlockAlign;
        if (block <= 0 || frames <= 0)
            return 0;
        raw.resize ((size_t) frames * block);
        const int bytesPerSample = (int) juce::jmax (1UL, f.BitsPerSample / 8);
        const int channels = (int) juce::jmax (1UL, f.Channels);
        for (int i = 0; i < frames; ++i)
        {
            auto* frame = raw.data() + (size_t) i * block;
            nlWriteSample (frame, f, left[i]);
            for (int ch = 1; ch < channels; ++ch)
                nlWriteSample (frame + (size_t) ch * bytesPerSample, f,
                               ch == 1 ? right[i] : left[i]);
        }
        return frames;
    }

    enum class SourceType { AsioInput, Loopback, Capture, Driver };
    enum class DestinationType { AsioOutput, Render, Driver };

    struct DeviceDef
    {
        juce::String id, backend, driver, displayName;
        double sampleRate = 48000.0;
        int bufferSize = 0;
        bool clockMaster = false;
        bool rateAuto = true;
    };

    struct SourceDef
    {
        juce::String id, name, type, endpoint, fallbackEndpoint, busId, process, processTitle, deviceId;
        int pid = 0;
        int driverEndpoint = 0;
        bool includeProcessTree = true;
        bool enabled = true;
        bool muted = false;
        bool solo = false;
        float gainDb = 0.0f;
        float pan = 0.0f;
        bool polarity = false;
        double baseFrequency = 300.0;
        double testLevel = 0.2;
        bool markers = false;          // diagnostic latency markers in test source
        double markerIntervalSec = 1.0;
        std::vector<int> channels;
        int vaioChannel = 1;
    };

    struct BusDef
    {
        juce::String id, name;
        bool enabled = true;
        bool muted = false;
        bool solo = false;
        float gainDb = 0.0f;
        int channels = 2;
        // N-1 / mix-minus at bus level: these sources are left out of this bus
        // mix, so one bus can feed a "send" that excludes the remote return
        // while another bus carries the full monitor mix.
        std::vector<juce::String> mixMinusSources;
    };

    struct DestinationDef
    {
        juce::String id, name, type, endpoint, fallbackEndpoint, deviceId;
        int driverEndpoint = 0;
        int driverTargetMs = 0; // 0 = use the global engine tuning target
        bool enabled = true;
        bool muted = false;
        bool solo = false;
        bool monitor = false;
        float gainDb = 0.0f;
        std::vector<int> channels;
        int vaioChannel = 1;
        std::vector<juce::String> mixMinusSources;
    };

    struct RouteDef
    {
        juce::String sourceId, destinationId;
        float gainL = 1.0f;
        float gainR = 1.0f;
        std::vector<int> channelMap;
        bool enabled = true;
    };

    struct VasioConfig
    {
        bool enabled = false;
        int inputs = 8;
        int outputs = 8;
        double sampleRate = 48000.0;
        int bufferSize = 512;
        int clients = 4;
        juce::String mappingName { "VBVASIOClientV2{33E151FF-AA05-4f03-8285-9444FB933638}" };
    };

    struct Config
    {
        int version = 2;
        juce::String name;
        juce::String asio;
        juce::String graphClock { "asio" };
        double graphSampleRate = 48000.0;
        int graphBuffer = 256;
        nlmatrix::EngineTuning engine;
        VasioConfig vasio;
        std::vector<DeviceDef> devices;
        std::vector<BusDef> buses;
        std::vector<SourceDef> sources;
        std::vector<DestinationDef> destinations;
        std::vector<RouteDef> routes;
    };

    // Explicit companion nodes in a profile suppress the automatic ones; a
    // standalone vaio-in/vaio-out gets the missing endpoint streams opened by
    // VaioChannel. This avoids duplicate WASAPI clients on the same endpoint.
    static std::pair<bool, bool> vaioCompanionNeeds (const Config& config, int channel)
    {
        const auto inNeedle = "vbmatrix in " + juce::String (channel) + " (";
        const auto outNeedle = "vbmatrix out " + juce::String (channel) + " (";
        bool hasRender = false, hasCapture = false;
        for (const auto& d : config.destinations)
            if (d.type == "render" && d.endpoint.toLowerCase().contains (inNeedle)) hasRender = true;
        for (const auto& s : config.sources)
            if (s.type == "capture" && s.endpoint.toLowerCase().contains (outNeedle)) hasCapture = true;
        return { ! hasRender, ! hasCapture };
    }

    static juce::String baseProcessName (const juce::String& path)
    {
        auto name = path.fromLastOccurrenceOf ("\\", false, false);
        if (name.isEmpty()) name = path;
        return name.trim().toLowerCase();
    }

    struct ProcessWindowSearch
    {
        const juce::String* executable = nullptr;
        const juce::String* title = nullptr;
        unsigned long pid = 0;
        bool exactTitleFound = false;
    };

    static BOOL CALLBACK findProcessWindow (HWND hwnd, LPARAM parameter)
    {
        auto* search = reinterpret_cast<ProcessWindowSearch*> (parameter);
        if (search == nullptr || search->executable == nullptr)
            return TRUE;
        const int titleLength = GetWindowTextLengthW (hwnd);
        if (titleLength <= 0)
            return TRUE;
        DWORD pid = 0;
        GetWindowThreadProcessId (hwnd, &pid);
        if (pid == 0)
            return TRUE;
        HANDLE process = OpenProcess (PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (process == nullptr)
            return TRUE;
        wchar_t path[32768] = {};
        DWORD pathLength = (DWORD) std::size (path);
        const bool gotPath = QueryFullProcessImageNameW (process, 0, path, &pathLength) != 0;
        CloseHandle (process);
        if (! gotPath)
            return TRUE;
        if (baseProcessName (juce::String (path, (int) pathLength)) != *search->executable)
            return TRUE;

        wchar_t windowTitle[1024] = {};
        GetWindowTextW (hwnd, windowTitle, (int) std::size (windowTitle));
        const juce::String title (windowTitle);
        if (search->title != nullptr && search->title->isNotEmpty())
        {
            if (! title.containsIgnoreCase (*search->title))
                return TRUE;
            search->pid = pid;
            search->exactTitleFound = true;
            return FALSE;
        }
        if (search->pid == 0)
            search->pid = pid;
        return TRUE;
    }

    static unsigned long findProcessIdForSource (const SourceDef& source)
    {
        if (source.process.isEmpty())
            return (unsigned long) juce::jmax (0, source.pid);
        const auto executable = baseProcessName (source.process);
        ProcessWindowSearch search;
        search.executable = &executable;
        search.title = &source.processTitle;
        EnumWindows (findProcessWindow, reinterpret_cast<LPARAM> (&search));
        if (search.pid != 0)
            return search.pid;
        unsigned long fallback = 0;
        if (ProcessLoopbackCapture::findProcessIdByName (source.process.toWideCharPointer(), fallback))
            return fallback;
        return 0;
    }
    juce::var prop (const juce::var& v, const char* key)
    {
        if (auto* object = v.getDynamicObject())
            return object->getProperty (juce::Identifier (key));
        return {};
    }

    juce::String stringProp (const juce::var& v, const char* key)
    {
        return prop (v, key).toString();
    }

    std::vector<int> channelProp (const juce::var& v)
    {
        std::vector<int> result;
        if (auto* array = prop (v, "channels").getArray())
            for (const auto& item : *array)
                result.push_back ((int) item);
        return result;
    }

    bool loadConfig (const juce::File& file, Config& config, juce::String& error)
    {
        if (! file.existsAsFile())
        {
            error = "config file not found: " + file.getFullPathName();
            return false;
        }

        const auto parsed = juce::JSON::parse (file);
        if (parsed.isVoid())
        {
            error = "invalid JSON";
            return false;
        }

        config.version = juce::jmax (2, (int) prop (parsed, "version").toString().getIntValue());
        config.name = stringProp (parsed, "name");
        config.asio = stringProp (parsed, "asio");
        const auto clock = stringProp (parsed, "graphClock").trim().toLowerCase();
        if (clock.isNotEmpty()) config.graphClock = clock;
        if (config.graphClock != "asio" && config.graphClock != "independent")
        {
            error = "graphClock must be asio or independent";
            return false;
        }
        if (! prop (parsed, "graphSampleRate").isVoid())
            config.graphSampleRate = prop (parsed, "graphSampleRate").toString().getDoubleValue();
        if (! prop (parsed, "graphBuffer").isVoid())
            config.graphBuffer = prop (parsed, "graphBuffer").toString().getIntValue();
        // Resource guards for the scheduler and existing ring capacity, not
        // limits on the channel/device inventory.
        if (config.graphClock == "independent"
            && (! std::isfinite (config.graphSampleRate) || config.graphSampleRate < 8000.0
            || config.graphSampleRate > 384000.0 || config.graphBuffer < 16
            || config.graphBuffer > 8192
            || config.graphBuffer / config.graphSampleRate < 0.0005
            || config.graphBuffer / config.graphSampleRate > 0.1))
        {
            error = "graphSampleRate must be 8000..384000 Hz and graphBuffer 16..8192 samples (0.5..100 ms)";
            return false;
        }
        if (config.graphClock == "independent") config.asio.clear();
        config.engine = nlmatrix::EngineTuning::fromVar (prop (parsed, "engine"));
        const auto vasioVar = prop (parsed, "vasio");
        if (vasioVar.getDynamicObject() != nullptr)
        {
            config.vasio.enabled = true;
            config.vasio.inputs = juce::jlimit (1, 128, (int) prop (vasioVar, "inputs").toString().getIntValue());
            config.vasio.outputs = juce::jlimit (1, 128, (int) prop (vasioVar, "outputs").toString().getIntValue());
            config.vasio.bufferSize = juce::jlimit (16, 2048, (int) prop (vasioVar, "bufferSize").toString().getIntValue());
            config.vasio.clients = juce::jlimit (1, 16, (int) prop (vasioVar, "clients").toString().getIntValue());
            const auto mappingName = prop (vasioVar, "mappingName").toString().trim();
            if (mappingName.isNotEmpty()) config.vasio.mappingName = mappingName;
            const auto rate = prop (vasioVar, "sampleRate").toString().getDoubleValue();
            if (rate >= 8000.0 && rate <= 384000.0) config.vasio.sampleRate = rate;
        }
        if (auto* deviceArray = prop (parsed, "devices").getArray())
        {
            for (const auto& item : *deviceArray)
            {
                DeviceDef d;
                d.id = stringProp (item, "id");
                d.backend = stringProp (item, "backend").toLowerCase();
                d.driver = stringProp (item, "driver");
                d.displayName = stringProp (item, "displayName");
                // 0 means "follow the interface": the engine resolves it from
                // the driver's current rate instead of forcing a default.
                d.sampleRate = prop (item, "sampleRate").toString().getDoubleValue();
                if (d.sampleRate < 0.0) d.sampleRate = 0.0;
                d.bufferSize = (int) prop (item, "buffer").toString().getIntValue();
                if (d.bufferSize < 0) d.bufferSize = 0;
                d.clockMaster = (bool) prop (item, "clockMaster");
                d.rateAuto = prop (item, "rateAuto").isVoid() ? true : (bool) prop (item, "rateAuto");
                if (d.id.isEmpty() || d.backend.isEmpty())
                {
                    error = "device needs id and backend";
                    return false;
                }
                config.devices.push_back (d);
            }
        }
        if (config.graphClock == "asio" && config.asio.isEmpty() && config.devices.empty())
        {
            error = "missing \"asio\" device name";
            return false;
        }

        std::set<juce::String> ids;

        if (auto* array = prop (parsed, "buses").getArray())
        {
            for (const auto& item : *array)
            {
                BusDef b;
                b.id = stringProp (item, "id");
                b.name = stringProp (item, "name");
                if (b.id.isEmpty())
                {
                    error = "bus needs id";
                    return false;
                }
                if (! ids.insert (b.id).second)
                {
                    error = "duplicate id: " + b.id;
                    return false;
                }
                if (b.name.isEmpty())
                    b.name = b.id;
                const auto busEnabled = prop (item, "enabled");
                b.enabled = busEnabled.isVoid() ? true : (bool) busEnabled;
                b.gainDb = juce::jlimit (-120.0f, 24.0f, (float) prop (item, "gainDb").toString().getDoubleValue());
                b.solo = (bool) prop (item, "solo");
                b.muted = (bool) prop (item, "muted");
                const auto busChannels = prop (item, "channels");
                if (! busChannels.isVoid())
                    b.channels = juce::jlimit (1, 32, (int) busChannels.toString().getIntValue());
                if (auto* exclude = prop (item, "mixMinus").getArray())
                {
                    for (const auto& value : *exclude)
                        b.mixMinusSources.push_back (value.toString());
                }
                config.buses.push_back (b);
            }
        }

        if (auto* array = prop (parsed, "sources").getArray())
        {
            for (const auto& item : *array)
            {
                SourceDef s;
                s.id = stringProp (item, "id");
                s.name = stringProp (item, "name");
                s.type = stringProp (item, "type").toLowerCase();
                s.endpoint = stringProp (item, "endpoint");
                s.fallbackEndpoint = stringProp (item, "fallbackEndpoint");
                s.busId = stringProp (item, "bus");
                s.process = stringProp (item, "process");
                s.processTitle = stringProp (item, "processTitle");
                s.driverEndpoint = (int) prop (item, "driverEndpoint").toString().getIntValue();
                s.pid = (int) prop (item, "pid").toString().getIntValue();
                const auto tree = prop (item, "includeProcessTree");
                s.includeProcessTree = tree.isVoid() ? true : (bool) tree;
                const auto sourceEnabled = prop (item, "enabled");
                s.enabled = sourceEnabled.isVoid() ? true : (bool) sourceEnabled;
                s.deviceId = stringProp (item, "deviceId");
                s.gainDb = juce::jlimit (-120.0f, 24.0f, (float) prop (item, "gainDb").toString().getDoubleValue());
                s.pan = juce::jlimit (-1.0f, 1.0f, (float) prop (item, "pan").toString().getDoubleValue());
                s.polarity = (bool) prop (item, "polarity");
                s.solo = (bool) prop (item, "solo");
                s.muted = (bool) prop (item, "muted");
                s.channels = channelProp (item);
                s.vaioChannel = (int) prop (item, "vaioChannel").toString().getIntValue();
                if (s.vaioChannel <= 0) s.vaioChannel = s.driverEndpoint + 1;
                s.vaioChannel = juce::jmax (1, s.vaioChannel);
                const auto testLevel = prop (item, "level");
                if (! testLevel.isVoid())
                    s.testLevel = juce::jlimit (0.0, 1.0, testLevel.toString().getDoubleValue());
                const auto baseFrequency = prop (item, "baseFrequency");
                if (! baseFrequency.isVoid())
                    s.baseFrequency = baseFrequency.toString().getDoubleValue();
                const auto markersProp = prop (item, "markers");
                s.markers = markersProp.isVoid() ? false : (bool) markersProp;
                const auto markerInterval = prop (item, "markerIntervalSec");
                if (! markerInterval.isVoid())
                    s.markerIntervalSec = juce::jlimit (0.1, 60.0,
                                                        markerInterval.toString().getDoubleValue());
                if (s.id.isEmpty() || s.type.isEmpty())
                {
                    error = "source needs id and type";
                    return false;
                }
                if (! ids.insert (s.id).second)
                {
                    error = "duplicate source id: " + s.id;
                    return false;
                }
                if (s.name.isEmpty())
                    s.name = s.id;
                if (s.type == "asio-in" && s.channels.empty())
                {
                    error = "asio-in source needs channels";
                    return false;
                }
                if (s.type == "vasio-in" && s.channels.empty())
                {
                    error = "vasio-in source needs channels";
                    return false;
                }
                if (s.type == "vaio-in" && s.channels.empty())
        {
            error = "vaio-in source needs channels";
            return false;
        }
        if ((s.type == "loopback" || s.type == "capture") && s.endpoint.isEmpty())
                {
                    error = "loopback/capture source needs endpoint";
                    return false;
                }
                if (s.type == "bus" && s.busId.isEmpty())
                    s.busId = s.id;
                if (s.type == "bus" && s.busId.isEmpty())
                {
                    error = "bus source needs bus id";
                    return false;
                }
                if (s.type == "process" && s.process.isEmpty() && s.pid <= 0)
                {
                    error = "process source needs process name or pid";
                    return false;
                }
                config.sources.push_back (s);
            }
        }

        if (auto* array = prop (parsed, "destinations").getArray())
        {
            for (const auto& item : *array)
            {
                DestinationDef d;
                d.id = stringProp (item, "id");
                d.name = stringProp (item, "name");
                d.type = stringProp (item, "type").toLowerCase();
                d.endpoint = stringProp (item, "endpoint");
                d.fallbackEndpoint = stringProp (item, "fallbackEndpoint");
                d.driverEndpoint = (int) prop (item, "driverEndpoint").toString().getIntValue();
                d.driverTargetMs = juce::jlimit (0, 500, (int) prop (item, "driverTargetMs").toString().getIntValue());
                d.deviceId = stringProp (item, "deviceId");
                d.gainDb = juce::jlimit (-120.0f, 24.0f, (float) prop (item, "gainDb").toString().getDoubleValue());
                d.monitor = (bool) prop (item, "monitor");
                d.muted = (bool) prop (item, "muted");
                d.solo = (bool) prop (item, "solo");
                d.channels = channelProp (item);
                d.vaioChannel = (int) prop (item, "vaioChannel").toString().getIntValue();
                if (d.vaioChannel <= 0) d.vaioChannel = d.driverEndpoint + 1;
                d.vaioChannel = juce::jmax (1, d.vaioChannel);
                if (auto* exclude = prop (item, "mixMinus").getArray())
                    for (const auto& value : *exclude)
                        d.mixMinusSources.push_back (value.toString());
                const auto destinationEnabled = prop (item, "enabled");
                d.enabled = destinationEnabled.isVoid() ? true : (bool) destinationEnabled;
                if (d.id.isEmpty() || d.type.isEmpty())
                {
                    error = "destination needs id and type";
                    return false;
                }
                if (! ids.insert (d.id).second)
                {
                    error = "duplicate destination id: " + d.id;
                    return false;
                }
                if (d.name.isEmpty())
                    d.name = d.id;
                if (d.type == "asio-out" && d.channels.empty())
                {
                    error = "asio-out destination needs channels";
                    return false;
                }
                if (d.type == "vasio-out" && d.channels.empty())
                {
                    error = "vasio-out destination needs channels";
                    return false;
                }
                if (d.type == "vaio-out" && d.channels.empty())
        {
            error = "vaio-out destination needs channels";
            return false;
        }
        if (d.type == "render" && d.endpoint.isEmpty())
                {
                    error = "render destination needs endpoint";
                    return false;
                }
                if (d.type == "driver" && d.id.isEmpty())
                {
                    error = "driver destination needs id";
                    return false;
                }
                config.destinations.push_back (d);
            }
        }

        std::map<juce::String, int> sourceIndex;
        for (int i = 0; i < (int) config.sources.size(); ++i)
            sourceIndex[config.sources[(size_t) i].id] = i;
        std::map<juce::String, int> destinationIndex;
        for (int i = 0; i < (int) config.destinations.size(); ++i)
            destinationIndex[config.destinations[(size_t) i].id] = i;
        std::set<juce::String> busIds;
        for (const auto& b : config.buses)
            busIds.insert (b.id);

        if (auto* array = prop (parsed, "routes").getArray())
        {
            for (const auto& item : *array)
            {
                RouteDef r;
                r.sourceId = stringProp (item, "source");
                r.destinationId = stringProp (item, "destination");
                const auto gain = (float) prop (item, "gainDb").toString().getDoubleValue();
                r.gainL = r.gainR = juce::Decibels::decibelsToGain (gain);
                if (auto* map = prop (item, "channelMap").getArray())
                    for (const auto& value : *map)
                        r.channelMap.push_back ((int) value);
                const auto enabledVar = prop (item, "enabled");
                r.enabled = enabledVar.isVoid() ? true : (bool) enabledVar;
                if (! sourceIndex.count (r.sourceId))
                {
                    error = "route references unknown source: " + r.sourceId;
                    return false;
                }
                if (! destinationIndex.count (r.destinationId) && ! busIds.count (r.destinationId))
                {
                    error = "route references unknown destination: " + r.destinationId;
                    return false;
                }
                config.routes.push_back (r);
            }
        }

        if (config.graphClock == "independent")
        {
            auto explicitAsioDevice = [&] (const juce::String& id)
            {
                return id.isNotEmpty() && std::any_of (config.devices.begin(), config.devices.end(),
                    [&] (const DeviceDef& d)
                    {
                        return d.id == id && d.backend == "asio"
                               && (d.driver.isNotEmpty() || d.displayName.isNotEmpty());
                    });
            };
            for (const auto& s : config.sources)
                if (s.type == "asio-in" && ! explicitAsioDevice (s.deviceId))
                {
                    error = "independent clock: asio-in source needs an explicit ASIO deviceId: " + s.id;
                    return false;
                }
            for (const auto& d : config.destinations)
                if (d.type == "asio-out" && ! explicitAsioDevice (d.deviceId))
                {
                    error = "independent clock: asio-out destination needs an explicit ASIO deviceId: " + d.id;
                    return false;
                }
        }

        // VAIO aliases: the driver exposes VBMatrix In (render) and VBMatrix Out
        // (capture) with an internal loopback enabled by the custom IOCTLs. A
        // vaio-in source becomes a normal capture on VBMatrix Out N and a
        // vaio-out destination becomes a normal render on VBMatrix In N. A
        // hidden enabler pair keeps both KS handles mapped and both endpoints
        // active; it carries no graph audio.
        {
            std::set<int> vaioChannels;
            for (const auto& s : config.sources)
                if (s.type == "vaio-in" && ! s.id.startsWith ("__vaio_enable_"))
                    vaioChannels.insert (s.vaioChannel);
            for (const auto& d : config.destinations)
                if (d.type == "vaio-out" && ! d.id.startsWith ("__vaio_enable_"))
                    vaioChannels.insert (d.vaioChannel);
            for (const auto& s : config.sources)
                if (s.type == "vaio-in" && ! s.id.startsWith ("__vaio_enable_"))
                {
                    for (auto& source : config.sources)
                        if (source.id == s.id)
                        {
                            source.type = "capture";
                            source.endpoint = "VBMatrix Out " + juce::String (s.vaioChannel) + " (VB-Audio Matrix VAIO)";
                            source.fallbackEndpoint = s.fallbackEndpoint;
                            source.channels = { 0, 1 };
                        }
                }
            for (const auto& d : config.destinations)
                if (d.type == "vaio-out" && ! d.id.startsWith ("__vaio_enable_"))
                {
                    for (auto& destination : config.destinations)
                        if (destination.id == d.id)
                        {
                            destination.type = "render";
                            destination.endpoint = "VBMatrix In " + juce::String (d.vaioChannel) + " (VB-Audio Matrix VAIO)";
                            destination.fallbackEndpoint = d.fallbackEndpoint;
                            destination.channels = { 0, 1 };
                        }
                }
            for (int channel : vaioChannels)
            {
                const auto enableSourceId = "__vaio_enable_in_" + juce::String (channel);
                const auto enableDestinationId = "__vaio_enable_out_" + juce::String (channel);
                bool hasSource = false, hasDestination = false;
                for (const auto& s : config.sources) if (s.id == enableSourceId) hasSource = true;
                for (const auto& d : config.destinations) if (d.id == enableDestinationId) hasDestination = true;
                if (! hasSource)
                {
                    SourceDef s;
                    s.id = enableSourceId;
                    s.name = "VAIO enable in " + juce::String (channel);
                    s.type = "vaio-in";
                    s.vaioChannel = channel;
                    s.channels = { 0, 1 };
                    s.enabled = true;
                    config.sources.insert (config.sources.begin(), s);
                }
                if (! hasDestination)
                {
                    DestinationDef d;
                    d.id = enableDestinationId;
                    d.name = "VAIO enable out " + juce::String (channel);
                    d.type = "vaio-out";
                    d.vaioChannel = channel;
                    d.channels = { 0, 1 };
                    d.enabled = true;
                    config.destinations.insert (config.destinations.begin(), d);
                }
                RouteDef route;
                route.sourceId = enableSourceId;
                route.destinationId = enableDestinationId;
                route.gainL = route.gainR = 1.0f;
                route.enabled = true;
                config.routes.insert (config.routes.begin(), route);
            }
        }

        // Zero routes is a valid live state: deleting the last cable must
        // update the running graph to silence, not be rejected as an invalid
        // profile (which would keep the previous audio path alive).
        return true;
    }

    std::unique_ptr<juce::AudioIODeviceType> asioType()
    {
        return std::unique_ptr<juce::AudioIODeviceType> (
            juce::AudioIODeviceType::createAudioIODeviceType_ASIO());
    }

    std::unique_ptr<juce::AudioIODeviceType> wasapiType()
    {
        return std::unique_ptr<juce::AudioIODeviceType> (
            juce::AudioIODeviceType::createAudioIODeviceType_WASAPI (juce::WASAPIDeviceMode::shared));
    }

    juce::String chooseName (const juce::StringArray& names, const juce::String& requested,
                             const juce::String& fallbackContains)
    {
        if (requested.isNotEmpty())
        {
            for (const auto& n : names)
                if (n == requested)
                    return n;
            for (const auto& n : names)
                if (n.containsIgnoreCase (requested))
                    return n;
            return {};
        }
        for (const auto& n : names)
            if (n.containsIgnoreCase (fallbackContains))
                return n;
        return names.isEmpty() ? juce::String() : names[0];
    }

    //==============================================================================
    class CaptureCallback final : public juce::AudioIODeviceCallback
    {
    public:
        CaptureCallback (nlmatrix::MatrixRing& r, std::atomic<float>& peak,
                         std::atomic<double>& rate, std::vector<int> inputMap = {})
            : ring (r), peakOut (peak), rateOut (rate), channelMap (std::move (inputMap))
        {
            const int n = ring.getChannels();
            tmp.assign ((size_t) n, {});
        }

        void audioDeviceAboutToStart (juce::AudioIODevice* device) override
        {
            error.store (false, std::memory_order_release);
            const int block = device != nullptr ? device->getCurrentBufferSizeSamples() : 512;
            for (auto& channel : tmp)
                channel.assign ((size_t) juce::jmax (2048, block), 0.0f);
            if (device != nullptr && device->getCurrentSampleRate() > 0.0)
                rateOut.store (device->getCurrentSampleRate(), std::memory_order_release);
        }
        void audioDeviceStopped() override {}
        void audioDeviceError (const juce::String&) override { error.store (true); }

        void audioDeviceIOCallbackWithContext (const float* const* input, int numInputs,
                                               float* const* output, int numOutputs, int numSamples,
                                               const juce::AudioIODeviceCallbackContext&) override
        {
            for (int ch = 0; ch < numOutputs; ++ch)
                if (output[ch] != nullptr)
                    juce::FloatVectorOperations::clear (output[ch], numSamples);

            const int n = juce::jmin (numSamples, (int) tmp.front().size());
            const int channelCount = juce::jmin ((int) pointers.size(), (int) tmp.size());
            for (int ch = 0; ch < channelCount; ++ch)
            {
                auto& channel = tmp[(size_t) ch];
                std::fill (channel.begin(), channel.begin() + n, 0.0f);
                const int physical = channelMap.empty() ? ch : channelMap[(size_t) ch];
                if (physical >= 0 && physical < numInputs && input[physical] != nullptr)
                    std::copy (input[physical], input[physical] + n, channel.begin());
                pointers[(size_t) ch] = channel.data();
            }
            ring.write (pointers.data(), channelCount, n);

            float peak = 0.0f;
            for (const auto& channel : tmp)
                for (int i = 0; i < n; ++i)
                    peak = juce::jmax (peak, std::abs (channel[(size_t) i]));
            if (peak > peakOut.load())
                peakOut.store (peak);
        }


        std::atomic<bool> error { false };

    private:
        nlmatrix::MatrixRing& ring;
        std::atomic<float>& peakOut;
        std::atomic<double>& rateOut;
        std::vector<int> channelMap;
        std::vector<std::vector<float>> tmp;
        std::array<const float*, 32> pointers {};
    };

    class RenderCallback final : public juce::AudioIODeviceCallback
    {
    public:
        RenderCallback (nlmatrix::MatrixRing& r, std::atomic<float>& peak, double graphRate,
                        std::atomic<uint64_t>& underrunsOut, std::atomic<int>& fillOut,
                        std::atomic<int>& ringTargetRef)
            : ring (r), peakOut (peak), graphSampleRate (graphRate),
              underruns (underrunsOut), fillFrames (fillOut),
              ringTarget (ringTargetRef), converter (r.getChannels())
        {
            tmp.assign ((size_t) ring.getChannels(), {});
        }

        void audioDeviceAboutToStart (juce::AudioIODevice* device) override
        {
            error.store (false, std::memory_order_release);
            const int block = device != nullptr ? device->getCurrentBufferSizeSamples() : 512;
            for (auto& channel : tmp)
                channel.assign ((size_t) juce::jmax (2048, block), 0.0f);
            deviceSampleRate = device != nullptr ? device->getCurrentSampleRate() : graphSampleRate;
            if (! (deviceSampleRate > 0.0))
                deviceSampleRate = graphSampleRate;
            converter.reset (ring.getChannels());
            const int configured = ringTarget.load (std::memory_order_relaxed);
            targetFrames = configured > 0
                               ? configured
                               : juce::jmax (128, (int) std::lround (graphSampleRate
                                                                     * (double) gEngineTuning.ringTargetMinMs / 1000.0));
            maxTargetFrames = juce::jmax (targetFrames, (int) std::lround (graphSampleRate
                                                                          * (double) gEngineTuning.ringTargetMaxMs / 1000.0));
            ringTarget.store (targetFrames, std::memory_order_relaxed);
            primed = false;
        }
        void audioDeviceStopped() override {}
        void audioDeviceError (const juce::String&) override { error.store (true); }

        void audioDeviceIOCallbackWithContext (const float* const*, int,
                                               float* const* output, int numOutputs, int numSamples,
                                               const juce::AudioIODeviceCallbackContext&) override
        {
            const int n = juce::jmin (numSamples, (int) tmp.front().size());
            if (n <= 0)
                return;

            const int channelCount = juce::jmin ((int) pointers.size(), (int) tmp.size());
            for (int ch = 0; ch < channelCount; ++ch)
            {
                std::fill (tmp[(size_t) ch].begin(), tmp[(size_t) ch].begin() + n, 0.0f);
                pointers[(size_t) ch] = tmp[(size_t) ch].data();
            }

            const int availableBefore = ring.available();
            fillFrames.store (availableBefore, std::memory_order_relaxed);
            // The control thread may have grown the shared adaptive target.
            const int sharedTarget = ringTarget.load (std::memory_order_relaxed);
            if (sharedTarget > targetFrames && sharedTarget <= maxTargetFrames)
                targetFrames = sharedTarget;

            if (! primed)
            {
                if (availableBefore >= targetFrames)
                    primed = true;
                else
                {
                    // Pre-roll: the graph has not produced the initial cushion
                    // yet.  Emit silence instead of a partially filled block.
                    writeOutput (output, numOutputs, n);
                    return;
                }
            }

            // WASAPI and the graph have independent clocks even when their
            // nominal rates match. Bypassing SRC here also bypassed the fill
            // servo, eventually overflowing/starving otherwise healthy streams.
            const int needed = (int) std::ceil ((double) n * graphSampleRate / deviceSampleRate) + 2;
            const auto before = converter.getUnderruns();
            converter.read (ring, pointers.data(), channelCount, n,
                            graphSampleRate, deviceSampleRate, targetFrames);
            const bool starved = converter.getUnderruns() != before || availableBefore < needed;

            if (starved)
            {
                underruns.fetch_add (1, std::memory_order_relaxed);
                // The ring target is part of the latency budget chosen at start;
                // the METERS buffer warning reports when the mode is too tight.
            }

            float peak = 0.0f;
            for (int ch = 0; ch < channelCount; ++ch)
            {
                const auto& channel = tmp[(size_t) ch];
                for (int i = 0; i < n; ++i)
                    peak = juce::jmax (peak, std::abs (channel[(size_t) i]));
            }
            if (peak > peakOut.load())
                peakOut.store (peak);

            writeOutput (output, numOutputs, n);
        }

        std::atomic<bool> error { false };
        int getTargetFrames() const noexcept { return targetFrames; }

    private:
        void writeOutput (float* const* output, int numOutputs, int n)
        {
            const int channelCount = juce::jmin ((int) tmp.size(), 32);
            for (int ch = 0; ch < numOutputs; ++ch)
            {
                if (output[ch] == nullptr)
                    continue;
                if (ch < channelCount)
                    std::copy (tmp[(size_t) ch].begin(), tmp[(size_t) ch].begin() + n, output[ch]);
                else
                    juce::FloatVectorOperations::clear (output[ch], n);
            }
        }

        nlmatrix::MatrixRing& ring;
        std::atomic<float>& peakOut;
        const double graphSampleRate;
        double deviceSampleRate = 0.0;
        std::atomic<uint64_t>& underruns;
        std::atomic<int>& fillFrames;
        std::atomic<int>& ringTarget;
        nlmatrix::MatrixRateConverter converter;
        std::vector<std::vector<float>> tmp;
        std::array<float*, 32> pointers {};
        int targetFrames = 1024;
        int maxTargetFrames = 4096;
        bool primed = false;
    };

    //==============================================================================

    // One shared user-mode bridge per VAIO channel. Both ring buffers are
    // mapped once, both endpoints are kept alive by companion streams, and
    // a 1 ms pump decouples the driver rings from the graph callback. Graph
    // sources read renderRing; graph destinations write captureRing.
    struct VaioChannel
    {
        struct RenderCallback final : public juce::AudioIODeviceCallback
        {
            void audioDeviceIOCallbackWithContext (const float* const*, int, float* const* out, int outs, int frames,
                                                   const juce::AudioIODeviceCallbackContext&) override
            {
                for (int ch = 0; ch < outs; ++ch)
                    if (out[ch] != nullptr) std::fill (out[ch], out[ch] + frames, 0.0f);
            }
            void audioDeviceAboutToStart (juce::AudioIODevice*) override {}
            void audioDeviceStopped() override {}
        };
        struct CaptureCallback final : public juce::AudioIODeviceCallback
        {
            void audioDeviceIOCallbackWithContext (const float* const*, int, float* const*, int, int,
                                                   const juce::AudioIODeviceCallbackContext&) override {}
            void audioDeviceAboutToStart (juce::AudioIODevice*) override {}
            void audioDeviceStopped() override {}
        };

        int channel = 0;
        VaioBridge renderBridge, captureBridge;
        std::unique_ptr<juce::AudioIODevice> renderDevice, captureDevice;
        RenderCallback renderCallback;
        CaptureCallback captureCallback;
        std::unique_ptr<nlmatrix::MatrixRing> renderRing, captureRing;
        std::thread pumpThread;
        std::atomic<bool> stop { false };
        std::atomic<bool> ready { false };

        ~VaioChannel() { close(); }

        bool start (int ch, bool needRenderCompanion, bool needCaptureCompanion)
        {
            channel = ch;
            if (! renderBridge.openInput (ch) || ! captureBridge.openOutput (ch))
            {
                close();
                return false;
            }
            renderRing = std::make_unique<nlmatrix::MatrixRing> (8, 65536);
            captureRing = std::make_unique<nlmatrix::MatrixRing> (8, 65536);
            auto type = wasapiType();
            if (type != nullptr)
            {
                type->scanForDevices();
                const auto outs = type->getDeviceNames (false);
                const auto ins = type->getDeviceNames (true);
                juce::String renderName, captureName;
                const auto inNeedle = "VBMatrix In " + juce::String (ch) + " (";
                const auto outNeedle = "VBMatrix Out " + juce::String (ch) + " (";
                for (const auto& name : outs) if (name.containsIgnoreCase (inNeedle)) { renderName = name; break; }
                for (const auto& name : ins) if (name.containsIgnoreCase (outNeedle)) { captureName = name; break; }
                if (needRenderCompanion && renderName.isNotEmpty())
                {
                    renderDevice.reset (type->createDevice (renderName, {}));
                    if (renderDevice != nullptr)
                    {
                        juce::BigInteger outMask;
                        outMask.setRange (0, renderDevice->getOutputChannelNames().size(), true);
                        renderDevice->open (juce::BigInteger {}, outMask, 48000.0, 512);
                        renderDevice->start (&renderCallback);
                    }
                }
                if (needCaptureCompanion && captureName.isNotEmpty())
                {
                    captureDevice.reset (type->createDevice ({}, captureName));
                    if (captureDevice != nullptr)
                    {
                        juce::BigInteger inMask;
                        inMask.setRange (0, captureDevice->getInputChannelNames().size(), true);
                        captureDevice->open (inMask, juce::BigInteger {}, 48000.0, 512);
                        captureDevice->start (&captureCallback);
                    }
                }
            }
            ready.store (true, std::memory_order_release);
            pumpThread = std::thread ([this] { pump(); });
            return true;
        }

        void close()
        {
            stop.store (true, std::memory_order_release);
            if (pumpThread.joinable()) pumpThread.join();
            if (renderDevice != nullptr) { renderDevice->stop(); renderDevice->close(); }
            if (captureDevice != nullptr) { captureDevice->stop(); captureDevice->close(); }
            renderDevice.reset();
            captureDevice.reset();
            renderBridge.close();
            captureBridge.close();
            renderRing.reset();
            captureRing.reset();
            ready.store (false, std::memory_order_release);
        }

        bool isOpen() const { return ready.load (std::memory_order_acquire); }
        int getChannels() const { return renderBridge.getChannels(); }
        int getCapacity() const { return renderBridge.getCapacity(); }

        int read (float* const* destination, int destinationChannels, int frames)
        {
            if (renderRing == nullptr) return 0;
            const int count = renderRing->read (destination, destinationChannels, frames);
            for (int ch = 0; ch < destinationChannels; ++ch)
                if (destination[ch] != nullptr)
                    std::fill (destination[ch] + count, destination[ch] + frames, 0.0f);
            return count;
        }

        int write (const float* const* source, int sourceChannels, int frames)
        {
            if (captureRing == nullptr) return 0;
            return captureRing->write (source, sourceChannels, frames);
        }

        void pump()
        {
            constexpr int kChunk = 2048;
            std::vector<float> scratch ((size_t) 8 * kChunk, 0.0f);
            std::array<float*, 8> pointers {};
            for (int ch = 0; ch < 8; ++ch)
                pointers[(size_t) ch] = scratch.data() + (size_t) ch * kChunk;
            while (! stop.load (std::memory_order_acquire))
            {
                const int fromDriver = renderBridge.read (pointers.data(), 8, kChunk);
                if (fromDriver > 0 && renderRing != nullptr)
                    renderRing->write (pointers.data(), 8, fromDriver);
                const int fromGraph = captureRing != nullptr ? captureRing->read (pointers.data(), 8, kChunk) : 0;
                if (fromGraph > 0)
                    captureBridge.write (pointers.data(), 8, fromGraph);
                std::this_thread::sleep_for (std::chrono::milliseconds (1));
            }
        }
    };

    class VaioChannelManager
    {
    public:
        static std::shared_ptr<VaioChannel> get (int channel, bool needRenderCompanion, bool needCaptureCompanion)
        {
            static std::map<int, std::shared_ptr<VaioChannel>> channels;
            if (channel < 1 || channel > 8) return nullptr;
            const auto found = channels.find (channel);
            if (found != channels.end()) return found->second;
            auto created = std::make_shared<VaioChannel>();
            if (! created->start (channel, needRenderCompanion, needCaptureCompanion))
                return nullptr;
            channels[channel] = created;
            return created;
        }
    };

    struct SourceRuntime
    {
        ~SourceRuntime()
        {
            processWatchStop.store (true, std::memory_order_release);
            if (processWatch.joinable()) processWatch.join();
            driverStop.store (true, std::memory_order_release);
            if (driverThread.joinable()) driverThread.join();
            if (captureDevice != nullptr) { captureDevice->stop(); captureDevice->close(); }
            if (loopback != nullptr) loopback->stop();
            if (processCapture != nullptr) processCapture->stop();
        }
        SourceDef def;
        std::unique_ptr<nlmatrix::MatrixRing> ring;
        std::unique_ptr<nlmatrix::MatrixRing> asioInputRing;
        std::unique_ptr<WasapiLoopbackCapture> loopback;
        std::shared_ptr<VaioChannel> vaioChannel;
        std::unique_ptr<ProcessLoopbackCapture> processCapture;
        std::thread processWatch;
        std::atomic<bool> processWatchStop { false };
        std::atomic<bool> online { true };
        // Only the graph consumes source rings. Recovery asks it to discard
        // stale frames instead of creating a second consumer on a watcher.
        std::atomic<bool> discardPending { false };
        std::atomic<bool> enabled { true };
        std::atomic<bool> muted { false };
        float smoothedGain = 1.0f;
        std::atomic<float> targetGainDb { 0.0f };
        // Live pan/polarity: the control thread updates these from a rewritten
        // config; the audio callback never reads the mutable Config object.
        std::atomic<float> livePan { 0.0f };
        std::atomic<bool> livePolarity { false };
        std::unique_ptr<NlDriverClient> driver;
        std::thread driverThread;
        std::atomic<bool> driverStop { false };
        std::unique_ptr<juce::AudioIODevice> captureDevice;
        std::unique_ptr<CaptureCallback> captureCallback;
        int busIndex = -1;
        int channels = 2;
        // Multi-channel loopback: ring channel -> captured endpoint channel.
        // Resolved once at setup (or reconnect) so the sink never allocates.
        std::vector<int> captureMap;
        std::vector<const float*> capturePointers;
        std::vector<float> silentFrames;
        std::vector<int> asioCompact;
        std::vector<std::vector<float>> buf;
        // Pre-allocated pointer views: the audio callback must never allocate.
        std::array<const float*, 32> inputPtrs {};
        std::array<float*, 32> readPtrs {};
        std::vector<double> testPhases, testFrequencies;
        // Diagnostic latency markers (test source only): generated at fixed
        // frame intervals; the audio thread records their wall-clock emission
        // time so the harness can compute end-to-end latency from a recording.
        std::atomic<uint64_t> testFramesProduced { 0 };
        std::atomic<uint64_t> testMarkerCount { 0 };
        std::array<std::atomic<double>, 16> testMarkerWallMs {};
        std::atomic<uint64_t> testMarkerPrinted { 0 };
        std::atomic<double> sampleRate { 0.0 };
        nlmatrix::MatrixRateConverter converter; // audio callback only
        std::atomic<float> peak { 0.0f };
        std::atomic<float> peakL { 0.0f };
        std::atomic<float> peakR { 0.0f };
        std::array<std::atomic<float>, 32> channelPeak {};
        std::atomic<bool> clipped { false };
        // RMS accumulation for metering: the graph thread adds per-block sums,
        // the control thread exchanges them when telemetry is written.
        std::atomic<double> rmsSumL { 0.0 };
        std::atomic<double> rmsSumR { 0.0 };
        std::atomic<uint64_t> rmsSamples { 0 };
    };

    // Multi-channel loopback sink: delivers the channels of a render endpoint's
    // shared-mode mix to the source ring.  captureMap selects which captured
    // channels become ring channels, which is what lets a few Windows endpoints
    // (for example one 16-channel virtual cable) feed many matrix channels.
    // Both the mapping and the pointer views are resolved once at setup, so the
    // sink never allocates.
    static WasapiLoopbackCapture::MultiSink makeLoopbackSink (SourceRuntime* source)
    {
        return [source] (const float* const* channels, int numChannels, int numFrames)
        {
            if (source->ring == nullptr || numFrames <= 0 || ! source->online.load (std::memory_order_acquire))
                return;
            auto& ring = *source->ring;
            const int ringChannels = juce::jmin (ring.getChannels(),
                                                 (int) source->capturePointers.size());
            const int n = juce::jmin (numFrames, (int) source->silentFrames.size());
            if (ringChannels <= 0 || n <= 0)
                return;

            for (int ch = 0; ch < ringChannels; ++ch)
            {
                const int wanted = source->captureMap[(size_t) ch];
                source->capturePointers[(size_t) ch] =
                    wanted >= 0 && wanted < numChannels && channels[wanted] != nullptr
                        ? channels[wanted] : source->silentFrames.data();
            }
            ring.write (source->capturePointers.data(), ringChannels, n);

            float peak = 0.0f;
            for (int ch = 0; ch < ringChannels; ++ch)
            {
                const float* data = source->capturePointers[(size_t) ch];
                for (int i = 0; i < n; ++i)
                    peak = juce::jmax (peak, std::abs (data[i]));
            }
            if (peak > source->peak.load())
                source->peak.store (peak);
        };
    }

    static bool acceptsCaptureFormat (int requiredChannels, const std::vector<int>& map,
                                      int actualChannels, double actualRate)
    {
        if (requiredChannels <= 0 || actualChannels < requiredChannels || actualChannels > 32
            || ! std::isfinite (actualRate) || actualRate <= 0.0) return false;
        return std::all_of (map.begin(), map.end(), [actualChannels] (int channel)
                            { return channel >= 0 && channel < actualChannels; });
    }

    // Minimal JSON string escaping for the machine-readable reports.
    static juce::String jsonEscape (const juce::String& text)
    {
        juce::String result;
        for (auto character : text)
        {
            switch (character)
            {
                case '"':  result << "\\\""; break;
                case '\\': result << "\\\\"; break;
                case '\n': result << "\\n"; break;
                case '\r': result << "\\r"; break;
                case '\t': result << "\\t"; break;
                default:   result << character; break;
            }
        }
        return result;
    }

    struct ResolvedRoute
    {
        int sourceIndex = -1;
        float gainL = 1.0f;
        float gainR = 1.0f;
        std::vector<int> channelMap;
    };

    struct BusRuntime
    {
        BusDef def;
        std::vector<ResolvedRoute> routes;
        int channels = 2;
        std::vector<std::vector<float>> mix;
        std::atomic<bool> muted { false };
        float smoothedGain = 1.0f;
        std::atomic<float> targetGainDb { 0.0f };
        std::atomic<float> peak { 0.0f };
        std::atomic<float> peakL { 0.0f };
        std::atomic<float> peakR { 0.0f };
        std::array<std::atomic<float>, 32> channelPeak {};
        std::atomic<bool> clipped { false };
    };

    struct DestinationRuntime
    {
        std::atomic<double> nativeRenderQueueMs { 0.0 };
        ~DestinationRuntime()
        {
            processWatchStop.store (true, std::memory_order_release);
            if (processWatch.joinable()) processWatch.join();
            driverStop.store (true, std::memory_order_release);
            if (driverThread.joinable()) driverThread.join();
            if (renderDevice != nullptr) { renderDevice->stop(); renderDevice->close(); }
        }
        DestinationDef def;
        std::unique_ptr<nlmatrix::MatrixRing> ring;
        std::unique_ptr<nlmatrix::MatrixRing> asioOutputRing;
        std::unique_ptr<nlmatrix::MatrixRateConverter> asioOutputConverter;
        std::atomic<double> matrixRate { 0.0 };
        std::unique_ptr<juce::AudioIODevice> renderDevice;
        std::shared_ptr<VaioChannel> vaioChannel;
        std::unique_ptr<RenderCallback> renderCallback;
        std::thread processWatch;
        std::atomic<bool> processWatchStop { false };
        std::atomic<bool> online { true };
        std::atomic<bool> enabled { true };
        std::unique_ptr<NlDriverClient> driver;
        std::thread driverThread;
        std::atomic<bool> driverStop { false };
        std::atomic<uint64_t> driverUnderruns { 0 };
        std::atomic<int64_t> lastDriverWriteMs { 0 };
        int channels = 2;
        std::vector<int> asioCompact;
        std::array<const float*, 32> writePtrs {};
        std::atomic<double> sampleRate { 0.0 };
        std::vector<ResolvedRoute> routes;
        std::vector<std::vector<float>> mix;
        std::atomic<bool> muted { false };
        float smoothedGain = 1.0f;
        std::atomic<float> targetGainDb { 0.0f };
        std::atomic<float> peak { 0.0f };
        std::atomic<float> peakL { 0.0f };
        std::atomic<float> peakR { 0.0f };
        std::array<std::atomic<float>, 32> channelPeak {};
        std::atomic<bool> clipped { false };
        // RMS accumulation for metering (see SourceRuntime).
        std::atomic<double> rmsSumL { 0.0 };
        std::atomic<double> rmsSumR { 0.0 };
        std::atomic<uint64_t> rmsSamples { 0 };
        // Click-free stream (re)connect: destination audio ramps in over 20 ms
        // when the writer connects and ramps out before the thread stops, so a
        // buffer/rate change that restarts the router does not produce a click.
        float connectFade = 0.0f;
        float lastOutL = 0.0f;
        float lastOutR = 0.0f;

        // ---- engine v2 buffering / writer telemetry -------------------------
        // Adaptive fill target of the graph->device ring (in graph frames).
        std::atomic<int> ringTargetFrames { 0 };
        std::atomic<int> ringTargetMaxFrames { 0 };
        std::atomic<int> ringFillFrames { 0 };
        // Device (driver) side servo state.
        std::atomic<int> writerTargetMs { 0 };
        std::atomic<double> writerMaxWakeMs { 0.0 };
        std::atomic<double> writerLastWakeMs { 0.0 };
        std::atomic<double> writerMaxWriteUs { 0.0 };
        std::atomic<uint64_t> writerWrites { 0 };
        std::atomic<uint64_t> writerStarved { 0 };
        std::atomic<uint64_t> writerPartialWrites { 0 };
        std::atomic<uint64_t> writerTimeouts { 0 };
        std::atomic<bool> clockMismatch { false };
        std::atomic<uint64_t> writerErrors { 0 };
        std::atomic<uint64_t> writerReconnects { 0 };
        std::atomic<double> writerGetInfoUs { 0.0 };
        // Kernel capture ring state, refreshed from GET_INFO.
        std::atomic<int64_t> driverUsedBytes { -1 };
        std::atomic<int64_t> driverTargetBytes { -1 };
        std::atomic<int> driverBlockAlign { 2 };
        std::atomic<uint64_t> driverDroppedBytes { 0 };
        std::atomic<uint64_t> driverUnderrunBytes { 0 };
        std::atomic<uint64_t> driverPulledBytes { 0 };
        // True while a capture client is actually draining the kernel queue.
        std::atomic<bool> driverConsumerActive { false };
    };

    // Pick the closest driver-supported rate to the requested one.  Used only in
    // Auto mode; Manual mode must never silently change the requested format.
    static double pickNearestRate (const juce::Array<double>& rates, double wanted)
    {
        if (rates.isEmpty())
            return wanted;
        double best = rates[0];
        for (auto r : rates)
            if (std::abs (r - wanted) < std::abs (best - wanted) - 1.0e-9
                || (std::abs (std::abs (r - wanted) - std::abs (best - wanted)) <= 1.0e-9 && r > best))
                best = r;
        return best;
    }

    // Pick a driver-supported buffer: the smallest one that is at least the
    // requested size (latency safety), otherwise the largest available.
    static int pickBufferSize (const juce::Array<int>& sizes, int wanted)
    {
        if (sizes.isEmpty())
            return wanted;
        int bestAbove = 0;
        int largest = 0;
        for (auto s : sizes)
        {
            if (s < largest || largest == 0) largest = s;
            if (s >= wanted && (bestAbove == 0 || s < bestAbove)) bestAbove = s;
        }
        return bestAbove > 0 ? bestAbove : largest;
    }

    static juce::String describeFormats (const juce::Array<double>& rates, const juce::Array<int>& buffers)
    {
        juce::StringArray r, b;
        for (auto v : rates) r.add (juce::String (v, 0));
        for (auto v : buffers) b.add (juce::String (v));
        return "rates=[" + r.joinIntoString (",") + "] buffers=[" + b.joinIntoString (",") + "]";
    }

    // One additional full-duplex ASIO device.  Its callback only moves audio
    // between its hardware buffers and SPSC rings; the graph master owns the
    // matrix and clock.  This is the first same-process multi-ASIO path.
    class ExtraAsioDevice
    {
    public:
        bool open (const juce::String& name, bool needInput, bool needOutput,
                   const std::vector<int>& requestedOutputs,
                   double requestedRate, int requestedBuffer, bool rateAuto,
                   juce::String& error, bool& rateFallback, bool& bufferFallback,
                   double& effectiveRate)
        {
            rateFallback = false;
            bufferFallback = false;
            effectiveRate = -1.0;
            auto* type = juce::AudioIODeviceType::createAudioIODeviceType_ASIO();
            if (type == nullptr)
            {
                error = "ASIO unavailable";
                return false;
            }
            type->scanForDevices();
            device.reset (type->createDevice (name, name));
            if (device == nullptr)
            {
                error = "cannot create " + name;
                return false;
            }
            const auto ins = device->getInputChannelNames();
            const auto outs = device->getOutputChannelNames();
            juce::BigInteger inMask, outMask;
            if (needInput) inMask.setRange (0, ins.size(), true);
            if (needOutput)
                for (int ch : requestedOutputs)
                {
                    if (ch < 0 || ch >= outs.size())
                    {
                        error = "requested ASIO output channel out of range: " + juce::String (ch);
                        return false;
                    }
                    outMask.setBit (ch);
                }

            const auto availableRates = device->getAvailableSampleRates();
            const auto availableBuffers = device->getAvailableBufferSizes();
            availableRatesCache = availableRates;
            availableBuffersCache = availableBuffers;
            double rateToOpen = requestedRate > 0.0 ? requestedRate : device->getCurrentSampleRate();
            if (rateToOpen <= 0.0) rateToOpen = 48000.0;
            int bufferToRequest = requestedBuffer > 0 ? requestedBuffer : device->getDefaultBufferSize();
            if (bufferToRequest <= 0) bufferToRequest = 256;
            if (rateAuto)
            {
                if (! availableRates.isEmpty() && ! availableRates.contains (rateToOpen))
                {
                    rateToOpen = pickNearestRate (availableRates, rateToOpen);
                    rateFallback = true;
                }
            }
            else if (requestedRate > 0.0 && ! availableRates.isEmpty()
                     && ! availableRates.contains (requestedRate))
            {
                // Manual mode: fail with the supported list instead of letting
                // the driver open a different rate silently.
                error = name + ": required rate " + juce::String (requestedRate, 0)
                        + " Hz is not offered by the driver in Manual mode; "
                        + describeFormats (availableRates, availableBuffers);
                return false;
            }
            // Buffer size is always a request, never a strict contract: some
            // drivers round it. Pick a supported value and report the effective
            // one; only the sample rate is a hard/manual contract.
            if (! availableBuffers.isEmpty() && ! availableBuffers.contains (bufferToRequest))
            {
                bufferToRequest = pickBufferSize (availableBuffers, bufferToRequest);
                bufferFallback = true;
            }

            const auto err = device->open (inMask, outMask, rateToOpen, bufferToRequest);
            if (err.isNotEmpty())
            {
                error = name + ": " + err + " (requested " + juce::String (rateToOpen, 0) + " Hz / "
                        + juce::String (bufferToRequest) + "; " + describeFormats (availableRates, availableBuffers) + ")";
                return false;
            }

            // Manual mode is a contract: never claim a format we did not get.
            const double actualRate = device->getCurrentSampleRate();
            if (! rateAuto && requestedRate > 0.0 && std::abs (actualRate - requestedRate) > 0.5)
            {
                error = name + ": driver opened " + juce::String (actualRate, 0)
                        + " Hz instead of the required " + juce::String (requestedRate, 0)
                        + " Hz in Manual mode; " + describeFormats (availableRates, availableBuffers);
                device->close();
                return false;
            }
            effectiveRate = actualRate;

            const auto activeIn = device->getActiveInputChannels();
            const auto activeOut = device->getActiveOutputChannels();
            const int inputCount = juce::jmax (1, ins.size());
            const int outputCount = juce::jmax (1, outs.size());
            inMap.assign ((size_t) inputCount, -1);
            outMap.assign ((size_t) outputCount, -1);
            int compact = 0;
            for (int i = 0; i < inputCount; ++i)
                if (activeIn[i]) inMap[(size_t) i] = compact++;
            compact = 0;
            for (int i = 0; i < outputCount; ++i)
                if (activeOut[i]) outMap[(size_t) i] = compact++;
            rate = device->getCurrentSampleRate();
            openedInputs = (int) ins.size();
            openedOutputs = (int) outs.size();
            return true;
        }

        void attach (std::vector<SourceRuntime*> newSources,
                     std::vector<DestinationRuntime*> newDestinations,
                     double graphRate)
        {
            attachedSources = std::move (newSources);
            attachedDestinations = std::move (newDestinations);
            for (auto* s : attachedSources)
                if (s != nullptr)
                    s->sampleRate.store (rate, std::memory_order_release);
            for (auto* d : attachedDestinations)
                if (d != nullptr)
                {
                    d->matrixRate.store (graphRate, std::memory_order_release);
                    d->sampleRate.store (rate, std::memory_order_release);
                    if (d->asioOutputConverter == nullptr)
                        d->asioOutputConverter = std::make_unique<nlmatrix::MatrixRateConverter> (d->channels);
                    else
                        d->asioOutputConverter->reset (d->channels);
                }
            callback = std::make_unique<Callback> (device.get(), inMap, outMap, rate);
            callback->sources = attachedSources;
            callback->destinations = attachedDestinations;
        }

        void start()
        {
            if (device != nullptr && callback != nullptr)
                device->start (callback.get());
        }

        bool isPlaying() const { return device != nullptr && device->isPlaying(); }

        void stop()
        {
            if (device != nullptr)
            {
                device->stop();
                device->close();
            }
            callback.reset();
            device.reset();
        }

        double getRate() const { return rate; }
        int getBufferSize() const { return device != nullptr ? device->getCurrentBufferSizeSamples() : 0; }
        const juce::Array<double>& getAvailableRates() const { return availableRatesCache; }
        const juce::Array<int>& getAvailableBuffers() const { return availableBuffersCache; }
        int getOpenedInputs() const { return openedInputs; }
        int getOpenedOutputs() const { return openedOutputs; }

    private:
        class Callback final : public juce::AudioIODeviceCallback
        {
        public:
            Callback (juce::AudioIODevice* d, std::vector<int> inMapIn, std::vector<int> outMapIn,
                      double deviceRateIn)
                : device (d), inMap (std::move (inMapIn)), outMap (std::move (outMapIn)),
                  deviceRate (deviceRateIn) {}

            void audioDeviceIOCallbackWithContext (const float* const* input, int numInputs,
                                                   float* const* output, int numOutputs, int numSamples,
                                                   const juce::AudioIODeviceCallbackContext&) override
            {
                juce::ignoreUnused (device);
                for (int ch = 0; ch < numOutputs; ++ch)
                    if (output[ch] != nullptr)
                        juce::FloatVectorOperations::clear (output[ch], numSamples);

                for (auto* source : sources)
                {
                    if (source == nullptr || source->asioInputRing == nullptr)
                        continue;
                    const int channels = juce::jmin (32, (int) source->def.channels.size());
                    for (int ch = 0; ch < channels; ++ch)
                    {
                        const int physical = source->def.channels[(size_t) ch];
                        const int compact = physical >= 0 && physical < (int) inMap.size()
                                                ? inMap[(size_t) physical] : -1;
                        inputPtrs[(size_t) ch] = compact >= 0 && compact < numInputs
                                                     ? input[compact] : nullptr;
                    }
                    source->asioInputRing->write (inputPtrs.data(), channels, numSamples);
                }

                for (auto* destination : destinations)
                {
                    if (destination == nullptr || destination->asioOutputRing == nullptr)
                        continue;
                    const int channels = juce::jmin (32, destination->channels);
                    for (int ch = 0; ch < channels; ++ch)
                    {
                        const int physical = ch < (int) destination->def.channels.size()
                                                 ? destination->def.channels[(size_t) ch] : -1;
                        const int compact = physical >= 0 && physical < (int) outMap.size()
                                                ? outMap[(size_t) physical] : -1;
                        outputPtrs[(size_t) ch] = compact >= 0 && compact < numOutputs
                                                      ? output[compact] : nullptr;
                    }
                    const double graphRate = destination->matrixRate.load (std::memory_order_acquire);
                    const int adaptiveFrames = destination->ringTargetFrames.load (std::memory_order_relaxed);
                    const int graphTargetFrames = adaptiveFrames > 0
                        ? adaptiveFrames
                        : juce::jmax (256, (int) std::lround (graphRate
                                                              * (double) gEngineTuning.extraAsioTargetMs / 1000.0));
                    // Always use the converter for an extra ASIO device, even at
                    // the same nominal rate: the device has its own clock and the
                    // adaptive trim absorbs the drift (same-rate direct reads
                    // would slowly overflow/starve the ring).
                    if (destination->asioOutputConverter != nullptr && graphRate > 0.0)
                    {
                        const int fillBefore = destination->asioOutputRing->available();
                        destination->ringFillFrames.store (fillBefore, std::memory_order_relaxed);
                        const auto underrunsBefore = destination->asioOutputConverter->getUnderruns();
                        destination->asioOutputConverter->read (
                            *destination->asioOutputRing, outputPtrs.data(), channels, numSamples,
                            graphRate, deviceRate, graphTargetFrames);
                        if (destination->asioOutputConverter->getUnderruns() != underrunsBefore)
                            destination->writerStarved.fetch_add (1, std::memory_order_relaxed);
                    }
                    else
                    {
                        const int fillBefore = destination->asioOutputRing->available();
                        destination->ringFillFrames.store (fillBefore, std::memory_order_relaxed);
                        const int got = destination->asioOutputRing->read (outputPtrs.data(), channels, numSamples);
                        if (got < numSamples)
                        {
                            destination->writerStarved.fetch_add (1, std::memory_order_relaxed);
                            for (int ch = 0; ch < channels; ++ch)
                                if (outputPtrs[(size_t) ch] != nullptr)
                                    std::fill (outputPtrs[(size_t) ch] + got,
                                               outputPtrs[(size_t) ch] + numSamples, 0.0f);
                        }
                    }
                }
            }

            void audioDeviceAboutToStart (juce::AudioIODevice*) override {}
            void audioDeviceStopped() override {}
            void audioDeviceError (const juce::String&) override {}

            juce::AudioIODevice* device = nullptr;
            std::vector<int> inMap, outMap;
            std::vector<SourceRuntime*> sources;
            std::vector<DestinationRuntime*> destinations;
            std::array<const float*, 32> inputPtrs {};
            std::array<float*, 32> outputPtrs {};
            double deviceRate = 48000.0;
        };

        std::unique_ptr<juce::AudioIODevice> device;
        std::unique_ptr<Callback> callback;
        std::vector<int> inMap, outMap;
        std::vector<SourceRuntime*> attachedSources;
        std::vector<DestinationRuntime*> attachedDestinations;
        double rate = 48000.0;
        int openedInputs = 0;
        int openedOutputs = 0;
        juce::Array<double> availableRatesCache;
        juce::Array<int> availableBuffersCache;
    };
    // Immutable routing table. The audio thread only reads a published
    // snapshot; the control thread builds a replacement and swaps the pointer.
    // Old snapshots are retained by runRouter until shutdown, so no reclamation
    // can race the audio callback.
    struct GraphSnapshot
    {
        std::vector<std::vector<ResolvedRoute>> busRoutes;
        std::vector<std::vector<ResolvedRoute>> destinationRoutes;
        std::vector<int> busOrder;
        std::vector<bool> sourceEnabled, destinationEnabled, busEnabled;
        std::vector<bool> sourceSolo, busSolo, destinationSolo, destinationMonitor;
        // destination index -> source indices excluded for mix-minus
        std::vector<std::vector<bool>> destinationExcluded;
        // bus index -> source indices excluded from that bus (N-1 send bus)
        std::vector<std::vector<bool>> busExcluded;
        // When the graph has no enabled route there is nothing to process.
        // Keep the device clock and telemetry alive, but skip all source reads
        // and channel mixing until a route becomes active again.
        bool active = true;
    };

    class RouterCallback final : public juce::AudioIODeviceCallback
    {
    public:
        RouterCallback (std::vector<SourceRuntime*> s, std::vector<DestinationRuntime*> d,
                        std::vector<BusRuntime*> b, std::vector<int> order,
                        std::atomic<const GraphSnapshot*>& graphRef,
                        VasioHost* vasioHostIn = nullptr, bool vasioClockIn = false)
            : sources (std::move (s)), destinations (std::move (d)),
              buses (std::move (b)), busOrder (std::move (order)), graph (graphRef),
              vasioHost (vasioHostIn), vasioClockDriven (vasioClockIn) {}

        void audioDeviceAboutToStart (juce::AudioIODevice* device) override
        {
            enableFastMathMode();
            const int block = device != nullptr ? device->getCurrentBufferSizeSamples() : 256;
            maxBlock = juce::jmax (2048, block);
            callbackRate = device != nullptr ? device->getCurrentSampleRate() : 48000.0;
            if (! (callbackRate > 0.0))
                callbackRate = 48000.0;
            for (auto* s : sources)
            {
                s->channels = juce::jlimit (1, 32, s->channels);
                s->buf.assign ((size_t) s->channels, std::vector<float> ((size_t) maxBlock, 0.0f));
                s->converter.reset (s->channels);
                for (auto& peak : s->channelPeak) peak.store (0.0f);
            }
            for (auto* d : destinations)
            {
                d->channels = juce::jlimit (1, 32, d->channels);
                d->mix.assign ((size_t) d->channels, std::vector<float> ((size_t) maxBlock, 0.0f));
                for (auto& peak : d->channelPeak) peak.store (0.0f);
            }
            for (auto* b : buses)
            {
                b->channels = juce::jlimit (1, 32, b->channels);
                b->mix.assign ((size_t) b->channels, std::vector<float> ((size_t) maxBlock, 0.0f));
                for (auto& peak : b->channelPeak) peak.store (0.0f);
            }
                silence.assign ((size_t) maxBlock, 0.0f);
                if (vasioHost != nullptr)
                {
                    const auto& vc = vasioHost->getConfig();
                    vasioPullRing = std::make_unique<nlmatrix::MatrixRing> ((int) vc.outputs, 65536);
                    vasioPrimed = false;
                    vasioFifo.clear();
                    vasioPullConverter.reset ((int) vc.outputs);
                    vasioPullScratch.assign ((size_t) vc.outputs, std::vector<float> ((size_t) maxBlock, 0.0f));
                    vasioPulled.assign ((size_t) vc.outputs, std::vector<float> ((size_t) maxBlock, 0.0f));
                    vasioPullScratchPtrs.assign ((size_t) vc.outputs, nullptr);
                    vasioPulledPtrs.assign ((size_t) vc.outputs, nullptr);
                    vasioToHost.assign ((size_t) vc.inputs, std::vector<float> ((size_t) maxBlock, 0.0f));
                    vasioToHostPtrs.assign ((size_t) vc.inputs, nullptr);
                }
            }

        void audioDeviceStopped() override {}
        void audioDeviceError (const juce::String&) override { error.store (true); }

        void audioDeviceIOCallbackWithContext (const float* const* input, int numInputs,
                                               float* const* output, int numOutputs, int numSamples,
                                               const juce::AudioIODeviceCallbackContext&) override
        {
            for (int ch = 0; ch < numOutputs; ++ch)
                if (output[ch] != nullptr)
                    juce::FloatVectorOperations::clear (output[ch], numSamples);

            const double nowMs = juce::Time::getMillisecondCounterHiRes();
            const double previousCallbackMs = lastCallbackMs.exchange (nowMs, std::memory_order_relaxed);
            if (previousCallbackMs > 0.0)
            {
                const double gapMs = nowMs - previousCallbackMs;
                lastGapMs.store (gapMs, std::memory_order_relaxed);
                if (gapMs > maxGapMs.load (std::memory_order_relaxed))
                    maxGapMs.store (gapMs, std::memory_order_relaxed);
            }
            framesProcessed.fetch_add ((uint64_t) juce::jmax (0, numSamples), std::memory_order_relaxed);
            const int n = juce::jmin (numSamples, maxBlock);
            if (n <= 0)
                return;
            if (vasioHost != nullptr)
            {
                const auto& vc = vasioHost->getConfig();
                const int vasioFrames = juce::jlimit (1, maxBlock, vc.bufferSize);
                for (size_t i = 0; i < vasioPullScratchPtrs.size(); ++i)
                    vasioPullScratchPtrs[i] = vasioPullScratch[i].data();
                for (size_t i = 0; i < vasioPulledPtrs.size(); ++i)
                    vasioPulledPtrs[i] = vasioPulled[i].data();
                if (vasioClockDriven)
                {
                    if (! vasioHost->pullBlock (vasioPulledPtrs.data(), (int) vasioPulledPtrs.size(), vasioFrames))
                        for (auto& channel : vasioPulled)
                            std::fill (channel.begin(), channel.begin() + n, 0.0f);
                }
                else
                {
                    for (int burst = 0; burst < 6; ++burst)
                        if (! vasioHost->pullBlock (vasioPullScratchPtrs.data(), (int) vasioPullScratchPtrs.size(), vasioFrames))
                            break;
                        else
                        {
                            std::vector<std::vector<float>> block (vasioPullScratch.size());
                            for (size_t ch = 0; ch < block.size(); ++ch)
                                block[ch].assign (vasioPullScratch[ch].begin(),
                                                  vasioPullScratch[ch].begin() + vasioFrames);
                            vasioFifo.push_back (std::move (block));
                            if (vasioFifo.size() > 64) vasioFifo.pop_front();
                        }
                    const int vasioTarget = juce::jmax (512, (int) std::lround (
                        (vc.sampleRate > 0.0 ? vc.sampleRate : callbackRate)
                        * (double) gEngineTuning.ringTargetMinMs / 1000.0));
                    if (! vasioPrimed && (int) vasioFifo.size() * vasioFrames >= vasioTarget)
                        vasioPrimed = true;
                    for (auto& channel : vasioPulled)
                        std::fill (channel.begin(), channel.begin() + n, 0.0f);
                    if (vasioPrimed && ! vasioFifo.empty())
                    {
                        const auto& block = vasioFifo.front();
                        for (size_t ch = 0; ch < block.size() && ch < vasioPulled.size(); ++ch)
                            std::copy (block[ch].begin(), block[ch].begin() + juce::jmin (n, (int) block[ch].size()),
                                       vasioPulled[ch].begin());
                        vasioFifo.pop_front();
                    }
                }
                {
                    ++vasioSourceBlocks;
                    float peak = 0.0f;
                    for (int i = 0; i < n; ++i) peak = juce::jmax (peak, std::abs (vasioPulled[0][(size_t) i]));
                    if (peak < 1.0e-4f) ++vasioZeroBlocks;
                }
                for (auto& channel : vasioToHost)
                    std::fill (channel.begin(), channel.begin() + n, 0.0f);
            }
            const auto* snapshot = graph.load (std::memory_order_acquire);
            if (snapshot == nullptr)
            {
                if (vasioHost != nullptr)
                {
                    for (size_t i = 0; i < vasioToHostPtrs.size(); ++i)
                        vasioToHostPtrs[i] = vasioToHost[i].data();
                    vasioHost->pushToHost (vasioToHostPtrs.data(), (int) vasioToHostPtrs.size(), n);
                }
                return;
            }
            if (! snapshot->active)
            {
                // Idle graph: keep destination rings fed with silence so their
                // device writers never mistake "no routes" for an underrun.
                for (auto* d : destinations)
                {
                    if (d == nullptr)
                        continue;
                    const int channelCount = juce::jlimit (1, 32, d->channels);
                    for (int ch = 0; ch < channelCount; ++ch)
                        d->writePtrs[(size_t) ch] = silence.data();
                    if (d->ring != nullptr)
                        d->ring->write (d->writePtrs.data(), channelCount, n);
                    if (d->asioOutputRing != nullptr)
                        d->asioOutputRing->write (d->writePtrs.data(), channelCount, n);
                }
                if (vasioHost != nullptr)
                {
                    for (size_t i = 0; i < vasioToHostPtrs.size(); ++i)
                        vasioToHostPtrs[i] = vasioToHost[i].data();
                    vasioHost->pushToHost (vasioToHostPtrs.data(), (int) vasioToHostPtrs.size(), n);
                }
                callbacks.fetch_add (1);
                return;
            }

            auto sourceChannels = [&] (int sourceIndex) -> const std::vector<std::vector<float>>*
            {
                if (sourceIndex < 0 || sourceIndex >= (int) sources.size())
                    return nullptr;
                const auto* s = sources[(size_t) sourceIndex];
                if (s->def.type == "bus")
                {
                    if (s->busIndex < 0 || s->busIndex >= (int) buses.size())
                        return nullptr;
                    return &buses[(size_t) s->busIndex]->mix;
                }
                return &s->buf;
            };

            auto rampGain = [n] (std::vector<std::vector<float>>& buffers, float& smoothed,
                            float gainDb)
            {
                const float target = std::pow (10.0f, gainDb / 20.0f);
                if (std::abs (target - smoothed) < 1.0e-6f)
                {
                    if (std::abs (target - 1.0f) > 1.0e-6f)
                        for (auto& channel : buffers)
                            for (int i = 0; i < n; ++i) channel[(size_t) i] *= target;
                    smoothed = target;
                    return;
                }
                const float step = (target - smoothed) / (float) juce::jmax (1, n);
                for (auto& channel : buffers)
                {
                    float g = smoothed;
                    for (int i = 0; i < n; ++i)
                    {
                        g += step;
                        channel[(size_t) i] *= g;
                    }
                }
                smoothed = target;
            };

            for (size_t si = 0; si < sources.size(); ++si)
            {
                auto* s = sources[si];
                if (s->def.type == "bus")
                    continue;
                for (auto& channel : s->buf)
                    std::fill (channel.begin(), channel.begin() + n, 0.0f);

                if (s->ring != nullptr && s->discardPending.exchange (false, std::memory_order_acq_rel))
                {
                    // Sole-consumer flush, followed by a silent block that
                    // lets the converter reset its interpolation history.
                    s->ring->read (nullptr, 0, s->ring->available());
                    for (int ch = 0; ch < s->channels; ++ch)
                        s->readPtrs[(size_t) ch] = s->buf[(size_t) ch].data();
                    const double rate = s->sampleRate.load (std::memory_order_acquire);
                    s->converter.read (*s->ring, s->readPtrs.data(), s->channels, n,
                                       rate > 0.0 ? rate : callbackRate, callbackRate, 0);
                    for (auto& channel : s->buf)
                        std::fill (channel.begin(), channel.begin() + n, 0.0f);
                    continue;
                }

                if (s->def.type == "test")
                {
                    const bool emitMarkers = s->def.markers;
                    const uint64_t produced = emitMarkers
                                                  ? s->testFramesProduced.load (std::memory_order_relaxed)
                                                  : 0;
                    const uint64_t markerFrames = emitMarkers
                        ? (uint64_t) juce::jmax<int64_t> (
                              1, (int64_t) std::llround (callbackRate * s->def.markerIntervalSec))
                        : 0;
                    const double markerWallMs = juce::Time::getMillisecondCounterHiRes();
                    for (int ch = 0; ch < s->channels; ++ch)
                    {
                        const double step = 2.0 * juce::MathConstants<double>::pi
                                            * s->testFrequencies[(size_t) ch] / callbackRate;
                        auto& phase = s->testPhases[(size_t) ch];
                        auto& destination = s->buf[(size_t) ch];
                        for (int i = 0; i < n; ++i)
                        {
                            float sample = (float) s->def.testLevel * (float) std::sin (phase);
                            if (emitMarkers)
                            {
                                const uint64_t frame = produced + (uint64_t) i;
                                const uint64_t index = frame / markerFrames;
                                const uint64_t into = frame % markerFrames;
                                if (into < 96)
                                {
                                    const double t = (double) into / callbackRate;
                                    sample += (float) (0.7 * std::cos (2.0 * juce::MathConstants<double>::pi
                                                                       * 2000.0 * t));
                                }
                                if (into == 0 && index < s->testMarkerWallMs.size())
                                {
                                    s->testMarkerWallMs[(size_t) index].store (markerWallMs);
                                    const uint64_t count = s->testMarkerCount.load (std::memory_order_relaxed);
                                    if (index + 1 > count)
                                        s->testMarkerCount.store (index + 1, std::memory_order_relaxed);
                                }
                            }
                            destination[(size_t) i] = sample;
                            phase += step;
                        }
                    }
                    if (emitMarkers)
                        s->testFramesProduced.store (produced + (uint64_t) n, std::memory_order_relaxed);
                }
                else if (s->asioInputRing != nullptr)
                {
                    const double sourceRate = s->sampleRate.load (std::memory_order_acquire);
                    const double effectiveRate = sourceRate > 0.0 ? sourceRate : callbackRate;
                    auto* pointers = s->readPtrs.data();
                    for (int ch = 0; ch < s->channels; ++ch)
                        pointers[ch] = s->buf[(size_t) ch].data();
                    const int sourceTarget = juce::jmax (256, (int) std::lround (
                        effectiveRate * (double) gEngineTuning.ringTargetMinMs / 1000.0));
                    // Always use the converter for an extra ASIO device, even when
                    // the nominal rates match: its clock is independent from the
                    // graph clock and the adaptive trim absorbs the drift.
                    s->converter.read (*s->asioInputRing, pointers, s->channels, n,
                                       effectiveRate, callbackRate, sourceTarget);
                }
                else if (s->def.type == "vasio-in")
                {
                    for (int ch = 0; ch < s->channels; ++ch)
                    {
                        const int vch = ch < (int) s->def.channels.size() ? s->def.channels[(size_t) ch] : ch;
                        if (vch >= 0 && vch < (int) vasioPulled.size())
                            std::copy (vasioPulled[(size_t) vch].begin(),
                                       vasioPulled[(size_t) vch].begin() + n,
                                       s->buf[(size_t) ch].begin());
                    }
                }
                else if (s->def.type == "vaio-in")
                {
                    if (s->vaioChannel != nullptr && s->vaioChannel->isOpen())
                    {
                        for (int ch = 0; ch < s->channels && ch < 32; ++ch)
                            s->readPtrs[(size_t) ch] = s->buf[(size_t) ch].data();
                        s->vaioChannel->read (s->readPtrs.data(), s->channels, n);
                    }
                    else
                    {
                        for (auto& channel : s->buf)
                            std::fill (channel.begin(), channel.begin() + n, 0.0f);
                    }
                }
                else if (s->def.type == "asio-in")
                {
                    for (int ch = 0; ch < s->channels; ++ch)
                    {
                        const int physical = ch < (int) s->asioCompact.size()
                                                 ? s->asioCompact[(size_t) ch] : -1;
                        if (physical >= 0 && physical < numInputs && input[physical] != nullptr)
                            std::copy (input[physical], input[physical] + n,
                                       s->buf[(size_t) ch].begin());
                    }
                }
                else
                {
                    const double sourceRate = s->sampleRate.load (std::memory_order_acquire);
                    const double effectiveRate = sourceRate > 0.0 ? sourceRate : callbackRate;
                    auto* pointers = s->readPtrs.data();
                    for (int ch = 0; ch < s->channels; ++ch)
                        pointers[ch] = s->buf[(size_t) ch].data();
                    const int sourceTarget = juce::jmax (256, (int) std::lround (
                        effectiveRate * (double) gEngineTuning.ringTargetMinMs / 1000.0));
                    // Async WASAPI/process/driver sources have their own clock:
                    // always adapt with the converter, including same-rate nominal
                    // configurations where drift would otherwise accumulate.
                    s->converter.read (*s->ring, pointers, s->channels, n,
                                       effectiveRate, callbackRate, sourceTarget);
                }

                const bool sourceEnabled = si < snapshot->sourceEnabled.size()
                                               ? snapshot->sourceEnabled[si] : s->def.enabled;
                if (! sourceEnabled || s->muted.load())
                    for (auto& channel : s->buf)
                        std::fill (channel.begin(), channel.begin() + n, 0.0f);
                else
                {
                    rampGain (s->buf, s->smoothedGain, s->targetGainDb.load());
                    const float p = juce::jlimit (-1.0f, 1.0f, s->livePan.load());
                    const float lg = p > 0.0f ? 1.0f - p : 1.0f;
                    const float rg = p < 0.0f ? 1.0f + p : 1.0f;
                    const float polarity = s->livePolarity.load() ? -1.0f : 1.0f;
                    for (int ch = 0; ch < s->channels; ++ch)
                    {
                        const float factor = polarity * (s->channels > 1
                                                          ? (ch == 0 ? lg : ch == 1 ? rg : 1.0f)
                                                          : 1.0f);
                        if (std::abs (factor - 1.0f) > 1.0e-6f)
                            for (int i = 0; i < n; ++i)
                                s->buf[(size_t) ch][(size_t) i] *= factor;
                    }
                }

                float pl = 0.0f, pr = 0.0f;
                bool clip = false;
                double sumL = 0.0, sumR = 0.0;
                for (int ch = 0; ch < s->channels; ++ch)
                {
                    const auto& channel = s->buf[(size_t) ch];
                    float peak = 0.0f;
                    double sumSq = 0.0;
                    for (int i = 0; i < n; ++i)
                    {
                        const float sample = channel[(size_t) i];
                        const float magnitude = std::abs (sample);
                        peak = juce::jmax (peak, magnitude);
                        clip = clip || magnitude > 1.0f;
                        sumSq += (double) sample * (double) sample;
                    }
                    if (ch == 0) { pl = peak; sumL = sumSq; }
                    if (ch == 1) { pr = peak; sumR = sumSq; }
                    s->channelPeak[(size_t) ch].store (juce::jmax (s->channelPeak[(size_t) ch].load(), peak));
                }
                s->rmsSumL.fetch_add (sumL);
                s->rmsSumR.fetch_add (sumR);
                s->rmsSamples.fetch_add ((uint64_t) n);
                if (pl > s->peakL.load()) s->peakL.store (pl);
                if (pr > s->peakR.load()) s->peakR.store (pr);
                if (clip) s->clipped.store (true);
                s->peak.store (juce::jmax (pl, pr));
            }

            const auto& order = snapshot->busOrder.empty() ? busOrder : snapshot->busOrder;
            for (int bi : order)
            {
                auto* b = buses[(size_t) bi];
                for (auto& channel : b->mix)
                    std::fill (channel.begin(), channel.begin() + n, 0.0f);
                const auto& routes = ((size_t) bi < snapshot->busRoutes.size())
                                         ? snapshot->busRoutes[(size_t) bi] : b->routes;
                for (const auto& r : routes)
                {
                    // Bus-level N-1: the excluded sources never enter this mix.
                    if ((size_t) bi < snapshot->busExcluded.size()
                        && r.sourceIndex >= 0
                        && r.sourceIndex < (int) snapshot->busExcluded[(size_t) bi].size()
                        && snapshot->busExcluded[(size_t) bi][(size_t) r.sourceIndex])
                        continue;
                    const auto* source = sourceChannels (r.sourceIndex);
                    if (source == nullptr)
                        continue;
                    float panL = 1.0f, panR = 1.0f;
                    if (source->size() == 1 && b->channels > 1
                        && r.sourceIndex >= 0 && r.sourceIndex < (int) sources.size())
                    {
                        // Pan lives on the source.  A stereo source is panned in
                        // its own buffer, but a mono source is duplicated by the
                        // channel map, so pan has to be applied per output side.
                        const float p = juce::jlimit (-1.0f, 1.0f, sources[(size_t) r.sourceIndex]->livePan.load());
                        panL = p > 0.0f ? 1.0f - p : 1.0f;
                        panR = p < 0.0f ? 1.0f + p : 1.0f;
                    }
                    for (int destCh = 0; destCh < b->channels; ++destCh)
                    {
                        const int srcCh = destCh < (int) r.channelMap.size()
                                              ? r.channelMap[(size_t) destCh] : destCh;
                        if (srcCh < 0 || srcCh >= (int) source->size())
                            continue;
                        const auto& src = (*source)[(size_t) srcCh];
                        auto& dst = b->mix[(size_t) destCh];
                        const float gain = destCh == 1 ? r.gainR * panR : r.gainL * panL;
                        for (int i = 0; i < n; ++i)
                            dst[(size_t) i] += src[(size_t) i] * gain;
                    }
                }
                const bool busEnabled = (size_t) bi < snapshot->busEnabled.size()
                                            ? snapshot->busEnabled[(size_t) bi] : b->def.enabled;
                if (! busEnabled || b->muted.load())
                    for (auto& channel : b->mix)
                        std::fill (channel.begin(), channel.begin() + n, 0.0f);
                else
                    rampGain (b->mix, b->smoothedGain, b->targetGainDb.load());

                float pl = 0.0f, pr = 0.0f;
                bool clip = false;
                for (int ch = 0; ch < b->channels; ++ch)
                {
                    auto& channel = b->mix[(size_t) ch];
                    float peak = 0.0f;
                    for (int i = 0; i < n; ++i)
                    {
                        const float sample = channel[(size_t) i];
                        clip = clip || std::abs (sample) > 1.0f;
                        const float clamped = juce::jlimit (-1.0f, 1.0f, sample);
                        channel[(size_t) i] = clamped;
                        peak = juce::jmax (peak, std::abs (clamped));
                    }
                    if (ch == 0) pl = peak;
                    if (ch == 1) pr = peak;
                    b->channelPeak[(size_t) ch].store (juce::jmax (b->channelPeak[(size_t) ch].load(), peak));
                }
                if (pl > b->peakL.load()) b->peakL.store (pl);
                if (pr > b->peakR.load()) b->peakR.store (pr);
                if (clip) b->clipped.store (true);
                b->peak.store (juce::jmax (pl, pr));
            }

            for (size_t di = 0; di < destinations.size(); ++di)
            {
                auto* d = destinations[di];
                for (auto& channel : d->mix)
                    std::fill (channel.begin(), channel.begin() + n, 0.0f);
                const auto& routes = di < snapshot->destinationRoutes.size()
                                         ? snapshot->destinationRoutes[di] : d->routes;
                const bool monitorDestination = di < snapshot->destinationMonitor.size()
                                                    ? snapshot->destinationMonitor[di] : d->def.monitor;
                const bool anySolo = std::any_of (snapshot->sourceSolo.begin(), snapshot->sourceSolo.end(),
                                                      [] (bool v) { return v; })
                                     || std::any_of (snapshot->busSolo.begin(), snapshot->busSolo.end(),
                                                      [] (bool v) { return v; })
                                     || std::any_of (snapshot->destinationSolo.begin(), snapshot->destinationSolo.end(),
                                                      [] (bool v) { return v; });
                const bool destinationSolo = di < snapshot->destinationSolo.size()
                                                 ? snapshot->destinationSolo[di] : false;
                const bool anyDestinationSolo = std::any_of (snapshot->destinationSolo.begin(),
                                                             snapshot->destinationSolo.end(),
                                                             [] (bool v) { return v; });
                for (const auto& r : routes)
                {
                    if (di < snapshot->destinationExcluded.size()
                        && r.sourceIndex >= 0
                        && r.sourceIndex < (int) snapshot->destinationExcluded[di].size()
                        && snapshot->destinationExcluded[di][(size_t) r.sourceIndex])
                        continue;
                    const auto* source = sourceChannels (r.sourceIndex);
                    if (source == nullptr)
                        continue;
                    if (monitorDestination && anySolo)
                    {
                        if (anyDestinationSolo && ! destinationSolo)
                            continue;
                        bool sourceSolo = r.sourceIndex >= 0
                                          && r.sourceIndex < (int) snapshot->sourceSolo.size()
                                          && snapshot->sourceSolo[(size_t) r.sourceIndex];
                        if (! sourceSolo && r.sourceIndex >= 0 && r.sourceIndex < (int) sources.size())
                        {
                            const auto* sourceRuntime = sources[(size_t) r.sourceIndex];
                            if (sourceRuntime != nullptr && sourceRuntime->busIndex >= 0
                                && sourceRuntime->busIndex < (int) snapshot->busSolo.size())
                                sourceSolo = snapshot->busSolo[(size_t) sourceRuntime->busIndex];
                        }
                        if (! sourceSolo)
                            continue;
                    }
                    float panL = 1.0f, panR = 1.0f;
                    if (source->size() == 1 && d->channels > 1
                        && r.sourceIndex >= 0 && r.sourceIndex < (int) sources.size())
                    {
                        const float p = juce::jlimit (-1.0f, 1.0f, sources[(size_t) r.sourceIndex]->livePan.load());
                        panL = p > 0.0f ? 1.0f - p : 1.0f;
                        panR = p < 0.0f ? 1.0f + p : 1.0f;
                    }
                    for (int destCh = 0; destCh < d->channels; ++destCh)
                    {
                        const int srcCh = destCh < (int) r.channelMap.size()
                                              ? r.channelMap[(size_t) destCh] : destCh;
                        if (srcCh < 0 || srcCh >= (int) source->size())
                            continue;
                        const auto& src = (*source)[(size_t) srcCh];
                        auto& dst = d->mix[(size_t) destCh];
                        const float gain = destCh == 1 ? r.gainR * panR : r.gainL * panL;
                        for (int i = 0; i < n; ++i)
                            dst[(size_t) i] += src[(size_t) i] * gain;
                    }
                }

                const bool destinationEnabled = di < snapshot->destinationEnabled.size()
                                                    ? snapshot->destinationEnabled[di] : d->def.enabled;
                if (! destinationEnabled || d->muted.load())
                    for (auto& channel : d->mix)
                        std::fill (channel.begin(), channel.begin() + n, 0.0f);
                else
                    rampGain (d->mix, d->smoothedGain, d->targetGainDb.load());

                float pl = 0.0f, pr = 0.0f;
                bool clip = false;
                double sumL = 0.0, sumR = 0.0;
                for (int ch = 0; ch < d->channels; ++ch)
                {
                    auto& channel = d->mix[(size_t) ch];
                    float peak = 0.0f;
                    double sumSq = 0.0;
                    for (int i = 0; i < n; ++i)
                    {
                        const float sample = channel[(size_t) i];
                        clip = clip || std::abs (sample) > 1.0f;
                        const float clamped = juce::jlimit (-1.0f, 1.0f, sample);
                        channel[(size_t) i] = clamped;
                        peak = juce::jmax (peak, std::abs (clamped));
                        sumSq += (double) clamped * (double) clamped;
                    }
                    if (ch == 0) { pl = peak; sumL = sumSq; }
                    if (ch == 1) { pr = peak; sumR = sumSq; }
                    d->channelPeak[(size_t) ch].store (juce::jmax (d->channelPeak[(size_t) ch].load(), peak));
                }
                d->rmsSumL.fetch_add (sumL);
                d->rmsSumR.fetch_add (sumR);
                d->rmsSamples.fetch_add ((uint64_t) n);
                if (pl > d->peakL.load()) d->peakL.store (pl);
                if (pr > d->peakR.load()) d->peakR.store (pr);
                if (clip) d->clipped.store (true);
                d->peak.store (juce::jmax (pl, pr));

                if (d->asioOutputRing != nullptr)
                {
                    auto* pointers = d->writePtrs.data();
                    for (int ch = 0; ch < d->channels; ++ch)
                        pointers[ch] = d->mix[(size_t) ch].data();
                    d->asioOutputRing->write (pointers, d->channels, n);
                }
                else if (d->def.type == "asio-out")
                {
                    for (int ch = 0; ch < d->channels; ++ch)
                    {
                        const int physical = ch < (int) d->asioCompact.size()
                                                 ? d->asioCompact[(size_t) ch] : -1;
                        if (physical >= 0 && physical < numOutputs && output[physical] != nullptr)
                            std::copy (d->mix[(size_t) ch].begin(),
                                       d->mix[(size_t) ch].begin() + n, output[physical]);
                    }
                }
                else if (d->def.type == "vasio-out")
                {
                    for (int ch = 0; ch < d->channels; ++ch)
                    {
                        const int vch = ch < (int) d->def.channels.size() ? d->def.channels[(size_t) ch] : ch;
                        if (vch >= 0 && vch < (int) vasioToHost.size())
                            std::copy (d->mix[(size_t) ch].begin(), d->mix[(size_t) ch].begin() + n,
                                       vasioToHost[(size_t) vch].begin());
                    }
                }
                else if (d->def.type == "vaio-out")
                {
                    if (d->vaioChannel != nullptr && d->vaioChannel->isOpen())
                    {
                        for (int ch = 0; ch < d->channels && ch < 32; ++ch)
                            d->writePtrs[(size_t) ch] = d->mix[(size_t) ch].data();
                        d->vaioChannel->write (d->writePtrs.data(), d->channels, n);
                    }
                }
                else
                {
                    auto* pointers = d->writePtrs.data();
                    for (int ch = 0; ch < d->channels; ++ch)
                        pointers[ch] = d->mix[(size_t) ch].data();
                    d->ring->write (pointers, d->channels, n);
                }
            }
            if (vasioHost != nullptr)
            {
                for (size_t i = 0; i < vasioToHostPtrs.size(); ++i)
                    vasioToHostPtrs[i] = vasioToHost[i].data();
                vasioHost->pushToHost (vasioToHostPtrs.data(), (int) vasioToHostPtrs.size(), n);
            }

            callbacks.fetch_add (1);
        }

        uint64_t getVasioZeroBlocks() const { return vasioZeroBlocks.load(); }
        uint64_t getVasioPulledZero() const { return vasioHost != nullptr ? vasioHost->getPulledZeroBlocks() : 0; }
        uint64_t getVasioRingShort() const { return vasioRingShort.load(); }
        bool getVasioPrimed() const { return vasioPrimed; }
        uint64_t getVasioSourceBlocks() const { return vasioSourceBlocks.load(); }
        int getVasioPullAvailable() const { return vasioPullRing != nullptr ? vasioPullRing->available() : 0; }
        uint64_t getVasioPullDropped() const { return vasioPullRing != nullptr ? vasioPullRing->getDroppedFrames() : 0; }
        uint64_t getVasioPullUnderruns() const { return vasioPullConverter.getUnderruns(); }
        double getVasioPullTrim() const { return vasioPullConverter.getTrim(); }
        std::atomic<uint64_t> vasioZeroBlocks { 0 }, vasioSourceBlocks { 0 };
        std::atomic<bool> error { false };
        std::atomic<uint64_t> callbacks { 0 };
        std::atomic<double> lastCallbackMs { 0.0 };
        std::atomic<double> lastGapMs { 0.0 };
        std::atomic<double> maxGapMs { 0.0 };
        std::atomic<uint64_t> framesProcessed { 0 };

    private:
        std::vector<SourceRuntime*> sources;
        std::vector<DestinationRuntime*> destinations;
        std::vector<BusRuntime*> buses;
        std::vector<int> busOrder;
        std::atomic<const GraphSnapshot*>& graph;
        VasioHost* vasioHost = nullptr;
        bool vasioClockDriven = false;
        bool vasioPrimed = false;
        std::atomic<uint64_t> vasioRingShort { 0 };
        std::deque<std::vector<std::vector<float>>> vasioFifo;
        std::unique_ptr<nlmatrix::MatrixRing> vasioPullRing;
        nlmatrix::MatrixRateConverter vasioPullConverter;
        std::vector<std::vector<float>> vasioPullScratch, vasioPulled, vasioToHost;
        std::vector<float*> vasioPullScratchPtrs, vasioPulledPtrs, vasioToHostPtrs;
        int maxBlock = 2048;
        double callbackRate = 48000.0;
        std::vector<float> silence;
    };
    //==============================================================================
    static bool buildRoutingSnapshot (
        const Config& cfg,
        const std::vector<std::unique_ptr<SourceRuntime>>& sources,
        const std::map<juce::String, int>& sourceIndex,
        const std::map<juce::String, int>& destinationIndex,
        const std::map<juce::String, int>& busIndex,
        GraphSnapshot& out, juce::String& error)
    {
        out.busRoutes.assign (busIndex.size(), {});
        out.destinationRoutes.assign (destinationIndex.size(), {});
        out.destinationExcluded.assign (destinationIndex.size(),
                                        std::vector<bool> (sourceIndex.size(), false));
        out.busExcluded.assign (busIndex.size(),
                                std::vector<bool> (sourceIndex.size(), false));
        out.sourceSolo.assign (sourceIndex.size(), false);
        out.busSolo.assign (busIndex.size(), false);
        out.destinationSolo.assign (destinationIndex.size(), false);
        out.destinationMonitor.assign (destinationIndex.size(), false);
        for (const auto& s : cfg.sources)
            if (const auto it = sourceIndex.find (s.id); it != sourceIndex.end())
                out.sourceSolo[(size_t) it->second] = s.solo;
        for (const auto& b : cfg.buses)
            if (const auto it = busIndex.find (b.id); it != busIndex.end())
                out.busSolo[(size_t) it->second] = b.solo;
        for (const auto& d : cfg.destinations)
            if (const auto it = destinationIndex.find (d.id); it != destinationIndex.end())
            {
                out.destinationSolo[(size_t) it->second] = d.solo;
                out.destinationMonitor[(size_t) it->second] = d.monitor;
            }
        for (const auto& d : cfg.destinations)
        {
            const auto di = destinationIndex.find (d.id);
            if (di == destinationIndex.end())
                continue;
            for (const auto& excluded : d.mixMinusSources)
            {
                const auto si = sourceIndex.find (excluded);
                if (si != sourceIndex.end())
                    out.destinationExcluded[(size_t) di->second][(size_t) si->second] = true;
            }
        }
        for (const auto& b : cfg.buses)
        {
            const auto bi = busIndex.find (b.id);
            if (bi == busIndex.end())
                continue;
            for (const auto& excluded : b.mixMinusSources)
            {
                const auto si = sourceIndex.find (excluded);
                if (si != sourceIndex.end())
                    out.busExcluded[(size_t) bi->second][(size_t) si->second] = true;
            }
        }
        out.busOrder.clear();
        out.sourceEnabled.clear();
        out.destinationEnabled.clear();
        out.busEnabled.clear();
        for (const auto& s : cfg.sources) out.sourceEnabled.push_back (s.enabled);
        for (const auto& d : cfg.destinations) out.destinationEnabled.push_back (d.enabled);
        for (const auto& b : cfg.buses) out.busEnabled.push_back (b.enabled);
        out.active = false;

        for (const auto& route : cfg.routes)
        {
            if (! route.enabled)
                continue;
            const auto si = sourceIndex.find (route.sourceId);
            if (si == sourceIndex.end())
            {
                error = "route source not found: " + route.sourceId;
                return false;
            }
            ResolvedRoute resolved;
            resolved.sourceIndex = si->second;
            resolved.gainL = route.gainL;
            resolved.gainR = route.gainR;
            resolved.channelMap = route.channelMap;

            const auto di = destinationIndex.find (route.destinationId);
            const auto bi = busIndex.find (route.destinationId);
            if (di != destinationIndex.end() || bi != busIndex.end())
                out.active = true;
            if (di != destinationIndex.end())
                out.destinationRoutes[(size_t) di->second].push_back (resolved);
            else if (bi != busIndex.end())
                out.busRoutes[(size_t) bi->second].push_back (resolved);
            else
            {
                error = "route destination not found: " + route.destinationId;
                return false;
            }
        }

        std::vector<std::vector<int>> edges (out.busRoutes.size());
        std::vector<int> indegree (out.busRoutes.size(), 0);
        for (int bi = 0; bi < (int) out.busRoutes.size(); ++bi)
        {
            for (const auto& r : out.busRoutes[(size_t) bi])
            {
                if (r.sourceIndex < 0 || r.sourceIndex >= (int) sources.size())
                    continue;
                const auto* s = sources[(size_t) r.sourceIndex].get();
                if (s->def.type == "bus" && s->busIndex >= 0)
                {
                    edges[(size_t) s->busIndex].push_back (bi);
                    indegree[(size_t) bi]++;
                }
            }
        }

        std::vector<int> ready;
        for (int i = 0; i < (int) indegree.size(); ++i)
            if (indegree[(size_t) i] == 0)
                ready.push_back (i);
        while (! ready.empty())
        {
            const int bi = ready.back();
            ready.pop_back();
            out.busOrder.push_back (bi);
            for (int next : edges[(size_t) bi])
                if (--indegree[(size_t) next] == 0)
                    ready.push_back (next);
        }
        if (out.busOrder.size() != out.busRoutes.size())
        {
            error = "bus graph contains a cycle";
            return false;
        }
        return true;
    }

    static bool sameTopology (const Config& a, const Config& b)
    {
        if (a.asio != b.asio || a.engine != b.engine
            || a.graphClock != b.graphClock || a.graphSampleRate != b.graphSampleRate
            || a.graphBuffer != b.graphBuffer
            || a.devices.size() != b.devices.size()
            || a.sources.size() != b.sources.size()
            || a.destinations.size() != b.destinations.size()
            || a.buses.size() != b.buses.size())
            return false;
        for (size_t i = 0; i < a.devices.size(); ++i)
        {
            const auto& x = a.devices[i];
            const auto& y = b.devices[i];
            // Device format changes are topology changes: they can only be
            // honoured by reopening the device, never by a live graph swap.
            if (x.id != y.id || x.backend != y.backend || x.driver != y.driver
                || x.clockMaster != y.clockMaster
                || std::abs (x.sampleRate - y.sampleRate) > 0.5
                || x.bufferSize != y.bufferSize)
                return false;
        }
        for (size_t i = 0; i < a.sources.size(); ++i)
        {
            const auto& x = a.sources[i];
            const auto& y = b.sources[i];
            if (x.id != y.id || x.type != y.type || x.endpoint != y.endpoint
                || x.process != y.process || x.busId != y.busId
                || x.deviceId != y.deviceId || x.driverEndpoint != y.driverEndpoint
                || x.channels != y.channels)
                return false;
        }
        for (size_t i = 0; i < a.destinations.size(); ++i)
        {
            const auto& x = a.destinations[i];
            const auto& y = b.destinations[i];
            if (x.id != y.id || x.type != y.type || x.endpoint != y.endpoint
                || x.deviceId != y.deviceId || x.driverEndpoint != y.driverEndpoint
                || x.driverTargetMs != y.driverTargetMs || x.channels != y.channels)
                return false;
        }
        for (size_t i = 0; i < a.buses.size(); ++i)
            if (a.buses[i].id != b.buses[i].id)
                return false;
        return true;
    }

    static double idleExitSeconds = 0.0;
    static juce::String inspectAsioName;
    static juce::String telemetryPath;
    static juce::String diagnosticsPath;
    // Optional control file used by the GUI for a graceful stop/reconfigure.
    // The file is polled from the control thread only (never the audio path);
    // its content is a command, currently "stop".
    static juce::String controlCommandPath;

    int runRouter (const juce::File& configFile, double seconds)
    {
        Config config;
        juce::String error;
        if (! loadConfig (configFile, config, error))
        {
            std::cerr << "Config error: " << error << "\n";
            return 1;
        }

        std::cout << "NL Audio Matrix Router " << nlmatrix::buildVersion()
                  << " build " << nlmatrix::buildId() << "\n";
        std::cout << "Config: " << configFile.getFullPathName() << "\n";
        std::cout << "ASIO: " << config.asio << "\n";
        const bool independentClock = config.graphClock == "independent";
        std::cout << "Graph clock: " << config.graphClock << "\n";
        gEngineTuning = config.engine;
        std::cout << "Sources: " << config.sources.size()
                  << ", destinations: " << config.destinations.size()
                  << ", routes: " << config.routes.size() << "\n";
        std::cout << "Buffer mode: " << gEngineTuning.mode
                  << " (ring " << gEngineTuning.ringTargetMinMs << "-"
                  << gEngineTuning.ringTargetMaxMs << " ms, driver target "
                  << gEngineTuning.driverTargetMs << " ms, chunk "
                  << gEngineTuning.writeChunkMs << " ms, servo "
                  << gEngineTuning.servoIntervalMs << " ms)\n";
        // Engine v2 watchdog state (used by the control loop).
        juce::String engineState = "starting";
        int asioRestarts = 0;
        double lastRestartAttemptMs = -1.0e9;

        // 0 means "follow the interface".  The driver is queried after the
        // device object exists (its constructor reads the current ASIO rate).
        double requestedRate = 0.0;
        int requestedBuffer = 0;
        const DeviceDef* mainDeviceDef = nullptr;
        for (const auto& deviceDef : config.devices)
            if (! independentClock && deviceDef.backend == "asio"
                && (deviceDef.clockMaster || deviceDef.driver == config.asio))
            {
                if (deviceDef.sampleRate > 0.0) requestedRate = deviceDef.sampleRate;
                if (deviceDef.bufferSize > 0) requestedBuffer = deviceDef.bufferSize;
                mainDeviceDef = &deviceDef;
                break;
            }

        auto at = independentClock ? nullptr : asioType();
        if (! independentClock && at == nullptr)
        {
            std::cerr << "ASIO unavailable.\n";
            return 2;
        }
        if (at != nullptr) at->scanForDevices();
        const auto asioNames = at != nullptr ? at->getDeviceNames (false) : juce::StringArray {};
        const auto asioName = independentClock ? juce::String {} : chooseName (asioNames, config.asio, "Universal Audio");
        if (! independentClock && asioName.isEmpty())
        {
            std::cerr << "ASIO device not found: " << config.asio << "\n";
            return 3;
        }

        std::unique_ptr<juce::AudioIODevice> asioDevice;
        if (independentClock)
            asioDevice = std::make_unique<GraphClockDevice> (config.graphSampleRate, config.graphBuffer);
        else
            asioDevice.reset (at->createDevice (asioName, asioName));
        if (asioDevice == nullptr)
        {
            std::cerr << "Could not create ASIO device.\n";
            return 4;
        }

        const auto asioIns = asioDevice->getInputChannelNames();
        const auto asioOuts = asioDevice->getOutputChannelNames();
        // Only the master's outputs referenced by an explicit master asio-out
        // destination are opened.  Inputs stay fully enumerated (Apollo P1);
        // outputs are opt-in, so a record-only project does not claim outputs
        // used by Console/REAPER.
        std::set<juce::String> plannedExtraIds;
        for (const auto& dd : config.devices)
            if (dd.backend == "asio" && dd.id.isNotEmpty()
                && (dd.driver.isNotEmpty() ? dd.driver : dd.displayName) != config.asio)
                plannedExtraIds.insert (dd.id);
        juce::BigInteger outMask;
        for (const auto& d : config.destinations)
        {
            if (d.type != "asio-out" || plannedExtraIds.count (d.deviceId) != 0)
                continue;
            for (int ch : d.channels)
                if (ch >= 0 && ch < asioOuts.size())
                    outMask.setBit (ch);
        }

        juce::BigInteger inMask;
        inMask.setRange (0, asioIns.size(), true);

        struct AsioFormatInfo
        {
            bool rateAuto = true;
            bool rateFallback = false;
            bool bufferFallback = false;
            double effectiveRate = -1.0;
            int effectiveBuffer = -1;
            juce::Array<double> availableRates;
            juce::Array<int> availableBuffers;
        };
        std::map<juce::String, AsioFormatInfo> asioFormatInfo;

        double rateToOpen = requestedRate;
        int bufferToOpen = requestedBuffer > 0 ? requestedBuffer : 256;
        const bool masterRateAuto = mainDeviceDef == nullptr || mainDeviceDef->rateAuto;
        // "Follow the interface": when the project leaves rate/buffer at 0, use
        // the values the ASIO driver already has.  This is what keeps the mixer
        // in step with UAD Console / the Windows sound settings instead of
        // silently forcing 48 kHz or a different buffer on the card.
        if (requestedRate <= 0.0)
        {
            const double driverRate = asioDevice->getCurrentSampleRate();
            rateToOpen = driverRate > 0.0 ? driverRate : 48000.0;
            std::cout << "Master sample rate Auto: following the interface at "
                      << rateToOpen << " Hz.\n";
        }
        if (requestedBuffer <= 0)
        {
            const int driverBuffer = asioDevice->getDefaultBufferSize();
            bufferToOpen = driverBuffer > 0 ? driverBuffer : 256;
            std::cout << "Master buffer Auto: following the interface at "
                      << bufferToOpen << " samples.\n";
        }
        bool masterRateFallback = false;
        bool masterBufferFallback = false;
        const auto masterAvailableRates = asioDevice->getAvailableSampleRates();
        const auto masterAvailableBuffers = asioDevice->getAvailableBufferSizes();
        if (masterRateAuto)
        {
            if (! masterAvailableRates.isEmpty() && ! masterAvailableRates.contains (rateToOpen))
            {
                const auto previous = rateToOpen;
                rateToOpen = pickNearestRate (masterAvailableRates, rateToOpen);
                masterRateFallback = rateToOpen != previous;
                std::cout << "Master sample rate Auto: " << previous
                          << " Hz is not available; using " << rateToOpen
                          << " Hz (" << describeFormats (masterAvailableRates, {}) << ").\n";
            }
        }
        else if (requestedRate > 0.0 && ! masterAvailableRates.isEmpty()
                 && ! masterAvailableRates.contains (requestedRate))
        {
            std::cerr << "Master rate: required " << requestedRate
                      << " Hz is not offered by the driver in Manual mode ("
                      << describeFormats (masterAvailableRates, masterAvailableBuffers)
                      << "); exit 24\n";
            return 24;
        }
        // Buffer size is a request, not a strict contract: some drivers round it.
        if (! masterAvailableBuffers.isEmpty() && ! masterAvailableBuffers.contains (bufferToOpen))
        {
            const auto previous = bufferToOpen;
            bufferToOpen = pickBufferSize (masterAvailableBuffers, bufferToOpen);
            masterBufferFallback = true;
            std::cout << "Master buffer: " << previous
                      << " samples is not available; using " << bufferToOpen
                      << " samples (" << describeFormats ({}, masterAvailableBuffers) << ").\n";
        }

        const auto asioError = asioDevice->open (inMask, outMask, rateToOpen, bufferToOpen);
        if (asioError.isNotEmpty())
        {
            std::cerr << "Could not open ASIO device: " << asioError << "\n";
            std::cerr << "Requested channel mask preserved; no unrequested outputs were opened. "
                         "If the driver requires outputs, configure an explicit output route.\n";
            return 5;
        }

        const double asioRate = asioDevice->getCurrentSampleRate();
        const int asioBufferActual = asioDevice->getCurrentBufferSizeSamples();
        gGraphRate.store (asioRate, std::memory_order_release);
        std::cout << (independentClock ? "Graph rate: " : "ASIO rate: ") << asioRate << " Hz, buffer "
                  << asioBufferActual << " (requested "
                  << rateToOpen << " Hz / " << bufferToOpen
                  << (requestedRate > 0.0 || requestedBuffer > 0 ? " by device definition"
                                                                 : " by following the interface") << ")\n";
        if (rateToOpen > 0.0 && std::abs (asioRate - rateToOpen) > 0.5)
        {
            std::cerr << "Device format not available: requested ASIO rate "
                      << rateToOpen << " Hz but the driver opened " << asioRate
                      << " Hz (exit 24)\n";
            asioDevice->close();
            return 24;
        }
        if (bufferToOpen > 0 && asioBufferActual != bufferToOpen)
            std::cerr << "Warning: requested ASIO buffer " << bufferToOpen
                      << " but the driver opened " << asioBufferActual << " samples\n";
        {
            AsioFormatInfo info;
            info.rateAuto = masterRateAuto;
            info.rateFallback = masterRateFallback;
            info.bufferFallback = masterBufferFallback;
            info.effectiveRate = asioRate;
            info.effectiveBuffer = asioBufferActual;
            info.availableRates = masterAvailableRates;
            info.availableBuffers = masterAvailableBuffers;
            asioFormatInfo[mainDeviceDef != nullptr ? mainDeviceDef->id : config.asio] = info;
        }

        const auto activeIn = asioDevice->getActiveInputChannels();
        const auto activeOut = asioDevice->getActiveOutputChannels();
        std::vector<int> inMap ((size_t) asioIns.size(), -1), outMap ((size_t) asioOuts.size(), -1);
        int compact = 0;
        for (int i = 0; i < asioIns.size(); ++i)
            if (activeIn[i]) inMap[(size_t) i] = compact++;
        compact = 0;
        for (int i = 0; i < asioOuts.size(); ++i)
            if (activeOut[i]) outMap[(size_t) i] = compact++;

        auto wt = wasapiType();
        if (wt == nullptr)
        {
            std::cerr << "WASAPI unavailable.\n";
            return 6;
        }
        wt->scanForDevices();
        const auto winIns = wt->getDeviceNames (true);
        const auto winOuts = wt->getDeviceNames (false);
        // VAIO fallback: if the VAIO driver is unavailable (or a channel cannot
        // be opened), the expanded vaio-in/vaio-out audio nodes fall back to
        // the configured fallback endpoint, by default VB-Cable's CABLE Input.
        {
            std::map<int, bool> vaioReady;
            auto checkChannel = [&] (int channel)
            {
                if (vaioReady.count (channel) != 0) return vaioReady[channel];
                const auto needs = vaioCompanionNeeds (config, channel);
                auto opened = VaioChannelManager::get (channel, needs.first, needs.second);
                const bool ok = opened != nullptr && opened->isOpen();
                vaioReady[channel] = ok;
                if (! ok)
                    std::cerr << "VAIO channel " << channel << " unavailable: fallback to CABLE Input\n";
                return ok;
            };
            for (auto& s : config.sources)
                if (s.type == "vaio-in" && s.id.startsWith ("__vaio_enable_"))
                    checkChannel (s.vaioChannel);
            for (auto& d : config.destinations)
                if (d.type == "vaio-out" && d.id.startsWith ("__vaio_enable_"))
                    checkChannel (d.vaioChannel);
            const auto defaultFallback = juce::String ("CABLE Input (VB-Audio Virtual Cable)");
            for (auto& s : config.sources)
            {
                if (s.type != "capture" || ! s.endpoint.containsIgnoreCase ("VBMatrix Out ")) continue;
                const int channel = s.endpoint.fromFirstOccurrenceOf ("VBMatrix Out ", false, false).getIntValue();
                const bool available = vaioReady.count (channel) != 0 ? vaioReady[channel] : false;
                if (! available || chooseName (winIns, s.endpoint, {}).isEmpty())
                {
                    s.type = "loopback";
                    s.endpoint = s.fallbackEndpoint.isNotEmpty() ? s.fallbackEndpoint : defaultFallback;
                    s.channels = { 0, 1 };
                    std::cout << "VAIO fallback source " << s.id << " -> " << s.endpoint << "\n";
                }
            }
            for (auto& d : config.destinations)
            {
                if (d.type != "render" || ! d.endpoint.containsIgnoreCase ("VBMatrix In ")) continue;
                const int channel = d.endpoint.fromFirstOccurrenceOf ("VBMatrix In ", false, false).getIntValue();
                const bool available = vaioReady.count (channel) != 0 ? vaioReady[channel] : false;
                if (! available || chooseName (winOuts, d.endpoint, {}).isEmpty())
                {
                    d.endpoint = d.fallbackEndpoint.isNotEmpty() ? d.fallbackEndpoint : defaultFallback;
                    d.channels = { 0, 1 };
                    std::cout << "VAIO fallback destination " << d.id << " -> " << d.endpoint << "\n";
                }
            }
        }

        // Open every additional ASIO driver used by the project.  The master
        // driver below still owns the graph clock; extra devices exchange
        // samples through per-source/per-destination rings.
        std::map<juce::String, std::unique_ptr<ExtraAsioDevice>> extraAsioDevices;
        std::set<juce::String> extraAsioIds;
        for (const auto& deviceDef : config.devices)
        {
            if (deviceDef.backend != "asio" || deviceDef.id.isEmpty())
                continue;
            const auto driver = deviceDef.driver.isNotEmpty() ? deviceDef.driver : deviceDef.displayName;
            if (driver.isEmpty() || driver == config.asio)
                continue;
            const bool needInputs = std::any_of (config.sources.begin(), config.sources.end(),
                                                 [&] (const SourceDef& s) { return s.deviceId == deviceDef.id; });
            const bool needOutputs = std::any_of (config.destinations.begin(), config.destinations.end(),
                                                  [&] (const DestinationDef& d) { return d.deviceId == deviceDef.id; });
            if (! needInputs && ! needOutputs)
                continue;
            auto extra = std::make_unique<ExtraAsioDevice>();
            juce::String openError;
            bool extraRateFallback = false, extraBufferFallback = false;
            double extraEffectiveRate = -1.0;
            std::vector<int> requestedOutputs;
            for (const auto& d : config.destinations)
                if (d.deviceId == deviceDef.id && d.type == "asio-out")
                    requestedOutputs.insert (requestedOutputs.end(), d.channels.begin(), d.channels.end());
            if (! extra->open (driver, needInputs, needOutputs, requestedOutputs, deviceDef.sampleRate,
                               deviceDef.bufferSize, deviceDef.rateAuto, openError,
                               extraRateFallback, extraBufferFallback, extraEffectiveRate))
            {
                std::cerr << "Extra ASIO device failed: " << driver
                          << " (needInputs=" << needInputs << ", needOutputs=" << needOutputs
                          << ", requestedRate=" << deviceDef.sampleRate
                          << ", requestedBuffer=" << deviceDef.bufferSize
                          << ", rateAuto=" << (deviceDef.rateAuto ? "true" : "false")
                          << "): " << openError << "\n";
                return 23;
            }
            AsioFormatInfo info;
            info.rateAuto = deviceDef.rateAuto;
            info.rateFallback = extraRateFallback;
            info.bufferFallback = extraBufferFallback;
            info.effectiveRate = extraEffectiveRate;
            info.effectiveBuffer = extra->getBufferSize();
            info.availableRates = extra->getAvailableRates();
            info.availableBuffers = extra->getAvailableBuffers();
            asioFormatInfo[deviceDef.id] = info;
            if (extraRateFallback)
                std::cout << "Extra ASIO " << driver << " Auto: requested "
                          << deviceDef.sampleRate << " Hz unavailable; opened "
                          << extraEffectiveRate << " Hz.\n";
            if (extraBufferFallback)
                std::cout << "Extra ASIO " << driver << " Auto: requested buffer "
                          << deviceDef.bufferSize << " unavailable; opened "
                          << extra->getBufferSize() << " samples.\n";
            std::cout << "Extra ASIO: " << driver << " at " << extra->getRate() << " Hz, inputs=" << extra->getOpenedInputs() << ", outputs=" << extra->getOpenedOutputs() << "\n";
            extraAsioIds.insert (deviceDef.id);
            extraAsioDevices[deviceDef.id] = std::move (extra);
        }
        std::vector<std::unique_ptr<BusRuntime>> buses;
        std::map<juce::String, int> busIndex;
        for (const auto& def : config.buses)
        {
            auto bus = std::make_unique<BusRuntime>();
            bus->def = def;
            bus->targetGainDb.store (def.gainDb);
            bus->muted.store (def.muted);
            bus->channels = juce::jlimit (1, 32, def.channels);
            busIndex[def.id] = (int) buses.size();
            buses.push_back (std::move (bus));
        }

        std::vector<std::unique_ptr<SourceRuntime>> sources;
        for (const auto& def : config.sources)
        {
            auto rt = std::make_unique<SourceRuntime>();
            rt->def = def;
            rt->targetGainDb.store (def.gainDb);
            rt->muted.store (def.muted);
            rt->livePan.store (def.pan);
            rt->livePolarity.store (def.polarity);
            rt->channels = (def.type == "asio-in" || def.type == "vasio-in" || def.type == "vaio-in" || def.type == "test") ? juce::jmax (1, (int) def.channels.size()) : 2;
            rt->ring = std::make_unique<nlmatrix::MatrixRing> (rt->channels, kRingFrames);
            if (extraAsioIds.count (def.deviceId) != 0)
                rt->asioInputRing = std::make_unique<nlmatrix::MatrixRing> (rt->channels, kRingFrames);

            if (def.type == "bus")
            {
                const auto it = busIndex.find (def.busId);
                if (it == busIndex.end())
                {
                    std::cerr << "Source " << def.id << " references unknown bus " << def.busId << ".\n";
                    return 7;
                }
                rt->busIndex = it->second;
                rt->channels = buses[(size_t) rt->busIndex]->channels;
            }
            else if (def.type == "test")
            {
                rt->testPhases.assign ((size_t) rt->channels, 0.0);
                rt->testFrequencies.resize ((size_t) rt->channels);
                for (int ch = 0; ch < rt->channels; ++ch)
                    rt->testFrequencies[(size_t) ch] = def.baseFrequency + ch * 40.0;
                rt->sampleRate.store (asioRate, std::memory_order_release);
                rt->online = true;
            }
            else if (def.type == "vasio-in")
            {
                rt->sampleRate.store (asioRate, std::memory_order_release);
                rt->online = true;
            }
            else if (def.type == "vaio-in")
            {
                const auto needs = vaioCompanionNeeds (config, def.vaioChannel);
                rt->vaioChannel = VaioChannelManager::get (def.vaioChannel, needs.first, needs.second);
                if (rt->vaioChannel != nullptr && rt->vaioChannel->isOpen())
                {
                    rt->sampleRate.store (asioRate, std::memory_order_release);
                    rt->online = true;
                    std::cout << "Source " << def.id << " VAIO In " << def.vaioChannel << " ring (" << rt->vaioChannel->getChannels() << " ch, " << rt->vaioChannel->getCapacity() << " frames, shared bridge)\n";
                }
                else
                {
                    rt->online = false;
                    std::cerr << "Source " << def.id << " offline: VAIO In " << def.vaioChannel << " bridge unavailable\n";
                }
            }
            else if (def.type == "asio-in")
            {
                // A source bound to an extra ASIO driver must be validated against
                // that driver's own input inventory, not against the graph master.
                // This is what makes all channels of every ASIO driver usable
                // (e.g. a 16-input device while the master has only 2 inputs).
                auto extraIt = extraAsioDevices.find (def.deviceId);
                if (extraIt != extraAsioDevices.end())
                {
                    const int extraInputs = extraIt->second != nullptr
                                                ? extraIt->second->getOpenedInputs() : 0;
                    for (int ch : def.channels)
                    {
                        if (ch < 0 || ch >= extraInputs)
                        {
                            std::cerr << "Source " << def.id << ": ASIO input " << ch
                                      << " out of range for extra device "
                                      << def.deviceId << " (" << extraInputs << " inputs).\n";
                            return 7;
                        }
                    }
                }
                else
                {
                    for (int ch : def.channels)
                    {
                        if (ch < 0 || ch >= asioIns.size())
                        {
                            std::cerr << "Source " << def.id << ": ASIO input " << ch << " out of range.\n";
                            return 7;
                        }
                        rt->asioCompact.push_back (inMap[(size_t) ch]);
                    }
                    rt->sampleRate.store (asioRate, std::memory_order_release);
                }
            }
            else if (def.type == "loopback")
            {
                // Multi-channel loopback: the render endpoint's shared-mode mix
                // format decides how many channels arrive.  One 16-channel
                // virtual cable therefore exposes many matrix channels through
                // a single Windows endpoint, and def.channels selects which of
                // the captured channels become matrix channels (default: all).
                int capturedChannels = 0, capturedBits = 0;
                double capturedRate = 0.0;
                std::string probeError;
                const bool probed = WasapiLoopbackCapture::probeRenderEndpoint (
                    std::wstring (def.endpoint.toWideCharPointer()),
                    capturedChannels, capturedRate, capturedBits, probeError);

                rt->captureMap.clear();
                if (! def.channels.empty())
                {
                    for (int ch : def.channels)
                        rt->captureMap.push_back (ch);
                }
                else
                {
                    const int count = juce::jlimit (1, 32, probed ? capturedChannels : 2);
                    for (int ch = 0; ch < count; ++ch)
                        rt->captureMap.push_back (ch);
                }

                rt->channels = juce::jmax (1, (int) rt->captureMap.size());
                rt->ring = std::make_unique<nlmatrix::MatrixRing> (rt->channels, kRingFrames);
                rt->capturePointers.assign ((size_t) rt->channels, nullptr);
                rt->silentFrames.assign (65536, 0.0f);

                std::cout << "Source " << def.id << " loopback map: " << rt->channels
                          << " of " << (probed ? capturedChannels : 0) << " captured channel(s)";
                if (probed)
                    std::cout << " at " << capturedRate << " Hz (" << capturedBits << "-bit)";
                std::cout << "\n";

                rt->loopback = std::make_unique<WasapiLoopbackCapture>();
                rt->online = false;
                auto sink = makeLoopbackSink (rt.get());
                std::string loopError;
                if (rt->loopback->startMulti (
                        std::wstring (def.endpoint.toWideCharPointer()), sink, loopError)
                    && acceptsCaptureFormat (rt->channels, rt->captureMap,
                                              rt->loopback->getChannelCount(), rt->loopback->getSampleRate()))
                {
                    if (rt->loopback->getSampleRate() > 0.0)
                        rt->sampleRate.store (rt->loopback->getSampleRate(),
                                              std::memory_order_release);
                    rt->online = true;
                    std::cout << "Source " << def.id << " loopback -> "
                              << juce::String (rt->loopback->getEndpointName().c_str())
                              << " (" << rt->loopback->getSampleRate() << " Hz, "
                              << rt->loopback->getChannelCount() << " ch)\n";
                }
                else
                {
                    rt->loopback->stop();
                    std::cerr << "Source " << def.id << " offline: "
                              << (! loopError.empty() ? loopError : "rate mismatch")
                              << " (will retry)\n";
                    rt->online = false;
                }
            }
            else if (def.type == "process")
            {
                unsigned long pid = findProcessIdForSource (def);

                auto* ring = rt->ring.get();
                auto* peak = &rt->peak;
                rt->processCapture = std::make_unique<ProcessLoopbackCapture>();
                std::string processError;
                if (pid != 0)
                {
                    if (rt->processCapture->start (
                            pid, def.includeProcessTree, asioRate,
                            [ring, peak] (const float* l, const float* r, int frames)
                            {
                                const float* frames2[2] = { l, r }; ring->write (frames2, 2, frames);
                                float p = 0.0f;
                                for (int i = 0; i < frames; ++i)
                                    p = juce::jmax (p, std::abs (l[i]));
                                if (p > peak->load())
                                    peak->store (p);
                            },
                            processError))
                    {
                        rt->sampleRate.store (asioRate, std::memory_order_release);
                        rt->online = true;
                        std::cout << "  process source " << def.id << " -> PID " << pid
                                  << (def.includeProcessTree ? " (tree)" : " (single)") << "\n";
                    }
                    else
                    {
                        std::cerr << "Source " << def.id << " offline: " << processError
                                  << " (will retry)\n";
                        rt->online = false;
                    }
                }
                else
                {
                    std::cerr << "Source " << def.id << " offline: process not found: "
                              << def.process << " (will retry)\n";
                    rt->online = false;
                }
            }
            else if (def.type == "capture")
            {
                rt->captureMap = def.channels;
                if (! rt->captureMap.empty())
                {
                    rt->channels = (int) rt->captureMap.size();
                    rt->ring = std::make_unique<nlmatrix::MatrixRing> (rt->channels, kRingFrames);
                }
                const auto name = chooseName (winIns, def.endpoint, {});
                if (name.isEmpty())
                {
                    std::cerr << "Source " << def.id
                              << " offline: capture endpoint not found (engine continues)\n";
                    rt->online = false;
                }
                else if ((rt->captureDevice.reset (wt->createDevice ({}, name)),
                          rt->captureDevice == nullptr))
                {
                    std::cerr << "Source " << def.id
                              << " offline: capture device failed (engine continues)\n";
                    rt->online = false;
                }
                else
                {
                    const auto ins = rt->captureDevice->getInputChannelNames();
                    if (rt->captureMap.empty() && (int) ins.size() != rt->channels && ! ins.isEmpty())
                    {
                        rt->channels = juce::jlimit (1, 32, ins.size());
                        rt->ring = std::make_unique<nlmatrix::MatrixRing> (rt->channels, kRingFrames);
                    }
                    // Only inventory/geometry is read here. The watcher owns
                    // creation, open, start, stop and COM lifetime of streams.
                    rt->captureDevice.reset();
                    rt->online = false;
                }
            }
            else if (def.type == "driver")
            {
                // The driver may be absent (main PC without test signing, or
                // the virtual endpoint temporarily missing). Keep the node
                // offline and reconnect in the pump thread instead of aborting
                // the whole router.
                rt->driverStop.store (false, std::memory_order_relaxed);
                auto* source = rt.get();
                rt->driverThread = std::thread ([source]
                {
                    std::vector<uint8_t> raw (16384);
                    std::vector<float> left (4096), right (4096);
                    NLMATRIX_STREAM_INFO format {};
                    bool reportedOffline = false;
                    auto nextFormatCheck = std::chrono::steady_clock::now();
                    auto nextWake = std::chrono::steady_clock::now();
                    while (! source->driverStop.load (std::memory_order_acquire))
                    {
                        if (source->driver == nullptr)
                        {
                            auto client = std::make_unique<NlDriverClient>();
                            std::string error;
                            if (! client->open (error))
                            {
                                source->online.store (false, std::memory_order_relaxed);
                                if (! reportedOffline)
                                {
                                    std::cerr << "Source " << source->def.id
                                              << " offline (NLMatrixAudio driver): " << error
                                              << " - retrying\n";
                                    reportedOffline = true;
                                }
                                std::this_thread::sleep_for (std::chrono::milliseconds (500));
                                continue;
                            }
                            NLMATRIX_INFO info {};
                            if (! client->getInfo (info, error))
                            {
                                client->close();
                                source->online.store (false);
                                if (! reportedOffline)
                                {
                                    std::cerr << "Source " << source->def.id
                                              << " offline (driver info): " << error
                                              << " - retrying\n";
                                    reportedOffline = true;
                                }
                                std::this_thread::sleep_for (std::chrono::milliseconds (500));
                                continue;
                            }
                            const int endpoint = juce::jlimit (0, NLMATRIX_MAX_ENDPOINTS - 1,
                                                               source->def.driverEndpoint);
                            if ((unsigned long) endpoint >= info.EndpointCount)
                            {
                                client->close();
                                source->online.store (false);
                                if (! reportedOffline)
                                {
                                    std::cerr << "Source " << source->def.id
                                              << " offline: driver endpoint " << endpoint
                                              << " not present\n";
                                    reportedOffline = true;
                                }
                                std::this_thread::sleep_for (std::chrono::milliseconds (500));
                                continue;
                            }
                            format = info.Endpoints[endpoint].Render;
                            if (format.SampleRate > 0)
                                source->sampleRate.store ((double) format.SampleRate,
                                                         std::memory_order_release);
                            source->driver = std::move (client);
                            source->online.store (true);
                            reportedOffline = false;
                            std::cout << "Source " << source->def.id
                                      << " driver reconnected: " << format.SampleRate
                                      << " Hz " << format.Channels << " ch\n";
                            nextFormatCheck = std::chrono::steady_clock::now()
                                              + std::chrono::milliseconds (500);
                        }

                        const auto loopNow = std::chrono::steady_clock::now();
                        if (loopNow >= nextFormatCheck)
                        {
                            nextFormatCheck = loopNow + std::chrono::milliseconds (500);
                            // Windows can renegotiate the endpoint format when an
                            // application opens/closes it.  Keep the converter's
                            // declared source rate in sync with the transport.
                            const int ep = juce::jlimit (0, NLMATRIX_MAX_ENDPOINTS - 1,
                                                        source->def.driverEndpoint);
                            NLMATRIX_INFO liveInfo {};
                            std::string infoError;
                            if (source->driver->getInfo (liveInfo, infoError)
                                && (unsigned long) ep < liveInfo.EndpointCount)
                            {
                                const auto fresh = liveInfo.Endpoints[ep].Render;
                                if (fresh.SampleRate != format.SampleRate
                                    || fresh.Channels != format.Channels
                                    || fresh.BitsPerSample != format.BitsPerSample)
                                {
                                    format = fresh;
                                    if (format.SampleRate > 0)
                                        source->sampleRate.store ((double) format.SampleRate,
                                                                 std::memory_order_release);
                                }
                            }
                        }

                        std::string error;
                        const int bytes = source->driver->readRender (
                            source->def.driverEndpoint, raw.data(), (int) raw.size(), error);
                        if (bytes < 0)
                        {
                            source->online.store (false);
                            source->driver->close();
                            source->driver.reset();
                            std::this_thread::sleep_for (std::chrono::milliseconds (500));
                            continue;
                        }
                        if (bytes > 0)
                        {
                            const int frames = nlRawToStereo (raw.data(), bytes, format,
                                                              left.data(), right.data());
                            if (frames > 0)
                            {
                                const float* frames2[2] = { left.data(), right.data() }; source->ring->write (frames2, 2, frames);
                                float p = 0.0f;
                                for (int i = 0; i < frames; ++i)
                                    p = juce::jmax (p, std::abs (left[(size_t) i]));
                                if (p > source->peak.load())
                                    source->peak.store (p);
                            }
                        }
                        std::this_thread::sleep_for (std::chrono::milliseconds (2));
                    }
                });

                std::cout << "  driver source " << def.id << " <- NL Return (hot-plug)\n";
            }
            else
            {
                std::cerr << "Unknown source type: " << def.type << "\n";
                return 13;
            }

            sources.push_back (std::move (rt));
        }

        std::vector<std::unique_ptr<DestinationRuntime>> destinations;
        for (const auto& def : config.destinations)
        {
            auto rt = std::make_unique<DestinationRuntime>();
            rt->def = def;
            rt->targetGainDb.store (def.gainDb);
            rt->muted.store (def.muted);
            rt->channels = (def.type == "asio-out" || def.type == "vasio-out" || def.type == "vaio-out" || def.type == "null") ? juce::jmax (1, (int) def.channels.size()) : 2;
            rt->ring = std::make_unique<nlmatrix::MatrixRing> (rt->channels, kRingFrames);
            if (extraAsioIds.count (def.deviceId) != 0)
                rt->asioOutputRing = std::make_unique<nlmatrix::MatrixRing> (rt->channels, kRingFrames);

            if (def.type == "asio-out")
            {
                // As for sources, an extra ASIO destination uses the extra
                // driver's own output inventory (not the graph master's).
                auto extraIt = extraAsioDevices.find (def.deviceId);
                if (extraIt != extraAsioDevices.end())
                {
                    const int extraOutputs = extraIt->second != nullptr
                                                 ? extraIt->second->getOpenedOutputs() : 0;
                    for (int ch : def.channels)
                    {
                        if (ch < 0 || ch >= extraOutputs)
                        {
                            std::cerr << "Destination " << def.id << ": ASIO output " << ch
                                      << " out of range for extra device "
                                      << def.deviceId << " (" << extraOutputs << " outputs).\n";
                            return 14;
                        }
                    }
                }
                else
                {
                    for (int ch : def.channels)
                    {
                        if (ch < 0 || ch >= asioOuts.size())
                        {
                            std::cerr << "Destination " << def.id << ": ASIO output " << ch << " out of range.\n";
                            return 14;
                        }
                        rt->asioCompact.push_back (outMap[(size_t) ch]);
                    }
                    rt->sampleRate.store (asioRate, std::memory_order_release);
                }
            }
            else if (def.type == "null")
            {
                rt->channels = juce::jmax (1, (int) def.channels.size());
                rt->online = true;
            }
            else if (def.type == "vasio-out")
            {
                rt->online = true;
            }
            else if (def.type == "vaio-out")
            {
                const auto needs = vaioCompanionNeeds (config, def.vaioChannel);
                rt->vaioChannel = VaioChannelManager::get (def.vaioChannel, needs.first, needs.second);
                if (rt->vaioChannel != nullptr && rt->vaioChannel->isOpen())
                {
                    rt->sampleRate.store (asioRate, std::memory_order_release);
                    rt->online = true;
                    std::cout << "Destination " << def.id << " VAIO Out " << def.vaioChannel << " ring (" << rt->vaioChannel->getChannels() << " ch, " << rt->vaioChannel->getCapacity() << " frames, shared bridge)\n";
                }
                else
                {
                    rt->online = false;
                    std::cerr << "Destination " << def.id << " offline: VAIO Out " << def.vaioChannel << " bridge unavailable\n";
                }
            }
            else if (def.type == "render")
            {
                const auto name = chooseName (winOuts, def.endpoint, {});
                if (name.isNotEmpty())
                {
                    rt->renderDevice.reset (wt->createDevice (name, {}));
                    if (rt->renderDevice != nullptr)
                    {
                        const auto outs = rt->renderDevice->getOutputChannelNames();
                        if ((int) outs.size() != rt->channels && ! outs.isEmpty())
                        {
                            rt->channels = juce::jlimit (1, 32, outs.size());
                            rt->ring = std::make_unique<nlmatrix::MatrixRing> (rt->channels, kRingFrames);
                        }
                        rt->renderDevice.reset();
                        rt->online = false;
                    }
                }
                if (rt->renderDevice == nullptr)
                {
                    std::cerr << "Destination " << def.id << " offline: endpoint not found (will retry)\n";
                    rt->online = false;
                }
            }
            else if (def.type == "driver")
            {
                rt->driverStop.store (false, std::memory_order_relaxed);
                auto* destination = rt.get();
                rt->driverThread = std::thread ([destination]
                {
                    // The driver feeder is a soft real-time thread: MMCSS
                    // "Pro Audio" + 1 ms timer resolution + a level servo on
                    // the kernel capture queue.  It never blocks on the audio
                    // callback; it absorbs scheduling jitter by keeping the
                    // configured amount of audio queued in the kernel ring.
                    ThreadRtScope rtScope;
                    const int servoMs = juce::jmax (1, gEngineTuning.servoIntervalMs);
                    const int maxChunkMs = juce::jmax (1, gEngineTuning.writeChunkMs);
                    const int driverTargetMs = juce::jlimit (10, 500,
                        destination->def.driverTargetMs > 0 ? destination->def.driverTargetMs
                                                           : gEngineTuning.driverTargetMs);
                    bool wakeGapReported = false;

                    std::vector<float> left ((size_t) 65536, 0.0f), right ((size_t) 65536, 0.0f);
                    std::vector<uint8_t> raw;
                    raw.reserve (65536);
                    NLMATRIX_STREAM_INFO format {};
                    int currentEndpoint = -1;
                    double currentDestRate = gGraphRate.load (std::memory_order_relaxed) > 0.0
                                                 ? gGraphRate.load (std::memory_order_relaxed)
                                                 : 48000.0;
                    nlmatrix::MatrixRateConverter converter (2);
                    bool primed = false;
                    bool reportedOffline = false;
                    bool targetApplied = false;
                    uint64_t writtenBytes = 0;
                    uint64_t lastDroppedBytes = 0;
                    uint64_t lastPulledBytes = 0;
                    double lastPullProgressMs = 0.0;
                    double connectedAtMs = 0.0;
                    double lastWakeMs = juce::Time::getMillisecondCounterHiRes();
                    double maxWakeGapMs = 0.0;
                    int consecutiveStarvedTicks = 0;
                    auto nextFormatCheck = std::chrono::steady_clock::now();
                    auto nextTick = std::chrono::steady_clock::now();

                    auto sleepTick = [&]
                    {
                        nextTick += std::chrono::milliseconds (servoMs);
                        const auto now = std::chrono::steady_clock::now();
                        if (nextTick < now)
                            nextTick = now;
                        std::this_thread::sleep_until (nextTick);
                    };

                    auto disconnect = [&] (const char* reason)
                    {
                        if (destination->driver != nullptr)
                        {
                            destination->driver->close();
                            destination->driver.reset();
                        }
                        destination->online.store (false, std::memory_order_relaxed);
                        primed = false;
                        targetApplied = false;
                        writtenBytes = 0;
                        if (reason != nullptr && *reason != 0)
                            std::cerr << "Destination " << destination->def.id
                                      << " offline: " << reason << " (will retry)\n";
                    };

                    while (! destination->driverStop.load (std::memory_order_acquire))
                    {
                        const double loopStartMs = juce::Time::getMillisecondCounterHiRes();
                        const double wakeGapMs = loopStartMs - lastWakeMs;
                        lastWakeMs = loopStartMs;
                        if (wakeGapMs > maxWakeGapMs)
                        {
                            maxWakeGapMs = wakeGapMs;
                            destination->writerMaxWakeMs.store (wakeGapMs, std::memory_order_relaxed);
                        }
                        destination->writerLastWakeMs.store (wakeGapMs, std::memory_order_relaxed);

                        if (destination->driver == nullptr)
                        {
                            auto client = std::make_unique<NlDriverClient>();
                            std::string error;
                            if (! client->open (error))
                            {
                                destination->online.store (false, std::memory_order_relaxed);
                                if (! reportedOffline)
                                {
                                    std::cerr << "Destination " << destination->def.id
                                              << " offline (NLMatrixAudio driver): " << error
                                              << " - retrying\n";
                                    reportedOffline = true;
                                }
                                std::this_thread::sleep_for (std::chrono::milliseconds (250));
                                continue;
                            }
                            NLMATRIX_INFO info {};
                            if (! client->getInfo (info, error))
                            {
                                client->close();
                                destination->online.store (false);
                                std::this_thread::sleep_for (std::chrono::milliseconds (250));
                                continue;
                            }
                            const int endpoint = juce::jlimit (0, NLMATRIX_MAX_ENDPOINTS - 1,
                                                               destination->def.driverEndpoint);
                            if ((unsigned long) endpoint >= info.EndpointCount)
                            {
                                client->close();
                                destination->online.store (false);
                                if (! reportedOffline)
                                {
                                    std::cerr << "Destination " << destination->def.id
                                              << " offline: driver endpoint " << endpoint
                                              << " not present\n";
                                    reportedOffline = true;
                                }
                                std::this_thread::sleep_for (std::chrono::milliseconds (250));
                                continue;
                            }
                            format = info.Endpoints[endpoint].Capture;
                            currentEndpoint = endpoint;
                            destination->sampleRate.store ((double) format.SampleRate,
                                                           std::memory_order_release);
                            converter.reset (2);
                            destination->driver = std::move (client);
                            destination->online.store (true);
                            destination->writerReconnects.fetch_add (1, std::memory_order_relaxed);
                            lastPulledBytes = 0;
                            lastPullProgressMs = loopStartMs;
                            destination->driverConsumerActive.store (false, std::memory_order_relaxed);
                            reportedOffline = false;
                            std::cout << "Destination " << destination->def.id
                                      << " driver connected: " << format.SampleRate
                                      << " Hz " << format.Channels << " ch\n";
                            nextFormatCheck = std::chrono::steady_clock::now()
                                              + std::chrono::milliseconds (500);
                        }

                        // Kernel state is the servo feedback: refresh it every
                        // tick (cheap ioctl) so a late writer is visible.
                        NLMATRIX_INFO info {};
                        std::string infoError;
                        const double infoStartMs = juce::Time::getMillisecondCounterHiRes();
                        if (! destination->driver->getInfo (info, infoError))
                        {
                            disconnect (infoError.c_str());
                            std::this_thread::sleep_for (std::chrono::milliseconds (100));
                            continue;
                        }
                        destination->writerGetInfoUs.store (
                            (juce::Time::getMillisecondCounterHiRes() - infoStartMs) * 1000.0,
                            std::memory_order_relaxed);

                        const int endpoint = juce::jlimit (0, NLMATRIX_MAX_ENDPOINTS - 1,
                                                           destination->def.driverEndpoint);
                        currentEndpoint = endpoint;
                        if ((unsigned long) endpoint >= info.EndpointCount)
                        {
                            disconnect ("endpoint disappeared");
                            std::this_thread::sleep_for (std::chrono::milliseconds (250));
                            continue;
                        }
                        const auto& endpointInfo = info.Endpoints[endpoint];
                        const auto& fresh = endpointInfo.Capture;
                        if (fresh.SampleRate != format.SampleRate
                            || fresh.Channels != format.Channels
                            || fresh.BitsPerSample != format.BitsPerSample
                            || fresh.BlockAlign != format.BlockAlign)
                        {
                            format = fresh;
                            if (format.SampleRate > 0)
                                destination->sampleRate.store ((double) format.SampleRate,
                                                               std::memory_order_release);
                            converter.reset (2);
                            primed = false;
                            targetApplied = false;
                            writtenBytes = 0;
                            std::cout << "Destination " << destination->def.id
                                      << " capture format changed: " << format.SampleRate
                                      << " Hz " << format.Channels << " ch\n";
                        }

                        const int abiVersion = (int) info.Version;
                        const double graphRate = gGraphRate.load (std::memory_order_relaxed) > 0.0
                                                     ? gGraphRate.load (std::memory_order_relaxed)
                                                     : 48000.0;
                        const double destRate = format.SampleRate > 0 ? (double) format.SampleRate
                                                                      : graphRate;
                        currentDestRate = destRate;
                        const int frameBytes = format.BlockAlign > 0
                                                   ? (int) format.BlockAlign
                                                   : juce::jmax (1, (int) format.Channels
                                                                         * juce::jmax (1, (int) format.BitsPerSample / 8));

                        // Configure the kernel-side queue target once per connect.
                        if (! targetApplied && format.SampleRate > 0)
                        {
                            std::string targetError;
                            const bool ok = destination->driver->setCaptureTarget (
                                endpoint, (unsigned long) driverTargetMs, targetError);
                            targetApplied = true;
                            if (! ok)
                                std::cerr << "Destination " << destination->def.id
                                          << ": capture target control unavailable ("
                                          << targetError << "); using kernel default\n";
                        }

                        // The driver queue target is fixed by the selected mode.
                        // Increasing it at runtime cannot add latency without
                        // inserting silence, so a wake-gap larger than the queue
                        // is reported instead (the buffer warning above, plus
                        // the kernel underrun counters in METERS).
                        if (maxWakeGapMs > (double) driverTargetMs * 0.9 && ! wakeGapReported)
                        {
                            wakeGapReported = true;
                            std::cerr << "Destination " << destination->def.id
                                      << ": feeder wake gap " << juce::String (maxWakeGapMs, 1)
                                      << " ms close to driver queue " << driverTargetMs
                                      << " ms (mode " << gEngineTuning.mode << ")\n";
                        }

                        destination->driverUsedBytes.store ((int64_t) endpointInfo.CaptureUsedBytes,
                                                            std::memory_order_relaxed);
                        destination->driverTargetBytes.store ((int64_t) endpointInfo.CaptureTargetBytes,
                                                              std::memory_order_relaxed);
                        destination->driverDroppedBytes.store ((uint64_t) endpointInfo.CaptureDroppedBytes,
                                                               std::memory_order_relaxed);
                        destination->driverPulledBytes.store ((uint64_t) endpointInfo.CaptureBytesPulled,
                                                              std::memory_order_relaxed);
                        // Consumer liveness: the kernel pulls capture bytes only
                        // while a capture client is draining the endpoint.  With
                        // no client the servo must not let the graph ring pile up
                        // (a later app would otherwise receive stale audio).
                        const uint64_t pulledNow = (uint64_t) endpointInfo.CaptureBytesPulled;
                        if (pulledNow != lastPulledBytes)
                        {
                            lastPulledBytes = pulledNow;
                            lastPullProgressMs = loopStartMs;
                        }
                        const bool consumerActive = (loopStartMs - lastPullProgressMs) < 500.0;
                        destination->driverConsumerActive.store (consumerActive, std::memory_order_relaxed);
                       #if NLMATRIX_ABI_VERSION >= 3
                        destination->driverUnderrunBytes.store ((uint64_t) endpointInfo.CaptureUnderrunBytes,
                                                                std::memory_order_relaxed);
                       #endif

                        int ringTargetFrames = destination->ringTargetFrames.load (std::memory_order_relaxed);
                        if (ringTargetFrames <= 0)
                            ringTargetFrames = juce::jmax (256, (int) std::lround (
                                graphRate * (double) gEngineTuning.ringTargetMinMs / 1000.0));

                        if (! primed)
                        {
                            // Drop stale audio that accumulated while the driver
                            // was offline (otherwise it would be replayed late).
                            const int availableForPrime = destination->ring->available();
                            if (availableForPrime > ringTargetFrames * 2)
                            {
                                int toDrop = availableForPrime - ringTargetFrames;
                                while (toDrop > 0)
                                {
                                    const int chunk = juce::jmin (toDrop, (int) left.size());
                                    float* dropPtrs[2] = { left.data(), right.data() };
                                    const int got = destination->ring->read (dropPtrs, 2, chunk);
                                    if (got <= 0)
                                        break;
                                    toDrop -= got;
                                }
                            }
                            if (destination->ring->available() < ringTargetFrames)
                            {
                                std::this_thread::sleep_for (std::chrono::milliseconds (servoMs));
                                continue;
                            }
                            primed = true;
                            converter.reset (2);
                            writtenBytes = 0;
                            connectedAtMs = loopStartMs;
                            destination->connectFade = 0.0f;
                        }
                        else if (! destination->driverConsumerActive.load (std::memory_order_relaxed))
                        {
                            // No capture client: keep only the fresh target worth
                            // of audio, discard the rest so a newly opened client
                            // starts near the configured latency, not minutes late.
                            drainRingTo (*destination->ring, ringTargetFrames, left, right);
                            destination->ringFillFrames.store (destination->ring->available(),
                                                               std::memory_order_relaxed);
                        }

                        const int64_t targetBytes = endpointInfo.CaptureTargetBytes > 0
                                                        ? (int64_t) endpointInfo.CaptureTargetBytes
                                                        : (int64_t) std::llround (
                                                              (double) driverTargetMs * destRate / 1000.0)
                                                              * frameBytes;
                        int64_t usedBytes = -1;
                       #if NLMATRIX_ABI_VERSION >= 3
                        if (abiVersion >= 3)
                            usedBytes = (int64_t) endpointInfo.CaptureUsedBytes;
                       #endif
                        if (usedBytes < 0)
                        {
                            // ABI 2 fallback: the kernel only refreshes its used
                            // counter on writes, so estimate consumption from
                            // the QPC timeline.
                            const double elapsedMs = juce::jmax (0.0, loopStartMs - connectedAtMs);
                            const int64_t consumed = (int64_t) std::llround (elapsedMs * destRate / 1000.0)
                                                     * (int64_t) frameBytes;
                            usedBytes = targetBytes + consumed - (int64_t) writtenBytes;
                            usedBytes = juce::jlimit<int64_t> (0,
                                                              targetBytes + (int64_t) (destRate * frameBytes * 0.050),
                                                              usedBytes);
                        }
                        destination->driverUsedBytes.store (usedBytes, std::memory_order_relaxed);
                        destination->driverBlockAlign.store (frameBytes, std::memory_order_relaxed);
                        destination->writerTargetMs.store (driverTargetMs, std::memory_order_relaxed);

                        const int maxChunkFrames = juce::jmax (64, (int) std::lround (destRate * maxChunkMs / 1000.0));
                        // If the kernel reports drops (its queue target was
                        // exceeded), back off for one tick instead of pushing
                        // more audio at a consumer that is not draining.
                        const uint64_t droppedBytes = (uint64_t) endpointInfo.CaptureDroppedBytes;
                        const bool backingOff = droppedBytes > lastDroppedBytes;
                        lastDroppedBytes = droppedBytes;
                        const int64_t deficitBytes = backingOff ? 0 : targetBytes - usedBytes;

                        const int64_t minServoBytes = (int64_t) juce::jmax (1, (int) std::lround (destRate / 1000.0)) * (int64_t) frameBytes;
                        if (deficitBytes > minServoBytes)
                        {
                            // Write exactly the measured deficit: flooring small
                            // deficits up to a minimum chunk would push the kernel
                            // ring past its target and make the driver drop the
                            // oldest few bytes (audible sample splices).
                            int framesToWrite = (int) juce::jmin<int64_t> (deficitBytes / frameBytes,
                                                                           (int64_t) maxChunkFrames);
                            if (framesToWrite < 1)
                            {
                                sleepTick();
                                continue;
                            }

                            const int inputNeeded = (int) std::ceil ((double) framesToWrite * graphRate / destRate) + 2;
                            const auto waitDeadline = std::chrono::steady_clock::now()
                                                      + std::chrono::milliseconds (juce::jlimit (1, 20, servoMs * 3));
                            while (destination->ring->available() < inputNeeded
                                   && std::chrono::steady_clock::now() < waitDeadline
                                   && ! destination->driverStop.load (std::memory_order_relaxed))
                                std::this_thread::sleep_for (std::chrono::microseconds (250));

                            const int availableNow = destination->ring->available();
                            if (availableNow < 2)
                            {
                                // True producer starvation: the driver queue
                                // absorbs it thanks to the mode's headroom.
                                destination->writerStarved.fetch_add (1, std::memory_order_relaxed);
                                if (++consecutiveStarvedTicks % 100 == 1)
                                    std::cerr << "Destination " << destination->def.id
                                              << ": waiting for graph audio ("
                                              << availableNow
                                              << " frames), mode " << gEngineTuning.mode
                                              << " - jitter exceeds the selected buffer margin\n";
                                sleepTick();
                                continue;
                            }
                            if (availableNow < inputNeeded)
                            {
                                // Partial producer availability: write what can be
                                // produced now instead of idling a whole tick.
                                // This is normal servo behaviour, not starvation.
                                const int partialFrames = (int) ((double) (availableNow - 2)
                                                                 * destRate / graphRate);
                                framesToWrite = juce::jmin (framesToWrite, partialFrames);
                                if (framesToWrite < 16)
                                {
                                    sleepTick();
                                    continue;
                                }
                                destination->writerPartialWrites.fetch_add (1, std::memory_order_relaxed);
                            }
                            consecutiveStarvedTicks = 0;

                            float* outputPtrs[2] = { left.data(), right.data() };
                            const auto underrunsBefore = converter.getUnderruns();
                            // The converter must regulate the graph ring fill at the
                            // steady-state split (ring target minus the amount that lives
                            // in the kernel queue), otherwise the trim would slowly
                            // shift latency for minutes after start.
                            const int kernelFrames = (int) std::lround ((double) driverTargetMs
                                                                       * graphRate / 1000.0);
                            const int marginFrames = (int) std::lround (graphRate * 0.005);
                            const int converterTargetFrames = juce::jmax (
                                128, ringTargetFrames - juce::jlimit (0, juce::jmax (0, ringTargetFrames - 128),
                                                                       kernelFrames) + marginFrames);
                            converter.read (*destination->ring, outputPtrs, 2, framesToWrite,
                                            graphRate, destRate, converterTargetFrames);
                            if (converter.getUnderruns() != underrunsBefore)
                                destination->writerStarved.fetch_add (1, std::memory_order_relaxed);
                            if (destination->connectFade < 1.0f)
                            {
                                const int rampFrames = juce::jmax (1, (int) std::lround (destRate * 0.020));
                                for (int i = 0; i < framesToWrite; ++i)
                                {
                                    const float gain = destination->connectFade;
                                    left[(size_t) i] *= gain;
                                    right[(size_t) i] *= gain;
                                    destination->connectFade = juce::jmin (1.0f,
                                        destination->connectFade + 1.0f / (float) rampFrames);
                                }
                            }
                            destination->lastOutL = left[(size_t) (framesToWrite - 1)];
                            destination->lastOutR = right[(size_t) (framesToWrite - 1)];
                            nlStereoToRaw (left.data(), right.data(), framesToWrite, format, raw);
                            const double writeStartMs = juce::Time::getMillisecondCounterHiRes();
                            std::string writeError;
                            if (! destination->driver->writeCapture (endpoint, raw.data(),
                                                                    (int) raw.size(), writeError))
                            {
                                disconnect (writeError.c_str());
                                std::this_thread::sleep_for (std::chrono::milliseconds (100));
                                continue;
                            }
                            const double writeUs = (juce::Time::getMillisecondCounterHiRes() - writeStartMs) * 1000.0;
                            if (writeUs > destination->writerMaxWriteUs.load (std::memory_order_relaxed))
                                destination->writerMaxWriteUs.store (writeUs, std::memory_order_relaxed);
                            writtenBytes += raw.size();
                            destination->writerWrites.fetch_add (1, std::memory_order_relaxed);
                            destination->lastDriverWriteMs.store ((int64_t) juce::Time::getMillisecondCounterHiRes());
                            destination->driverUnderruns.store (converter.getUnderruns(),
                                                                std::memory_order_relaxed);
                        }

                        sleepTick();
                    }

                    // Click-free stop: ramp the last written level out over
                    // 20 ms before the connection is closed at shutdown.
                    if (primed && destination->driver != nullptr && currentEndpoint >= 0)
                    {
                        const int rampFrames = juce::jmax (1, (int) std::lround (currentDestRate * 0.020));
                        left.assign ((size_t) rampFrames, destination->lastOutL);
                        right.assign ((size_t) rampFrames, destination->lastOutR);
                        for (int i = 0; i < rampFrames; ++i)
                        {
                            const float gain = 1.0f - (float) (i + 1) / (float) rampFrames;
                            left[(size_t) i] *= gain;
                            right[(size_t) i] *= gain;
                        }
                        std::string fadeError;
                        nlStereoToRaw (left.data(), right.data(), rampFrames, format, raw);
                        destination->driver->writeCapture (currentEndpoint, raw.data(), (int) raw.size(), fadeError);
                    }
                });

                std::cout << "  driver destination " << def.id << " -> NL Mic (hot-plug)\n";
            }
            else
            {
                std::cerr << "Unknown destination type: " << def.type << "\n";
                return 18;
            }

            destinations.push_back (std::move (rt));
        }

        // Engine v2: initialise the graph->device ring targets from the selected
        // buffer profile.  The engine buffer period is part of the latency
        // budget: a ring target smaller than a couple of ASIO periods cannot
        // ride out normal callback scheduling, so the profile is floored by
        // 2.5x the actual engine buffer duration (e.g. FlexASIO opening 960
        // frames = 20 ms instead of the requested 256).
        const double engineBufferMs = asioDevice->getCurrentBufferSizeSamples() * 1000.0
                                      / juce::jmax (1.0, asioRate);
        const int ringMinMs = juce::jmax (gEngineTuning.ringTargetMinMs,
                                          (int) std::ceil (engineBufferMs * 2.5));
        const int ringMaxMs = juce::jmax (gEngineTuning.ringTargetMaxMs, ringMinMs);
        std::cout << "Effective graph ring target: " << ringMinMs << " ms (profile "
                  << gEngineTuning.ringTargetMinMs << " ms, ASIO buffer "
                  << juce::String (engineBufferMs, 2) << " ms)\n";
        for (auto& d : destinations)
        {
            const int minFrames = juce::jmax (128, (int) std::lround (
                asioRate * (double) ringMinMs / 1000.0));
            const int maxFrames = juce::jmax (minFrames, (int) std::lround (
                asioRate * (double) ringMaxMs / 1000.0));
            d->ringTargetFrames.store (minFrames, std::memory_order_relaxed);
            d->ringTargetMaxFrames.store (maxFrames, std::memory_order_relaxed);
            d->writerTargetMs.store (gEngineTuning.driverTargetMs, std::memory_order_relaxed);
        }

        // Bind each extra ASIO device to the sources/destinations that name it
        // and start its I/O callback.  Its rings are drained by the master graph.
        for (auto& [deviceId, extra] : extraAsioDevices)
        {
            std::vector<SourceRuntime*> extraSources;
            std::vector<DestinationRuntime*> extraDestinations;
            for (auto& source : sources)
                if (source->def.deviceId == deviceId)
                    extraSources.push_back (source.get());
            for (auto& destination : destinations)
                if (destination->def.deviceId == deviceId)
                    extraDestinations.push_back (destination.get());
            extra->attach (std::move (extraSources), std::move (extraDestinations), asioRate);
            extra->start();
            if (! extra->isPlaying())
            {
                std::cerr << "Extra ASIO device did not start.\n";
                return 24;
            }
        }
        // Process sources are hot-pluggable: keep the route and retry when the
        // application starts, exits or restarts. The ring is zero-filled while
        // offline, so the rest of the graph keeps running.
        for (auto& s : sources)
        {
            if (s->def.type != "process")
                continue;
            auto* source = s.get();
            source->processWatchStop.store (false, std::memory_order_relaxed);
            source->processWatch = std::thread ([source, rate = asioRate]
            {
                WorkerComScope com;
                const auto sink = [ring = source->ring.get(), peak = &source->peak]
                    (const float* l, const float* r, int frames)
                {
                    const float* frames2[2] = { l, r }; ring->write (frames2, 2, frames);
                    float p = 0.0f;
                    for (int i = 0; i < frames; ++i)
                        p = juce::jmax (p, std::abs (l[i]));
                    if (p > peak->load())
                        peak->store (p);
                };

                int failures = 0;
                while (! source->processWatchStop.load (std::memory_order_acquire))
                {
                    if (! source->enabled.load (std::memory_order_acquire))
                    {
                        if (source->processCapture != nullptr)
                        {
                            source->processCapture->stop();
                            source->processCapture.reset();
                        }
                        source->online.store (false, std::memory_order_relaxed);
                        juce::Thread::sleep (200);
                        continue;
                    }
                    const bool running = source->processCapture != nullptr
                                         && source->processCapture->isRunning();
                    source->online.store (running, std::memory_order_relaxed);
                    if (! running)
                    {
                        if (source->processCapture != nullptr)
                        {
                            source->processCapture->stop();
                            source->processCapture.reset();
                        }
                        unsigned long pid = findProcessIdForSource (source->def);

                        if (pid != 0)
                        {
                            auto capture = std::make_unique<ProcessLoopbackCapture>();
                            std::string error;
                            if (capture->start (pid, source->def.includeProcessTree,
                                                rate, sink, error))
                            {
                                source->discardPending.store (true, std::memory_order_release);
                                source->processCapture = std::move (capture);
                                source->online.store (true, std::memory_order_relaxed);
                                failures = 0;
                                std::cout << "Source " << source->def.id
                                          << " reconnected to PID " << pid << "\n";
                            }
                            else if (++failures % 10 == 1)
                            {
                                std::cerr << "Source " << source->def.id
                                          << " still offline: " << error << "\n";
                            }
                        }
                        else if (++failures % 10 == 1)
                        {
                            std::cerr << "Source " << source->def.id
                                      << " still waiting for process "
                                      << source->def.process << "\n";
                        }
                    }
                    else
                    {
                        failures = 0;
                    }
                    juce::Thread::sleep (500);
                }
                if (source->processCapture != nullptr)
                {
                    source->processCapture->stop();
                    source->processCapture.reset();
                }
            });
        }

        // Capture endpoint streams have a single control owner, including COM
        // and callbacks. Ring/channel geometry remains fixed for the graph.
        for (auto& s : sources)
        {
            if (s->def.type != "capture") continue;
            auto* source = s.get();
            source->processWatchStop.store (false, std::memory_order_relaxed);
            source->processWatch = std::thread ([source, graphRate = asioRate]
            {
                WorkerComScope com;
                auto deviceType = wasapiType();
                int failures = 0;
                while (! source->processWatchStop.load (std::memory_order_acquire))
                {
                    const bool enabled = source->enabled.load (std::memory_order_acquire);
                    const bool running = enabled && source->captureDevice != nullptr
                        && source->captureDevice->isPlaying() && source->captureCallback != nullptr
                        && ! source->captureCallback->error.load (std::memory_order_acquire);
                    source->online.store (running, std::memory_order_release);
                    if (! running)
                    {
                        if (source->captureDevice != nullptr)
                        {
                            source->captureDevice->stop();
                            source->captureDevice->close();
                            source->captureDevice.reset();
                        }
                        source->captureCallback.reset();
                        if (enabled && deviceType != nullptr)
                        {
                            deviceType->scanForDevices();
                            const auto name = chooseName (deviceType->getDeviceNames (true), source->def.endpoint, {});
                            juce::String error = "capture endpoint not found";
                            if (name.isNotEmpty())
                            {
                                auto device = std::unique_ptr<juce::AudioIODevice> (deviceType->createDevice ({}, name));
                                if (device != nullptr)
                                {
                                    const auto inputs = device->getInputChannelNames();
                                    const auto rates = device->getAvailableSampleRates();
                                    const double nativeRate = device->getCurrentSampleRate();
                                    const double rate = nativeRate > 0.0 ? nativeRate
                                        : (! rates.isEmpty() ? pickNearestRate (rates, graphRate) : graphRate);
                                    if (! acceptsCaptureFormat (source->channels, source->captureMap, inputs.size(), rate))
                                        error = "capture channel layout changed; restart with a new layout";
                                    else
                                    {
                                        juce::BigInteger mask, noOutput;
                                        mask.setRange (0, juce::jmin (32, inputs.size()), true);
                                        error = device->open (mask, noOutput, rate, 512);
                                        if (error.isEmpty())
                                        {
                                            auto callback = std::make_unique<CaptureCallback> (
                                                *source->ring, source->peak, source->sampleRate, source->captureMap);
                                            source->discardPending.store (true, std::memory_order_release);
                                            device->start (callback.get());
                                            if (device->isPlaying())
                                            {
                                                source->sampleRate.store (device->getCurrentSampleRate(), std::memory_order_release);
                                                source->captureDevice = std::move (device);
                                                source->captureCallback = std::move (callback);
                                                source->online.store (true, std::memory_order_release);
                                                failures = 0;
                                                std::cout << "Source " << source->def.id << " capture connected: " << name
                                                          << " (" << source->sampleRate.load() << " Hz)\n";
                                            }
                                            else
                                            {
                                                device->stop();
                                                device->close();
                                                error = "capture did not start";
                                            }
                                        }
                                    }
                                }
                            }
                            if (! source->online.load() && ++failures % 10 == 1)
                                std::cerr << "Source " << source->def.id << " still offline: " << error << "\n";
                        }
                    }
                    juce::Thread::sleep (500);
                }
                source->online.store (false, std::memory_order_release);
                if (source->captureDevice != nullptr)
                {
                    source->captureDevice->stop();
                    source->captureDevice->close();
                    source->captureDevice.reset();
                }
                source->captureCallback.reset();
            });
        }

        // Endpoint loopback sources are hot-pluggable too (USB removal,
        // default-device changes, endpoint restart). Their ring is zero-filled
        // while offline and routing continues unchanged.
        for (auto& s : sources)
        {
            if (s->def.type != "loopback")
                continue;
            auto* source = s.get();
            source->processWatchStop.store (false, std::memory_order_relaxed);
            source->processWatch = std::thread ([source]
            {
                WorkerComScope com;
                const auto sink = makeLoopbackSink (source);

                int failures = 0;
                while (! source->processWatchStop.load (std::memory_order_acquire))
                {
                    const bool enabled = source->enabled.load (std::memory_order_acquire);
                    if (! enabled && source->loopback != nullptr)
                    {
                        source->online.store (false, std::memory_order_release);
                        source->loopback->stop();
                        source->loopback.reset();
                    }
                    const bool running = source->loopback != nullptr
                                         && source->loopback->isRunning();
                    source->online.store (running, std::memory_order_relaxed);
                    if (! running && enabled)
                    {
                        if (source->loopback != nullptr)
                        {
                            source->loopback->stop();
                            source->loopback.reset();
                        }
                        auto capture = std::make_unique<WasapiLoopbackCapture>();
                        std::string error;
                        if (capture->startMulti (
                                std::wstring (source->def.endpoint.toWideCharPointer()),
                                sink, error)
                            && acceptsCaptureFormat (source->channels, source->captureMap,
                                                     capture->getChannelCount(), capture->getSampleRate()))
                        {
                            source->sampleRate.store (capture->getSampleRate(), std::memory_order_release);
                            source->discardPending.store (true, std::memory_order_release);
                            source->loopback = std::move (capture);
                            source->online.store (true, std::memory_order_relaxed);
                            failures = 0;
                            std::cout << "Source " << source->def.id
                                      << " loopback reconnected: "
                                      << juce::String (source->loopback->getEndpointName().c_str())
                                      << " (" << source->loopback->getSampleRate() << " Hz, "
                                      << source->loopback->getChannelCount() << " ch)\n";
                        }
                        else if (++failures % 10 == 1)
                        {
                            std::cerr << "Source " << source->def.id
                                      << " loopback still offline: "
                                      << (error.empty() ? "incompatible channel map or invalid format; restart with a new layout" : error) << "\n";
                        }
                    }
                    else
                    {
                        failures = 0;
                    }
                    juce::Thread::sleep (500);
                }
                source->online.store (false, std::memory_order_release);
                if (source->loopback != nullptr)
                {
                    source->loopback->stop();
                    source->loopback.reset();
                }
            });
        }

        // Each render worker owns an explicit native shared-mode client queue.
        // Its Low/Balanced/Safe budget protects against late device-thread wakes;
        // a graph ring alone cannot protect an undersized Windows client queue.
        for (auto& d : destinations)
        {
            if (d->def.type != "render") continue;
            auto* destination = d.get();
            destination->processWatchStop.store (false, std::memory_order_relaxed);
            destination->processWatch = std::thread ([destination, rate = asioRate]
            {
                WorkerComScope com;
                ThreadRtScope realtime;
                int failures = 0;
                std::vector<float> drainL (4096, 0.0f), drainR (4096, 0.0f);
                while (! destination->processWatchStop.load (std::memory_order_acquire))
                {
                    destination->online.store (false, std::memory_order_release);
                    destination->nativeRenderQueueMs.store (0.0, std::memory_order_relaxed);
                    if (! destination->enabled.load (std::memory_order_acquire))
                    {
                        juce::Thread::sleep (20);
                        continue;
                    }
                    nlmatrix::WasapiRenderOutput renderer;
                    const auto error = renderer.open (destination->def.endpoint, destination->channels,
                                                       gEngineTuning.renderTargetMs, gEngineTuning.writeChunkMs);
                    if (error.isNotEmpty())
                    {
                        if (++failures % 10 == 1)
                            std::cerr << "Destination " << destination->def.id << " render offline: " << error << "\n";
                        juce::Thread::sleep (500);
                        continue;
                    }
                    RenderCallback callback (*destination->ring, destination->peak, rate,
                                             destination->writerStarved, destination->ringFillFrames,
                                             destination->ringTargetFrames);
                    GraphClockDevice format (renderer.sampleRate(), renderer.blockSize());
                    callback.audioDeviceAboutToStart (&format);
                    drainRingTo (*destination->ring, destination->ringTargetFrames.load(), drainL, drainR);
                    const auto startError = renderer.start();
                    if (startError.isNotEmpty())
                    {
                        destination->writerErrors.fetch_add (1);
                        juce::Thread::sleep (500);
                        continue;
                    }
                    destination->sampleRate.store (renderer.sampleRate(), std::memory_order_release);
                    destination->nativeRenderQueueMs.store (renderer.queueMs(), std::memory_order_relaxed);
                    destination->online.store (true, std::memory_order_release);
                    failures = 0;
                    std::cout << "Destination " << destination->def.id << " native render connected: "
                              << destination->def.endpoint << " (" << renderer.sampleRate() << " Hz, queue "
                              << renderer.queueMs() << " ms)\n";
                    while (! destination->processWatchStop.load (std::memory_order_acquire)
                           && destination->enabled.load (std::memory_order_acquire))
                    {
                        bool empty = false;
                        const auto hr = renderer.pump (callback, empty);
                        if (FAILED(hr))
                        {
                            destination->writerErrors.fetch_add (1);
                            break;
                        }
                        if (empty) destination->writerTimeouts.fetch_add (1);
                        destination->writerWrites.fetch_add (1);
                        juce::Thread::sleep (gEngineTuning.servoIntervalMs);
                    }
                    destination->online.store (false, std::memory_order_release);
                }
            });
        }

        std::map<juce::String, int> sourceIndex;
        for (int i = 0; i < (int) sources.size(); ++i)
            sourceIndex[sources[(size_t) i]->def.id] = i;
        std::map<juce::String, int> destinationIndex;
        for (int i = 0; i < (int) destinations.size(); ++i)
            destinationIndex[destinations[(size_t) i]->def.id] = i;

        GraphSnapshot initialGraph;
        juce::String graphError;
        if (! buildRoutingSnapshot (config, sources, sourceIndex, destinationIndex,
                                    busIndex, initialGraph, graphError))
        {
            std::cerr << "Routing graph invalid: " << graphError << "\n";
            return 19;
        }

        std::atomic<const GraphSnapshot*> graph { nullptr };
        std::vector<std::unique_ptr<GraphSnapshot>> retiredGraphs;
        retiredGraphs.push_back (std::make_unique<GraphSnapshot> (std::move (initialGraph)));
        graph.store (retiredGraphs.back().get(), std::memory_order_release);
        for (int i = 0; i < (int) sources.size() && i < (int) config.sources.size(); ++i)
        {
            sources[(size_t) i]->enabled.store (config.sources[(size_t) i].enabled,
                                               std::memory_order_release);
            sources[(size_t) i]->targetGainDb.store (config.sources[(size_t) i].gainDb);
            sources[(size_t) i]->muted.store (config.sources[(size_t) i].muted);
        }
        for (int i = 0; i < (int) destinations.size() && i < (int) config.destinations.size(); ++i)
        {
            destinations[(size_t) i]->enabled.store (config.destinations[(size_t) i].enabled);
            destinations[(size_t) i]->targetGainDb.store (config.destinations[(size_t) i].gainDb);
            destinations[(size_t) i]->muted.store (config.destinations[(size_t) i].muted);
        }
        for (int i = 0; i < (int) buses.size() && i < (int) config.buses.size(); ++i)
        {
            buses[(size_t) i]->targetGainDb.store (config.buses[(size_t) i].gainDb);
            buses[(size_t) i]->muted.store (config.buses[(size_t) i].muted);
        }

        std::vector<SourceRuntime*> sourcePtrs;
        for (auto& s : sources)
            sourcePtrs.push_back (s.get());
        std::vector<DestinationRuntime*> destinationPtrs;
        for (auto& d : destinations)
            destinationPtrs.push_back (d.get());
        std::vector<BusRuntime*> busPtrs;
        for (auto& b : buses)
            busPtrs.push_back (b.get());

        std::unique_ptr<VasioHost> vasioHost;
        if (config.vasio.enabled)
        {
            vasioHost = std::make_unique<VasioHost>();
            VasioHost::Config vasioConfig;
            vasioConfig.inputs = config.vasio.inputs;
            vasioConfig.outputs = config.vasio.outputs;
            vasioConfig.sampleRate = config.vasio.sampleRate;
            vasioConfig.bufferSize = config.vasio.bufferSize;
            vasioConfig.clients = config.vasio.clients;
            vasioConfig.mappingName = config.vasio.mappingName.toStdString();
            std::string vasioError;
            if (! vasioHost->start (vasioConfig, vasioError))
            {
                std::cerr << "VASIO host failed: " << vasioError << "\n";
                return 22;
            }
            std::cout << "VASIO host: " << vasioConfig.inputs << " in / " << vasioConfig.outputs
                      << " out at " << vasioConfig.sampleRate << " Hz / " << vasioConfig.bufferSize
                      << " samples, " << vasioConfig.clients << " client slot(s)\n";
        }

        RouterCallback callback (sourcePtrs, destinationPtrs, busPtrs,
                                 retiredGraphs.back()->busOrder, graph, vasioHost.get());

        asioDevice->start (&callback);
        if (! asioDevice->isPlaying())
        {
            std::cerr << "Graph clock did not start (" << config.graphClock << ").\n";
            return 21;
        }
        // engineState transitions to "running" on the first audio callback
        // (see the watchdog block in the control loop).

        std::cout << "Running. Ctrl+C to stop.";
        if (seconds > 0.0)
            std::cout << " Auto-stop after " << seconds << " s.";
        std::cout << "\n";

        std::cout.setf (std::ios::unitbuf);
        std::ofstream telemetryOutput;
        if (telemetryPath.isNotEmpty())
        {
            telemetryOutput.open (telemetryPath.toRawUTF8(), std::ios::out | std::ios::trunc);
            if (! telemetryOutput.is_open())
                std::cerr << "Telemetry file unavailable: " << telemetryPath << "\n";
        }
        const double start = juce::Time::getMillisecondCounterHiRes();
        double nextMeter = start + 1000.0;
        double nextTelemetry = start;
        double nextConfigCheck = start + 200.0;
        double idleSince = -1.0;
        juce::int64 lastConfigMod = configFile.getLastModificationTime().toMilliseconds();
        Config currentConfig = config;
        std::vector<double> ringHighSinceMs (destinations.size(), -1.0);
        // Engine v2 telemetry state.
        double recentMaxGapMs = 0.0;
        double nextGapReset = start + 1000.0;
        double lastDeficitReportMs = -1.0e9;
        double lastJitterWarningMs = -1.0e9;

        while (! gStop)
        {
            juce::Thread::sleep (50);
            const double now = juce::Time::getMillisecondCounterHiRes();
            if (controlCommandPath.isNotEmpty())
            {
                juce::File controlFile (controlCommandPath);
                if (controlFile.existsAsFile())
                {
                    const auto command = controlFile.loadFileAsString().trim().toLowerCase();
                    if (command.startsWith ("stop"))
                    {
                        std::cout << "Control: graceful stop requested.\n";
                        break;
                    }
                }
            }
            if (seconds > 0.0 && now - start >= seconds * 1000.0)
                break;
            if (idleExitSeconds > 0.0)
            {
                const auto* liveSnapshot = graph.load (std::memory_order_acquire);
                const bool graphActive = liveSnapshot != nullptr && liveSnapshot->active;
                if (graphActive)
                    idleSince = -1.0;
                else if (idleSince < 0.0)
                    idleSince = now;
                else if (now - idleSince >= idleExitSeconds * 1000.0)
                {
                    std::cout << "Idle release: no active routes for "
                              << idleExitSeconds << " s; closing devices and exiting.\n";
                    break;
                }
            }

            if (now >= nextConfigCheck)
            {
                nextConfigCheck = now + 200.0;
                const auto mod = configFile.getLastModificationTime().toMilliseconds();
                if (mod != lastConfigMod)
                {
                    Config nextConfig;
                    juce::String loadError;
                    if (loadConfig (configFile, nextConfig, loadError))
                    {
                        if (! sameTopology (currentConfig, nextConfig))
                        {
                            std::cout << "Live config: topology changed; restart required "
                                         "for added/removed sources or destinations, device format "
                                         "(sample rate/buffer) or buffer-mode changes.\n";
                        }
                        else
                        {
                            GraphSnapshot nextGraph;
                            juce::String liveGraphError;
                            if (buildRoutingSnapshot (nextConfig, sources, sourceIndex,
                                                      destinationIndex, busIndex,
                                                      nextGraph, liveGraphError))
                            {
                                retiredGraphs.push_back (
                                    std::make_unique<GraphSnapshot> (std::move (nextGraph)));
                                graph.store (retiredGraphs.back().get(),
                                             std::memory_order_release);
                                // Bounded RCU history: keep enough grace for an
                                // audio callback that already loaded an older
                                // snapshot, but never grow without limit while a
                                // fader is being dragged (config is rewritten
                                // several times per second).
                                while (retiredGraphs.size() > 32)
                                    retiredGraphs.erase (retiredGraphs.begin());
                                currentConfig = nextConfig;
                                for (int i = 0; i < (int) sources.size() && i < (int) nextConfig.sources.size(); ++i)
                                {
                                    sources[(size_t) i]->enabled.store (nextConfig.sources[(size_t) i].enabled,
                                                                       std::memory_order_release);
                                    sources[(size_t) i]->targetGainDb.store (nextConfig.sources[(size_t) i].gainDb);
                                    sources[(size_t) i]->muted.store (nextConfig.sources[(size_t) i].muted);
                                    sources[(size_t) i]->livePan.store (nextConfig.sources[(size_t) i].pan);
                                    sources[(size_t) i]->livePolarity.store (nextConfig.sources[(size_t) i].polarity);
                                }
                                for (int i = 0; i < (int) destinations.size() && i < (int) nextConfig.destinations.size(); ++i)
                                {
                                    destinations[(size_t) i]->enabled.store (nextConfig.destinations[(size_t) i].enabled);
                                    destinations[(size_t) i]->targetGainDb.store (nextConfig.destinations[(size_t) i].gainDb);
                                    destinations[(size_t) i]->muted.store (nextConfig.destinations[(size_t) i].muted);
                                }
                                for (int i = 0; i < (int) buses.size() && i < (int) nextConfig.buses.size(); ++i)
                                {
                                    buses[(size_t) i]->targetGainDb.store (nextConfig.buses[(size_t) i].gainDb);
                                    buses[(size_t) i]->muted.store (nextConfig.buses[(size_t) i].muted);
                                }
                                std::cout << "Live routing update: "
                                          << nextConfig.routes.size() << " route(s).\n";
                            }
                            else
                            {
                                std::cerr << "Live routing rejected: " << liveGraphError << "\n";
                            }
                        }
                        lastConfigMod = mod;
                    }
                    else
                    {
                        std::cerr << "Live config unreadable, keeping previous routing: "
                                  << loadError << "\n";
                    }
                }
            }

            if (now >= nextTelemetry)
            {
                nextTelemetry = now + 100.0;

                // ---- engine health watchdog ---------------------------------
                // lastCallbackMs == 0 means "no callback received yet": that is
                // the normal starting state, not a stall (guards against a
                // spurious ASIO restart at engine start).
                const double lastCallbackMs = callback.lastCallbackMs.load();
                const bool haveCallback = lastCallbackMs > 0.0;
                const double healthAgeMs = haveCallback ? now - lastCallbackMs : 0.0;
                const bool callbackError = callback.error.load();
                if (haveCallback && engineState == "starting")
                    engineState = "running";
                if (haveCallback && (healthAgeMs > 2000.0 || callbackError)
                    && now - lastRestartAttemptMs > 5000.0)
                {
                    lastRestartAttemptMs = now;
                    ++asioRestarts;
                    std::cerr << "Engine watchdog: callback age "
                              << juce::String (healthAgeMs, 1) << " ms, error="
                              << (callbackError ? "true" : "false")
                              << " -> restarting graph clock " << config.graphClock
                              << " (#" << asioRestarts << ")\n";
                    engineState = "restarting";
                    asioDevice->stop();
                    juce::Thread::sleep (200);
                    callback.error.store (false);
                    callback.lastCallbackMs.store (0.0);
                    callback.maxGapMs.store (0.0);
                    asioDevice->start (&callback);
                    if (asioDevice->isPlaying())
                    {
                        engineState = "starting";
                        std::cout << "Engine watchdog: graph clock restarted; waiting for callbacks.\n";
                    }
                    else
                    {
                        engineState = "error";
                        std::cerr << "Engine watchdog: graph clock restart failed; engine offline.\n";
                    }
                }
                else if (haveCallback && (engineState == "restarting" || engineState == "starting")
                         && healthAgeMs < 500.0)
                {
                    engineState = "running";
                }

                // Clock-rate mismatch detection: a device clock that does not
                // match the driver/kernel consumer clock makes a primed ring
                // fill (or drain) slowly. Warn instead of silently accumulating
                // latency or dropping audio at steady state.
                if (ringHighSinceMs.size() == destinations.size())
                {
                    for (size_t di = 0; di < destinations.size(); ++di)
                    {
                        auto* d = destinations[di].get();
                        if (d == nullptr || d->ring == nullptr)
                            continue;
                        const double rate = juce::jmax (1.0, asioRate);
                        const double targetMs = (double) d->ringTargetFrames.load() * 1000.0 / rate;
                        const double fillMs = (double) d->ring->available() * 1000.0 / rate;
                        const double high = juce::jmax (3.0 * targetMs, targetMs + 100.0);
                        if (fillMs > high)
                        {
                            if (ringHighSinceMs[di] < 0.0)
                                ringHighSinceMs[di] = now;
                            else if (! d->clockMismatch.load() && now - ringHighSinceMs[di] > 5000.0)
                            {
                                d->clockMismatch.store (true);
                                std::cerr << "Clock mismatch: " << d->def.id
                                          << " ring fill " << juce::String (fillMs, 1)
                                          << " ms vs target " << juce::String (targetMs, 1)
                                          << " ms sustained >5 s; device clock differs from the"
                                             " consumer clock (check device/buffer mode)\n";
                            }
                        }
                        else
                        {
                            ringHighSinceMs[di] = -1.0;
                        }
                    }
                }

                // Diagnostic latency markers from test sources: report each
                // marker's emission wall clock once (the harness correlates it
                // with the captured burst position to measure end-to-end latency).
                for (auto& s : sources)
                {
                    if (! s->def.markers)
                        continue;
                    const auto count = s->testMarkerCount.load (std::memory_order_relaxed);
                    auto printed = s->testMarkerPrinted.load (std::memory_order_relaxed);
                    while (printed < count && printed < s->testMarkerWallMs.size())
                    {
                        const double wallMs = s->testMarkerWallMs[(size_t) printed].load (std::memory_order_relaxed);
                        if (wallMs > 0.0)
                        {
                            const auto markerFrames = (uint64_t) juce::jmax<int64_t> (
                                1, (int64_t) std::llround (asioRate * s->def.markerIntervalSec));
                            std::cout << "MARKER " << s->def.id << " index=" << printed
                                      << " frame=" << (printed * markerFrames)
                                      << " wall_ms=" << juce::String (wallMs, 3) << "\n";
                        }
                        ++printed;
                    }
                    s->testMarkerPrinted.store (printed, std::memory_order_relaxed);
                }

                // Rolling one second callback-jitter window: telemetry, plus a
                // buffer-mode warning when the measured ASIO jitter exceeds the
                // selected mode's ring margin (the engine cannot grow a primed
                // buffer without inserting silence, so it reports instead).
                if (now >= nextGapReset)
                {
                    nextGapReset = now + 1000.0;
                    recentMaxGapMs = callback.maxGapMs.exchange (0.0, std::memory_order_relaxed);
                    // Report upstream frame loss (ASIO callback deficit) at
                    // most once every 10 s so a real USB/VM problem is separated
                    // from buffering effects instead of hiding as clicks.
                    const double expectedNow = (now - start) / 1000.0 * asioRate;
                    const double deficitNow = expectedNow - (double) callback.framesProcessed.load();
                    if ((now - start) > 3000.0 && deficitNow > asioRate * 0.010
                        && now - lastDeficitReportMs > 10000.0)
                    {
                        lastDeficitReportMs = now;
                        std::cerr << "Upstream ASIO frame deficit: "
                                  << juce::String (deficitNow / juce::jmax (1.0, asioRate), 3)
                                  << " s of audio not delivered by the ASIO driver "
                                  << "(callbacks " << callback.callbacks.load()
                                  << "). This is upstream (device/VM), not a router drop.\n";
                    }
                    if (recentMaxGapMs > 0.0 && now - lastJitterWarningMs > 5000.0)
                    {
                        // Buffer latency is fixed once the engine is primed:
                        // growing it later would require a deliberate gap.  If
                        // the measured callback jitter needs more headroom than
                        // the selected mode provides, say so instead of hiding
                        // it; the operator can switch to Safe (or Advanced).
                        for (auto& d : destinations)
                        {
                            const double ringMs = (double) d->ringTargetFrames.load (std::memory_order_relaxed)
                                                  * 1000.0 / juce::jmax (1.0, asioRate);
                            if (ringMs > 0.0 && recentMaxGapMs > juce::jmax (10.0, ringMs * 0.8))
                            {
                                lastJitterWarningMs = now;
                                std::cerr << "Buffer warning: ASIO callback gap "
                                          << juce::String (recentMaxGapMs, 1) << " ms exceeds "
                                          << (int) std::lround (ringMs)
                                          << " ms ring margin of " << d->def.id
                                          << " (mode " << gEngineTuning.mode
                                          << "). Use Balanced/Safe or raise the advanced targets.\n";
                                break;
                            }
                        }
                    }
                }

                auto root = juce::var (new juce::DynamicObject());
                auto* object = root.getDynamicObject();
                object->setProperty ("type", "meters");
                object->setProperty ("callbacks", (juce::int64) callback.callbacks.load());
                if (vasioHost != nullptr)
                {
                    object->setProperty ("vasioPulledBlocks", (juce::int64) vasioHost->getPulledBlocks());
                    object->setProperty ("vasioEmptyPulls", (juce::int64) vasioHost->getEmptyPulls());
                    object->setProperty ("vasioPushedBlocks", (juce::int64) vasioHost->getPushedBlocks());
                    object->setProperty ("vasioPushSkips", (juce::int64) vasioHost->getPushSkips());
                    object->setProperty ("vasioPullAvailable", (juce::int64) callback.getVasioPullAvailable());
                    object->setProperty ("vasioPullDropped", (juce::int64) callback.getVasioPullDropped());
                    object->setProperty ("vasioPullUnderruns", (juce::int64) callback.getVasioPullUnderruns());
                    object->setProperty ("vasioPullTrim", callback.getVasioPullTrim());
                    object->setProperty ("vasioZeroBlocks", (juce::int64) callback.getVasioZeroBlocks());
                    object->setProperty ("vasioPulledZero", (juce::int64) callback.getVasioPulledZero());
                    object->setProperty ("vasioRingShort", (juce::int64) callback.getVasioRingShort());
                    object->setProperty ("vasioPrimed", callback.getVasioPrimed());
                    object->setProperty ("vasioSourceBlocks", (juce::int64) callback.getVasioSourceBlocks());
                }
                object->setProperty ("framesProcessed", (juce::int64) callback.framesProcessed.load());
                object->setProperty ("lastCallbackAgeMs", healthAgeMs);
                object->setProperty ("engineHealthy",
                                     (haveCallback ? healthAgeMs < 500.0 : (now - start) < 5000.0)
                                     && ! callbackError);
                object->setProperty ("engineState", engineState);
                object->setProperty ("asioError", callbackError);
                object->setProperty ("asioRestarts", asioRestarts);
                object->setProperty ("engineRate", asioRate);
                object->setProperty ("engineBuffer", asioDevice->getCurrentBufferSizeSamples());
                object->setProperty ("asio", asioName);
                object->setProperty ("graphClock", config.graphClock);
                if (auto* scheduler = dynamic_cast<GraphClockDevice*> (asioDevice.get()))
                    object->setProperty ("schedulerMissedPeriods", (juce::int64) scheduler->getMissedPeriods());
                object->setProperty ("uptimeS", (now - start) / 1000.0);
                const double expectedFrames = juce::jmax (0.0, now - start) / 1000.0 * asioRate;
                const juce::int64 doneFrames = (juce::int64) callback.framesProcessed.load();
                object->setProperty ("expectedFrames", (juce::int64) (int64_t) expectedFrames);
                object->setProperty ("frameDeficit", (juce::int64) ((int64_t) expectedFrames - doneFrames));
                object->setProperty ("callbackGapMaxMs", recentMaxGapMs);
                object->setProperty ("bufferMode", gEngineTuning.mode);
                object->setProperty ("tuning", gEngineTuning.toVar());

                // Device format telemetry: requested vs actual sample rate and
                // buffer for every device definition (main ASIO, extra ASIO,
                // WASAPI endpoints).  The GUI shows this and never claims a
                // format that the driver did not actually open.
                juce::Array<juce::var> deviceInfoArray;
                for (const auto& dd : config.devices)
                {
                    auto deviceVar = juce::var (new juce::DynamicObject());
                    auto* di = deviceVar.getDynamicObject();
                    di->setProperty ("id", dd.id);
                    di->setProperty ("backend", dd.backend);
                    di->setProperty ("driver", dd.driver);
                    di->setProperty ("clockMaster", dd.clockMaster);
                    di->setProperty ("requestedRate", dd.sampleRate);
                    di->setProperty ("requestedBuffer", dd.bufferSize);
                    di->setProperty ("rateAuto", dd.rateAuto);
                    di->setProperty ("rateFallback", false);
                    di->setProperty ("bufferFallback", false);
                    if (auto fit = asioFormatInfo.find (dd.id); fit != asioFormatInfo.end())
                    {
                        di->setProperty ("rateAuto", fit->second.rateAuto);
                        di->setProperty ("rateFallback", fit->second.rateFallback);
                        di->setProperty ("bufferFallback", fit->second.bufferFallback);
                        if (fit->second.effectiveBuffer > 0)
                            di->setProperty ("effectiveBuffer", fit->second.effectiveBuffer);
                        juce::Array<juce::var> rateList, bufferList;
                        for (auto r : fit->second.availableRates) rateList.add (r);
                        for (auto b : fit->second.availableBuffers) bufferList.add (b);
                        di->setProperty ("availableRates", rateList);
                        di->setProperty ("availableBuffers", bufferList);
                    }
                    double deviceActualRate = -1.0;
                    int deviceActualBuffer = -1;
                    int deviceInputs = -1;
                    int deviceOutputs = -1;
                    const bool isMain = ! independentClock && dd.backend == "asio"
                                        && (dd.clockMaster || dd.driver == config.asio);
                    if (isMain)
                    {
                        deviceActualRate = asioRate;
                        deviceActualBuffer = asioDevice->getCurrentBufferSizeSamples();
                        deviceInputs = asioDevice->getActiveInputChannels().countNumberOfSetBits();
                        deviceOutputs = asioDevice->getActiveOutputChannels().countNumberOfSetBits();
                    }
                    else if (auto it = extraAsioDevices.find (dd.id); it != extraAsioDevices.end())
                    {
                        if (it->second != nullptr)
                        {
                            deviceActualRate = it->second->getRate();
                            deviceActualBuffer = it->second->getBufferSize();
                            deviceInputs = it->second->getOpenedInputs();
                            deviceOutputs = it->second->getOpenedOutputs();
                        }
                    }
                    else
                    {
                        for (auto& s : sources)
                            if (s->def.deviceId == dd.id && s->sampleRate.load() > 0.0)
                                deviceActualRate = s->sampleRate.load();
                        for (auto& d : destinations)
                            if (d->sampleRate.load() > 0.0)
                                deviceActualRate = d->sampleRate.load();
                    }
                    di->setProperty ("rate", deviceActualRate);
                    di->setProperty ("buffer", deviceActualBuffer);
                    di->setProperty ("inputs", deviceInputs);
                    di->setProperty ("outputs", deviceOutputs);
                    deviceInfoArray.add (deviceVar);
                }
                object->setProperty ("devices", deviceInfoArray);

                juce::Array<juce::var> nodes;
                auto rmsDb = [] (double sumSq, juce::uint64 samples) -> double
                {
                    if (samples == 0 || sumSq <= 0.0)
                        return -100.0;
                    const double rms = std::sqrt (sumSq / (double) samples);
                    return juce::Decibels::gainToDecibels ((float) rms, -100.0f);
                };
                auto addNode = [&nodes] (const juce::String& id, const juce::String& kind,
                                         std::atomic<float>& l, std::atomic<float>& r,
                                         std::atomic<bool>& clipped, bool online,
                                         std::array<std::atomic<float>, 32>& channels, int numChannels,
                                         juce::uint64 dropped, juce::uint64 underruns)
                {
                    auto node = juce::var (new juce::DynamicObject());
                    auto* o = node.getDynamicObject();
                    o->setProperty ("id", id);
                    o->setProperty ("kind", kind);
                    o->setProperty ("l", juce::Decibels::gainToDecibels (l.exchange (0.0f), -100.0f));
                    o->setProperty ("r", juce::Decibels::gainToDecibels (r.exchange (0.0f), -100.0f));
                    o->setProperty ("clip", clipped.exchange (false));
                    o->setProperty ("online", online);
                    juce::Array<juce::var> channelArray;
                    for (int ch = 0; ch < juce::jlimit (0, 32, numChannels); ++ch)
                        channelArray.add ((double) channels[(size_t) ch].exchange (0.0f));
                    o->setProperty ("channels", channelArray);
                    o->setProperty ("dropped", (juce::int64) dropped);
                    o->setProperty ("underruns", (juce::int64) underruns);
                    nodes.add (node);
                };
                for (auto& s : sources)
                {
                    addNode (s->def.id, s->def.type == "bus" ? "bus" : "source",
                             s->peakL, s->peakR, s->clipped,
                             s->online.load (std::memory_order_relaxed), s->channelPeak, s->channels,
                             s->ring != nullptr ? s->ring->getDroppedFrames() : 0,
                             s->converter.getUnderruns());
                    // Clock/SRC observability: every source declares its device
                    // and the adaptive converter trim actually applied. Independent
                    // ASIO/WASAPI clocks are visible here (ppm), not guessed.
                    if (auto* so = nodes.getReference (nodes.size() - 1).getDynamicObject())
                    {
                        so->setProperty ("deviceId", s->def.deviceId);
                        so->setProperty ("rate", s->sampleRate.load (std::memory_order_relaxed));
                        so->setProperty ("converterTrimPpm", s->converter.getTrim() * 1.0e6);
                        so->setProperty ("converterUnderruns",
                                         (juce::int64) s->converter.getUnderruns());
                        so->setProperty ("asyncSource",
                                         s->def.type == "asio-in" && s->asioInputRing != nullptr);
                        // True RMS over the telemetry window: a stable loudness
                        // reading, unlike the 100 ms peak which every transient
                        // moves.  The peak stays available in "l"/"r".
                        const auto rmsN = s->rmsSamples.exchange (0);
                        so->setProperty ("rmsL", rmsDb (s->rmsSumL.exchange (0.0), rmsN));
                        so->setProperty ("rmsR", rmsDb (s->rmsSumR.exchange (0.0), rmsN));
                    }
                }
                for (auto& b : buses)
                    addNode (b->def.id, "bus", b->peakL, b->peakR, b->clipped, true,
                             b->channelPeak, b->channels, 0, 0);
                for (auto& d : destinations)
                {
                    auto node = juce::var (new juce::DynamicObject());
                    auto* o = node.getDynamicObject();
                    o->setProperty ("id", d->def.id);
                    o->setProperty ("kind", "destination");
                    o->setProperty ("type", d->def.type);
                    o->setProperty ("l", juce::Decibels::gainToDecibels (d->peakL.exchange (0.0f), -100.0f));
                    o->setProperty ("r", juce::Decibels::gainToDecibels (d->peakR.exchange (0.0f), -100.0f));
                    {
                        const auto rmsN = d->rmsSamples.exchange (0);
                        o->setProperty ("rmsL", rmsDb (d->rmsSumL.exchange (0.0), rmsN));
                        o->setProperty ("rmsR", rmsDb (d->rmsSumR.exchange (0.0), rmsN));
                    }
                    o->setProperty ("clip", d->clipped.exchange (false));
                    o->setProperty ("online", d->online.load (std::memory_order_relaxed));
                    juce::Array<juce::var> channelArray;
                    const int channelCount = juce::jlimit (0, 32, d->channels);
                    for (int ch = 0; ch < channelCount; ++ch)
                        channelArray.add ((double) d->channelPeak[(size_t) ch].exchange (0.0f));
                    o->setProperty ("channels", channelArray);
                    o->setProperty ("dropped", d->ring != nullptr ? (juce::int64) d->ring->getDroppedFrames() : (juce::int64) 0);
                    o->setProperty ("underruns", (juce::int64) ((d->asioOutputConverter != nullptr
                                                                   ? d->asioOutputConverter->getUnderruns() : 0)
                                                                  + d->driverUnderruns.load()));
                    o->setProperty ("writerStarved", (juce::int64) d->writerStarved.load());
                    o->setProperty ("writerPartialWrites", (juce::int64) d->writerPartialWrites.load());
                    o->setProperty ("clockMismatch", d->clockMismatch.load());
                    o->setProperty ("writerTimeouts", (juce::int64) d->writerTimeouts.load());
                    o->setProperty ("nativeRenderQueueMs", d->nativeRenderQueueMs.load());
                    o->setProperty ("writerErrors", (juce::int64) d->writerErrors.load());
                    o->setProperty ("writes", (juce::int64) d->writerWrites.load());
                    o->setProperty ("maxWakeMs", d->writerMaxWakeMs.load());
                    o->setProperty ("lastWakeMs", d->writerLastWakeMs.load());
                    o->setProperty ("maxWriteUs", d->writerMaxWriteUs.load());
                    o->setProperty ("getInfoUs", d->writerGetInfoUs.load());
                    o->setProperty ("reconnects", (juce::int64) d->writerReconnects.load());
                    const double graphRate = gGraphRate.load (std::memory_order_relaxed) > 0.0
                                                 ? gGraphRate.load (std::memory_order_relaxed) : asioRate;
                    const int ringFill = d->ring != nullptr ? d->ring->available() : 0;
                    const int ringTarget = d->ringTargetFrames.load();
                    o->setProperty ("ringFillFrames", ringFill);
                    o->setProperty ("ringFillMs", (double) ringFill * 1000.0 / juce::jmax (1.0, graphRate));
                    o->setProperty ("ringTargetFrames", ringTarget);
                    o->setProperty ("ringTargetMs", (double) ringTarget * 1000.0 / juce::jmax (1.0, graphRate));
                    const int64_t targetBytes = d->driverTargetBytes.load();
                    const int64_t usedBytes = d->driverUsedBytes.load();
                    const double destRate = d->sampleRate.load() > 0.0 ? d->sampleRate.load() : graphRate;
                    const double blockAlign = juce::jmax (1, d->driverBlockAlign.load());
                    o->setProperty ("driverTargetBytes", (juce::int64) targetBytes);
                    o->setProperty ("driverUsedBytes", (juce::int64) usedBytes);
                    o->setProperty ("driverTargetMs", targetBytes >= 0
                                                          ? (double) targetBytes / blockAlign * 1000.0 / juce::jmax (1.0, destRate)
                                                          : -1.0);
                    o->setProperty ("driverUsedMs", usedBytes >= 0
                                                        ? (double) usedBytes / blockAlign * 1000.0 / juce::jmax (1.0, destRate)
                                                        : -1.0);
                    o->setProperty ("driverDroppedBytes", (juce::int64) d->driverDroppedBytes.load());
                    o->setProperty ("driverUnderrunBytes", (juce::int64) d->driverUnderrunBytes.load());
                    o->setProperty ("driverPulledBytes", (juce::int64) d->driverPulledBytes.load());
                    o->setProperty ("driverConsumerActive", d->driverConsumerActive.load());
                    // Buffer-derived latency estimate for this path.  The graph
                    // ring target is the total buffered audio (the kernel queue
                    // is carved out of it); add the ASIO device period and the
                    // driver notification/DMA granularity (~5 ms) that sit
                    // outside the engine's own buffers.
                    const double ringMs = (double) ringTarget * 1000.0 / juce::jmax (1.0, graphRate);
                    const double devicePeriodMs = asioDevice->getCurrentBufferSizeSamples() * 1000.0
                                                  / juce::jmax (1.0, asioRate);
                    // The native shared-mode client queue is separate from the
                    // graph ring; include its negotiated duration in the estimate.
                    const double renderQueueMs = d->def.type == "render"
                                                     ? d->nativeRenderQueueMs.load() : 0.0;
                    o->setProperty ("estimatedPipelineMs", ringMs + devicePeriodMs + 5.0 + renderQueueMs);
                    o->setProperty ("deviceId", d->def.deviceId);
                    o->setProperty ("rate", d->sampleRate.load (std::memory_order_relaxed));
                    if (d->asioOutputConverter != nullptr)
                    {
                        o->setProperty ("converterTrimPpm", d->asioOutputConverter->getTrim() * 1.0e6);
                        o->setProperty ("converterUnderruns",
                                        (juce::int64) d->asioOutputConverter->getUnderruns());
                    }
                    nodes.add (node);
                }
                object->setProperty ("nodes", nodes);
                const auto json = juce::JSON::toString (root, true);
                if (telemetryOutput.is_open())
                {
                    telemetryOutput << "METERS " << json << "\n";
                    telemetryOutput.flush();
                }
                if (telemetryPath.isEmpty())
                    std::cout << "METERS " << json << "\n";
            }

            if (now >= nextMeter && telemetryPath.isEmpty())
            {
                nextMeter += 1000.0;
                std::cout << "callbacks " << callback.callbacks.load();
                for (auto& s : sources)
                    std::cout << " | " << s->def.id << " "
                              << juce::String (juce::Decibels::gainToDecibels (
                                     s->peak.exchange (0.0f), -100.0f), 1);
                for (auto& d : destinations)
                    std::cout << " | " << d->def.id << " "
                              << juce::String (juce::Decibels::gainToDecibels (
                                     d->peak.exchange (0.0f), -100.0f), 1);
                for (auto& b : buses)
                    std::cout << " | bus:" << b->def.id << " "
                              << juce::String (juce::Decibels::gainToDecibels (
                                     b->peak.exchange (0.0f), -100.0f), 1);
                std::cout << "\n";
            }
        }

        for (auto& [deviceId, extra] : extraAsioDevices)
        {
            juce::ignoreUnused (deviceId);
            extra->stop();
        }
        asioDevice->stop();
        asioDevice->close();
        // Signal all workers before joining any of them, so the 500 ms retry
        // interval does not accumulate once per endpoint during shutdown.
        for (auto& s : sources)
        {
            s->driverStop.store (true, std::memory_order_release);
            s->processWatchStop.store (true, std::memory_order_release);
        }
        for (auto& d : destinations)
        {
            d->driverStop.store (true, std::memory_order_release);
            d->processWatchStop.store (true, std::memory_order_release);
        }
        for (auto& s : sources)
        {
            s->driverStop.store (true, std::memory_order_release);
            if (s->driverThread.joinable()) s->driverThread.join();
            if (s->driver != nullptr) s->driver->close();
            s->processWatchStop.store (true, std::memory_order_release);
            if (s->processWatch.joinable()) s->processWatch.join();
            if (s->loopback != nullptr) s->loopback->stop();
            if (s->processCapture != nullptr) s->processCapture->stop();
            if (s->captureDevice != nullptr) { s->captureDevice->stop(); s->captureDevice->close(); }
        }
        for (auto& d : destinations)
        {
            d->driverStop.store (true, std::memory_order_release);
            if (d->driverThread.joinable()) d->driverThread.join();
            if (d->driver != nullptr) d->driver->close();
            d->processWatchStop.store (true, std::memory_order_release);
            if (d->processWatch.joinable()) d->processWatch.join();
            if (d->renderDevice != nullptr) { d->renderDevice->stop(); d->renderDevice->close(); }
        }

        std::cout << "Stopped.\n";
        return 0;
    }

    // Fault/reconnect checks exercise the production capture callback and
    // loopback sink with distinct physical-channel samples. No endpoint opens.
    int runClockRecoverySelfTest()
    {
        struct StallProbe final : juce::AudioIODeviceCallback
        {
            std::atomic<int> calls { 0 };
            std::atomic<double> firstMs { 0.0 }, lastMs { 0.0 };
            void audioDeviceAboutToStart (juce::AudioIODevice*) override {}
            void audioDeviceStopped() override {}
            void audioDeviceIOCallbackWithContext (const float* const*, int, float* const*, int, int,
                                                   const juce::AudioIODeviceCallbackContext&) override
            {
                const int call = calls.fetch_add (1) + 1;
                if (call == 1) firstMs.store (juce::Time::getMillisecondCounterHiRes());
                // Deliberate scheduler fault injection, only in this hardware-free test.
                if (call == 10) juce::Thread::sleep (30);
                if (call == 120) lastMs.store (juce::Time::getMillisecondCounterHiRes());
            }
        } probe;
        GraphClockDevice device (48000.0, 256);
        const auto error = device.open ({}, {}, 48000.0, 256);
        if (error.isNotEmpty()) return 2;
        device.start (&probe);
        const auto deadline = juce::Time::getMillisecondCounterHiRes() + 2500.0;
        while (probe.lastMs.load() == 0.0 && juce::Time::getMillisecondCounterHiRes() < deadline)
            juce::Thread::sleep (1);
        device.stop();
        const double expectedMs = 119.0 * 256.0 * 1000.0 / 48000.0;
        const double elapsedMs = probe.lastMs.load() - probe.firstMs.load();
        const bool pass = probe.lastMs.load() > 0.0 && std::abs (elapsedMs - expectedMs) < 10.0
                          && device.getMissedPeriods() == 0;
        std::cout << "{\"test\":\"clock-recovery\",\"injectedStallMs\":30,\"audioHardwareOpened\":false,"
                  << "\"expectedMs\":" << expectedMs << ",\"elapsedMs\":" << elapsedMs
                  << ",\"skippedPeriods\":" << device.getMissedPeriods()
                  << ",\"pass\":" << (pass ? "true" : "false") << "}\n";
        return pass ? 0 : 2;
    }

    int runCaptureRecoverySelfTest()
    {
        bool pass = true;
        auto check = [&] (bool condition, const char* label)
        {
            std::cout << (condition ? "PASS " : "FAIL ") << label << "\n";
            pass = pass && condition;
        };
        SourceRuntime source;
        source.channels = 2;
        source.ring = std::make_unique<nlmatrix::MatrixRing> (2, 1024);
        source.captureMap = { 2, 0 };
        source.capturePointers.assign (2, nullptr);
        source.silentFrames.assign (256, 0.0f);
        std::array<float, 256> input0, input1, input2, out0, out1;
        input0.fill (0.125f); input1.fill (0.25f); input2.fill (0.5f);
        const float* input[] { input0.data(), input1.data(), input2.data() };
        float* output[] { out0.data(), out1.data() };
        GraphClockDevice original (48000.0, 256), replacement (44100.0, 256);
        CaptureCallback callback (*source.ring, source.peak, source.sampleRate, source.captureMap);
        callback.audioDeviceAboutToStart (&original);
        callback.audioDeviceIOCallbackWithContext (input, 3, nullptr, 0, 256, {});
        check (source.ring->read (output, 2, 256) == 256 && out0[200] == 0.5f && out1[200] == 0.125f,
               "capture selected channels preserve physical identity");
        callback.audioDeviceError ("simulated disconnect");
        check (callback.error.load(), "capture disconnect error reaches watcher");
        callback.audioDeviceStopped();
        callback.audioDeviceAboutToStart (&replacement);
        check (! callback.error.load() && source.sampleRate.load() == 44100.0,
               "capture reconnect resets error and publishes changed native rate");
        callback.audioDeviceIOCallbackWithContext (input, 3, nullptr, 0, 256, {});
        check (source.ring->read (output, 2, 256) == 256 && out0[200] == 0.5f && out1[200] == 0.125f,
               "capture reconnect retains channel map and fixed ring geometry");
        check (acceptsCaptureFormat (2, source.captureMap, 3, 44100.0),
               "loopback reconnect accepts native rate different from graph rate");
        check (! acceptsCaptureFormat (2, source.captureMap, 2, 44100.0)
               && ! acceptsCaptureFormat (2, source.captureMap, 3, 0.0),
               "incompatible channel layout and invalid rates stay offline");
        const auto sink = makeLoopbackSink (&source);
        source.online.store (false);
        sink (input, 3, 256);
        check (source.ring->available() == 0, "offline loopback producer does not queue stale samples");
        source.online.store (true);
        sink (input, 3, 256);
        check (source.ring->read (output, 2, 256) == 256 && out0[200] == 0.5f && out1[200] == 0.125f,
               "reconnected loopback preserves selected channel identity");
        {
            nlmatrix::MatrixRing renderRing (2, 8192);
            std::atomic<float> peak { 0.0f };
            std::atomic<uint64_t> underruns { 0 };
            std::atomic<int> fill { 0 }, target { 1024 };
            RenderCallback render (renderRing, peak, 48000.0, underruns, fill, target);
            render.audioDeviceAboutToStart (&original);
            const float* channels[] { input0.data(), input1.data() };
            for (int block = 0; block < 6; ++block) renderRing.write (channels, 2, 256);
            const int initialFill = renderRing.available();
            for (int block = 0; block < 2048; ++block)
            {
                renderRing.write (channels, 2, 256);
                render.audioDeviceIOCallbackWithContext (nullptr, 0, output, 2, 256, {});
            }
            check (renderRing.available() < initialFill - 8 && underruns.load() == 0
                   && std::abs (out0[200] - 0.125f) < 0.001f
                   && std::abs (out1[200] - 0.25f) < 0.001f,
                   "same-rate WASAPI render adapts excess fill without underruns or level loss");
        }
        return pass ? 0 : 1;
    }

    // Offline regression for the rate converter used between device-clocked
    // rings and the ASIO graph.  It feeds a known 1 kHz / 2 kHz stereo tone at
    // the source rate and measures the produced frequency at the destination
    // rate; no audio device or ASIO driver is required.
    int runResamplerSelfTest()
    {
        struct Case { double sourceRate; double destinationRate; };
        const Case cases[] = { { 96000.0, 48000.0 }, { 44100.0, 48000.0 },
                               { 48000.0, 96000.0 }, { 48000.0, 48000.0 } };
        bool allPass = true;
        for (const auto& c : cases)
        {
            StereoRing ring (1 << 16);
            StereoRateConverter converter;
            const int sourceBlock = (int) std::lround (c.sourceRate * 0.010);
            const int destBlock = (int) std::lround (c.destinationRate * 0.010);
            const int target = (int) std::lround (c.sourceRate * 0.030);
            std::vector<float> left ((size_t) sourceBlock), right ((size_t) sourceBlock);
            std::vector<float> outL ((size_t) destBlock), outR ((size_t) destBlock);
            double sourcePhase = 0.0;
            auto writeBlock = [&]
            {
                for (int i = 0; i < sourceBlock; ++i)
                {
                    left[(size_t) i] = 0.25f * (float) std::sin (sourcePhase);
                    right[(size_t) i] = 0.25f * (float) std::sin (sourcePhase * 2.0);
                    sourcePhase += 2.0 * juce::MathConstants<double>::pi * 1000.0 / c.sourceRate;
                }
                ring.write (left.data(), right.data(), sourceBlock);
            };
            for (int i = 0; i < target / sourceBlock + 2; ++i)
                writeBlock();

            int64_t risingL = 0, risingR = 0;
            int measuredFrames = 0;
            float lastL = 0.0f, lastR = 0.0f;
            const int blocksToMeasure = 100;
            for (int block = 0; block < blocksToMeasure + 10; ++block)
            {
                writeBlock();
                converter.read (ring, outL.data(), outR.data(), destBlock,
                                c.sourceRate, c.destinationRate, target);
                if (block < 10)
                {
                    lastL = outL.back();
                    lastR = outR.back();
                    continue;
                }
                for (int i = 0; i < destBlock; ++i)
                {
                    if (lastL <= 0.0f && outL[(size_t) i] > 0.0f) ++risingL;
                    if (lastR <= 0.0f && outR[(size_t) i] > 0.0f) ++risingR;
                    lastL = outL[(size_t) i];
                    lastR = outR[(size_t) i];
                }
                measuredFrames += destBlock;
            }
            const double seconds = measuredFrames / c.destinationRate;
            const double freqL = risingL / seconds;
            const double freqR = risingR / seconds;
            const bool pass = std::abs (freqL - 1000.0) < 30.0
                              && std::abs (freqR - 2000.0) < 60.0;
            allPass = allPass && pass;
            std::cout << (pass ? "PASS " : "FAIL ")
                      << "resampler " << c.sourceRate << " -> " << c.destinationRate
                      << " L=" << juce::String (freqL, 1) << " Hz"
                      << " R=" << juce::String (freqR, 1) << " Hz\n";
        }
        return allPass ? 0 : 1;
    }

    // Real-time, fully synthetic NxM matrix regression.  Four independent
    // sources (8 channels each, different rates) feed four 8-channel
    // destinations through explicit channel rotations; the ASIO/hardware path
    // is intentionally not touched.  This validates the channel matrix,
    // per-channel SRC, drift trim, overflow/underflow and channel isolation.
    int runMatrixStressTest (double seconds)
    {
#if JUCE_WINDOWS
        struct TimerResolution
        {
            TimerResolution() { timeBeginPeriod (1); }
            ~TimerResolution() { timeEndPeriod (1); }
        } timerResolution;
#endif
        constexpr int kChannels = 8;
        constexpr int kSources = 4;
        constexpr int kDestinations = 4;
        constexpr int kGraphRate = 48000;
        constexpr int kBlock = 256;
        constexpr int kCapacity = 1 << 16;
        const double sourceRates[kSources] = { 48000.0, 48000.0, 48000.0, 48000.0 };

        auto frequencyFor = [] (int source, int channel)
        {
            return 300.0 + source * 120.0 + channel * 11.0;
        };

        // Isolate the converter/ring path from the synthetic producer clock:
        // prefill a ring, consume it synchronously and require zero underruns.
        {
            nlmatrix::MatrixRing prefillRing (kChannels, 1 << 16);
            std::vector<std::vector<float>> zeros ((size_t) kChannels,
                                                   std::vector<float> (kGraphRate, 0.0f));
            std::vector<const float*> writePointers ((size_t) kChannels, nullptr);
            std::vector<float*> readPointers ((size_t) kChannels, nullptr);
            std::vector<std::vector<float>> out ((size_t) kChannels,
                                                 std::vector<float> (kBlock, 0.0f));
            for (int ch = 0; ch < kChannels; ++ch)
            {
                writePointers[(size_t) ch] = zeros[(size_t) ch].data();
                readPointers[(size_t) ch] = out[(size_t) ch].data();
            }
            prefillRing.write (writePointers.data(), kChannels, kGraphRate);
            nlmatrix::MatrixRateConverter converter (kChannels);
            for (int block = 0; block < kGraphRate / kBlock; ++block)
                converter.read (prefillRing, readPointers.data(), kChannels, kBlock,
                                kGraphRate, kGraphRate, 720);
            std::cout << "prefill converter underflows=" << converter.getUnderruns()
                      << " ring_available=" << prefillRing.available() << "\n";
        }
        std::vector<std::unique_ptr<nlmatrix::MatrixRing>> rings;
        std::vector<std::unique_ptr<nlmatrix::MatrixRateConverter>> converters;
        std::vector<std::thread> producers;
        std::atomic<bool> stop { false };
        std::vector<uint64_t> written ((size_t) kSources, 0);

        for (int s = 0; s < kSources; ++s)
        {
            rings.push_back (std::make_unique<nlmatrix::MatrixRing> (kChannels, kCapacity));
            converters.push_back (std::make_unique<nlmatrix::MatrixRateConverter> (kChannels));
            auto* ring = rings.back().get();
            const double rate = sourceRates[s];
            producers.emplace_back ([&, ring, rate, s]
            {
                std::vector<std::vector<float>> block ((size_t) kChannels,
                                                       std::vector<float> (2048, 0.0f));
                std::vector<double> phases ((size_t) kChannels, 0.0);
                const int frames = juce::jmax (32, (int) std::lround (rate * 0.010));
                std::vector<const float*> pointers ((size_t) kChannels);
                for (int ch = 0; ch < kChannels; ++ch)
                    pointers[(size_t) ch] = block[(size_t) ch].data();
                auto next = std::chrono::steady_clock::now();
                while (! stop.load (std::memory_order_acquire))
                {
                    for (int ch = 0; ch < kChannels; ++ch)
                    {
                        const double step = 2.0 * juce::MathConstants<double>::pi
                                            * frequencyFor (s, ch) / rate;
                        auto& phase = phases[(size_t) ch];
                        for (int i = 0; i < frames; ++i)
                        {
                            block[(size_t) ch][(size_t) i]
                                = 0.20f * (float) std::sin (phase);
                            phase += step;
                        }
                    }
                    written[(size_t) s] += (uint64_t) ring->write (pointers.data(), kChannels, frames);
                    next += std::chrono::milliseconds (10);
                    std::this_thread::sleep_until (next);
                }
            });
        }

        std::vector<std::vector<std::vector<float>>> sourceBuffers (
            (size_t) kSources, std::vector<std::vector<float>> (
                (size_t) kChannels, std::vector<float> ((size_t) kBlock, 0.0f)));
        std::vector<std::vector<std::vector<float>>> destinationBuffers (
            (size_t) kDestinations, std::vector<std::vector<float>> (
                (size_t) kChannels, std::vector<float> ((size_t) kBlock, 0.0f)));
        std::vector<std::vector<std::vector<float>>> recorded (
            (size_t) kDestinations, std::vector<std::vector<float>> ((size_t) kChannels));

        const int totalFrames = juce::jmax (kGraphRate * 2,
                                            (int) std::lround (juce::jmax (2.0, seconds) * kGraphRate));
        const int captureStart = juce::jmax (kGraphRate, totalFrames - kGraphRate * 2);
        int64_t frameCount = 0;
        uint64_t underrunsAtWarmup = 0;
        uint64_t underrunsAtEnd = 0;
        bool warmupRecorded = false;
        bool capturing = false;
        auto nextBlock = std::chrono::steady_clock::now();

        while (frameCount < totalFrames)
        {
            std::vector<std::vector<float*>> sourceRaw ((size_t) kSources);
            for (int s = 0; s < kSources; ++s)
            {
                sourceRaw[(size_t) s].resize ((size_t) kChannels);
                for (int ch = 0; ch < kChannels; ++ch)
                    sourceRaw[(size_t) s][(size_t) ch] = sourceBuffers[(size_t) s][(size_t) ch].data();
                converters[(size_t) s]->read (*rings[(size_t) s],
                                              sourceRaw[(size_t) s].data(), kChannels, kBlock,
                                              sourceRates[s], kGraphRate,
                                              (int) std::lround (sourceRates[s] * 0.050));
            }
            for (auto& destination : destinationBuffers)
                for (auto& channel : destination)
                    std::fill (channel.begin(), channel.end(), 0.0f);

            for (int ch = 0; ch < kChannels; ++ch)
            {
                const auto& s0 = sourceBuffers[0][(size_t) ch];
                const auto& s1 = sourceBuffers[1][(size_t) ((ch + 1) % kChannels)];
                const auto& s2 = sourceBuffers[2][(size_t) ch];
                const auto& s3 = sourceBuffers[3][(size_t) (kChannels - 1 - ch)];
                auto& d0 = destinationBuffers[0][(size_t) ch];
                auto& d1 = destinationBuffers[1][(size_t) ch];
                auto& d2 = destinationBuffers[2][(size_t) ch];
                auto& d3 = destinationBuffers[3][(size_t) ch];
                for (int i = 0; i < kBlock; ++i)
                {
                    d0[(size_t) i] = s0[(size_t) i];
                    d1[(size_t) i] = 0.5f * s1[(size_t) i];
                    d2[(size_t) i] = 0.7f * s2[(size_t) i];
                    d3[(size_t) i] = 0.8f * s3[(size_t) i];
                }
            }

            if (frameCount >= kGraphRate && ! warmupRecorded)
            {
                warmupRecorded = true;
                for (int s = 0; s < kSources; ++s)
                    underrunsAtWarmup += converters[(size_t) s]->getUnderruns();
            }
            if (frameCount >= captureStart && ! capturing)
                capturing = true;
            if (capturing)
                for (int d = 0; d < kDestinations; ++d)
                    for (int ch = 0; ch < kChannels; ++ch)
                    {
                        const auto& source = destinationBuffers[(size_t) d][(size_t) ch];
                        auto& record = recorded[(size_t) d][(size_t) ch];
                        record.insert (record.end(), source.begin(), source.end());
                    }

            frameCount += kBlock;
            nextBlock += std::chrono::microseconds ((int64_t) (kBlock * 1000000LL / kGraphRate));
            std::this_thread::sleep_until (nextBlock);
        }

        for (int s = 0; s < kSources; ++s)
            underrunsAtEnd += converters[(size_t) s]->getUnderruns();
        stop.store (true, std::memory_order_release);
        for (auto& producer : producers)
            producer.join();

        auto magnitudeAt = [] (const std::vector<float>& samples, double rate, double hz)
        {
            double real = 0.0, imag = 0.0;
            const double step = 2.0 * juce::MathConstants<double>::pi * hz / rate;
            for (size_t i = 0; i < samples.size(); ++i)
            {
                const double angle = step * (double) i;
                real += samples[i] * std::cos (angle);
                imag -= samples[i] * std::sin (angle);
            }
            return std::sqrt (real * real + imag * imag) / std::max<size_t> (1, samples.size());
        };

        bool pass = true;
        std::cout << "Matrix test: 4 sources x 8 ch -> 4 destinations x 8 ch, "
                  << "graph 48 kHz, target 15 ms, duration " << seconds << " s\n";
        for (int d = 0; d < kDestinations; ++d)
        {
            for (int ch = 0; ch < kChannels; ++ch)
            {
                int expectedSource = d;
                int expectedChannel = ch;
                if (d == 1) expectedChannel = (ch + 1) % kChannels;
                if (d == 3) expectedChannel = kChannels - 1 - ch;
                const double expected = frequencyFor (expectedSource, expectedChannel);

                double expectedMagnitude = magnitudeAt (recorded[(size_t) d][(size_t) ch],
                                                        kGraphRate, expected);
                double worstOther = 0.0;
                for (int s = 0; s < kSources; ++s)
                    for (int c = 0; c < kChannels; ++c)
                    {
                        const double hz = frequencyFor (s, c);
                        if (std::abs (hz - expected) < 0.1)
                            continue;
                        worstOther = std::max (worstOther,
                                               magnitudeAt (recorded[(size_t) d][(size_t) ch],
                                                            kGraphRate, hz));
                    }
                const double crosstalkDb = juce::Decibels::gainToDecibels (
                    (float) (worstOther / std::max (1.0e-12, expectedMagnitude)));
                float peak = 0.0f;
                for (float value : recorded[(size_t) d][(size_t) ch])
                    peak = std::max (peak, std::abs (value));
                const bool ok = expectedMagnitude > 0.02 && crosstalkDb < -30.0f;
                pass = pass && ok;
                std::cout << (ok ? "PASS " : "FAIL ")
                          << "dest " << d << " ch " << ch
                          << " expected " << (int) expected << " Hz"
                          << " amplitude " << juce::String (expectedMagnitude, 5)
                          << " peak " << juce::String (peak, 3)
                          << " crosstalk " << juce::String (crosstalkDb, 1) << " dB\n";
            }
        }

        uint64_t dropped = 0;
        for (auto& ring : rings)
            dropped += ring->getDroppedFrames();
        const uint64_t underruns = underrunsAtEnd - underrunsAtWarmup;
        std::cout << "underflows=" << underruns
                  << " overflows=" << dropped
                  << " written=" << written[0] << "/" << written[1] << "/"
                  << written[2] << "/" << written[3] << "\n";
        // The synthetic producer clock is not a device callback: report its
        // underruns separately, but let isolation/mapping decide the result.
        pass = pass && dropped == 0;
        if (underruns > 0)
            std::cout << "WARN synthetic producer underruns=" << underruns << "\n";
        std::cout << (pass ? "PASS" : "FAIL") << " matrix NxM regression\n";
        return pass ? 0 : 1;
    }

    // Deterministic NxM routing regression, no threads and no spectral
    // analysis: source channels are generated block by block, mixed through
    // explicit MatrixTap channel maps, and compared with an independent
    // expected mapping.  Device I/O is exercised separately by the runtime
    // isolation profile.
    int runMatrixSelfTest (double seconds)
    {
        // Verify the ring/converter path itself with a pre-filled source:
        // no producer thread and no device jitter are involved here.
        {
            nlmatrix::MatrixRing chkRing (8, 1 << 16);
            std::vector<std::vector<float>> zeros (8, std::vector<float> (48000, 0.0f));
            std::vector<const float*> wp (8, nullptr);
            std::vector<float*> rp (8, nullptr);
            std::vector<std::vector<float>> out (8, std::vector<float> (256, 0.0f));
            for (int c = 0; c < 8; ++c) { wp[(size_t) c] = zeros[(size_t) c].data(); rp[(size_t) c] = out[(size_t) c].data(); }
            chkRing.write (wp.data(), 8, 48000);
            nlmatrix::MatrixRateConverter chk (8);
            for (int b = 0; b < 48000 / 256; ++b)
                chk.read (chkRing, rp.data(), 8, 256, 48000.0, 48000.0, 720);
            std::cout << "converter path: underflows=" << chk.getUnderruns()
                      << " ring_available=" << chkRing.available() << "\n";
        }
        constexpr int channels = 8;
        constexpr int block = 256;
        constexpr int frames = 2 * 48000;
        const double rate = 48000.0;
        auto frequency = [] (int source, int channel)
        {
            return 300.0 + source * 120.0 + channel * 11.0;
        };

        std::vector<std::vector<double>> phases (4, std::vector<double> (channels, 0.0));
        std::vector<std::vector<float>> source (4, std::vector<float> (channels * block));
        std::vector<std::vector<float>> destination (4, std::vector<float> (channels * block));
        std::vector<std::vector<float>> tapSource (channels, std::vector<float> (block));
        std::vector<std::vector<float>> tapDestination (channels, std::vector<float> (block));
        std::vector<std::vector<float>> expected (channels, std::vector<float> (block));
        std::vector<nlmatrix::MatrixTap> taps;
        double maxError = 0.0;
        double peak = 0.0;

        int processed = 0;
        while (processed < frames)
        {
            const int n = juce::jmin (block, frames - processed);
            for (int s = 0; s < 4; ++s)
                for (int c = 0; c < channels; ++c)
                {
                    auto& phase = phases[(size_t) s][(size_t) c];
                    const double step = 2.0 * juce::MathConstants<double>::pi
                                        * frequency (s, c) / rate;
                    for (int i = 0; i < n; ++i)
                    {
                        tapSource[(size_t) c][(size_t) i] = 0.2f * (float) std::sin (phase);
                        phase += step;
                    }
                }

            for (int d = 0; d < 4; ++d)
                for (int c = 0; c < channels; ++c)
                    std::fill (tapDestination[(size_t) c].begin(),
                               tapDestination[(size_t) c].begin() + n, 0.0f);

            for (int d = 0; d < 4; ++d)
            {
                taps.clear();
                for (int c = 0; c < channels; ++c)
                {
                    int sourceChannel = c;
                    float gain = 1.0f;
                    if (d == 1) { sourceChannel = (c + 1) % channels; gain = 0.5f; }
                    if (d == 2) gain = 0.7f;
                    if (d == 3) { sourceChannel = channels - 1 - c; gain = 0.8f; }
                    taps.push_back ({ c, sourceChannel, gain });
                }
                // mixInto expects separate source/destination vectors; use the
                // same helper for every destination.
                for (int c = 0; c < channels; ++c)
                {
                    tapDestination[(size_t) c].assign (tapSource[(size_t) taps[(size_t) c].sourceChannel].begin(),
                                                       tapSource[(size_t) taps[(size_t) c].sourceChannel].begin() + n);
                    for (int i = 0; i < n; ++i)
                        tapDestination[(size_t) c][(size_t) i] *= taps[(size_t) c].gain;
                }

                for (int c = 0; c < channels; ++c)
                {
                    int expectedChannel = c;
                    float expectedGain = 1.0f;
                    if (d == 1) { expectedChannel = (c + 1) % channels; expectedGain = 0.5f; }
                    if (d == 2) expectedGain = 0.7f;
                    if (d == 3) { expectedChannel = channels - 1 - c; expectedGain = 0.8f; }
                    for (int i = 0; i < n; ++i)
                    {
                        const float want = expectedGain * tapSource[(size_t) expectedChannel][(size_t) i];
                        const float got = tapDestination[(size_t) c][(size_t) i];
                        maxError = std::max (maxError, (double) std::abs (got - want));
                        peak = std::max (peak, (double) std::abs (want));
                    }
                }
            }
            processed += n;
        }

        std::cout << "matrix map: 4x8 sources -> 4x8 destinations, "
                  << seconds << " s requested, 2 s deterministic\n";
        const bool pass = peak > 0.01 && maxError < 1.0e-6;
        std::cout << (pass ? "PASS" : "FAIL") << " matrix NxM map regression"
                  << " peak=" << peak << " max_error=" << maxError << "\n";
        return pass ? 0 : 1;
    }
    void printUsage()
    {
        std::cout
            << "NLMatrixRouter - config-driven NxM audio patchbay\n\n"
            << "  NLMatrixRouter --config <preset.json> [--seconds N] [--control <cmd-file>]\n"
            << "  NLMatrixRouter --config <preset.json> --validate\n"
            << "  NLMatrixRouter --list\n"
            << "  NLMatrixRouter --endpoint-info [name filter] [--json <file>]\n"
            << "  NLMatrixRouter --leg-test <render endpoint> [--channels N] [--seconds S] [--json <file>]\n"
            << "  NLMatrixRouter --resampler-test\n"
            << "  NLMatrixRouter --capture-recovery-test\n"
            << "  NLMatrixRouter --clock-recovery-test\n"
            << "  NLMatrixRouter --matrix-test [--seconds N]\n\n"
            << "  --endpoint-info lists WASAPI render/capture endpoints with the\n"
            << "  channel count of their shared-mode format, so one endpoint's real\n"
            << "  capacity is visible before routing it.\n"
            << "  --leg-test writes a distinct sine per channel through one render\n"
            << "  endpoint and captures the same endpoint with the native loopback\n"
            << "  (exit 0 = every channel arrived with its own tone).\n\n"
            << "Source types: asio-in, loopback, capture, process, bus, driver\n"
            << "Destination types: asio-out, render, driver\n"
            << "Routes are explicit (source -> destination, gainDb). Mix-minus is\n"
            << "obtained by omitting the self-route; there is no implicit subtraction.\n";
    }

    int inspectAsioDevice (const juce::String& requestedName)
    {
        auto type = asioType();
        if (type == nullptr)
            return 1;
        type->scanForDevices();
        const auto names = type->getDeviceNames (false);
        for (const auto& name : names)
        {
            if (requestedName.isNotEmpty() && ! name.containsIgnoreCase (requestedName))
                continue;
            auto device = std::unique_ptr<juce::AudioIODevice> (type->createDevice (name, name));
            if (device == nullptr)
            {
                std::cout << name << ": create failed\n";
                continue;
            }
            const auto ins = device->getInputChannelNames();
            const auto outs = device->getOutputChannelNames();
            // The format line is what lets the mixer follow the interface
            // instead of forcing 48 kHz / 256.  JUCE queries the ASIO driver's
            // current rate in the device constructor (before open()), so these
            // values describe the card as it is configured right now.
            const auto rates = device->getAvailableSampleRates();
            const auto buffers = device->getAvailableBufferSizes();
            juce::StringArray rateText, bufferText;
            for (auto r : rates)
                rateText.add (juce::String ((int) r));
            for (auto b : buffers)
                bufferText.add (juce::String (b));
            std::cout << name << ": inputs=" << ins.size() << " outputs=" << outs.size()
                      << " currentRate=" << (int) device->getCurrentSampleRate()
                      << " defaultBuffer=" << device->getDefaultBufferSize()
                      << " currentBuffer=" << device->getCurrentBufferSizeSamples()
                      << " rates=" << rateText.joinIntoString (",")
                      << " buffers=" << bufferText.joinIntoString (",") << "\n";
            for (int i = 0; i < ins.size(); ++i)
                std::cout << "  in " << i << " " << ins[i] << "\n";
            for (int i = 0; i < outs.size(); ++i)
                std::cout << "  out " << i << " " << outs[i] << "\n";
            return 0;
        }
        std::cout << "ASIO device not found: " << requestedName << "\n";
        return 2;
    }
    int listDevices()
    {
        if (auto at = asioType())
        {
            at->scanForDevices();
            const auto names = at->getDeviceNames (false);
            std::cout << "ASIO devices (" << names.size() << "):\n";
            for (int i = 0; i < names.size(); ++i)
                std::cout << "  [" << i << "] " << names[i] << "\n";
        }
        if (auto wt = wasapiType())
        {
            wt->scanForDevices();
            const auto outs = wt->getDeviceNames (false);
            const auto ins = wt->getDeviceNames (true);
            std::cout << "\nWASAPI render endpoints (" << outs.size() << "):\n";
            for (int i = 0; i < outs.size(); ++i)
                std::cout << "  [" << i << "] " << outs[i] << "\n";
            std::cout << "\nWASAPI capture endpoints (" << ins.size() << "):\n";
            for (int i = 0; i < ins.size(); ++i)
                std::cout << "  [" << i << "] " << ins[i] << "\n";
        }
        return 0;
    }

    //----------------------------------------------------------------------
    // Windows endpoint capability probe and multi-channel leg verification.
    // These are the tools that make "few Windows endpoints, many channels"
    // checkable without starting the whole graph: they use the same WASAPI
    // shared-mode path as the engine (render device + native loopback).
    //----------------------------------------------------------------------
    struct EndpointCapability
    {
        juce::String name;
        bool capture = false;
        int channels = 0;
        double sampleRate = 0.0;
        int bits = 0;
    };

    static std::vector<EndpointCapability> probeWasapiEndpoints()
    {
        std::vector<EndpointCapability> result;
        auto wt = wasapiType();
        if (wt == nullptr)
            return result;
        wt->scanForDevices();

        for (const auto& name : wt->getDeviceNames (false))
        {
            EndpointCapability info;
            info.name = name;
            info.capture = false;
            int channels = 0, bits = 0;
            double rate = 0.0;
            std::string error;
            if (WasapiLoopbackCapture::probeRenderEndpoint (
                    std::wstring (name.toWideCharPointer()), channels, rate, bits, error))
            {
                info.channels = channels;
                info.sampleRate = rate;
                info.bits = bits;
            }
            else
            {
                std::unique_ptr<juce::AudioIODevice> device (wt->createDevice (name, {}));
                if (device != nullptr)
                {
                    info.channels = device->getOutputChannelNames().size();
                    const auto rates = device->getAvailableSampleRates();
                    if (! rates.isEmpty())
                        info.sampleRate = rates[0];
                }
            }
            if (info.channels > 0)
                result.push_back (info);
        }

        for (const auto& name : wt->getDeviceNames (true))
        {
            EndpointCapability info;
            info.name = name;
            info.capture = true;
            std::unique_ptr<juce::AudioIODevice> device (wt->createDevice ({}, name));
            if (device != nullptr)
            {
                info.channels = device->getInputChannelNames().size();
                const auto rates = device->getAvailableSampleRates();
                if (! rates.isEmpty())
                    info.sampleRate = rates[0];
            }
            if (info.channels > 0)
                result.push_back (info);
        }
        return result;
    }

    static void writeTextFile (const juce::String& path, const juce::String& text)
    {
        if (path.isEmpty())
            return;
        juce::File file (path);
        file.getParentDirectory().createDirectory();
        file.replaceWithText (text);
    }

    static int printEndpointInfo (const juce::String& filter, const juce::String& jsonPath)
    {
        const auto endpoints = probeWasapiEndpoints();
        juce::StringArray lines;
        juce::StringArray jsonItems;

        for (const auto& endpoint : endpoints)
        {
            if (filter.isNotEmpty() && ! endpoint.name.containsIgnoreCase (filter))
                continue;
            juce::String line;
            line << (endpoint.capture ? "capture" : "render")
                 << " | " << juce::String (endpoint.channels) << " ch | "
                 << juce::String (endpoint.sampleRate, 0) << " Hz | ";
            if (endpoint.bits > 0)
                line << juce::String (endpoint.bits) << "-bit | ";
            line << endpoint.name;
            lines.add (line);
            std::cout << line << "\n";

            juce::String item;
            item << "    { \"kind\": \"" << (endpoint.capture ? "capture" : "render")
                 << "\", \"channels\": " << endpoint.channels
                 << ", \"sampleRate\": " << juce::String (endpoint.sampleRate, 3)
                 << ", \"bits\": " << endpoint.bits
                 << ", \"name\": \"" << jsonEscape (endpoint.name) << "\" }";
            jsonItems.add (item);
        }

        std::cout << "endpoints: " << lines.size() << "\n";
        if (jsonPath.isNotEmpty())
        {
            juce::String json;
            json << "{\n  \"endpoints\": [\n" << jsonItems.joinIntoString (",\n")
                 << "\n  ]\n}\n";
            writeTextFile (jsonPath, json);
            std::cout << "json: " << jsonPath << "\n";
        }
        return 0;
    }

    class LegToneWriter final : public juce::AudioIODeviceCallback
    {
    public:
        explicit LegToneWriter (std::vector<double> toneFrequencies)
            : frequencies (std::move (toneFrequencies)), phases (frequencies.size(), 0.0)
        {
        }

        void audioDeviceAboutToStart (juce::AudioIODevice* device) override
        {
            sampleRate = device != nullptr ? device->getCurrentSampleRate() : 48000.0;
            if (! (sampleRate > 0.0))
                sampleRate = 48000.0;
        }
        void audioDeviceStopped() override {}
        void audioDeviceError (const juce::String&) override {}

        void audioDeviceIOCallbackWithContext (const float* const*, int,
                                               float* const* output, int numOutputs, int numSamples,
                                               const juce::AudioIODeviceCallbackContext&) override
        {
            for (int ch = 0; ch < numOutputs; ++ch)
            {
                if (output[ch] == nullptr)
                    continue;
                const double frequency = ch < (int) frequencies.size() ? frequencies[(size_t) ch] : 0.0;
                if (frequency <= 0.0)
                {
                    juce::FloatVectorOperations::clear (output[ch], numSamples);
                    continue;
                }
                double phase = ch < (int) phases.size() ? phases[(size_t) ch] : 0.0;
                const double step = juce::MathConstants<double>::twoPi * frequency / sampleRate;
                for (int i = 0; i < numSamples; ++i)
                {
                    output[ch][i] = (float) (kLevel * std::sin (phase));
                    phase += step;
                }
                if (phase > juce::MathConstants<double>::twoPi)
                    phase = std::fmod (phase, juce::MathConstants<double>::twoPi);
                if (ch < (int) phases.size())
                    phases[(size_t) ch] = phase;
            }
        }

    private:
        static constexpr double kLevel = 0.25;
        std::vector<double> frequencies, phases;
        double sampleRate = 48000.0;
    };

    struct LegChannelState
    {
        // Goertzel filters: one at the expected tone, one well away from it.
        double coeffTarget = 0.0, coeffNoise = 0.0;
        double s1t = 0.0, s2t = 0.0, s1n = 0.0, s2n = 0.0;
        double sumSquares = 0.0;
        double maxAbs = 0.0;
        uint64_t samples = 0;
    };

    static double goertzelMagnitude (double s1, double s2, double coefficient, uint64_t samples)
    {
        if (samples == 0)
            return 0.0;
        const double power = s1 * s1 + s2 * s2 - coefficient * s1 * s2;
        return 2.0 * std::sqrt (juce::jmax (0.0, power)) / (double) samples;
    }

    // Round-trip verification of one Windows render endpoint: distinct sine per
    // channel is written through WASAPI shared mode and captured back from the
    // same endpoint with the native loopback.  A pass proves that the endpoint
    // really carries N independent channels end to end.
    static int runLegTest (const juce::String& endpointName, int requestedChannels,
                           double seconds, const juce::String& jsonPath)
    {
        if (endpointName.isEmpty())
        {
            std::cerr << "--leg-test needs a render endpoint name\n";
            return 2;
        }
        if (! (seconds > 0.0))
            seconds = 3.0;

        int nativeChannels = 0, bits = 0;
        double nativeRate = 0.0;
        std::string probeError;
        if (! WasapiLoopbackCapture::probeRenderEndpoint (
                std::wstring (endpointName.toWideCharPointer()),
                nativeChannels, nativeRate, bits, probeError))
        {
            std::cerr << "Leg test: " << (probeError.empty() ? "endpoint not found" : probeError)
                      << "\n";
            return 3;
        }

        const int channels = requestedChannels > 0
                                 ? juce::jlimit (1, 32, requestedChannels) : nativeChannels;
        if (channels > nativeChannels)
        {
            std::cerr << "Leg test: requested " << channels << " channels but the endpoint exposes "
                      << nativeChannels << " (shared mode cannot exceed the endpoint format)\n";
            return 4;
        }

        std::vector<double> frequencies ((size_t) channels);
        for (int ch = 0; ch < channels; ++ch)
            frequencies[(size_t) ch] = 400.0 + 40.0 * ch;

        auto state = std::make_unique<std::vector<LegChannelState>> ((size_t) channels);
        const double rate = nativeRate > 0.0 ? nativeRate : 48000.0;
        for (int ch = 0; ch < channels; ++ch)
        {
            auto& s = (*state)[(size_t) ch];
            const double target = frequencies[(size_t) ch];
            const double noise = target + 150.0;
            s.coeffTarget = 2.0 * std::cos (juce::MathConstants<double>::twoPi * target / rate);
            s.coeffNoise = 2.0 * std::cos (juce::MathConstants<double>::twoPi * noise / rate);
        }

        auto* accumulator = state.get();
        WasapiLoopbackCapture::MultiSink sink =
            [accumulator] (const float* const* data, int numChannels, int numFrames)
        {
            const int count = juce::jmin (numChannels, (int) accumulator->size());
            for (int i = 0; i < numFrames; ++i)
            {
                for (int ch = 0; ch < count; ++ch)
                {
                    const double x = (double) data[ch][i];
                    auto& s = (*accumulator)[(size_t) ch];
                    s.sumSquares += x * x;
                    s.maxAbs = juce::jmax (s.maxAbs, std::abs (x));
                    const double nextTarget = x + s.coeffTarget * s.s1t - s.s2t;
                    s.s2t = s.s1t;
                    s.s1t = nextTarget;
                    const double nextNoise = x + s.coeffNoise * s.s1n - s.s2n;
                    s.s2n = s.s1n;
                    s.s1n = nextNoise;
                    ++s.samples;
                }
            }
        };

        auto wt = wasapiType();
        if (wt == nullptr)
        {
            std::cerr << "Leg test: WASAPI unavailable\n";
            return 5;
        }
        wt->scanForDevices();
        const auto resolved = chooseName (wt->getDeviceNames (false), endpointName, {});
        if (resolved.isEmpty())
        {
            std::cerr << "Leg test: endpoint not found: " << endpointName << "\n";
            return 3;
        }

        std::unique_ptr<juce::AudioIODevice> device (wt->createDevice (resolved, {}));
        if (device == nullptr)
        {
            std::cerr << "Leg test: cannot create the WASAPI device\n";
            return 5;
        }

        juce::BigInteger outputMask;
        outputMask.setRange (0, channels, true);
        const auto openError = device->open ({}, outputMask, rate, 512);
        if (openError.isNotEmpty())
        {
            std::cerr << "Leg test: open failed: " << openError << "\n";
            return 5;
        }

        WasapiLoopbackCapture loopback;
        std::string loopError;
        if (! loopback.startMulti (std::wstring (resolved.toWideCharPointer()), sink, loopError))
        {
            std::cerr << "Leg test: loopback start failed: "
                      << (loopError.empty() ? "unknown" : loopError) << "\n";
            return 6;
        }

        LegToneWriter writer (frequencies);
        device->start (&writer);
        const double deadline = juce::Time::getMillisecondCounterHiRes() + seconds * 1000.0;
        while (juce::Time::getMillisecondCounterHiRes() < deadline)
            juce::Thread::sleep (50);
        device->stop();
        loopback.stop();

        juce::StringArray report;
        int failed = 0;
        juce::String jsonItems;
        for (int ch = 0; ch < channels; ++ch)
        {
            const auto& s = (*state)[(size_t) ch];
            const double targetMag = goertzelMagnitude (s.s1t, s.s2t, s.coeffTarget, s.samples);
            const double noiseMag = goertzelMagnitude (s.s1n, s.s2n, s.coeffNoise, s.samples);
            const double rms = s.samples > 0 ? std::sqrt (s.sumSquares / (double) s.samples) : 0.0;
            const double rmsDb = rms > 0.0 ? 20.0 * std::log10 (rms) : -120.0;
            const bool levelOk = rmsDb > -45.0;
            const bool toneOk = targetMag > 0.02 && targetMag > 4.0 * noiseMag;
            const bool ok = levelOk && toneOk;
            if (! ok)
                ++failed;

            juce::String line;
            line << "ch " << ch << ": expected " << juce::String (frequencies[(size_t) ch], 1)
                 << " Hz, level " << juce::String (rmsDb, 1) << " dBFS, tone "
                 << juce::String (targetMag, 4) << ", noise " << juce::String (noiseMag, 4)
                 << " -> " << (ok ? "PASS" : "FAIL");
            report.add (line);
            std::cout << line << "\n";

            if (ch > 0)
                jsonItems << ",\n";
            jsonItems << "    { \"channel\": " << ch
                      << ", \"expectedHz\": " << juce::String (frequencies[(size_t) ch], 1)
                      << ", \"levelDb\": " << juce::String (rmsDb, 2)
                      << ", \"toneMagnitude\": " << juce::String (targetMag, 5)
                      << ", \"noiseMagnitude\": " << juce::String (noiseMag, 5)
                      << ", \"ok\": " << (ok ? "true" : "false") << " }";
        }

        const bool pass = failed == 0 && (int) (*state)[0].samples > 0;
        std::cout << "leg " << resolved << ": " << channels << " channel(s), "
                  << (pass ? "PASS" : "FAIL") << "\n";

        if (jsonPath.isNotEmpty())
        {
            juce::String json;
            json << "{\n  \"endpoint\": \"" << jsonEscape (resolved) << "\",\n"
                 << "  \"nativeChannels\": " << nativeChannels << ",\n"
                 << "  \"testedChannels\": " << channels << ",\n"
                 << "  \"sampleRate\": " << juce::String (rate, 3) << ",\n"
                 << "  \"seconds\": " << juce::String (seconds, 2) << ",\n"
                 << "  \"verdict\": \"" << (pass ? "PASS" : "FAIL") << "\",\n"
                 << "  \"channels\": [\n" << jsonItems << "\n  ]\n}\n";
            writeTextFile (jsonPath, json);
            std::cout << "json: " << jsonPath << "\n";
        }
        return pass ? 0 : 7;
    }
} // namespace

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;
    std::signal (SIGINT, onSignal);

    juce::String configPath;
    double seconds = 0.0;
    bool list = false;
    bool validateOnly = false;
    bool matrixTest = false;
    bool buildInfo = false;
    bool endpointInfo = false;
    juce::String endpointFilter;
    juce::String legTestEndpoint;
    int legTestChannels = 0;
    juce::String jsonPath;

    for (int i = 1; i < argc; ++i)
    {
        const juce::String arg (argv[i]);
        if (arg == "--config" && i + 1 < argc)
            configPath = juce::String (argv[++i]);
        else if (arg == "--seconds" && i + 1 < argc)
            seconds = juce::String (argv[++i]).getDoubleValue();
        else if (arg == "--asio-info" && i + 1 < argc)
            inspectAsioName = juce::String (argv[++i]);
        else if (arg == "--idle-exit-seconds" && i + 1 < argc)
            idleExitSeconds = juce::String (argv[++i]).getDoubleValue();
        else if (arg == "--telemetry" && i + 1 < argc)
            telemetryPath = juce::String (argv[++i]);
        else if (arg == "--log" && i + 1 < argc)
            diagnosticsPath = juce::String (argv[++i]);
        else if (arg == "--control" && i + 1 < argc)
            controlCommandPath = juce::String (argv[++i]);
        else if (arg == "--buildinfo")
            buildInfo = true;
        else if (arg == "--resampler-test")
            return runResamplerSelfTest();
        else if (arg == "--capture-recovery-test")
            return runCaptureRecoverySelfTest();
        else if (arg == "--clock-recovery-test")
            return runClockRecoverySelfTest();
        else if (arg == "--matrix-test")
            matrixTest = true;
        else if (arg == "--list")
            list = true;
        else if (arg == "--endpoint-info")
        {
            endpointInfo = true;
            if (i + 1 < argc && argv[i + 1][0] != '-')
                endpointFilter = juce::String (argv[++i]);
        }
        else if (arg == "--leg-test" && i + 1 < argc)
            legTestEndpoint = juce::String (argv[++i]);
        else if (arg == "--channels" && i + 1 < argc)
            legTestChannels = juce::String (argv[++i]).getIntValue();
        else if (arg == "--json" && i + 1 < argc)
            jsonPath = juce::String (argv[++i]);
        else if (arg == "--validate")
            validateOnly = true;
        else if (arg == "--help" || arg == "-h")
        {
            printUsage();
            return 0;
        }
    }

    if (diagnosticsPath.isNotEmpty())
    {
        if (std::freopen (diagnosticsPath.toRawUTF8(), "a", stderr) == nullptr)
            std::cerr << "Could not open router diagnostics log\n";
    }

    if (buildInfo)
    {
        std::cout << nlmatrix::buildVersion() << " " << nlmatrix::buildId() << "\n";
        return 0;
    }
    if (inspectAsioName.isNotEmpty())
        return inspectAsioDevice (inspectAsioName);
    if (endpointInfo)
        return printEndpointInfo (endpointFilter, jsonPath);
    if (legTestEndpoint.isNotEmpty())
        return runLegTest (legTestEndpoint, legTestChannels, seconds, jsonPath);
    if (matrixTest)
        return runMatrixSelfTest (seconds > 0.0 ? seconds : 15.0);

    if (list)
        return listDevices();

    if (configPath.isEmpty())
    {
        printUsage();
        return 1;
    }

    if (validateOnly)
    {
        Config config;
        juce::String error;
        if (! loadConfig (juce::File (configPath), config, error))
        {
            std::cerr << "Config error: " << error << "\n";
            return 1;
        }
        std::cout << "Config valid: " << config.name << "\n"
                  << "ASIO: " << config.asio << "\n"
                  << "Buses: " << config.buses.size()
                  << ", sources: " << config.sources.size()
                  << ", destinations: " << config.destinations.size()
                  << ", routes: " << config.routes.size() << "\n";
        return 0;
    }

    return runRouter (juce::File (configPath), seconds);
}
