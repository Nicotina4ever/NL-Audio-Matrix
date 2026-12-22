#include "vasio_host.h"

#include <chrono>
#include <cstdlib>
#include <cmath>
#include <iostream>
#include <thread>
#include <vector>

int main()
{
    VasioHost host;
    std::string error;
    VasioHost::Config config;
    config.inputs = 8; config.outputs = 8; config.sampleRate = 48000.0;
    config.bufferSize = 512; config.clients = 4;
    if (const char* rate = std::getenv ("VASIO_RATE")) config.sampleRate = std::atof (rate);
    if (const char* buffer = std::getenv ("VASIO_BUFFER")) config.bufferSize = std::atoi (buffer);
    if (! host.start (config, error))
    {
        std::cerr << "start failed: " << error << std::endl;
        return 1;
    }
    constexpr int frames = 512;
    constexpr int channels = 8;
    constexpr double pi = 3.14159265358979323846;
    std::vector<std::vector<float>> in (channels, std::vector<float> (frames));
    std::vector<std::vector<float>> out (channels, std::vector<float> (frames, 0.0f));
    const float* inPtr[channels];
    float* outPtr[channels];
    double phase = 0.0;
    const double inc = 2.0 * pi * 1000.0 / config.sampleRate;
    auto next = std::chrono::steady_clock::now();
    for (int block = 0; block < 1400; ++block)
    {
        for (int i = 0; i < frames; ++i)
        {
            const auto sample = (float) (0.25 * std::sin (phase));
            phase += inc;
            for (int ch = 0; ch < channels; ++ch) in[(size_t) ch][(size_t) i] = sample;
        }
        for (int ch = 0; ch < channels; ++ch)
        {
            inPtr[ch] = in[(size_t) ch].data();
            outPtr[ch] = out[(size_t) ch].data();
        }
        host.processBlock (inPtr, outPtr, channels, frames);
        if (block % 100 == 0)
        {
            double rms = 0.0;
            for (auto value : out[0]) rms += (double) value * value;
            rms = std::sqrt (rms / frames);
            std::cout << "block " << block << " clients=" << host.getConnectedClients ()
                      << " outRms=" << rms << std::endl;
        }
        next += std::chrono::microseconds (10667);
        std::this_thread::sleep_until (next);
    }
    host.stop ();
    std::cout << "DONE" << std::endl;
    return 0;
}
