#include "vasio_host.h"

#ifndef NOMINMAX
 #define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cstring>
#include <vector>

namespace
{
constexpr std::uint32_t kMagic = 0xFE25D632u;
constexpr int kHeaderBytes = 0x280;
constexpr int kBuffers = 3;
constexpr int kMaxBlockFrames = 2048;
constexpr int kSlotBytes = 0x98;
constexpr int kSlotBase = 0x20;
constexpr int kSlotOwner = 0x44;
constexpr int kSlotLock = 0x48;
constexpr int kSlotOutIndex = 0x58;
constexpr int kSlotInIndex = 0x5c;
constexpr int kSlotInFlags = 0x68;
constexpr int kSlotOutFlags = 0x74;
constexpr int kChannelStride = kBuffers * kMaxBlockFrames * 4; // 0x6000

std::atomic<int>& asAtomic (unsigned char* base, int offset)
{
    return *reinterpret_cast<std::atomic<int>*> (base + offset);
}

int clampedIndex (unsigned char* slot, int offset)
{
    return std::clamp (asAtomic (slot, offset).load (std::memory_order_acquire), 0, kBuffers - 1);
}
} // namespace

VasioHost::VasioHost() = default;

VasioHost::~VasioHost() { stop(); }

bool VasioHost::start (const Config& config, std::string& error)
{
    stop();
    error.clear();
    if (config.inputs <= 0 || config.outputs <= 0 || config.clients <= 0
        || config.bufferSize <= 0 || config.bufferSize > kMaxBlockFrames
        || config.sampleRate < 8000.0 || config.sampleRate > 384000.0)
    {
        error = "invalid VASIO host configuration";
        return false;
    }
    active = config;
    pushFifo.assign ((size_t) active.clients * kPushFifoBlocks * (size_t) active.inputs,
                     std::vector<float> ((size_t) active.bufferSize, 0.0f));
    pushFifoRead.assign ((size_t) active.clients, 0);
    pushFifoWrite.assign ((size_t) active.clients, 0);
    pushFifoCount.assign ((size_t) active.clients, 0);
    const int inputRegion = active.inputs * kChannelStride;
    const int outputRegion = active.outputs * kChannelStride;
    clientBlockBytes = inputRegion + outputRegion;
    headerBytes = kHeaderBytes;
    const int totalBytes = headerBytes + active.clients * clientBlockBytes;

    fileMapping = CreateFileMappingA (INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0,
                                      (DWORD) totalBytes, active.mappingName.c_str());
    if (fileMapping == nullptr)
    {
        error = "CreateFileMapping failed: " + std::to_string (GetLastError());
        return false;
    }
    if (GetLastError() == ERROR_ALREADY_EXISTS)
    {
        CloseHandle ((HANDLE) fileMapping);
        fileMapping = nullptr;
        error = "VASIO shared memory already owned by another process";
        return false;
    }
    mapping = static_cast<unsigned char*> (MapViewOfFile ((HANDLE) fileMapping, FILE_MAP_ALL_ACCESS,
                                                        0, 0, (SIZE_T) totalBytes));
    if (mapping == nullptr)
    {
        error = "MapViewOfFile failed: " + std::to_string (GetLastError());
        CloseHandle ((HANDLE) fileMapping);
        fileMapping = nullptr;
        return false;
    }
    std::memset (mapping, 0, (size_t) totalBytes);
    auto* h32 = reinterpret_cast<std::int32_t*> (mapping);
    h32[0] = (std::int32_t) kMagic;
    auto* h16 = reinterpret_cast<std::uint16_t*> (mapping + 4);
    h16[0] = (std::uint16_t) active.inputs;
    h16[1] = (std::uint16_t) active.outputs;
    h32[3] = kBuffers;          // +0x0c buffers per channel
    h32[4] = inputRegion;      // +0x10 engine -> ASIO host region
    h32[5] = outputRegion;     // +0x14 ASIO host -> engine region
    h32[6] = (std::int32_t) active.sampleRate; // +0x18
    h32[7] = active.bufferSize;               // +0x1c
    // Publish the slot format before the client opens: the driver's callback
    // thread validates state, rate and buffer on its first block.
    for (int c = 0; c < active.clients; ++c)
    {
        auto* slot = mapping + kSlotBase + c * kSlotBytes;
        asAtomic (slot, 0x64).store (0, std::memory_order_release);
        for (int i = 0; i < kBuffers; ++i)
        {
            asAtomic (slot, 0x80 + i * 4).store ((int) active.sampleRate, std::memory_order_release);
            asAtomic (slot, 0x8c + i * 4).store (active.bufferSize, std::memory_order_release);
        }
    }
    return true;
}

void VasioHost::stop()
{
    if (mapping != nullptr)
    {
        *reinterpret_cast<std::int32_t*> (mapping) = 0;
        UnmapViewOfFile (mapping);
        mapping = nullptr;
    }
    if (fileMapping != nullptr)
    {
        CloseHandle ((HANDLE) fileMapping);
        fileMapping = nullptr;
    }
}

void VasioHost::kick (int frames)
{
    if (mapping == nullptr || frames <= 0) return;
    frames = std::min (frames, active.bufferSize);
    for (int c = 0; c < active.clients; ++c)
    {
        auto* slot = mapping + kSlotBase + c * kSlotBytes;
        if (asAtomic (slot, kSlotOwner).load (std::memory_order_acquire) == 0) continue;
        const int index = clampedIndex (slot, kSlotInIndex);
        auto& flag = asAtomic (slot, kSlotInFlags + index * 4);
        if (flag.load (std::memory_order_acquire) != 0) continue;
        auto* dst = mapping + headerBytes + c * clientBlockBytes + index * kMaxBlockFrames * 4;
        for (int ch = 0; ch < active.inputs; ++ch)
            std::memset (dst + ch * kChannelStride, 0, (size_t) frames * sizeof (float));
        flag.store (1, std::memory_order_release);
    }
}

bool VasioHost::hasBlock() const
{
    if (mapping == nullptr) return false;
    for (int c = 0; c < active.clients; ++c)
    {
        auto* slot = mapping + kSlotBase + c * kSlotBytes;
        if (asAtomic (slot, kSlotOwner).load (std::memory_order_acquire) == 0) continue;
        for (int b = 0; b < kBuffers; ++b)
            if (asAtomic (slot, kSlotOutFlags + b * 4).load (std::memory_order_acquire) == 1) return true;
    }
    return false;
}

int VasioHost::getConnectedClients() const
{
    if (mapping == nullptr) return 0;
    int count = 0;
    for (int c = 0; c < active.clients; ++c)
    {
        auto* slot = mapping + kSlotBase + c * kSlotBytes;
        // The driver's audio thread validates these three values against its
        // own negotiated format before it processes a block; publish ours.
        asAtomic (slot, 0x64).store (0, std::memory_order_release);
        for (int i = 0; i < kBuffers; ++i)
        {
            asAtomic (slot, 0x80 + i * 4).store ((int) active.sampleRate, std::memory_order_release);
            asAtomic (slot, 0x8c + i * 4).store (active.bufferSize, std::memory_order_release);
        }
        if (asAtomic (slot, kSlotOwner).load (std::memory_order_acquire) != 0) ++count;
    }
    return count;
}

void VasioHost::processBlock (const float* const* engineToHost,
                              float* const* hostToEngine,
                              int channels,
                              int frames)
{
    pullFromHost (hostToEngine, channels, frames);
    pushToHost (engineToHost, channels, frames);
}

bool VasioHost::pullBlock (float* const* hostToEngine, int channels, int frames)
{
    if (mapping == nullptr || hostToEngine == nullptr || frames <= 0) return false;
    frames = std::min (frames, active.bufferSize);
    const int inputRegion = active.inputs * kChannelStride;
    bool pulled = false;
    for (int c = 0; c < active.clients; ++c)
    {
        auto* slot = mapping + kSlotBase + c * kSlotBytes;
        asAtomic (slot, 0x64).store (0, std::memory_order_release);
        for (int i = 0; i < kBuffers; ++i)
        {
            asAtomic (slot, 0x80 + i * 4).store ((int) active.sampleRate, std::memory_order_release);
            asAtomic (slot, 0x8c + i * 4).store (active.bufferSize, std::memory_order_release);
        }
        if (asAtomic (slot, kSlotOwner).load (std::memory_order_acquire) == 0) continue;
        // Consume one block in production order, tracked by our own index: the
        // driver sets a flag and then advances its index.
        for (int attempt = 0; attempt < kBuffers && ! pulled; ++attempt)
        {
            const int index = (pullIndices[(size_t) c] + attempt) % kBuffers;
            auto& outFlag = asAtomic (slot, kSlotOutFlags + index * 4);
            if (outFlag.load (std::memory_order_acquire) != 1) continue;
            auto* src = mapping + headerBytes + c * clientBlockBytes + inputRegion
                         + index * kMaxBlockFrames * 4;
            for (int ch = 0; ch < active.outputs && ch < channels; ++ch)
                if (hostToEngine[ch] != nullptr)
                    std::memcpy (hostToEngine[ch], src + ch * kChannelStride,
                                 (size_t) frames * sizeof (float));
            outFlag.store (0, std::memory_order_release);
            pullIndices[(size_t) c] = (index + 1) % kBuffers;
            {
                float peak = 0.0f;
                if (hostToEngine[0] != nullptr)
                    for (int i = 0; i < frames; ++i) peak = std::max (peak, std::abs (hostToEngine[0][i]));
                if (peak < 1.0e-4f) ++pulledZeroBlocks;
            }
            pulled = true;
        }
    }
    if (pulled) ++pulledBlocks; else ++emptyPulls;
    return pulled;
}

void VasioHost::pullFromHost (float* const* hostToEngine, int channels, int frames)
{
    if (! pullBlock (hostToEngine, channels, frames))
        for (int ch = 0; ch < channels; ++ch)
            if (hostToEngine != nullptr && hostToEngine[ch] != nullptr)
                std::memset (hostToEngine[ch], 0, (size_t) frames * sizeof (float));
}

void VasioHost::pushToHost (const float* const* engineToHost, int channels, int frames)
{
    if (mapping == nullptr || engineToHost == nullptr || frames <= 0) return;
    frames = std::min (frames, active.bufferSize);
    for (int c = 0; c < active.clients; ++c)
    {
        auto* slot = mapping + kSlotBase + c * kSlotBytes;
        if (asAtomic (slot, kSlotOwner).load (std::memory_order_acquire) == 0) continue;
        // Keep a queue of graph blocks and fill the shared buffers in the
        // driver's read order, starting at its input read index. Filling 0..2
        // regardless of that index rotates the blocks and destroys coherence.
        if (pushFifoCount[(size_t) c] < kPushFifoBlocks)
        {
            const int write = pushFifoWrite[(size_t) c];
            for (int ch = 0; ch < active.inputs && ch < channels; ++ch)
            {
                auto& target = pushFifo[(((size_t) c * kPushFifoBlocks + (size_t) write)
                                         * (size_t) active.inputs) + (size_t) ch];
                if (engineToHost[ch] != nullptr)
                    std::memcpy (target.data(), engineToHost[ch],
                                 (size_t) frames * sizeof (float));
                else
                    std::memset (target.data(), 0, (size_t) frames * sizeof (float));
            }
            pushFifoWrite[(size_t) c] = (write + 1) % kPushFifoBlocks;
            ++pushFifoCount[(size_t) c];
        }
        else
        {
            ++pushSkips;
        }
        const int startIndex = clampedIndex (slot, kSlotInIndex);
        for (int offset = 0; offset < kBuffers; ++offset)
        {
            const int buffer = (startIndex + offset) % kBuffers;
            auto& inFlag = asAtomic (slot, kSlotInFlags + buffer * 4);
            if (inFlag.load (std::memory_order_acquire) != 0) continue;
            if (pushFifoCount[(size_t) c] == 0) break;
            const int read = pushFifoRead[(size_t) c];
            auto* dst = mapping + headerBytes + c * clientBlockBytes
                         + buffer * kMaxBlockFrames * 4;
            for (int ch = 0; ch < active.inputs; ++ch)
            {
                const auto& source = pushFifo[(((size_t) c * kPushFifoBlocks + (size_t) read)
                                               * (size_t) active.inputs) + (size_t) ch];
                std::memcpy (dst + ch * kChannelStride, source.data(),
                             (size_t) frames * sizeof (float));
            }
            inFlag.store (1, std::memory_order_release);
            pushFifoRead[(size_t) c] = (read + 1) % kPushFifoBlocks;
            --pushFifoCount[(size_t) c];
            ++pushedBlocks;
        }
    }
}
