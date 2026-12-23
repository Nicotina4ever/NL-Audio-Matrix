#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

// Server side of the VB-Audio VASIO shared-memory interface, reconstructed
// from the shipped driver with REA/Ghidra.  The VASIO COM driver opens the
// named file mapping below; this class creates it and exchanges audio through
// the driver's triple-buffered per-client regions, so NL Matrix can use the
// VB-Matrix drivers without the VB-Matrix engine process.
class VasioHost
{
public:
    struct Config
    {
        int inputs = 8;
        int outputs = 8;
        double sampleRate = 48000.0;
        int bufferSize = 512;
        int clients = 4;
        std::string mappingName = "VBVASIOClientV2{33E151FF-AA05-4f03-8285-9444FB933638}";
    };

    VasioHost();
    ~VasioHost();

    VasioHost (const VasioHost&) = delete;
    VasioHost& operator= (const VasioHost&) = delete;

    bool start (const Config& config, std::string& error);
    void stop();
    bool isRunning() const { return mapping != nullptr; }
    bool hasBlock() const;
    void kick (int frames);
    std::uint64_t getPulledBlocks() const { return pulledBlocks.load(); }
    std::uint64_t getEmptyPulls() const { return emptyPulls.load(); }
    std::uint64_t getPushedBlocks() const { return pushedBlocks.load(); }
    std::uint64_t getPulledZeroBlocks() const { return pulledZeroBlocks.load(); }
    std::uint64_t getPushSkips() const { return pushSkips.load(); }

    // Called from the router graph thread (or a paced test thread).
    // engineToHost: audio the ASIO host captures; hostToEngine: audio the
    // ASIO host renders.  Both are float, frames <= bufferSize.
    void processBlock (const float* const* engineToHost,
                       float* const* hostToEngine,
                       int channels,
                       int frames);
    // Split halves for a router that pulls at the start of its graph block and
    // pushes at the end.  channels is the number of entries in the array.
    bool pullBlock (float* const* hostToEngine, int channels, int frames);
    void pullFromHost (float* const* hostToEngine, int channels, int frames);
    void pushToHost (const float* const* engineToHost, int channels, int frames);

    const Config& getConfig() const { return active; }
    int getConnectedClients() const;

private:
    struct Slot;
    unsigned char* mapping = nullptr;
    void* fileMapping = nullptr;
    Config active;
    int clientBlockBytes = 0;
    std::array<int, 16> pullIndices {};
    static constexpr int kPushFifoBlocks = 8;
    std::atomic<std::uint64_t> pulledBlocks { 0 }, emptyPulls { 0 }, pushedBlocks { 0 }, pushSkips { 0 }, pulledZeroBlocks { 0 };
    std::vector<std::vector<float>> pushFifo;
    std::vector<int> pushFifoRead, pushFifoWrite, pushFifoCount;
    int headerBytes = 0;
};