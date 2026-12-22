#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_events/juce_events.h>
#include <atomic>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <cstring>
#include <cstdlib>
#if defined (_WIN32)
 #include <windows.h>
#endif

// Diagnostic ASIO host used to map the VASIO shared-memory ABI.  It opens one
// named ASIO driver and prints every capability and error the driver reports;
// it does not touch the NL router or any Windows endpoint.

// Read VASIO's private globals from the loaded DLL (same process) to see why
// the driver refuses to start.  Offsets are from the REA analysis of
// vbmatrix_vasio8_driver64.dll (image base 0x180000000).
static void dumpVasioGlobals()
{
   #if JUCE_WINDOWS
    auto* module = GetModuleHandleA ("vbmatrix_vasio8_driver64.dll");
    if (module == nullptr) { std::cout << "vasio module: not loaded" << std::endl; return; }
    auto* base = reinterpret_cast<unsigned char*> (module);
    auto readInt = [base] (int offset) { int value = 0; std::memcpy (&value, base + offset, sizeof (value)); return value; };
    auto readPtr = [base] (int offset) { std::uintptr_t value = 0; std::memcpy (&value, base + offset, sizeof (value)); return value; };
    std::cout << "vasio module base=" << (void*) base << std::endl;
    std::cout << "g_state=" << readInt (0x1b158) << " g_mapping=" << (void*) readPtr (0x1b168)
              << " g_in=" << readInt (0x1b178) << " g_out=" << readInt (0x1b17c)
              << " g_clients=" << readInt (0x1b184) << std::endl;
    std::cout << "g_rate=" << readInt (0x1b1a8) << " g_buffer=" << readInt (0x1b1ac)
              << " g_state2=" << readInt (0x1b1b0) << std::endl;
    auto* mapping = reinterpret_cast<unsigned char*> (readPtr (0x1b168));
    if (mapping != nullptr)
    {
        auto mapInt = [mapping] (int offset) { int value = 0; std::memcpy (&value, mapping + offset, sizeof (value)); return value; };
        std::cout << "map magic=0x" << std::hex << mapInt (0) << std::dec
                  << " chans=0x" << std::hex << mapInt (4) << std::dec
                  << " rate=" << mapInt (0x18) << " buffer=" << mapInt (0x1c) << std::endl;
        for (int slot = 0; slot < 4; ++slot)
        {
            const int s = 0x20 + slot * 0x98;
            std::cout << "slot" << slot << " owner=" << mapInt (s + 0x44)
                      << " lock=" << mapInt (s + 0x48)
                      << " idx=" << mapInt (s + 0x58) << "/" << mapInt (s + 0x5c)
                      << " state=" << mapInt (s + 0x64)
                      << " rate=" << mapInt (s + 0x80)
                      << " buffer=" << mapInt (s + 0x8c) << std::endl;
        }
    }
   #endif
}

struct ProbeCallback final : juce::AudioIODeviceCallback
{
    std::atomic<int> callbacks { 0 };
    std::atomic<double> inputRms { 0.0 };
    std::atomic<double> loopRms { 0.0 };
    double toneHz = 500.0;
    double phase = 0.0;
    double tonePhases[8] {};

    void audioDeviceIOCallbackWithContext (const float* const* inputChannelData,
                                           int numInputChannels,
                                           float* const* outputChannelData,
                                           int numOutputChannels,
                                           int numSamples,
                                           const juce::AudioIODeviceCallbackContext&) override
    {
        callbacks.fetch_add (1);
        if (numInputChannels > 0 && inputChannelData[0] != nullptr && numSamples > 0)
        {
            double sum = 0.0;
            for (int i = 0; i < numSamples; ++i)
            {
                const auto value = (double) inputChannelData[0][i];
                sum += value * value;
            }
            inputRms.store (std::sqrt (sum / numSamples));
        }
        const bool echo = std::getenv ("PROBE_ECHO") != nullptr;
        for (int ch = 0; ch < numOutputChannels; ++ch)
            if (outputChannelData[ch] != nullptr)
            {
                if (echo && ch < numInputChannels && inputChannelData[ch] != nullptr)
                    std::copy (inputChannelData[ch], inputChannelData[ch] + numSamples, outputChannelData[ch]);
                else
                    std::fill (outputChannelData[ch], outputChannelData[ch] + numSamples, 0.0f);
            }
        if (! echo && numOutputChannels > 0)
        {
            for (int ch = 0; ch < numOutputChannels && ch < 8; ++ch)
            {
                if (outputChannelData[ch] == nullptr) continue;
                const double hz = toneHz + 40.0 * (double) ch;
                for (int i = 0; i < numSamples; ++i)
                {
                    outputChannelData[ch][i] = (float) (0.1 * std::sin (tonePhases[ch]));
                    tonePhases[ch] += 2.0 * 3.14159265358979323846 * hz / 48000.0;
                }
            }
        }
        if (numInputChannels > 1 && inputChannelData[1] != nullptr && numSamples > 0)
        {
            double sum = 0.0;
            for (int i = 0; i < numSamples; ++i)
            {
                const auto value = (double) inputChannelData[1][i];
                sum += value * value;
            }
            loopRms.store (std::sqrt (sum / numSamples));
        }
    }
    void audioDeviceAboutToStart (juce::AudioIODevice*) override {}
    void audioDeviceStopped() override {}
};
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    const juce::String driver = argc > 1 ? juce::String (argv[1]) : juce::String ("VB-Matrix VASIO-8");
    auto type = std::unique_ptr<juce::AudioIODeviceType> (juce::AudioIODeviceType::createAudioIODeviceType_ASIO());
    if (type == nullptr) { std::cout << "ASIO type unavailable" << std::endl; return 2; }
    type->scanForDevices();
    std::cout << "devices:" << std::endl;
    for (auto& name : type->getDeviceNames()) std::cout << "  " << name << std::endl;
    std::unique_ptr<juce::AudioIODevice> device (type->createDevice (driver, driver));
    if (device == nullptr) { std::cout << "cannot create device " << driver << std::endl; return 3; }
    std::cout << "driver: " << device->getName() << std::endl;
    std::cout << "inputs:";
    for (auto& name : device->getInputChannelNames()) std::cout << " [" << name << "]";
    std::cout << std::endl << "outputs:";
    for (auto& name : device->getOutputChannelNames()) std::cout << " [" << name << "]";
    std::cout << std::endl << "rates:";
    for (auto rate : device->getAvailableSampleRates()) std::cout << " " << rate;
    std::cout << std::endl << "buffers:";
    for (auto size : device->getAvailableBufferSizes()) std::cout << " " << size;
    std::cout << std::endl << "current rate=" << device->getCurrentSampleRate()
              << " buffer=" << device->getCurrentBufferSizeSamples() << std::endl;
    juce::BigInteger inMask, outMask;
    inMask.setRange (0, device->getInputChannelNames().size(), true);
    outMask.setRange (0, device->getOutputChannelNames().size(), true);
    const double requestedRate = argc > 2 ? juce::String (argv[2]).getDoubleValue() : 48000.0;
    const int requestedBuffer = argc > 3 ? juce::String (argv[3]).getIntValue() : 512;
    const auto error = device->open (inMask, outMask, requestedRate, requestedBuffer);
    std::cout << "open error: " << (error.isEmpty() ? juce::String ("(none)") : error) << std::endl;
    dumpVasioGlobals();
    std::cout << "opened=" << device->isOpen() << " rate=" << device->getCurrentSampleRate()
              << " buffer=" << device->getCurrentBufferSizeSamples()
              << " activeIns=" << device->getActiveInputChannels().countNumberOfSetBits()
              << " activeOuts=" << device->getActiveOutputChannels().countNumberOfSetBits() << std::endl;
    if (device->isOpen())
    {
        ProbeCallback callback;
        if (argc > 5) callback.toneHz = juce::String (argv[5]).getDoubleValue();
        device->start (&callback);
        const int runSeconds = argc > 4 ? juce::jmax (1, juce::String (argv[4]).getIntValue()) : 2;
        juce::Thread::sleep (runSeconds * 1000);
        device->stop();
        std::cout << "callbacks=" << callback.callbacks.load()
                  << " inputRms=" << callback.inputRms.load()
                  << " loopRms=" << callback.loopRms.load() << std::endl;
    }
    device->close();
    return 0;
}
