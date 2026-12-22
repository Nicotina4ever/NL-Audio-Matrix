#include "vasio_host.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cmath>
#include <iostream>
#include <thread>
#include <vector>
#include <deque>

int main()
{
    VasioHost host;
    std::string error;
    VasioHost::Config config;
    const int channels = [] { const char* value = std::getenv ("VASIO_CHANNELS"); return value != nullptr ? std::max (1, std::atoi (value)) : 8; }();
    config.inputs = channels; config.outputs = channels; config.sampleRate = 48000.0;
    config.bufferSize = 512; config.clients = 4;
    if (const char* rate = std::getenv ("VASIO_RATE")) config.sampleRate = std::atof (rate);
    if (const char* mapping = std::getenv ("VASIO_MAPPING")) config.mappingName = mapping;
    if (const char* clients = std::getenv ("VASIO_CLIENTS")) config.clients = std::atoi (clients);
    if (const char* buffer = std::getenv ("VASIO_BUFFER")) config.bufferSize = std::atoi (buffer);
    if (! host.start (config, error))
    {
        std::cerr << "start failed: " << error << std::endl;
        return 1;
    }
    constexpr int frames = 512;
    constexpr double pi = 3.14159265358979323846;
    std::vector<std::vector<float>> in (channels, std::vector<float> (frames));
    std::vector<std::vector<float>> out (channels, std::vector<float> (frames, 0.0f));
    std::vector<const float*> inPtr ((size_t) channels);
    std::vector<float*> outPtr ((size_t) channels);
    double phase = 0.0;
    const double inc = 2.0 * pi * 1000.0 / config.sampleRate;
    auto next = std::chrono::steady_clock::now();
    std::vector<float> captured;
    captured.reserve (120000);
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
            inPtr[(size_t) ch] = in[(size_t) ch].data();
            outPtr[(size_t) ch] = out[(size_t) ch].data();
        }
        host.processBlock (inPtr.data(), outPtr.data(), channels, frames);
        if (block >= 500 && captured.size() < 96000) captured.insert (captured.end(), out[0].begin(), out[0].end());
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
    {
        const double hz = std::getenv ("VASIO_ANALYZE_HZ") ? std::atof (std::getenv ("VASIO_ANALYZE_HZ")) : 500.0;
        const size_t count = captured.size();
        double re = 0.0, im = 0.0, rms = 0.0;
        for (size_t i = 0; i < count; ++i)
        {
            const double v = captured[captured.size() - count + i];
            const double w = 2.0 * pi * hz * (double) i / config.sampleRate;
            re += v * std::cos (w); im += v * std::sin (w); rms += v * v;
        }
        const double amp = 2.0 * std::sqrt (re * re + im * im) / (double) count;
        std::cout << "analysisHz=" << hz << " amp=" << amp << " rms=" << std::sqrt (rms / (double) count) << " samples=" << count << std::endl;
    }
    host.stop ();
    std::cout << "DONE" << std::endl;
    return 0;
}
