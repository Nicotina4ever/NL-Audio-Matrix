#pragma once

// Direct user-mode bridge to the VB-Audio Matrix VAIO driver. The driver
// exposes the per-channel render/capture ring buffers through custom KS
// IOCTLs; this class maps them and exchanges float frames without the
// VB-Matrix engine or GUI.
class VaioBridge
{
public:
    VaioBridge() = default;
    ~VaioBridge();
    VaioBridge (const VaioBridge&) = delete;
    VaioBridge& operator= (const VaioBridge&) = delete;

    bool openInput (int channel);   // VBMatrix In N: render ring, buffer 1
    bool openOutput (int channel);  // VBMatrix Out N: capture ring, buffer 2
    void close();
    bool isOpen() const { return handle != nullptr && ring != nullptr; }
    int getChannels() const;
    int getCapacity() const;
    int read (float* const* destination, int destinationChannels, int frames);
    int write (const float* const* source, int sourceChannels, int frames);

private:
    bool open (int channel, bool input);
    void enableMode();
    void* handle = nullptr;
    unsigned char* ring = nullptr;
    bool inputSide = false;
};
