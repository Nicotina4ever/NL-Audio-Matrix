#include "vaio_bridge.h"

#ifndef NOMINMAX
 #define NOMINMAX
#endif
#include <windows.h>
#include <setupapi.h>
#include <algorithm>
#include <cstring>
#include <cwctype>
#include <string>
#include <vector>
#pragma comment(lib, "setupapi.lib")

namespace
{
constexpr DWORD kIoctlMode = 0x222010;
constexpr DWORD kIoctlMap = 0x222054;

std::wstring lower (std::wstring value)
{
    for (auto& c : value) c = (wchar_t) std::towlower (c);
    return value;
}

std::wstring findWavePath (int channel, bool input)
{
    const std::wstring needle = L"vbmatrixvaio2022_" + std::wstring (input ? L"in" : L"out")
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

bool ioctl (HANDLE handle, DWORD code, std::vector<unsigned char>& in, std::vector<unsigned char>& out)
{
    DWORD returned = 0;
    return DeviceIoControl (handle, code, in.data(), (DWORD) in.size(),
                            out.data(), (DWORD) out.size(), &returned, nullptr) != 0;
}
} // namespace

VaioBridge::~VaioBridge() { close(); }

bool VaioBridge::open (int channel, bool input)
{
    close();
    if (channel < 1 || channel > 8) return false;
    const std::wstring path = findWavePath (channel, input);
    if (path.empty()) return false;
    HANDLE h = CreateFileW (path.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                            nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    std::vector<unsigned char> in16 (16, 0), out4 (4, 0);
    *(unsigned int*) in16.data() = 1;
    if (! ioctl (h, kIoctlMode, in16, out4))
    {
        CloseHandle (h);
        return false;
    }
    std::vector<unsigned char> mapIn (16, 0), mapOut (64, 0);
    *(unsigned long long*) mapIn.data() = (1ULL << 32) | 0ULL;
    if (! ioctl (h, kIoctlMap, mapIn, mapOut))
    {
        std::vector<unsigned char> off (16, 0);
        ioctl (h, kIoctlMode, off, out4);
        CloseHandle (h);
        return false;
    }
    // IOCTL 0x222054 returns [buffer1, buffer2, mdl1, mdl2]. The engine reads
    // the render ring from buffer 1 and writes the capture ring to buffer 2.
    const size_t offset = input ? 0 : 8;
    unsigned char* mapped = reinterpret_cast<unsigned char*> (*(unsigned long long*) (mapOut.data() + offset));
    if (mapped == nullptr)
    {
        std::vector<unsigned char> off (16, 0);
        ioctl (h, kIoctlMap, off, out4);
        ioctl (h, kIoctlMode, off, out4);
        CloseHandle (h);
        return false;
    }
    handle = h;
    ring = mapped;
    inputSide = input;
    return true;
}

bool VaioBridge::openInput (int channel) { return open (channel, true); }
bool VaioBridge::openOutput (int channel) { return open (channel, false); }

void VaioBridge::close()
{
    if (handle != nullptr)
    {
        HANDLE h = static_cast<HANDLE> (handle);
        std::vector<unsigned char> off (16, 0), out64 (64, 0), out4 (4, 0);
        ioctl (h, kIoctlMap, off, out64);
        ioctl (h, kIoctlMode, off, out4);
        CloseHandle (h);
    }
    handle = nullptr;
    ring = nullptr;
}

void VaioBridge::enableMode()
{
    if (handle == nullptr) return;
    std::vector<unsigned char> in16 (16, 0), out4 (4, 0);
    *(unsigned int*) in16.data() = 1;
    ioctl (static_cast<HANDLE> (handle), kIoctlMode, in16, out4);
}

int VaioBridge::getChannels() const
{
    if (ring == nullptr) return 0;
    return reinterpret_cast<volatile int*> (ring)[4];
}

int VaioBridge::getCapacity() const
{
    if (ring == nullptr) return 0;
    return reinterpret_cast<volatile int*> (ring)[5];
}

int VaioBridge::read (float* const* destination, int destinationChannels, int frames)
{
    if (ring == nullptr || destination == nullptr || frames <= 0) return 0;
    enableMode();
    auto* h = reinterpret_cast<volatile int*> (ring);
    const int dataOffset = h[2], ringChannels = h[4], capacity = h[5];
    int writeIndex = h[6], readIndex = h[7];
    if (ringChannels <= 0 || capacity <= 0) return 0;
    int available = writeIndex - readIndex;
    if (available < 0) available += capacity;
    const int count = std::min (frames, available);
    const float* data = reinterpret_cast<const float*> (ring + dataOffset);
    for (int i = 0; i < count; ++i)
    {
        const int frame = (readIndex + i) % capacity;
        for (int ch = 0; ch < destinationChannels; ++ch)
            if (destination[ch] != nullptr)
                destination[ch][i] = ch < ringChannels ? data[(size_t) frame * ringChannels + ch] : 0.0f;
    }
    for (int ch = 0; ch < destinationChannels; ++ch)
        if (destination[ch] != nullptr)
            std::fill (destination[ch] + count, destination[ch] + frames, 0.0f);
    h[7] = (readIndex + count) % capacity;
    MemoryBarrier();
    return count;
}

int VaioBridge::write (const float* const* source, int sourceChannels, int frames)
{
    if (ring == nullptr || source == nullptr || frames <= 0) return 0;
    enableMode();
    auto* h = reinterpret_cast<volatile int*> (ring);
    const int dataOffset = h[2], ringChannels = h[4], capacity = h[5];
    int writeIndex = h[6], readIndex = h[7];
    if (ringChannels <= 0 || capacity <= 0) return 0;
    int used = writeIndex - readIndex;
    if (used < 0) used += capacity;
    const int space = capacity - used;
    const int count = std::min (frames, space);
    float* data = reinterpret_cast<float*> (ring + dataOffset);
    for (int i = 0; i < count; ++i)
    {
        const int frame = (writeIndex + i) % capacity;
        for (int ch = 0; ch < ringChannels; ++ch)
            data[(size_t) frame * ringChannels + ch] = ch < sourceChannels && source[ch] != nullptr ? source[ch][i] : 0.0f;
    }
    h[6] = (writeIndex + count) % capacity;
    MemoryBarrier();
    return count;
}
