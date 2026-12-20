#pragma once

#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <functiondiscoverykeys_devpkey.h>
#include <wrl/client.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace nlmatrix
{
// Worker-owned shared-mode renderer. The Windows client queue has its own
// explicit latency budget; a graph ring alone cannot protect a 10ms client
// queue from a late worker. COM, polling and conversion stay outside graph DSP.
class WasapiRenderOutput
{
public:
    ~WasapiRenderOutput() { if (client != nullptr) client->Stop(); }

    juce::String open (const juce::String& selector, int requiredChannels,
                       int targetMs, int chunkMs)
    {
        using Microsoft::WRL::ComPtr;
        ComPtr<IMMDeviceEnumerator> enumerator;
        HRESULT hr = CoCreateInstance (__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                       IID_PPV_ARGS (&enumerator));
        if (FAILED(hr)) return failure ("enumerator", hr);
        ComPtr<IMMDeviceCollection> devices;
        hr = enumerator->EnumAudioEndpoints (eRender, DEVICE_STATE_ACTIVE, &devices);
        if (FAILED(hr)) return failure ("enumerate render", hr);
        UINT count = 0;
        if (FAILED(hr = devices->GetCount (&count))) return failure ("device count", hr);
        ComPtr<IMMDevice> selected, partial;
        int exactMatches = 0, partialMatches = 0;
        for (UINT i = 0; i < count; ++i)
        {
            ComPtr<IMMDevice> device;
            if (FAILED(devices->Item (i, &device))) continue;
            LPWSTR rawId = nullptr;
            if (FAILED(device->GetId (&rawId))) continue;
            const juce::String id (rawId);
            CoTaskMemFree (rawId);
            ComPtr<IPropertyStore> properties;
            PROPVARIANT value; PropVariantInit (&value);
            juce::String name;
            if (SUCCEEDED(device->OpenPropertyStore (STGM_READ, &properties))
                && SUCCEEDED(properties->GetValue (PKEY_Device_FriendlyName, &value))
                && value.vt == VT_LPWSTR) name = juce::String (value.pwszVal);
            PropVariantClear (&value);
            if (selector == id || selector == name) { selected = device; ++exactMatches; }
            else if (selector.isNotEmpty() && name.containsIgnoreCase (selector)) { partial = device; ++partialMatches; }
        }
        if (exactMatches > 1 || (exactMatches == 0 && partialMatches > 1)) return "Ambiguous render endpoint";
        if (exactMatches == 0) selected = partial;
        if (selected == nullptr) return "Render endpoint not found";
        if (FAILED(hr = selected->Activate (__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void**)client.GetAddressOf())))
            return failure ("activate", hr);
        WAVEFORMATEX* raw = nullptr;
        if (FAILED(hr = client->GetMixFormat (&raw))) return failure ("mix format", hr);
        const auto release = juce::ScopeGuard ([&] { CoTaskMemFree (raw); });
        channels = raw->nChannels; rate = raw->nSamplesPerSec;
        bits = raw->wBitsPerSample; validBits = bits; blockAlign = raw->nBlockAlign;
        bool pcm = raw->wFormatTag == WAVE_FORMAT_PCM;
        floating = raw->wFormatTag == WAVE_FORMAT_IEEE_FLOAT;
        if (raw->wFormatTag == WAVE_FORMAT_EXTENSIBLE && raw->cbSize >= 22)
        {
            const auto* extended = reinterpret_cast<const WAVEFORMATEXTENSIBLE*> (raw);
            const GUID floatType = {3,0,0x0010,{0x80,0,0,0xaa,0,0x38,0x9b,0x71}};
            const GUID pcmType = {1,0,0x0010,{0x80,0,0,0xaa,0,0x38,0x9b,0x71}};
            floating = IsEqualGUID (extended->SubFormat, floatType);
            pcm = IsEqualGUID (extended->SubFormat, pcmType);
            validBits = extended->Samples.wValidBitsPerSample;
        }
        if (channels < requiredChannels || channels <= 0 || rate <= 0
            || (floating ? bits != 32 : (!pcm || (bits != 16 && bits != 24 && bits != 32)))
            || validBits <= 0 || validBits > bits || blockAlign != channels * (bits / 8))
            return "Incompatible render channel layout or mix format";
        graphChannels = requiredChannels;
        const REFERENCE_TIME duration = (REFERENCE_TIME) std::max (1, targetMs) * 10000;
        hr = client->Initialize (AUDCLNT_SHAREMODE_SHARED, 0, duration, 0, raw, nullptr);
        if (FAILED(hr)) return failure ("initialize", hr);
        if (FAILED(hr = client->GetBufferSize (&bufferFrames))) return failure ("buffer size", hr);
        if (FAILED(hr = client->GetService (IID_PPV_ARGS (&writer)))) return failure ("render service", hr);
        chunkFrames = std::clamp ((int) std::ceil (rate * std::max (1, chunkMs) / 1000.0), 1, 2048);
        planar.assign ((size_t) graphChannels, std::vector<float> ((size_t) chunkFrames, 0.0f));
        pointers.resize ((size_t) graphChannels);
        for (int ch = 0; ch < graphChannels; ++ch) pointers[(size_t) ch] = planar[(size_t) ch].data();
        BYTE* initial = nullptr;
        if (FAILED(hr = writer->GetBuffer (bufferFrames, &initial))) return failure ("prime buffer", hr);
        if (FAILED(hr = writer->ReleaseBuffer (bufferFrames, AUDCLNT_BUFFERFLAGS_SILENT))) return failure ("prime release", hr);
        return {};
    }

    juce::String start()
    {
        const auto hr = client->Start();
        return SUCCEEDED(hr) ? juce::String() : failure ("start", hr);
    }

    template<class Callback>
    HRESULT pump (Callback& callback, bool& emptyQueue)
    {
        UINT32 padding = 0;
        auto hr = client->GetCurrentPadding (&padding);
        if (FAILED(hr)) return hr;
        emptyQueue = padding == 0;
        UINT32 free = bufferFrames - std::min (padding, bufferFrames);
        while (free > 0)
        {
            const UINT32 n = std::min (free, (UINT32) chunkFrames);
            BYTE* output = nullptr;
            if (FAILED(hr = writer->GetBuffer (n, &output))) return hr;
            callback.audioDeviceIOCallbackWithContext (nullptr, 0, pointers.data(), graphChannels, (int)n, {});
            for (UINT32 frame = 0; frame < n; ++frame)
                for (int ch = 0; ch < channels; ++ch)
                {
                    BYTE* dest = output + frame * blockAlign + ch * (bits / 8);
                    const float sample = ch < graphChannels ? planar[(size_t)ch][frame] : 0.0f;
                    if (floating) std::memcpy (dest, &sample, sizeof (sample));
                    else
                    {
                        const double bounded = std::clamp ((double)sample, -1.0, std::nextafter (1.0, 0.0));
                        int64_t value = (int64_t) std::llround (bounded * (double) (int64_t(1) << (validBits - 1)));
                        value = std::clamp (value, -(int64_t(1) << (validBits - 1)), (int64_t(1) << (validBits - 1)) - 1);
                        const uint32_t encoded = (uint32_t)value << (bits - validBits);
                        for (int byte = 0; byte < bits/8; ++byte) dest[byte] = (BYTE) (encoded >> (byte * 8));
                    }
                }
            if (FAILED(hr = writer->ReleaseBuffer (n, 0))) return hr;
            free -= n;
        }
        return S_OK;
    }

    double sampleRate() const { return rate; }
    int blockSize() const { return chunkFrames; }
    double queueMs() const { return rate > 0 ? bufferFrames * 1000.0 / rate : 0.0; }
private:
    static juce::String failure (const char* operation, HRESULT hr)
    { return juce::String (operation) + ": 0x" + juce::String::toHexString ((int)hr); }
    Microsoft::WRL::ComPtr<IAudioClient> client;
    Microsoft::WRL::ComPtr<IAudioRenderClient> writer;
    int channels = 0, graphChannels = 0, bits = 0, validBits = 0, blockAlign = 0, chunkFrames = 0;
    double rate = 0;
    UINT32 bufferFrames = 0;
    bool floating = false;
    std::vector<std::vector<float>> planar;
    std::vector<float*> pointers;
};
}
