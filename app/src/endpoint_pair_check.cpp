// Native endpoint diagnostic. --list/--probe never initialize an audio stream.
// --verify-pair writes explicit test tones and captures the selected input in RAM.
#define NOMINMAX
#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <audiopolicy.h>
#include <functiondiscoverykeys_devpkey.h>
#include <ks.h>
#include <ksmedia.h>
#include <setupapi.h>
#include <cwctype>
#pragma comment(lib, "setupapi.lib")
#include <wrl/client.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <limits>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

using Microsoft::WRL::ComPtr;
namespace
{
constexpr double pi = 3.14159265358979323846;
constexpr size_t maxCaptureBytes = 256u * 1024u * 1024u;

std::string utf8(const std::wstring& value)
{
    if (value.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, value.data(), (int)value.size(), nullptr, 0, nullptr, nullptr);
    std::string result((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, value.data(), (int)value.size(), result.data(), n, nullptr, nullptr);
    return result;
}

std::string json(const std::string& value)
{
    std::ostringstream result;
    result << '"';
    for (unsigned char c : value)
    {
        if (c == '"' || c == '\\') result << '\\' << c;
        else if (c < 32) result << "\\u" << std::hex << std::setw(4) << std::setfill('0') << (unsigned)c << std::dec;
        else result << c;
    }
    result << '"';
    return result.str();
}

void check(HRESULT hr, const char* operation)
{
    if (SUCCEEDED(hr)) return;
    std::ostringstream message;
    message << operation << " failed: HRESULT 0x" << std::hex << (unsigned long)hr;
    throw std::runtime_error(message.str());
}

struct ComScope
{
    ComScope() { check(CoInitializeEx(nullptr, COINIT_MULTITHREADED), "CoInitializeEx"); }
    ~ComScope() { CoUninitialize(); }
};

struct CoFree { void operator()(WAVEFORMATEX* p) const { CoTaskMemFree(p); } };
using FormatPtr = std::unique_ptr<WAVEFORMATEX, CoFree>;

struct Format
{
    unsigned channels = 0, rate = 0, bits = 0, validBits = 0, sampleBytes = 0, block = 0;
    bool floating = false;
    bool supported = false;
    DWORD mask = 0;
    explicit Format(const WAVEFORMATEX* f)
    {
        channels = f->nChannels; rate = f->nSamplesPerSec; bits = f->wBitsPerSample;
        validBits = bits; block = f->nBlockAlign;
        WORD tag = f->wFormatTag;
        if (tag == WAVE_FORMAT_EXTENSIBLE && f->cbSize >= sizeof(WAVEFORMATEXTENSIBLE) - sizeof(WAVEFORMATEX))
        {
            const auto* ext = reinterpret_cast<const WAVEFORMATEXTENSIBLE*>(f);
            mask = ext->dwChannelMask;
            validBits = ext->Samples.wValidBitsPerSample ? ext->Samples.wValidBitsPerSample : bits;
            if (IsEqualGUID(ext->SubFormat, KSDATAFORMAT_SUBTYPE_IEEE_FLOAT)) tag = WAVE_FORMAT_IEEE_FLOAT;
            else if (IsEqualGUID(ext->SubFormat, KSDATAFORMAT_SUBTYPE_PCM)) tag = WAVE_FORMAT_PCM;
        }
        floating = tag == WAVE_FORMAT_IEEE_FLOAT;
        sampleBytes = bits / 8;
        supported = channels > 0 && rate >= 8000 && sampleBytes > 0 && block == channels * sampleBytes
            && ((floating && (bits == 32 || bits == 64))
                || (tag == WAVE_FORMAT_PCM && (bits == 8 || bits == 16 || bits == 24 || bits == 32)
                    && validBits > 0 && validBits <= bits));
    }
    void print() const
    {
        std::cout << "{\"rate\":" << rate << ",\"channels\":" << channels << ",\"containerBits\":" << bits
                  << ",\"validBits\":" << validBits << ",\"blockAlign\":" << block
                  << ",\"channelMask\":" << mask << ",\"floatingPoint\":" << (floating ? "true" : "false")
                  << ",\"codecSupported\":" << (supported ? "true" : "false") << '}';
    }
};

float decode(const BYTE* p, const Format& f)
{
    if (f.floating && f.bits == 32) { float v; std::memcpy(&v, p, 4); return std::isfinite(v) ? v : 0.0f; }
    if (f.floating) { double v; std::memcpy(&v, p, 8); return std::isfinite(v) ? (float)v : 0.0f; }
    if (f.bits == 8) return ((int)*p - 128) / 128.0f;
    uint32_t raw = 0;
    std::memcpy(&raw, p, f.sampleBytes);
    if (f.bits < 32 && (raw & (1u << (f.bits - 1)))) raw |= ~((1u << f.bits) - 1);
    return (float)((double)(int32_t)raw / std::ldexp(1.0, (int)f.bits - 1));
}

void encode(BYTE* p, const Format& f, double sample)
{
    if (f.floating && f.bits == 32) { const float v = (float)sample; std::memcpy(p, &v, 4); return; }
    if (f.floating) { std::memcpy(p, &sample, 8); return; }
    if (f.bits == 8) { *p = (BYTE)std::clamp((int)std::lround(sample * 127.0) + 128, 0, 255); return; }
    const int64_t quantized = std::llround(sample * (std::ldexp(1.0, (int)f.validBits - 1) - 1.0));
    const uint32_t raw = (uint32_t)(quantized * (int64_t(1) << (f.bits - f.validBits)));
    std::memcpy(p, &raw, f.sampleBytes);
}

struct Sessions { int activeOthers = 0, activeTotal = 0; bool known = false; };
Sessions sessions(IMMDevice* device)
{
    Sessions result;
    ComPtr<IAudioSessionManager2> manager;
    if (FAILED(device->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr, &manager))) return result;
    ComPtr<IAudioSessionEnumerator> list;
    if (FAILED(manager->GetSessionEnumerator(&list))) return result;
    int count = 0;
    if (FAILED(list->GetCount(&count))) return result;
    for (int i = 0; i < count; ++i)
    {
        ComPtr<IAudioSessionControl> control;
        AudioSessionState state;
        if (FAILED(list->GetSession(i, &control)) || FAILED(control->GetState(&state))) return result;
        if (state != AudioSessionStateActive) continue;
        ++result.activeTotal;
        ComPtr<IAudioSessionControl2> extended;
        DWORD pid = 0;
        if (FAILED(control.As(&extended)) || FAILED(extended->GetProcessId(&pid))) return result;
        if (pid != GetCurrentProcessId()) ++result.activeOthers;
    }
    result.known = true;
    return result;
}

struct Endpoint
{
    ComPtr<IMMDevice> device;
    std::wstring id, name;
    EDataFlow flow = eAll;
};

std::vector<Endpoint> enumerate(IMMDeviceEnumerator* enumerator)
{
    ComPtr<IMMDeviceCollection> collection;
    check(enumerator->EnumAudioEndpoints(eAll, DEVICE_STATE_ACTIVE, &collection), "EnumAudioEndpoints");
    UINT count = 0;
    check(collection->GetCount(&count), "Endpoint count");
    std::vector<Endpoint> result;
    for (UINT i = 0; i < count; ++i)
    {
        Endpoint endpoint;
        check(collection->Item(i, &endpoint.device), "Endpoint item");
        LPWSTR id = nullptr;
        check(endpoint.device->GetId(&id), "Endpoint id");
        endpoint.id = id;
        CoTaskMemFree(id);
        ComPtr<IPropertyStore> properties;
        check(endpoint.device->OpenPropertyStore(STGM_READ, &properties), "Endpoint properties");
        PROPVARIANT value; PropVariantInit(&value);
        const HRESULT hr = properties->GetValue(PKEY_Device_FriendlyName, &value);
        if (SUCCEEDED(hr) && value.vt == VT_LPWSTR && value.pwszVal) endpoint.name = value.pwszVal;
        PropVariantClear(&value);
        check(hr, "Endpoint friendly name");
        ComPtr<IMMEndpoint> endpointInterface;
        check(endpoint.device.As(&endpointInterface), "IMMEndpoint");
        check(endpointInterface->GetDataFlow(&endpoint.flow), "Endpoint direction");
        result.push_back(std::move(endpoint));
    }
    return result;
}

const Endpoint& select(const std::vector<Endpoint>& endpoints, const std::wstring& wanted, EDataFlow flow)
{
    const Endpoint* found = nullptr;
    for (const auto& endpoint : endpoints)
        if (endpoint.flow == flow && (_wcsicmp(endpoint.id.c_str(), wanted.c_str()) == 0
                                    || _wcsicmp(endpoint.name.c_str(), wanted.c_str()) == 0))
        {
            if (found) throw std::runtime_error("Endpoint name is ambiguous; select its exact ID");
            found = &endpoint;
        }
    if (!found) throw std::runtime_error("No active endpoint matches exact requested name/ID and direction: " + utf8(wanted));
    return *found;
}

ComPtr<IAudioClient> audioClient(IMMDevice* device)
{
    ComPtr<IAudioClient> client;
    check(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, &client), "Activate IAudioClient");
    return client;
}

FormatPtr mixFormat(IAudioClient* client)
{
    WAVEFORMATEX* raw = nullptr;
    check(client->GetMixFormat(&raw), "GetMixFormat");
    return FormatPtr(raw);
}

void identity(const Endpoint& endpoint)
{
    std::cout << "\"id\":" << json(utf8(endpoint.id)) << ",\"name\":" << json(utf8(endpoint.name))
              << ",\"direction\":" << json(endpoint.flow == eRender ? "render" : "capture");
}

void probe(const Endpoint& endpoint)
{
    std::cout << '{'; identity(endpoint);
    const auto state = sessions(endpoint.device.Get());
    std::cout << ",\"sessionsKnown\":" << (state.known ? "true" : "false")
              << ",\"activeSessions\":" << state.activeTotal << ",\"activeOtherSessions\":" << state.activeOthers;
    try
    {
        const auto client = audioClient(endpoint.device.Get());
        const auto raw = mixFormat(client.Get());
        std::cout << ",\"mixFormat\":"; Format(raw.get()).print();
        REFERENCE_TIME normal = 0, minimum = 0;
        if (SUCCEEDED(client->GetDevicePeriod(&normal, &minimum)))
            std::cout << ",\"defaultPeriodMs\":" << normal / 10000.0 << ",\"minimumPeriodMs\":" << minimum / 10000.0;
    }
    catch (const std::exception& e) { std::cout << ",\"probeError\":" << json(e.what()); }
    std::cout << '}';
}

struct Stream
{
    ComPtr<IAudioClient> client;
    bool started = false;
    explicit Stream(IMMDevice* device) : client(audioClient(device)) {}
    void start() { check(client->Start(), "Start"); started = true; }
    void stop() { if (started) { client->Stop(); started = false; } }
    ~Stream() { stop(); }
};

double amplitude(const std::vector<float>& samples, size_t first, size_t frames, unsigned channels,
                 unsigned channel, unsigned rate, double frequency)
{
    // Hann-windowed complex correlation, insensitive to driver phase/latency.
    double re = 0, im = 0, weight = 0;
    const double step = 2.0 * pi * frequency / rate;
    for (size_t i = 0; i < frames; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos(2.0 * pi * i / (frames - 1));
        const double sample = samples[(first + i) * channels + channel] * w;
        re += sample * std::cos(step * i); im += sample * std::sin(step * i); weight += w;
    }
    return 2.0 * std::hypot(re, im) / weight;
}

bool observeCapture(const Endpoint& endpoint, double seconds, double baseFrequency,
                    double frequencyStep, double expectedLevel, bool allowActive,
                    double settleMs, double additionalBaseFrequency)
{
    const auto before = sessions(endpoint.device.Get());
    if (!allowActive && (!before.known || before.activeOthers))
        throw std::runtime_error("Capture observation refused: another process captures this endpoint, or session inventory is unavailable");
    Stream input(endpoint.device.Get());
    const auto raw = mixFormat(input.client.Get());
    const Format in(raw.get());
    if (!in.supported) throw std::runtime_error("Unsupported capture PCM/float mix format");
    if (baseFrequency + frequencyStep * (in.channels - 1) + 2.0 >= in.rate * 0.5)
        throw std::runtime_error("Expected tones exceed capture Nyquist limit");
    if (additionalBaseFrequency > 0 && additionalBaseFrequency + frequencyStep * (in.channels - 1) + 2.0 >= in.rate * 0.5)
        throw std::runtime_error("Additional expected tones exceed capture Nyquist limit");
    const size_t maxFrames = (size_t)std::ceil((seconds + 1.0) * in.rate);
    if (maxFrames > maxCaptureBytes / sizeof(float) / in.channels)
        throw std::runtime_error("Capture exceeds 256 MiB RAM guard");
    const size_t analysisLimit = std::min<size_t>((size_t)in.rate * 2,
        120000000ull / ((uint64_t)in.channels * (in.channels + 17)));
    if (analysisLimit < in.rate / 2)
        throw std::runtime_error("Channel/rate combination exceeds 120 million spectral-projection sample guard");
    std::vector<float> samples(maxFrames * in.channels, 0.0f);
    check(input.client->Initialize(AUDCLNT_SHAREMODE_SHARED, 0, 1000000, 0, raw.get(), nullptr), "Initialize capture observation");
    ComPtr<IAudioCaptureClient> reader;
    check(input.client->GetService(IID_PPV_ARGS(&reader)), "Get observation capture client");
    const auto immediatelyBefore = sessions(endpoint.device.Get());
    if (!allowActive && (!immediatelyBefore.known || immediatelyBefore.activeOthers))
        throw std::runtime_error("Capture activity changed during initialization");
    size_t captured = 0;
    uint64_t discontinuities = 0, timestampErrors = 0;
    bool overflow = false;
    input.start();
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::duration<double>(seconds);
    while (std::chrono::steady_clock::now() < deadline)
    {
        UINT32 next = 0;
        check(reader->GetNextPacketSize(&next), "Get observation packet size");
        while (next)
        {
            BYTE* data = nullptr; UINT32 frames = 0; DWORD flags = 0;
            check(reader->GetBuffer(&data, &frames, &flags, nullptr, nullptr), "Get observation buffer");
            if ((flags & AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY) && captured > 0) ++discontinuities;
            if (flags & AUDCLNT_BUFFERFLAGS_TIMESTAMP_ERROR) ++timestampErrors;
            const size_t count = std::min((size_t)frames, maxFrames - captured);
            if (count != frames) overflow = true;
            if (!(flags & AUDCLNT_BUFFERFLAGS_SILENT) && data)
                for (size_t frame = 0; frame < count; ++frame)
                    for (unsigned c = 0; c < in.channels; ++c)
                        samples[(captured + frame) * in.channels + c] = decode(data + frame * in.block + c * in.sampleBytes, in);
            captured += count;
            check(reader->ReleaseBuffer(frames), "Release observation buffer");
            check(reader->GetNextPacketSize(&next), "Get next observation packet size");
            if (overflow) break;
        }
        if (overflow) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    input.stop();
    // The external renderer should be running before observation begins.
    // Ignore the first 250 ms of capture client startup, then measure all data
    // up to the bounded analysis window (including silence when expected).
    const size_t first = std::min<size_t>((size_t)std::ceil(in.rate * settleMs / 1000.0), captured);
    const size_t frames = std::min(captured - first, analysisLimit);
    bool pass = frames >= in.rate / 2 && !overflow && !discontinuities;
    std::cout << "{\"mode\":\"observe-capture\",\"audioWritten\":false,\"capture\":{";
    identity(endpoint); std::cout << ",\"format\":"; in.print();
    std::cout << "},\"secondsRequested\":" << seconds << ",\"capturedFrames\":" << captured
              << ",\"analyzedFrames\":" << frames << ",\"expectedLevel\":" << expectedLevel
              << ",\"settleMs\":" << settleMs << ",\"additionalBaseFrequency\":" << additionalBaseFrequency
              << ",\"baseFrequency\":" << baseFrequency << ",\"frequencyStep\":" << frequencyStep
              << ",\"captureDiscontinuities\":" << discontinuities << ",\"timestampErrors\":" << timestampErrors
              << ",\"memoryOverflow\":" << (overflow ? "true" : "false") << ",\"channels\":[";
    bool startupTransient = false;
    for (unsigned c = 0; c < in.channels; ++c)
    {
        const double expectedHz = baseFrequency + frequencyStep * c;
        double energy = 0, peak = 0, own = 0, unwanted = 0, measured = expectedHz;
        if (frames >= 2)
        {
            for (size_t frame = first; frame < first + frames; ++frame)
            {
                const double sample = samples[frame * in.channels + c];
                energy += sample * sample; peak = std::max(peak, std::abs(sample));
            }
            for (int delta = -8; delta <= 8; ++delta)
            {
                const double hz = expectedHz + 0.25 * delta;
                const double value = amplitude(samples, first, frames, in.channels, c, in.rate, hz);
                if (value > own) { own = value; measured = hz; }
            }
            for (unsigned other = 0; other < in.channels; ++other)
                if (other != c)
                    unwanted = std::max(unwanted, amplitude(samples, first, frames, in.channels, c, in.rate, baseFrequency + frequencyStep * other));
        }
        const double rms = frames ? std::sqrt(energy / frames) : 0.0;
        const double crossDb = 20.0 * std::log10(std::max(1e-9, unwanted) / std::max(1e-9, own));
        // Diagnostics over the ENTIRE retained capture after startup, including
        // a soak longer than the bounded coherent spectral-analysis window.
        // The sine recurrence residual exposes phase steps that a healthy RMS
        // alone cannot detect. Additional intended tones also raise it, so it
        // is reported separately from the generic level/frequency verdict.
        double residualEnergy = 0.0, residualPeak = 0.0;
        size_t residualPeakFrame = 0;
        uint64_t largeResiduals = 0;
        const double predictor = 2.0 * std::cos(2.0 * pi * measured / in.rate);
        const unsigned predictionOrder = additionalBaseFrequency > 0 ? 4u : 2u;
        const double extraHz = (additionalBaseFrequency + frequencyStep * c) * measured / expectedHz;
        const double extraPredictor = 2.0 * std::cos(2.0 * pi * extraHz / in.rate);
        const auto residualAt = [&](size_t frame) {
            const auto x = [&](size_t lag) { return (double)samples[(frame - lag) * in.channels + c]; };
            if (predictionOrder == 4)
                return x(0) - (predictor + extraPredictor) * x(1) + (predictor * extraPredictor + 2.0) * x(2)
                    - (predictor + extraPredictor) * x(3) + x(4);
            return x(0) - predictor * x(1) + x(2);
        };
        const double residualThreshold = std::max(0.0001, expectedLevel * 0.02);
        for (size_t frame = first + predictionOrder; frame < captured; ++frame)
        {
            const double residual = residualAt(frame);
            residualEnergy += residual * residual;
            if (std::abs(residual) > residualPeak) { residualPeak = std::abs(residual); residualPeakFrame = frame; }
            if (std::abs(residual) > residualThreshold) ++largeResiduals;
        }
        double startupResidualPeak = 0;
        uint64_t startupLargeResiduals = 0;
        size_t startupPeakFrame = 0;
        for (size_t frame = predictionOrder; frame < first; ++frame)
        {
            const double residual = std::abs(residualAt(frame));
            if (residual > startupResidualPeak) { startupResidualPeak = residual; startupPeakFrame = frame; }
            if (residual > residualThreshold) ++startupLargeResiduals;
        }
        startupTransient |= startupLargeResiduals > 0;
        const size_t residualFrames = captured > first + predictionOrder ? captured - first - predictionOrder : 0;
        const double residualRms = residualFrames ? std::sqrt(residualEnergy / residualFrames) : 0.0;
        double minimumWindowAmplitude = std::numeric_limits<double>::infinity(), maximumWindowAmplitude = 0.0;
        const size_t shortWindow = in.rate / 5;
        unsigned shortWindows = 0;
        size_t minimumWindowFirst = first;
        // Non-overlapping 200 ms windows retain amplitude across phase changes
        // between windows while the recurrence residual exposes those changes.
        for (size_t windowFirst = first; windowFirst + shortWindow <= captured; windowFirst += shortWindow)
        {
            const double value = amplitude(samples, windowFirst, shortWindow, in.channels, c, in.rate, measured);
            if (value < minimumWindowAmplitude) { minimumWindowAmplitude = value; minimumWindowFirst = windowFirst; }
            maximumWindowAmplitude = std::max(maximumWindowAmplitude, value);
            ++shortWindows;
        }
        const bool levelPass = expectedLevel == 0.0 ? (rms < 0.0001 && peak < 0.001)
            : (std::abs(own - expectedLevel) < expectedLevel * 0.2 && peak < 0.99 && crossDb < -35.0);
        const bool channelPass = frames >= in.rate / 2 && levelPass;
        pass &= channelPass;
        if (c) std::cout << ',';
        std::cout << "{\"channel1Based\":" << c + 1 << ",\"expectedHz\":" << expectedHz << ",\"measuredHz\":";
        if (own > 1e-7) std::cout << measured; else std::cout << "null";
        std::cout << ",\"toneAmplitude\":" << own << ",\"rms\":" << rms << ",\"peak\":" << peak
                  << ",\"predictionResidualRms\":" << residualRms << ",\"predictionResidualPeak\":" << residualPeak
                  << ",\"predictionOrder\":" << predictionOrder
                  << ",\"predictionResidualPeakTimeSeconds\":" << (double)residualPeakFrame / in.rate
                  << ",\"predictionResidualThreshold\":" << residualThreshold << ",\"largePredictionResiduals\":" << largeResiduals
                  << ",\"continuityFrames\":" << residualFrames << ",\"shortWindows\":" << shortWindows
                  << ",\"minimumWindowToneAmplitude\":" << (shortWindows ? minimumWindowAmplitude : 0.0)
                  << ",\"minimumWindowStartSeconds\":" << (double)minimumWindowFirst / in.rate
                  << ",\"maximumWindowToneAmplitude\":" << maximumWindowAmplitude << ",\"worstOtherToneDb\":";
        if (own > 1e-7) std::cout << crossDb; else std::cout << "null";
        std::cout << ",\"startupLargePredictionResiduals\":" << startupLargeResiduals
                  << ",\"startupPredictionResidualPeak\":" << startupResidualPeak
                  << ",\"startupPredictionResidualPeakTimeSeconds\":" << (double)startupPeakFrame / in.rate
                  << ",\"pass\":" << (channelPass ? "true" : "false") << '}';
    }
    std::cout << "],\"startupTransient\":" << (startupTransient ? "true" : "false") << ",\"pass\":" << (pass ? "true" : "false") << "}\n";
    return pass;
}


// Experimental VAIO bridge: maps the driver's second ring buffer through the
// custom KS IOCTLs and copies render frames to capture frames in user mode.
struct VaioBridge
{
    HANDLE renderHandle = INVALID_HANDLE_VALUE, captureHandle = INVALID_HANDLE_VALUE;
    unsigned char* renderRing = nullptr;
    unsigned char* captureRing = nullptr;
    bool active = false;

    static std::wstring lower (std::wstring s)
    {
        for (auto& c : s) c = (wchar_t) std::towlower (c);
        return s;
    }

    static int channelFromName (const std::wstring& name, const std::wstring& kind)
    {
        const auto low = lower (name);
        const auto prefix = L"vbmatrix " + lower (kind) + L" ";
        const auto pos = low.find (prefix);
        if (pos == std::wstring::npos) return 0;
        size_t i = pos + prefix.size();
        int value = 0;
        while (i < low.size() && low[i] >= L'0' && low[i] <= L'9') { value = value * 10 + (int)(low[i] - L'0'); ++i; }
        return value;
    }

    static std::wstring findWavePath (const std::wstring& name, bool render)
    {
        const int channel = channelFromName (name, render ? L"In" : L"Out");
        if (channel <= 0) return {};
        const std::wstring needle = L"vbmatrixvaio2022_" + std::wstring (render ? L"in" : L"out")
                                 + std::to_wstring (channel) + L"_wave_";
        static const GUID kAudioClass = { 0x6994ad04, 0x93ef, 0x11d0, { 0xa3, 0xcc, 0x00, 0xa0, 0xc9, 0x22, 0x31, 0x96 } };
        HDEVINFO info = SetupDiGetClassDevsW (&kAudioClass, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
        if (info == INVALID_HANDLE_VALUE) return {};
        std::wstring result;
        for (DWORD index = 0; ; ++index)
        {
            SP_DEVICE_INTERFACE_DATA data {}; data.cbSize = sizeof (data);
            if (! SetupDiEnumDeviceInterfaces (info, nullptr, &kAudioClass, index, &data)) break;
            DWORD needed = 0;
            SetupDiGetDeviceInterfaceDetailW (info, &data, nullptr, 0, &needed, nullptr);
            if (needed == 0) continue;
            std::vector<unsigned char> storage (needed);
            auto* detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*> (storage.data());
            detail->cbSize = sizeof (SP_DEVICE_INTERFACE_DETAIL_DATA_W);
            if (! SetupDiGetDeviceInterfaceDetailW (info, &data, detail, needed, &needed, nullptr)) continue;
            std::wstring path = detail->DevicePath;
            if (lower (path).find (needle) != std::wstring::npos) { result = path; break; }
        }
        SetupDiDestroyDeviceInfoList (info);
        return result;
    }

    static bool ioctl (HANDLE h, DWORD code, const std::vector<unsigned char>& in, std::vector<unsigned char>& out)
    {
        DWORD returned = 0;
        return DeviceIoControl (h, code, const_cast<unsigned char*> (in.data()), (DWORD) in.size(),
                                out.data(), (DWORD) out.size(), &returned, nullptr) != 0;
    }

    bool open (const std::wstring& renderName, const std::wstring& captureName)
    {
        const auto renderPath = findWavePath (renderName, true);
        const auto capturePath = findWavePath (captureName, false);
        if (renderPath.empty() || capturePath.empty()) return false;
        renderHandle = CreateFileW (renderPath.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                    nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        captureHandle = CreateFileW (capturePath.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                     nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (renderHandle == INVALID_HANDLE_VALUE || captureHandle == INVALID_HANDLE_VALUE) return false;
        std::vector<unsigned char> in16 (16, 0), out4 (4, 0);
        *(unsigned int*) in16.data() = 1;
        if (! ioctl (renderHandle, 0x222010, in16, out4) || ! ioctl (captureHandle, 0x222010, in16, out4)) return false;
        auto map = [this] (HANDLE h, unsigned char*& ring, size_t offset) -> bool
        {
            std::vector<unsigned char> mapIn (16, 0), mapOut (64, 0);
            *(unsigned long long*) mapIn.data() = (1ULL << 32) | 0ULL;
            if (! ioctl (h, 0x222054, mapIn, mapOut)) return false;
            ring = reinterpret_cast<unsigned char*> (*(unsigned long long*) (mapOut.data() + offset));
            return ring != nullptr;
        };
        // Buffer 1 is the render ring the engine reads; buffer 2 is the capture
        // ring the engine writes. Both are mapped by IOCTL 0x222054.
        if (! map (renderHandle, renderRing, 0) || ! map (captureHandle, captureRing, 8)) return false;
        active = true;
        return true;
    }

    void pump()
    {
        if (! active || renderRing == nullptr || captureRing == nullptr) return;
        auto* rh = reinterpret_cast<volatile int*> (renderRing);
        auto* ch = reinterpret_cast<volatile int*> (captureRing);
        const int rOff = rh[2], rCh = rh[4], rCap = rh[5];
        const int cOff = ch[2], cCh = ch[4], cCap = ch[5];
        if (rCh <= 0 || rCap <= 0 || cCh <= 0 || cCap <= 0) return;
        int rW = rh[6], rR = rh[7], cW = ch[6], cR = ch[7];
        int avail = rW - rR; if (avail < 0) avail += rCap;
        int used = cW - cR; if (used < 0) used += cCap;
        int space = cCap - used; if (space < 0) space = 0;
        const int n = std::min (avail, space);
        if (n <= 0) return;
        const int channels = std::min (rCh, cCh);
        const float* rData = reinterpret_cast<const float*> (renderRing + rOff);
        float* cData = reinterpret_cast<float*> (captureRing + cOff);
        for (int i = 0; i < n; ++i)
        {
            const int rf = (rR + i) % rCap;
            const int cf = (cW + i) % cCap;
            std::memcpy (cData + (size_t) cf * (size_t) cCh, rData + (size_t) rf * (size_t) rCh,
                         (size_t) channels * sizeof (float));
        }
        rh[7] = (rR + n) % rCap;
        ch[6] = (cW + n) % cCap;
        MemoryBarrier();
    }

    ~VaioBridge()
    {
        if (renderHandle != INVALID_HANDLE_VALUE || captureHandle != INVALID_HANDLE_VALUE)
        {
            std::vector<unsigned char> in16 (16, 0), out4 (4, 0);
            if (renderHandle != INVALID_HANDLE_VALUE) { ioctl (renderHandle, 0x222054, in16, out4); ioctl (renderHandle, 0x222010, in16, out4); }
            if (captureHandle != INVALID_HANDLE_VALUE) { ioctl (captureHandle, 0x222054, in16, out4); ioctl (captureHandle, 0x222010, in16, out4); }
        }
        if (renderHandle != INVALID_HANDLE_VALUE) CloseHandle (renderHandle);
        if (captureHandle != INVALID_HANDLE_VALUE) CloseHandle (captureHandle);
    }
};

bool gVaioBridge = false;

bool verify(const Endpoint& render, const Endpoint& capture, double seconds, bool allowActive,
            double baseFrequency, double frequencyStep, double settleMs)
{
    const auto renderSessions = sessions(render.device.Get());
    const auto captureSessions = sessions(capture.device.Get());
    if (!allowActive && (!renderSessions.known || !captureSessions.known
        || renderSessions.activeOthers || captureSessions.activeOthers))
        throw std::runtime_error("Pair verification refused: another process has an active audio session, or session inventory is unavailable. Close those clients first; --allow-active explicitly overrides this guard");

    Stream output(render.device.Get()), input(capture.device.Get());
    const auto renderRaw = mixFormat(output.client.Get()), captureRaw = mixFormat(input.client.Get());
    const Format out(renderRaw.get()), in(captureRaw.get());
    if (!out.supported || !in.supported) throw std::runtime_error("Unsupported endpoint PCM/float mix format");
    if (out.channels != in.channels) throw std::runtime_error("Pair channel counts differ; all-channel identity test requires equal negotiated mix channel counts");
    VaioBridge bridge;
    if (gVaioBridge && ! bridge.open (render.name, capture.name))
        throw std::runtime_error("VAIO bridge mapping failed (driver IOCTL or KS interface unavailable)");
    // Bound post-capture analysis independently of the audio RAM allowance.
    const size_t analysisFrameLimit = std::min<size_t>((size_t)in.rate * 2,
        120000000ull / ((uint64_t)in.channels * (in.channels + 17)));
    if (analysisFrameLimit < in.rate / 2)
        throw std::runtime_error("Channel/rate combination exceeds 120 million spectral-projection sample guard");
    const size_t maxFrames = (size_t)std::ceil((seconds + 3.0) * in.rate);
    if (maxFrames > maxCaptureBytes / sizeof(float) / in.channels)
        throw std::runtime_error("Capture exceeds documented 256 MiB RAM guard; reduce duration/channels");
    const double spacing = frequencyStep > 0 ? frequencyStep
        : std::floor(std::min(211.0, (std::min(out.rate, in.rate) * 0.4 - baseFrequency) / out.channels));
    if (spacing < 17.0) throw std::runtime_error("Too many channels for separated test tones at these sample rates");
    if (baseFrequency + spacing * (out.channels - 1) + 2 >= std::min(out.rate, in.rate) * 0.5)
        throw std::runtime_error("Selected pair test tones exceed Nyquist limit");
    std::vector<double> frequencies(out.channels);
    for (unsigned c = 0; c < out.channels; ++c) frequencies[c] = baseFrequency + spacing * c;
    std::vector<float> samples(maxFrames * in.channels, 0.0f);
    size_t captured = 0;
    uint64_t discontinuities = 0, timestampErrors = 0, silentFrames = 0, renderStarvations = 0;
    bool overflow = false;
    // Shared mode uses exactly each endpoint's own mix format. Windows/driver
    // performs any cross-endpoint rate conversion; no loopback flag is used.
    check(input.client->Initialize(AUDCLNT_SHAREMODE_SHARED, 0, 1000000, 0, captureRaw.get(), nullptr), "Initialize capture");
    check(output.client->Initialize(AUDCLNT_SHAREMODE_SHARED, 0, 1000000, 0, renderRaw.get(), nullptr), "Initialize render");
    ComPtr<IAudioRenderClient> writer;
    ComPtr<IAudioCaptureClient> reader;
    check(output.client->GetService(IID_PPV_ARGS(&writer)), "Get render client");
    check(input.client->GetService(IID_PPV_ARGS(&reader)), "Get capture client");
    UINT32 bufferFrames = 0;
    check(output.client->GetBufferSize(&bufferFrames), "Get render buffer size");
    BYTE* initial = nullptr;
    check(writer->GetBuffer(bufferFrames, &initial), "Prime render buffer");
    check(writer->ReleaseBuffer(bufferFrames, AUDCLNT_BUFFERFLAGS_SILENT), "Release silent priming buffer");
    uint64_t rendered = bufferFrames;
    const uint64_t toneStart = (uint64_t)std::ceil(0.25 * out.rate) + bufferFrames;
    const uint64_t toneFrames = (uint64_t)std::ceil(seconds * out.rate);
    const uint64_t toneEnd = toneStart + toneFrames;
    const uint64_t totalRender = toneEnd + (uint64_t)std::ceil(0.25 * out.rate);
    const uint64_t fadeFrames = (uint64_t)std::ceil(0.02 * out.rate);
    // Endpoint activation/initialization can take time. Repeat the external
    // session check immediately before starting either stream.
    if (!allowActive)
    {
        const auto renderNow = sessions(render.device.Get()), captureNow = sessions(capture.device.Get());
        if (!renderNow.known || !captureNow.known || renderNow.activeOthers || captureNow.activeOthers)
            throw std::runtime_error("Pair verification refused: endpoint activity changed during initialization");
    }
    input.start(); output.start();
    const auto started = std::chrono::steady_clock::now();
    const auto deadline = started + std::chrono::duration<double>(seconds + 2.0);
    bool wroteTone = false;
    while (std::chrono::steady_clock::now() < deadline)
    {
        bridge.pump();
        UINT32 next = 0;
        check(reader->GetNextPacketSize(&next), "GetNextPacketSize");
        while (next)
        {
            BYTE* data = nullptr; UINT32 frames = 0; DWORD flags = 0;
            check(reader->GetBuffer(&data, &frames, &flags, nullptr, nullptr), "Get capture buffer");
            if ((flags & AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY) && captured > 0) ++discontinuities;
            if (flags & AUDCLNT_BUFFERFLAGS_TIMESTAMP_ERROR) ++timestampErrors;
            if (flags & AUDCLNT_BUFFERFLAGS_SILENT) silentFrames += frames;
            const size_t count = std::min((size_t)frames, maxFrames - captured);
            if (count != frames) overflow = true;
            if (!(flags & AUDCLNT_BUFFERFLAGS_SILENT) && data)
                for (size_t frame = 0; frame < count; ++frame)
                    for (unsigned c = 0; c < in.channels; ++c)
                        samples[(captured + frame) * in.channels + c] = decode(data + frame * in.block + c * in.sampleBytes, in);
            captured += count;
            check(reader->ReleaseBuffer(frames), "Release capture buffer");
            check(reader->GetNextPacketSize(&next), "GetNextPacketSize");
            if (overflow) break;
        }
        if (overflow) break;
        if (rendered < totalRender)
        {
            UINT32 padding = 0;
            check(output.client->GetCurrentPadding(&padding), "GetCurrentPadding");
            if (!padding && wroteTone) ++renderStarvations;
            const UINT32 available = (UINT32)std::min<uint64_t>(bufferFrames - padding, totalRender - rendered);
            if (available)
            {
                BYTE* data = nullptr;
                check(writer->GetBuffer(available, &data), "Get render buffer");
                for (UINT32 frame = 0; frame < available; ++frame)
                {
                    const uint64_t position = rendered + frame;
                    const bool tone = position >= toneStart && position < toneEnd;
                    const double time = tone ? (double)(position - toneStart) / out.rate : 0.0;
                    const double envelope = tone ? std::min({1.0, (double)(position - toneStart) / fadeFrames,
                        (double)(toneEnd - position) / fadeFrames}) : 0.0;
                    for (unsigned c = 0; c < out.channels; ++c)
                        encode(data + frame * out.block + c * out.sampleBytes, out,
                            0.1 * envelope * std::sin(2.0 * pi * frequencies[c] * time));
                    wroteTone |= tone;
                }
                check(writer->ReleaseBuffer(available, 0), "Release render buffer");
                rendered += available;
                bridge.pump();
            }
        }
        else
        {
            UINT32 padding = 0;
            check(output.client->GetCurrentPadding(&padding), "Get final render padding");
            if (!padding && std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count() > seconds + 0.8) break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    output.stop(); input.stop();

    // Locate the transmitted signal, excluding leading/trailing silence and
    // fades. A fixed endpoint latency does not alter channel identity.
    size_t first = captured, last = 0;
    for (size_t frame = 0; frame < captured; ++frame)
        for (unsigned c = 0; c < in.channels; ++c)
            if (std::abs(samples[frame * in.channels + c]) > 0.005f)
            { first = std::min(first, frame); last = std::max(last, frame); }
    const size_t trim = in.rate / 10;
    const size_t detectedFirst = first;
    const bool signalDetected = first < captured && last > first + 2 * trim + in.rate / 2;
    if (signalDetected)
    {
        // Capture can contain nonzero samples left from a previous consumer
        // before this writer's deliberate silent pre-roll. Preserve those
        // startup samples, but do not count the known priming interval as a
        // steady tone window when an explicit settling interval is requested.
        first = std::max(first + trim, (size_t)std::ceil(settleMs * in.rate / 1000.0));
        last -= trim;
    }
    const bool signalFound = signalDetected && last > first && last - first >= in.rate / 2;
    const size_t frames = signalFound ? std::min(last - first, analysisFrameLimit) : 0;
    bool pass = signalFound && !overflow && !discontinuities && !renderStarvations && rendered == totalRender;
    std::cout << "{\"mode\":\"verify-pair\",\"path\":\"render-to-capture\",\"loopback\":false,\"render\":{";
    identity(render); std::cout << ",\"format\":"; out.print();
    std::cout << "},\"capture\":{"; identity(capture); std::cout << ",\"format\":"; in.print();
    std::cout << "},\"secondsRequested\":" << seconds << ",\"capturedFrames\":" << captured
              << ",\"analyzedFrames\":" << frames << ",\"silentFrames\":" << silentFrames
              << ",\"captureDiscontinuities\":" << discontinuities << ",\"timestampErrors\":" << timestampErrors
              << ",\"renderStarvations\":" << renderStarvations << ",\"memoryOverflow\":" << (overflow ? "true" : "false")
              << ",\"continuityStrict\":true,\"settleMs\":" << settleMs
              << ",\"intentionalPrimingSeconds\":" << (double)toneStart / out.rate
              << ",\"signalStartSeconds\":" << (signalDetected ? (double)(detectedFirst + trim) / in.rate : 0.0)
              << ",\"steadyStartSeconds\":" << (signalFound ? (double)first / in.rate : 0.0)
              << ",\"signalEndSeconds\":" << (signalFound ? (double)last / in.rate : 0.0)
              << ",\"allowActive\":" << (allowActive ? "true" : "false") << ",\"channels\":[";
    bool startupTransient = false;
    for (unsigned c = 0; c < in.channels; ++c)
    {
        double energy = 0, peak = 0, own = 0, unwanted = 0, measured = frequencies[c];
        if (frames)
        {
            for (size_t frame = first; frame < first + frames; ++frame)
            {
                const double sample = samples[frame * in.channels + c];
                energy += sample * sample; peak = std::max(peak, std::abs(sample));
            }
            // Bounded frequency search tolerates modest independent-clock drift.
            for (int delta = -8; delta <= 8; ++delta)
            {
                const double hz = frequencies[c] + 0.25 * delta;
                const double value = amplitude(samples, first, frames, in.channels, c, in.rate, hz);
                if (value > own) { own = value; measured = hz; }
            }
            for (unsigned other = 0; other < in.channels; ++other)
                if (other != c)
                    unwanted = std::max(unwanted, amplitude(samples, first, frames, in.channels, c, in.rate, frequencies[other]));
        }
        const double rms = frames ? std::sqrt(energy / frames) : 0.0;
        const double crosstalkDb = 20.0 * std::log10(std::max(1e-9, unwanted) / std::max(1e-9, own));
        double residualPeak = 0.0, residualEnergy = 0.0;
        size_t residualPeakFrame = 0;
        uint64_t largeResiduals = 0;
        const double predictor = 2.0 * std::cos(2.0 * pi * measured / in.rate);
        const auto residualAt = [&](size_t frame) {
            return samples[frame * in.channels + c]
                - predictor * samples[(frame - 1) * in.channels + c] + samples[(frame - 2) * in.channels + c];
        };
        if (signalFound)
            for (size_t frame = first + 2; frame < last; ++frame)
            {
                const double residual = residualAt(frame);
                residualEnergy += residual * residual;
                if (std::abs(residual) > residualPeak) { residualPeak = std::abs(residual); residualPeakFrame = frame; }
                if (std::abs(residual) > 0.002) ++largeResiduals;
            }
        const size_t continuityFrames = signalFound && last > first + 2 ? last - first - 2 : 0;
        double minimumWindowAmplitude = std::numeric_limits<double>::infinity();
        unsigned shortWindows = 0;
        const size_t windowFrames = in.rate / 5;
        if (signalFound)
            for (size_t frame = first; frame + windowFrames <= last; frame += windowFrames)
            {
                minimumWindowAmplitude = std::min(minimumWindowAmplitude,
                    amplitude(samples, frame, windowFrames, in.channels, c, in.rate, measured));
                ++shortWindows;
            }
        const size_t startupFrames = std::min(first, captured);
        double startupEnergy = 0.0, startupPeak = 0.0, startupResidualPeak = 0.0;
        size_t startupResidualPeakFrame = 0;
        uint64_t startupLargeResiduals = 0;
        for (size_t frame = 0; frame < startupFrames; ++frame)
        {
            const double sample = samples[frame * in.channels + c];
            startupEnergy += sample * sample;
            startupPeak = std::max(startupPeak, std::abs(sample));
            if (frame < 2) continue;
            const double residual = std::abs(residualAt(frame));
            if (residual > startupResidualPeak) { startupResidualPeak = residual; startupResidualPeakFrame = frame; }
            if (residual > 0.002) ++startupLargeResiduals;
        }
        double startupMinimumAmplitude = std::numeric_limits<double>::infinity();
        unsigned startupWindows = 0;
        for (size_t frame = 0; frame + windowFrames <= startupFrames; frame += windowFrames)
        {
            startupMinimumAmplitude = std::min(startupMinimumAmplitude,
                amplitude(samples, frame, windowFrames, in.channels, c, in.rate, measured));
            ++startupWindows;
        }
        // Low startup windows may be the deliberately generated priming
        // silence. They are reported and qualify the verdict, never hidden or
        // mislabeled as a steady dropout. Late phase steps still fail below.
        const bool startupLowWindow = startupWindows && startupMinimumAmplitude < 0.08;
        startupTransient |= startupLargeResiduals > 0 || startupLowWindow;
        const bool channelPass = frames && own > 0.08 && rms > 0.05 && peak < 0.99 && crosstalkDb < -35.0
            && largeResiduals == 0 && shortWindows > 0 && minimumWindowAmplitude > 0.08;
        pass &= channelPass;
        if (c) std::cout << ',';
        std::cout << "{\"channel1Based\":" << c + 1 << ",\"expectedHz\":" << frequencies[c] << ",\"measuredHz\":" << measured
                  << ",\"toneAmplitude\":" << own << ",\"rms\":" << rms << ",\"peak\":" << peak
                  << ",\"worstOtherToneDb\":" << crosstalkDb
                  << ",\"predictionResidualRms\":" << (continuityFrames ? std::sqrt(residualEnergy / continuityFrames) : 0.0)
                  << ",\"predictionResidualPeak\":" << residualPeak << ",\"predictionResidualPeakTimeSeconds\":" << (double)residualPeakFrame / in.rate
                  << ",\"largePredictionResiduals\":" << largeResiduals << ",\"continuityFrames\":" << continuityFrames
                  << ",\"minimumWindowToneAmplitude\":" << (shortWindows ? minimumWindowAmplitude : 0.0)
                  << ",\"shortWindows\":" << shortWindows
                  << ",\"startupFrames\":" << startupFrames << ",\"startupRms\":" << (startupFrames ? std::sqrt(startupEnergy / startupFrames) : 0.0)
                  << ",\"startupPeak\":" << startupPeak << ",\"startupLargePredictionResiduals\":" << startupLargeResiduals
                  << ",\"startupPredictionResidualPeak\":" << startupResidualPeak
                  << ",\"startupPredictionResidualPeakTimeSeconds\":" << (double)startupResidualPeakFrame / in.rate
                  << ",\"startupMinimumWindowToneAmplitude\":" << (startupWindows ? startupMinimumAmplitude : 0.0)
                  << ",\"startupShortWindows\":" << startupWindows << ",\"startupLowToneWindow\":" << (startupLowWindow ? "true" : "false")
                  << ",\"pass\":" << (channelPass ? "true" : "false") << '}';
    }
    std::cout << "],\"startupTransient\":" << (startupTransient ? "true" : "false")
              << ",\"status\":" << json(pass ? (startupTransient ? "PASS_WITH_STARTUP_TRANSIENTS" : "PASS") : "FAIL")
              << ",\"steadyPass\":" << (pass ? "true" : "false") << ",\"pass\":" << (pass ? "true" : "false") << "}\n";
    return pass;
}
}

int wmain(int argc, wchar_t** argv)
{
    try
    {
        std::wstring renderName, captureName, endpointName;
        bool list = false, probing = false, verifying = false, observing = false, allowActive = false;
        double seconds = 3.0;
        double baseFrequency = 1000.0, frequencyStep = 40.0, expectedLevel = 0.25;
        double settleMs = 250.0, additionalBaseFrequency = 0.0;
        bool observationOptions = false;
        bool verifyFrequencyOptionsOnly = true, customVerifyFrequencies = false, settleSpecified = false;
        for (int i = 1; i < argc; ++i)
        {
            const std::wstring argument = argv[i];
            const auto value = [&]() -> std::wstring {
                if (++i == argc) throw std::runtime_error("Missing value for " + utf8(argument));
                return argv[i];
            };
            if (argument == L"--list") list = true;
            else if (argument == L"--probe") probing = true;
            else if (argument == L"--verify-pair") verifying = true;
            else if (argument == L"--observe-capture") observing = true;
            else if (argument == L"--render") renderName = value();
            else if (argument == L"--capture") captureName = value();
            else if (argument == L"--endpoint") endpointName = value();
            else if (argument == L"--seconds")
            {
                const auto text = value(); size_t used = 0;
                seconds = std::stod(text, &used);
                if (used != text.size()) throw std::runtime_error("Invalid --seconds");
            }
            else if (argument == L"--base-frequency" || argument == L"--frequency-step" || argument == L"--expect-level"
                     || argument == L"--settle-ms" || argument == L"--additional-base-frequency")
            {
                const auto text = value(); size_t used = 0;
                const double number = std::stod(text, &used);
                if (used != text.size() || !std::isfinite(number)) throw std::runtime_error("Invalid observation option");
                if (argument == L"--base-frequency") baseFrequency = number;
                else if (argument == L"--frequency-step") frequencyStep = number;
                else if (argument == L"--expect-level") expectedLevel = number;
                else if (argument == L"--settle-ms") { settleMs = number; settleSpecified = true; }
                else additionalBaseFrequency = number;
                observationOptions = true;
                if (argument == L"--base-frequency" || argument == L"--frequency-step") customVerifyFrequencies = true;
                else if (argument != L"--settle-ms") verifyFrequencyOptionsOnly = false;
            }
            else if (argument == L"--allow-active") allowActive = true;
            else if (argument == L"--vaio-bridge") gVaioBridge = true;
            else if (argument == L"--help" || argument == L"-h")
            {
                std::cout << "NLMatrixEndpointCheck --list | --probe [--endpoint <exact name or ID>]\n"
                    "NLMatrixEndpointCheck --verify-pair --render <exact name or ID> --capture <exact name or ID> [--seconds 1..30] [--base-frequency Hz --frequency-step Hz] [--settle-ms 1000] [--allow-active] [--vaio-bridge]\n"
                    "NLMatrixEndpointCheck --observe-capture --capture <exact name or ID> [--seconds 1..30] [--base-frequency 1000] [--frequency-step 40] [--expect-level 0.25] [--settle-ms 250] [--additional-base-frequency Hz]\n"
                    "Probe never starts audio. Pair verification writes -20 dBFS channel-specific tones; samples remain in RAM (256 MiB maximum).\n";
                return 0;
            }
            else throw std::runtime_error("Unknown argument: " + utf8(argument));
        }
        if ((int)list + (int)probing + (int)verifying + (int)observing != 1) throw std::runtime_error("Select exactly one mode: --list, --probe, --verify-pair or --observe-capture");
        if (!std::isfinite(seconds) || seconds < 1.0 || seconds > 30.0) throw std::runtime_error("--seconds must be in [1,30]");
        if (verifying && (renderName.empty() || captureName.empty())) throw std::runtime_error("--verify-pair requires explicit --render and --capture");
        if (observing && (captureName.empty() || !renderName.empty())) throw std::runtime_error("--observe-capture requires --capture and does not accept --render");
        if (!verifying && !observing && (allowActive || !renderName.empty() || !captureName.empty())) throw std::runtime_error("Audio endpoint arguments require --verify-pair or --observe-capture");
        if ((verifying || observing) && !endpointName.empty()) throw std::runtime_error("--endpoint applies only to --probe or --list");
        if (!observing && observationOptions && !(verifying && verifyFrequencyOptionsOnly))
            throw std::runtime_error("Level/additional-frequency options require --observe-capture");
        if (baseFrequency < 10.0 || frequencyStep < 17.0 || expectedLevel < 0.0 || expectedLevel > 1.0)
            throw std::runtime_error("Observe frequencies require base >=10 Hz, step >=17 Hz, expected level in [0,1]");
        if (settleMs < 0 || settleMs > 10000 || ((observing || (verifying && settleSpecified)) && settleMs > (seconds - 0.5) * 1000.0)
            || (additionalBaseFrequency != 0 && additionalBaseFrequency < 10))
            throw std::runtime_error("Observe settle time must leave at least 500 ms of capture; additional base must be zero or >=10 Hz");
        ComScope com;
        ComPtr<IMMDeviceEnumerator> enumerator;
        check(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&enumerator)), "Create endpoint enumerator");
        const auto endpoints = enumerate(enumerator.Get());
        std::cout << std::setprecision(9);
        if (verifying)
            return verify(select(endpoints, renderName, eRender), select(endpoints, captureName, eCapture), seconds, allowActive,
                          customVerifyFrequencies ? baseFrequency : 337.0, customVerifyFrequencies ? frequencyStep : 0.0,
                          settleSpecified ? settleMs : 0.0) ? 0 : 2;
        if (observing)
            return observeCapture(select(endpoints, captureName, eCapture), seconds, baseFrequency, frequencyStep, expectedLevel,
                                  allowActive, settleMs, additionalBaseFrequency) ? 0 : 2;
        std::cout << "{\"mode\":" << json(probing ? "probe" : "list") << ",\"audioStarted\":false,\"endpoints\":[";
        bool separator = false;
        for (const auto& endpoint : endpoints)
        {
            if (!endpointName.empty() && _wcsicmp(endpoint.name.c_str(), endpointName.c_str()) != 0
                && _wcsicmp(endpoint.id.c_str(), endpointName.c_str()) != 0) continue;
            if (separator) std::cout << ',';
            separator = true;
            if (probing) probe(endpoint);
            else { std::cout << '{'; identity(endpoint); std::cout << '}'; }
        }
        std::cout << "]}\n";
        return separator || endpointName.empty() ? 0 : 3;
    }
    catch (const std::exception& error)
    {
        std::cout << "{\"pass\":false,\"error\":" << json(error.what()) << "}\n";
        return 1;
    }
}
