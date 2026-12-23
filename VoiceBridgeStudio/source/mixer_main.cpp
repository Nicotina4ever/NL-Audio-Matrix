/*
    NL Audio Mixer - lightweight Windows mixer built on the NL Audio Matrix
    router engine.  The GUI owns a small, user-facing project model, writes the
    engine config and controls the existing router process.  It never opens an
    audio device itself, so ASIO/WASAPI ownership stays with the engine.
*/

#include <juce_gui_extra/juce_gui_extra.h>
#include <juce_data_structures/juce_data_structures.h>

#include <cmath>
#include <algorithm>
#include <array>
#include <map>
#include <memory>
#include <vector>
#include <windows.h>
#include <tlhelp32.h>

namespace nlmixer
{

//==============================================================================
static constexpr const char* kAppName = "NL Audio Mixer";
static constexpr const char* kAppVersion = "0.2.0";
static constexpr int kMaxNlEndpoints = 8;
static juce::File dataDirectoryOverride;

static juce::File appDataDirectory()
{
    if (dataDirectoryOverride != juce::File())
    {
        dataDirectoryOverride.createDirectory();
        return dataDirectoryOverride;
    }
    auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile ("NL Audio Mixer");
    dir.createDirectory();
    return dir;
}

static juce::File routerExecutable()
{
    auto exeDir = juce::File::getSpecialLocation (juce::File::currentExecutableFile)
                      .getParentDirectory();
    auto beside = exeDir.getChildFile ("NLMatrixRouter.exe");
    if (beside.existsAsFile())
        return beside;

    // Development layout: app/build/NLMatrixMixer_artefacts/Release/
    auto dev = exeDir.getParentDirectory().getParentDirectory().getParentDirectory()
                   .getChildFile ("NLMatrixRouter_artefacts")
                   .getChildFile ("Release")
                   .getChildFile ("NLMatrixRouter.exe");
    if (dev.existsAsFile())
        return dev;

    auto repo = juce::File ("K:\\AI\\NL Audio Matrix\\app\\build\\NLMatrixRouter_artefacts\\Release\\NLMatrixRouter.exe");
    if (repo.existsAsFile())
        return repo;

    return beside;
}

static juce::String dbText (float db)
{
    if (db <= -59.9f)
        return "-inf";
    return juce::String (db, db > -10.0f ? 1 : 0);
}

static juce::String channelRangeText (int first, int count)
{
    if (count <= 1)
        return juce::String (first + 1);
    return juce::String (first + 1) + "-" + juce::String (first + count);
}

static float gainToDb (float gain)
{
    return gain <= 0.0f ? -100.0f : 20.0f * std::log10 (gain);
}
static float meterNormFromDb (float db)
{
    // Meter bars follow a dB scale.  A linear amplitude bar hides ordinary
    // speech at -30 dBFS in the first 3 % of its height, which reads as a
    // dead input indicator.  60 dB below full scale is the bar floor.
    if (db <= -60.0f)
        return 0.0f;
    return juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
}

// Palette derived from the NL Voice logo: deep violet-black surfaces,
// electric violet primary, magenta/pink secondary and cyan pulse accents.
static juce::Colour colBackground()   { return juce::Colour (0xff121019); }
static juce::Colour colPanel()        { return juce::Colour (0xff1b1826); }
static juce::Colour colPanelAlt()     { return juce::Colour (0xff252132); }
static juce::Colour colLine()         { return juce::Colour (0xff4a4160); }
static juce::Colour colText()         { return juce::Colour (0xffe9e4f2); }
static juce::Colour colMuted()        { return juce::Colour (0xffb4aac6); }
static juce::Colour colAccent()       { return juce::Colour (0xff8f7ae0); }
static juce::Colour colAccentDark()   { return juce::Colour (0xff5b4a9e); }
static juce::Colour colCyan()         { return juce::Colour (0xff66b8c4); }
static juce::Colour colPink()         { return juce::Colour (0xffc979a7); }
static juce::Colour colPeak()         { return juce::Colour (0xffe9e4f2); }
static juce::Colour colRed()          { return juce::Colour (0xffd67c88); }

static juce::Font uiFont (float height, bool bold = false)
{
    return juce::Font (juce::FontOptions (height, bold ? juce::Font::bold : juce::Font::plain));
}

//==============================================================================
struct SourceModel
{
    juce::String id, name;
    juce::String type { "asio" }; // asio, capture, loopback, process, test
    int deviceIndex = 0;
    int firstChannel = 0;
    int driverEndpoint = 0;
    int numChannels = 1;
    juce::String endpoint;
    juce::String processName;
    float gainDb = 0.0f;
    bool muted = false;
    float pan = 0.0f;
    bool polarity = false;
    bool enabled = true;

    int channelCount() const { return juce::jlimit (1, 32, numChannels); }
};

struct DestinationModel
{
    juce::String id, name;
    juce::String type { "render" }; // render, asio
    int deviceIndex = 0;
    int firstChannel = 0;
    int driverEndpoint = 0;
    int numChannels = 2;
    juce::String endpoint;
    juce::String role { "none" }; // send, monitor, none
    float gainDb = 0.0f;
    bool muted = false;
    juce::StringArray excludeSourceIds;

    int channelCount() const { return juce::jlimit (1, 32, numChannels); }
    bool excludes (const juce::String& sourceId) const
    {
        return excludeSourceIds.contains (sourceId);
    }
};

struct ProjectModel
{
    juce::String name { "Quick Connect" };
    juce::String preset { "quick" }; // quick, remote, custom
    juce::StringArray asioDrivers;
    bool independentClock = false;
    double sampleRate = 48000.0;
    int bufferSize = 256;
    // Auto = follow the ASIO driver's current rate/buffer.  This is the default
    // because the interface (Apollo/Console) is the authority on its format.
    bool rateAuto = true;
    bool bufferAuto = true;
    juce::String engineMode { "balanced" };
    std::vector<SourceModel> sources;
    std::vector<DestinationModel> destinations;
    bool engineAutostart = true;
    bool closeToTray = true;

    bool hasAsio() const { return ! asioDrivers.isEmpty() && asioDrivers[0].isNotEmpty(); }

    juce::String uniqueSourceId() const
    {
        for (int n = 1; n < 1000; ++n)
        {
            auto id = "s" + juce::String (n);
            bool used = false;
            for (const auto& s : sources)
                used = used || s.id == id;
            if (! used)
                return id;
        }
        return "s999";
    }

    juce::String uniqueDestinationId() const
    {
        for (int n = 1; n < 1000; ++n)
        {
            auto id = "d" + juce::String (n);
            bool used = false;
            for (const auto& d : destinations)
                used = used || d.id == id;
            if (! used)
                return id;
        }
        return "d999";
    }

    DestinationModel* findDestination (const juce::String& id)
    {
        for (auto& d : destinations)
            if (d.id == id)
                return &d;
        return nullptr;
    }

    const DestinationModel* findDestination (const juce::String& id) const
    {
        for (const auto& d : destinations)
            if (d.id == id)
                return &d;
        return nullptr;
    }

    DestinationModel* findRole (const juce::String& role)
    {
        for (auto& d : destinations)
            if (d.role == role)
                return &d;
        return nullptr;
    }
};

//==============================================================================
static juce::var projectToVar (const ProjectModel& p)
{
    auto* root = new juce::DynamicObject();
    root->setProperty ("app", kAppName);
    root->setProperty ("version", kAppVersion);
    root->setProperty ("name", p.name);
    root->setProperty ("preset", p.preset);
    root->setProperty ("asioDrivers", p.asioDrivers);
    root->setProperty ("independentClock", p.independentClock);
    root->setProperty ("sampleRate", p.sampleRate);
    root->setProperty ("bufferSize", p.bufferSize);
    root->setProperty ("rateAuto", p.rateAuto);
    root->setProperty ("bufferAuto", p.bufferAuto);
    root->setProperty ("engineMode", p.engineMode);
    root->setProperty ("engineAutostart", p.engineAutostart);
    root->setProperty ("closeToTray", p.closeToTray);

    juce::Array<juce::var> sources;
    for (const auto& s : p.sources)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("id", s.id);
        o->setProperty ("name", s.name);
        o->setProperty ("type", s.type);
        o->setProperty ("deviceIndex", s.deviceIndex);
        o->setProperty ("firstChannel", s.firstChannel);
        o->setProperty ("driverEndpoint", s.driverEndpoint);
        o->setProperty ("numChannels", s.numChannels);
        o->setProperty ("endpoint", s.endpoint);
        o->setProperty ("process", s.processName);
        o->setProperty ("gainDb", s.gainDb);
        o->setProperty ("muted", s.muted);
        o->setProperty ("pan", s.pan);
        o->setProperty ("polarity", s.polarity);
        o->setProperty ("enabled", s.enabled);
        sources.add (juce::var (o));
    }
    root->setProperty ("sources", sources);

    juce::Array<juce::var> destinations;
    for (const auto& d : p.destinations)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("id", d.id);
        o->setProperty ("name", d.name);
        o->setProperty ("type", d.type);
        o->setProperty ("deviceIndex", d.deviceIndex);
        o->setProperty ("firstChannel", d.firstChannel);
        o->setProperty ("driverEndpoint", d.driverEndpoint);
        o->setProperty ("numChannels", d.numChannels);
        o->setProperty ("endpoint", d.endpoint);
        o->setProperty ("role", d.role);
        o->setProperty ("gainDb", d.gainDb);
        o->setProperty ("muted", d.muted);
        o->setProperty ("exclude", d.excludeSourceIds);
        destinations.add (juce::var (o));
    }
    root->setProperty ("destinations", destinations);
    return juce::var (root);
}

static bool projectFromVar (const juce::var& v, ProjectModel& p, juce::String& error)
{
    auto* o = v.getDynamicObject();
    if (o == nullptr)
    {
        error = "file di sessione non valido";
        return false;
    }

    p.name = o->getProperty ("name").toString();
    if (o->hasProperty ("routes") && ! o->hasProperty ("asioDrivers"))
    {
        error = "Questo e' un profilo motore/matrice: aprilo in NLMatrixUI. Qui carica un profilo NL Audio Mixer.";
        return false;
    }
    if (p.name.isEmpty()) p.name = "Sessione";
    p.preset = o->getProperty ("preset").toString();
    p.independentClock = (bool) o->getProperty ("independentClock");
    if (p.preset.isEmpty()) p.preset = "custom";
    if (auto* drivers = o->getProperty ("asioDrivers").getArray())
    {
        p.asioDrivers.clear();
        for (const auto& d : *drivers)
            p.asioDrivers.add (d.toString());
    }
    p.sampleRate = o->getProperty ("sampleRate").toString().getDoubleValue();
    if (p.sampleRate < 0.0) p.sampleRate = 0.0;
    p.bufferSize = (int) o->getProperty ("bufferSize").toString().getIntValue();
    if (p.bufferSize < 0) p.bufferSize = 0;
    p.rateAuto = o->hasProperty ("rateAuto") ? (bool) o->getProperty ("rateAuto") : true;
    p.bufferAuto = o->hasProperty ("bufferAuto") ? (bool) o->getProperty ("bufferAuto") : true;
    if (p.sampleRate <= 0.0 && ! p.rateAuto) p.sampleRate = 48000.0;
    if (p.bufferSize <= 0 && ! p.bufferAuto) p.bufferSize = 256;
    p.engineMode = o->getProperty ("engineMode").toString();
    if (p.engineMode.isEmpty()) p.engineMode = "balanced";
    p.engineAutostart = o->hasProperty ("engineAutostart")
                            ? (bool) o->getProperty ("engineAutostart") : true;
    p.closeToTray = o->hasProperty ("closeToTray")
                        ? (bool) o->getProperty ("closeToTray") : true;

    p.sources.clear();
    if (auto* arr = o->getProperty ("sources").getArray())
    {
        for (const auto& item : *arr)
        {
            if (auto* so = item.getDynamicObject())
            {
                SourceModel s;
                s.id = so->getProperty ("id").toString();
                s.name = so->getProperty ("name").toString();
                s.type = so->getProperty ("type").toString();
                if (s.type != "asio" && s.type != "capture" && s.type != "loopback"
                    && s.type != "process" && s.type != "test" && s.type != "driver")
                {
                    error = "Tipo di sorgente non supportato dal mixer: " + s.type;
                    return false;
                }
                s.deviceIndex = (int) so->getProperty ("deviceIndex").toString().getIntValue();
                s.firstChannel = (int) so->getProperty ("firstChannel").toString().getIntValue();
                s.driverEndpoint = (int) so->getProperty ("driverEndpoint").toString().getIntValue();
                s.numChannels = (int) so->getProperty ("numChannels").toString().getIntValue();
                s.endpoint = so->getProperty ("endpoint").toString();
                s.processName = so->getProperty ("process").toString();
                s.gainDb = (float) so->getProperty ("gainDb").toString().getDoubleValue();
                s.muted = (bool) so->getProperty ("muted");
                s.pan = (float) so->getProperty ("pan").toString().getDoubleValue();
                s.polarity = (bool) so->getProperty ("polarity");
                s.enabled = so->hasProperty ("enabled") ? (bool) so->getProperty ("enabled") : true;
                if (s.id.isEmpty() || s.type.isEmpty())
                    continue;
                if (s.name.isEmpty()) s.name = s.id;
                s.numChannels = juce::jlimit (1, 32, s.numChannels > 0 ? s.numChannels : 1);
                p.sources.push_back (s);
            }
        }
    }

    p.destinations.clear();
    if (auto* arr = o->getProperty ("destinations").getArray())
    {
        for (const auto& item : *arr)
        {
            if (auto* d = item.getDynamicObject())
            {
                DestinationModel x;
                x.id = d->getProperty ("id").toString();
                x.name = d->getProperty ("name").toString();
                x.type = d->getProperty ("type").toString();
                if (x.type != "render" && x.type != "asio" && x.type != "driver")
                {
                    error = "Tipo di destinazione non supportato dal mixer: " + x.type;
                    return false;
                }
                x.deviceIndex = (int) d->getProperty ("deviceIndex").toString().getIntValue();
                x.firstChannel = (int) d->getProperty ("firstChannel").toString().getIntValue();
                x.driverEndpoint = (int) d->getProperty ("driverEndpoint").toString().getIntValue();
                x.numChannels = (int) d->getProperty ("numChannels").toString().getIntValue();
                x.endpoint = d->getProperty ("endpoint").toString();
                x.role = d->getProperty ("role").toString();
                if (x.role.isEmpty()) x.role = "none";
                x.gainDb = (float) d->getProperty ("gainDb").toString().getDoubleValue();
                x.muted = (bool) d->getProperty ("muted");
                if (auto* ex = d->getProperty ("exclude").getArray())
                    for (const auto& e : *ex)
                        x.excludeSourceIds.add (e.toString());
                if (x.id.isEmpty() || x.type.isEmpty())
                    continue;
                if (x.name.isEmpty()) x.name = x.id;
                x.numChannels = juce::jlimit (1, 32, x.numChannels > 0 ? x.numChannels : 2);
                p.destinations.push_back (x);
            }
        }
    }

    return ! p.sources.empty() || ! p.destinations.empty();
}

//==============================================================================
struct AsioChannels
{
    // True when the driver actually answered --asio-info.  An empty list with
    // probed=false means "could not ask", not "the device has no channels".
    bool probed = false;
    juce::StringArray inputs, outputs;
    // Format reported by the driver when the device object is created.  These
    // are what "Auto / follow the interface" uses and what Settings displays.
    double currentRate = 0.0;
    int defaultBuffer = 0;
    int currentBuffer = 0;
    juce::Array<double> availableRates;
    juce::Array<int> availableBuffers;
};

struct Inventory
{
    juce::StringArray asioDrivers;
    juce::StringArray renderEndpoints;
    juce::StringArray captureEndpoints;
    std::map<juce::String, int> renderChannels;
    std::map<juce::String, int> captureChannels;
    std::map<juce::String, AsioChannels> asioChannels;
    bool loaded = false;
};

static juce::StringArray sectionItems (const juce::String& text, const juce::String& header)
{
    juce::StringArray result;
    auto lines = juce::StringArray::fromLines (text);
    bool inSection = false;
    for (auto line : lines)
    {
        auto trimmed = line.trim();
        if (trimmed.startsWith (header))
        {
            inSection = true;
            continue;
        }
        if (! inSection)
            continue;
        if (trimmed.isEmpty())
        {
            inSection = false;
            continue;
        }
        if (trimmed.startsWith ("ASIO devices") || trimmed.startsWith ("WASAPI"))
        {
            inSection = false;
            continue;
        }
        auto bracket = trimmed.indexOfChar ('[');
        if (bracket >= 0)
        {
            auto close = trimmed.indexOfChar (']');
            if (close > bracket)
                result.add (trimmed.substring (close + 1).trim());
        }
    }
    return result;
}

static int parseChannelLine (const juce::String& line, juce::String& name)
{
    auto rest = line.trim();
    if (! rest.startsWith ("in ") && ! rest.startsWith ("out "))
        return -1;
    rest = rest.substring (3).trim();
    auto indexText = rest.upToFirstOccurrenceOf (" ", false, false);
    name = rest.fromFirstOccurrenceOf (" ", false, false).trim();
    return indexText.getIntValue();
}

static bool runRouterCommand (const juce::StringArray& extraArgs, int timeoutMs,
                              juce::String& output, int& exitCode)
{
    auto exe = routerExecutable();
    if (! exe.existsAsFile())
    {
        exitCode = -1;
        return false;
    }

    juce::StringArray args;
    args.add (exe.getFullPathName());
    args.addArray (extraArgs);

    juce::ChildProcess process;
    if (! process.start (args, juce::ChildProcess::wantStdOut | juce::ChildProcess::wantStdErr))
    {
        exitCode = -2;
        return false;
    }

    const auto started = juce::Time::getMillisecondCounter();
    char buffer[4096];
    for (;;)
    {
        for (;;)
        {
            const int n = process.readProcessOutput (buffer, (int) sizeof (buffer));
            if (n <= 0)
                break;
            output += juce::String::fromUTF8 (buffer, n);
        }
        if (! process.isRunning())
            break;
        if (juce::Time::getMillisecondCounter() - started > (juce::uint32) timeoutMs)
        {
            process.kill();
            exitCode = -3;
            return false;
        }
        juce::Thread::sleep (10);
    }

    for (;;)
    {
        const int n = process.readProcessOutput (buffer, (int) sizeof (buffer));
        if (n <= 0)
            break;
        output += juce::String::fromUTF8 (buffer, n);
    }
    exitCode = process.getExitCode();
    return true;
}

static AsioChannels probeAsioChannels (const juce::String& driver)
{
    AsioChannels result;
    if (driver.isEmpty())
        return result;

    juce::String output;
    int exitCode = 0;
    runRouterCommand ({ "--asio-info", driver }, 20000, output, exitCode);
    if (exitCode != 0)
        return result;

    result.probed = true;
    auto lines = juce::StringArray::fromLines (output);
    for (auto line : lines)
    {
        juce::String name;
        const int index = parseChannelLine (line, name);
        if (index < 0)
        {
            // Header line: "<driver>: inputs=N outputs=M currentRate=... "
            // Parse the format fields without disturbing the channel parsing.
            auto tokens = juce::StringArray::fromTokens (line, " ", "");
            for (const auto& token : tokens)
            {
                auto key = token.upToFirstOccurrenceOf ("=", false, false);
                auto value = token.fromFirstOccurrenceOf ("=", false, false);
                if (key == "currentRate")
                    result.currentRate = value.getDoubleValue();
                else if (key == "defaultBuffer")
                    result.defaultBuffer = value.getIntValue();
                else if (key == "currentBuffer")
                    result.currentBuffer = value.getIntValue();
                else if (key == "rates")
                {
                    auto parts = juce::StringArray::fromTokens (value, ",", "");
                    for (const auto& p : parts)
                        if (p.getIntValue() > 0)
                            result.availableRates.add (p.getDoubleValue());
                }
                else if (key == "buffers")
                {
                    auto parts = juce::StringArray::fromTokens (value, ",", "");
                    for (const auto& p : parts)
                        if (p.getIntValue() > 0)
                            result.availableBuffers.add (p.getIntValue());
                }
            }
            continue;
        }
        auto& list = line.trim().startsWith ("in ") ? result.inputs : result.outputs;
        while (list.size() <= index)
            list.add ({});
        list.set (index, name);
    }
    return result;
}

static juce::StringArray driverPriority (const juce::StringArray& drivers)
{
    juce::StringArray ordered;
    auto addMatching = [&] (const juce::String& token)
    {
        for (const auto& d : drivers)
            if (d.containsIgnoreCase (token))
                ordered.addIfNotAlreadyThere (d);
    };
    addMatching ("Universal Audio Thunderbolt");
    addMatching ("Universal Audio USB");
    addMatching ("Universal Audio");
    addMatching ("Focusrite USB");
    addMatching ("Focusrite Thunderbolt");
    addMatching ("Focusrite");
    for (const auto& d : drivers)
        ordered.addIfNotAlreadyThere (d);
    return ordered;
}

static bool hasIo (const AsioChannels& channels)
{
    return ! channels.inputs.isEmpty() || ! channels.outputs.isEmpty();
}

struct LoopbackPair
{
    int inputIndex = -1;
    int outputIndex = -1;
    juce::String name;
};

// A driver loopback exposes the same name as both a capture and a render
// channel (Apollo VIRTUAL 1/2).  Sending to the render side and capturing the
// matching input side is a real internal loop, not a routing trick.
static std::vector<LoopbackPair> findLoopbackPairs (const AsioChannels& channels)
{
    std::vector<LoopbackPair> pairs;
    for (int in = 0; in < channels.inputs.size(); ++in)
    {
        const auto name = channels.inputs[in].trim();
        if (name.isEmpty())
            continue;
        for (int out = 0; out < channels.outputs.size(); ++out)
            if (channels.outputs[out].trim().equalsIgnoreCase (name))
            {
                pairs.push_back ({ in, out, name });
                break;
            }
    }
    return pairs;
}

// A loopback pair (same name on the capture and render side, e.g. Apollo
// VIRTUAL 1) is usable as an internal send/return.  The return source is
// excluded from its own loopback output so the graph cannot feed back.
static bool buildLoopbackDestination (const ProjectModel& project,
                                      const AsioChannels& channels,
                                      int driverIndex,
                                      const LoopbackPair& pair,
                                      const juce::String& returnSourceId,
                                      DestinationModel& result)
{
    juce::ignoreUnused (channels);
    if (driverIndex < 0 || driverIndex >= project.asioDrivers.size()
        || pair.outputIndex < 0)
        return false;
    result = {};
    result.id = project.uniqueDestinationId();
    result.name = pair.name + " loopback";
    result.type = "asio";
    result.deviceIndex = driverIndex;
    result.firstChannel = pair.outputIndex;
    result.numChannels = 1;
    result.role = "none";
    if (returnSourceId.isNotEmpty())
        result.excludeSourceIds.add (returnSourceId);
    return true;
}

static juce::String chooseDefaultAsioDriver (const juce::StringArray& drivers)
{
    const auto ordered = driverPriority (drivers);
    return ordered.isEmpty() ? juce::String() : ordered[0];
}

static bool looksVirtualEndpoint (const juce::String& name)
{
    const auto lower = name.toLowerCase();
    return lower.contains ("virtual") || lower.contains ("cable")
           || lower.contains ("matrix") || lower.contains ("vaio")
           || lower.contains ("loopback");
}

// Endpoint discovery is generic: a preset asks for a virtual endpoint when it
// needs a software loopback, and for a physical one when it needs monitoring.
// Any vendor's endpoint works; the user can always override the choice in the
// output editor.
static juce::String endpointDeviceName (const juce::String& name)
{
    const auto trimmed = name.trim();
    const int open = trimmed.lastIndexOfChar ('(');
    const int close = trimmed.lastIndexOfChar (')');
    if (open >= 0 && close > open)
        return trimmed.substring (open + 1, close).trim();
    return trimmed;
}

static juce::String findVirtualEndpoint (const juce::StringArray& endpoints)
{
    for (const auto& e : endpoints)
        if (looksVirtualEndpoint (e))
            return e;
    return {};
}

// A point-to-point virtual cable exposes exactly one render and one capture
// endpoint for the same device (for example a simple stereo cable).  Matrix
// products expose many render/capture pairs and need their own engine running;
// preferring a one-to-one pair makes "Quick Connect" work without any vendor
// application.  The heuristic is vendor-neutral: it only counts endpoints.
struct VirtualCablePair
{
    juce::String render, capture;
};

static VirtualCablePair findVirtualCablePair (const juce::StringArray& renders,
                                              const juce::StringArray& captures)
{
    std::map<juce::String, std::pair<int, int>> groups;
    for (const auto& e : renders)
        if (looksVirtualEndpoint (e))
            groups[endpointDeviceName (e)].first++;
    for (const auto& e : captures)
        if (looksVirtualEndpoint (e))
            groups[endpointDeviceName (e)].second++;

    VirtualCablePair result;
    for (const auto& [device, counts] : groups)
    {
        if (counts.first != 1 || counts.second != 1)
            continue;
        for (const auto& e : renders)
            if (looksVirtualEndpoint (e) && endpointDeviceName (e) == device)
                result.render = e;
        for (const auto& e : captures)
            if (looksVirtualEndpoint (e) && endpointDeviceName (e) == device)
                result.capture = e;
        if (result.render.isNotEmpty() && result.capture.isNotEmpty())
            return result;
    }

    result.render = findVirtualEndpoint (renders);
    result.capture = findVirtualEndpoint (captures);
    return result;
}

static juce::String findPhysicalEndpoint (const juce::StringArray& endpoints,
                                          const juce::String& vendorHint)
{
    if (vendorHint.isNotEmpty())
        for (const auto& e : endpoints)
            if (e.containsIgnoreCase (vendorHint) && ! looksVirtualEndpoint (e))
                return e;
    for (const auto& e : endpoints)
        if (! looksVirtualEndpoint (e))
            return e;
    return {};
}

static juce::String vendorHintForDriver (const juce::String& driver)
{
    if (driver.containsIgnoreCase ("Universal Audio")) return "Universal Audio";
    if (driver.containsIgnoreCase ("Focusrite")) return "Focusrite";
    return {};
}

static juce::String friendlyInputName (const Inventory& inv, const juce::String& driver, int index)
{
    if (auto it = inv.asioChannels.find (driver); it != inv.asioChannels.end())
        if (index >= 0 && index < it->second.inputs.size() && it->second.inputs[index].isNotEmpty())
            return it->second.inputs[index];
    return "Ingresso " + juce::String (index + 1);
}

static int endpointChannelCount (const Inventory& inv, bool capture, const juce::String& endpoint)
{
    const auto& table = capture ? inv.captureChannels : inv.renderChannels;
    if (auto it = table.find (endpoint); it != table.end())
        return juce::jmax (1, it->second);
    return 2;
}

//==============================================================================
class TelemetryReader
{
public:
    void open (const juce::File& f)
    {
        file = f;
        stream.reset();
        position = 0;
        pending.clear();
    }

    void close()
    {
        stream.reset();
        pending.clear();
        position = 0;
    }

    bool readLastMeters (juce::var& result)
    {
        if (file == juce::File())
            return false;
        if (stream == nullptr)
            stream = file.createInputStream();
        if (stream == nullptr)
            return false;

        const auto length = stream->getTotalLength();
        if (length < position)
        {
            position = 0;
            pending.clear();
            stream->setPosition (0);
        }
        if (length == position)
            return false;

        const auto toRead = (int) juce::jmin ((juce::int64) 262144, length - position);
        juce::MemoryBlock block ((size_t) toRead);
        const int got = stream->read (block.getData(), toRead);
        if (got <= 0)
            return false;
        position += got;
        pending += juce::String::fromUTF8 ((const char*) block.getData(), got);

        bool found = false;
        for (;;)
        {
            const int newline = pending.indexOfChar ('\n');
            if (newline < 0)
                break;
            auto line = pending.substring (0, newline).trim();
            pending = pending.substring (newline + 1);
            if (! line.startsWith ("METERS "))
                continue;
            auto parsed = juce::JSON::parse (line.substring (7));
            if (! parsed.isVoid())
            {
                result = parsed;
                found = true;
            }
        }
        return found;
    }

private:
    juce::File file;
    std::unique_ptr<juce::FileInputStream> stream;
    juce::int64 position = 0;
    juce::String pending;
};

//==============================================================================
class EngineController
{
public:
    EngineController()
        : configFile (appDataDirectory().getChildFile ("engine.json")),
          telemetryFile (appDataDirectory().getChildFile ("engine_meters.log")),
          controlFile (appDataDirectory().getChildFile ("engine_stop.cmd")),
          logFile (appDataDirectory().getChildFile ("engine.log"))
    {
    }

    ~EngineController() { stop(); }

    juce::File getConfigFile() const { return configFile; }
    juce::File getTelemetryFile() const { return telemetryFile; }
    juce::File getControlFile() const { return controlFile; }
    juce::File getLogFile() const { return logFile; }
    TelemetryReader& telemetry() { return telemetryReader; }

    // Writes the engine document atomically.  Public because the mixer uses the
    // same writer for live gain/mute/pan/routing updates while the engine is
    // already running: one schema, one writer, no GUI/engine drift.
    bool writeConfig (const ProjectModel& project, juce::String& error) const
    {
        return writeEngineConfig (project, configFile, error);
    }

    // Offline export uses the same production writer, without opening audio
    // devices or loading/saving the user's current session.
    static bool exportConfig (const ProjectModel& project, const juce::File& destination,
                              juce::String& error)
    {
        return writeEngineConfig (project, destination, error);
    }

    bool start (const ProjectModel& project, juce::String& error)
    {
        stop();

        auto exe = routerExecutable();
        if (! exe.existsAsFile())
        {
            error = "NLMatrixRouter.exe non trovato. Tienilo nella stessa cartella di NL Audio Mixer.";
            return false;
        }

        juce::String configError;
        if (! writeConfig (project, configError))
        {
            error = configError;
            return false;
        }

        telemetryFile.deleteFile();
        controlFile.deleteFile();
        logFile.deleteFile();
        telemetryReader.open (telemetryFile);
        {
            const juce::ScopedLock lock (outputLock);
            output.clear();
        }

        juce::StringArray args;
        args.add (exe.getFullPathName());
        args.add ("--config");
        args.add (configFile.getFullPathName());
        args.add ("--telemetry");
        args.add (telemetryFile.getFullPathName());
        args.add ("--control");
        args.add (controlFile.getFullPathName());
        args.add ("--log");
        args.add (logFile.getFullPathName());

        process = std::make_unique<juce::ChildProcess>();
        if (! process->start (args, juce::ChildProcess::wantStdOut | juce::ChildProcess::wantStdErr))
        {
            process.reset();
            error = "Impossibile avviare il motore audio (NLMatrixRouter).";
            return false;
        }

        readerStop.store (false);
        reader = std::thread ([this]
        {
            char buffer[2048];
            while (! readerStop.load())
            {
                const int n = process != nullptr
                                  ? process->readProcessOutput (buffer, (int) sizeof (buffer))
                                  : 0;
                if (n > 0)
                {
                    const juce::ScopedLock lock (outputLock);
                    output += juce::String::fromUTF8 (buffer, n);
                    if (output.length() > 65536)
                        output = output.substring (output.length() - 65536);
                }
                else
                {
                    if (process == nullptr || ! process->isRunning())
                        break;
                    juce::Thread::sleep (5);
                }
            }
        });

        return true;
    }

    void stop()
    {
        if (process == nullptr)
        {
            readerStop.store (true);
            if (reader.joinable())
                reader.join();
            telemetryReader.close();
            controlFile.deleteFile();
            return;
        }

        if (process->isRunning())
        {
            controlFile.replaceWithText ("stop\n");
            const auto deadline = juce::Time::getMillisecondCounter() + 2500;
            while (process->isRunning() && juce::Time::getMillisecondCounter() < deadline)
                juce::Thread::sleep (20);
            if (process->isRunning())
                process->kill();
            juce::Thread::sleep (80);
        }

        readerStop.store (true);
        if (reader.joinable())
            reader.join();
        process.reset();
        controlFile.deleteFile();
        telemetryReader.close();
    }

    bool isRunning() const
    {
        return process != nullptr && process->isRunning();
    }

    bool hasProcess() const { return process != nullptr; }

    int exitCode() const
    {
        return process != nullptr ? process->getExitCode() : 0;
    }

    juce::String outputTail (int maxChars = 6000) const
    {
        const juce::ScopedLock lock (outputLock);
        return output.length() > maxChars ? output.substring (output.length() - maxChars) : output;
    }

private:
    static bool writeEngineConfig (const ProjectModel& project, const juce::File& destination,
                                   juce::String& error)
    {
        if (project.sources.empty())
        {
            error = "Aggiungi almeno una sorgente.";
            return false;
        }
        if (project.destinations.empty())
        {
            error = "Aggiungi almeno un'uscita.";
            return false;
        }

        auto* root = new juce::DynamicObject();
        root->setProperty ("name", project.name);
        root->setProperty ("version", 3);
        const bool independent = project.independentClock || ! project.hasAsio();
        root->setProperty ("asio", project.hasAsio() ? project.asioDrivers[0] : juce::String());
        root->setProperty ("graphClock", independent ? "independent" : "asio");
        root->setProperty ("graphSampleRate", project.sampleRate > 0.0 ? project.sampleRate : 48000.0);
        root->setProperty ("graphBuffer", project.bufferSize > 0 ? project.bufferSize : 256);

        juce::Array<juce::var> devices;
        for (int i = 0; i < project.asioDrivers.size(); ++i)
        {
            if (project.asioDrivers[i].isEmpty())
                continue;
            auto* d = new juce::DynamicObject();
            d->setProperty ("id", i == 0 ? "main" : "asio" + juce::String (i + 1));
            d->setProperty ("backend", "asio");
            d->setProperty ("driver", project.asioDrivers[i]);
            // 0 = follow the interface.  Only an explicit choice overrides it,
            // so the engine never forces 48 kHz / 256 on the card behind the
            // user's back.
            d->setProperty ("sampleRate", project.rateAuto ? 0.0 : project.sampleRate);
            d->setProperty ("buffer", project.bufferAuto ? 0 : project.bufferSize);
            d->setProperty ("clockMaster", i == 0 && ! independent);
            d->setProperty ("rateAuto", project.rateAuto);
            devices.add (juce::var (d));
        }
        root->setProperty ("devices", devices);

        auto* engine = new juce::DynamicObject();
        engine->setProperty ("bufferMode", project.engineMode);
        root->setProperty ("engine", juce::var (engine));

        juce::Array<juce::var> sources;
        for (const auto& s : project.sources)
        {
            auto* o = new juce::DynamicObject();
            o->setProperty ("id", s.id);
            o->setProperty ("name", s.name);
            o->setProperty ("gainDb", s.gainDb);
            o->setProperty ("pan", s.pan);
            o->setProperty ("polarity", s.polarity);
            o->setProperty ("muted", s.muted);
            o->setProperty ("enabled", s.enabled);
            if (s.type == "asio")
            {
                o->setProperty ("type", "asio-in");
                o->setProperty ("deviceId", s.deviceIndex == 0 ? "main"
                                                                : "asio" + juce::String (s.deviceIndex + 1));
                juce::Array<juce::var> ch;
                for (int i = 0; i < s.channelCount(); ++i)
                    ch.add (s.firstChannel + i);
                o->setProperty ("channels", ch);
            }
            else if (s.type == "driver")
            {
                o->setProperty ("type", "driver");
                o->setProperty ("driverEndpoint", s.driverEndpoint);
                juce::Array<juce::var> ch;
                ch.add (0); ch.add (1);
                o->setProperty ("channels", ch);
            }
            else if (s.type == "capture")
            {
                o->setProperty ("type", "capture");
                o->setProperty ("endpoint", s.endpoint);
                juce::Array<juce::var> ch;
                for (int i = 0; i < s.channelCount(); ++i) ch.add (s.firstChannel + i);
                o->setProperty ("channels", ch);
            }
            else if (s.type == "loopback")
            {
                o->setProperty ("type", "loopback");
                o->setProperty ("endpoint", s.endpoint);
                juce::Array<juce::var> ch;
                for (int i = 0; i < s.channelCount(); ++i)
                    ch.add (i);
                o->setProperty ("channels", ch);
            }
            else if (s.type == "process")
            {
                o->setProperty ("type", "process");
                o->setProperty ("process", s.processName);
            }
            else
            {
                o->setProperty ("type", "test");
                o->setProperty ("baseFrequency", 1000.0);
                o->setProperty ("level", 0.2);
                juce::Array<juce::var> ch;
                ch.add (0);
                ch.add (1);
                o->setProperty ("channels", ch);
            }
            sources.add (juce::var (o));
        }
        root->setProperty ("sources", sources);

        juce::Array<juce::var> destinations;
        for (const auto& d : project.destinations)
        {
            auto* o = new juce::DynamicObject();
            o->setProperty ("id", d.id);
            o->setProperty ("name", d.name);
            o->setProperty ("gainDb", d.gainDb);
            o->setProperty ("muted", d.muted);
            o->setProperty ("enabled", true);
            if (d.type == "asio")
            {
                o->setProperty ("type", "asio-out");
                o->setProperty ("deviceId", d.deviceIndex == 0 ? "main"
                                                                : "asio" + juce::String (d.deviceIndex + 1));
                juce::Array<juce::var> ch;
                for (int i = 0; i < d.channelCount(); ++i)
                    ch.add (d.firstChannel + i);
                o->setProperty ("channels", ch);
            }
            else if (d.type == "driver")
            {
                o->setProperty ("type", "driver");
                o->setProperty ("driverEndpoint", d.driverEndpoint);
                juce::Array<juce::var> ch;
                ch.add (0); ch.add (1);
                o->setProperty ("channels", ch);
            }
            else
            {
                o->setProperty ("type", "render");
                o->setProperty ("endpoint", d.endpoint);
                juce::Array<juce::var> ch;
                for (int i = 0; i < d.channelCount(); ++i)
                    ch.add (i);
                o->setProperty ("channels", ch);
            }
            juce::Array<juce::var> excluded;
            for (const auto& id : d.excludeSourceIds)
                excluded.add (id);
            o->setProperty ("mixMinus", excluded);
            destinations.add (juce::var (o));
        }
        root->setProperty ("destinations", destinations);

        juce::Array<juce::var> routes;
        for (const auto& d : project.destinations)
        {
            for (const auto& s : project.sources)
            {
                if (d.excludes (s.id))
                    continue;
                auto* r = new juce::DynamicObject();
                r->setProperty ("source", s.id);
                r->setProperty ("destination", d.id);
                r->setProperty ("gainDb", 0.0);
                juce::Array<juce::var> map;
                for (int ch = 0; ch < d.channelCount(); ++ch)
                    map.add (s.channelCount() == 1 ? 0 : ch < s.channelCount() ? ch : -1);
                r->setProperty ("channelMap", map);
                routes.add (juce::var (r));
            }
        }
        root->setProperty ("routes", routes);

        const auto text = juce::JSON::toString (juce::var (root), false, 6);
        auto temp = destination.getSiblingFile (destination.getFileNameWithoutExtension() + ".tmp.json");
        if (! temp.replaceWithText (text))
        {
            error = "Impossibile scrivere la configurazione del motore.";
            return false;
        }
        if (! temp.replaceFileIn (destination))
        {
            destination.deleteFile();
            if (! temp.moveFileTo (destination))
            {
                error = "Impossibile aggiornare la configurazione del motore.";
                return false;
            }
        }
        return true;
    }

    juce::File configFile, telemetryFile, controlFile, logFile;
    std::unique_ptr<juce::ChildProcess> process;
    std::thread reader;
    std::atomic<bool> readerStop { false };
    mutable juce::CriticalSection outputLock;
    juce::String output;
    TelemetryReader telemetryReader;
};

//==============================================================================
class MeterBar : public juce::Component
{
public:
    void setHorizontal (bool shouldBeHorizontal) { horizontal = shouldBeHorizontal; }

    void setLevel (float newLevel)
    {
        if (newLevel > level)
            level = newLevel;
        else
            level = juce::jmax (0.0f, level - 0.045f);

        if (level > peak)
            peak = level;
        else
            peak = juce::jmax (0.0f, peak - 0.012f);

        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto bounds = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (juce::Colour (0xff0f0e14));
        g.fillRoundedRectangle (bounds, 2.0f);
        g.setColour (colLine().withAlpha (0.75f));
        g.drawRoundedRectangle (bounds, 2.0f, 1.0f);

        const float fill = juce::jlimit (0.0f, 1.0f, level);
        auto filled = bounds.reduced (2.0f);
        if (horizontal)
            filled = filled.removeFromLeft (filled.getWidth() * fill);
        else
            filled = filled.removeFromBottom (filled.getHeight() * fill);

        if (filled.getWidth() > 0.5f && filled.getHeight() > 0.5f)
        {
            juce::ColourGradient gradient (colCyan(), bounds.getBottomLeft(),
                                           colRed(), bounds.getTopLeft(), false);
            if (horizontal)
                gradient = juce::ColourGradient (colCyan(), bounds.getTopLeft(),
                                                 colRed(), bounds.getTopRight(), false);
            gradient.addColour (0.55, colAccent());
            gradient.addColour (0.78, colPink());
            g.setGradientFill (gradient);
            g.fillRect (filled);
        }

        if (peak > 0.001f)
        {
            g.setColour (peak > 0.94f ? colRed() : colPeak());
            if (horizontal)
            {
                const float x = bounds.getX() + 2.0f
                                + (bounds.getWidth() - 4.0f) * juce::jlimit (0.0f, 1.0f, peak);
                g.fillRect (juce::Rectangle<float> (x - 1.0f, bounds.getY() + 1.0f,
                                                    2.0f, bounds.getHeight() - 2.0f));
            }
            else
            {
                const float y = bounds.getBottom() - 2.0f
                                - (bounds.getHeight() - 4.0f) * juce::jlimit (0.0f, 1.0f, peak);
                g.fillRect (juce::Rectangle<float> (bounds.getX() + 1.0f, y - 1.0f,
                                                    bounds.getWidth() - 2.0f, 2.0f));
            }
        }
    }

private:
    float level = 0.0f;
    float peak = 0.0f;
    bool horizontal = false;
};

//==============================================================================
class SourceStrip : public juce::Component
{
public:
    explicit SourceStrip (const SourceModel& model) : source (model)
    {
        title.setFont (uiFont (12.5f, true));
        title.setColour (juce::Label::textColourId, colText());
        title.setJustificationType (juce::Justification::centredLeft);
        title.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (title);

        subtitle.setFont (uiFont (10.5f));
        subtitle.setColour (juce::Label::textColourId, colMuted());
        subtitle.setJustificationType (juce::Justification::centredLeft);
        subtitle.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (subtitle);

        fader.setSliderStyle (juce::Slider::LinearVertical);
        fader.setRange (-60.0, 12.0, 0.1);
        fader.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 64, 16);
        fader.setTextValueSuffix (" dB");
        fader.textFromValueFunction = [] (double v)
        {
            return (v > 0.0 ? "+" : "") + juce::String (v, 1);
        };
        fader.setDoubleClickReturnValue (true, 0.0);
        fader.setTitle ("Guadagno sorgente");
        fader.setTooltip ("Guadagno della sorgente in dB; doppio clic = 0 dB");
        fader.setValue (source.gainDb, juce::dontSendNotification);
        fader.setColour (juce::Slider::thumbColourId, colAccent());
        fader.setColour (juce::Slider::trackColourId, colAccentDark());
        fader.setColour (juce::Slider::backgroundColourId, juce::Colour (0xff282631));
        fader.onValueChange = [this]
        {
            source.gainDb = (float) fader.getValue();
            if (onGainChanged)
                onGainChanged (source.id, source.gainDb);
        };
        addAndMakeVisible (fader);

        addAndMakeVisible (meterL);
        addAndMakeVisible (meterR);

        peakLabel.setFont (uiFont (8.5f));
        peakLabel.setColour (juce::Label::textColourId, colMuted());
        peakLabel.setJustificationType (juce::Justification::centred);
        peakLabel.setMinimumHorizontalScale (0.75f);
        peakLabel.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (peakLabel);

        panLabel.setText ("PAN", juce::dontSendNotification);
        panLabel.setFont (uiFont (9.0f, true));
        panLabel.setColour (juce::Label::textColourId, colMuted());
        panLabel.setJustificationType (juce::Justification::centredLeft);
        panLabel.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (panLabel);

        pan.setSliderStyle (juce::Slider::LinearHorizontal);
        pan.setRange (-1.0, 1.0, 0.01);
        pan.setTextBoxStyle (juce::Slider::TextBoxRight, false, 52, 16);
        pan.setTooltip ("Pan: -100 = L, 0 = C, +100 = R (accetta anche L50 / R50)");
        pan.textFromValueFunction = [] (double v)
        {
            const int percent = (int) std::lround (v * 100.0);
            return (percent > 0 ? "+" : "") + juce::String (percent);
        };
        pan.valueFromTextFunction = [] (const juce::String& text)
        {
            auto t = text.trim().toUpperCase();
            if (t.isEmpty() || t == "C")
                return 0.0;
            if (t.startsWithChar ('L'))
                return -juce::jlimit (0.0, 100.0, t.substring (1).getDoubleValue()) / 100.0;
            if (t.startsWithChar ('R'))
                return juce::jlimit (0.0, 100.0, t.substring (1).getDoubleValue()) / 100.0;
            return juce::jlimit (-100.0, 100.0, t.getDoubleValue()) / 100.0;
        };
        pan.setDoubleClickReturnValue (true, 0.0);
        pan.setTitle ("Pan sorgente");
        pan.setTooltip ("Pan: -100 = L, 0 = C, +100 = R; doppio clic = centro");
        // Slider skips updateText when the value is unchanged; a temporary
        // suffix forces the box to format the initial value with the functions above.
        pan.setTextValueSuffix (" ");
        pan.setTextValueSuffix ("");
        pan.setValue (source.pan, juce::dontSendNotification);
        pan.setColour (juce::Slider::thumbColourId, colAccent());
        pan.setColour (juce::Slider::trackColourId, colAccentDark());
        pan.setColour (juce::Slider::backgroundColourId, juce::Colour (0xff282631));
        pan.onValueChange = [this]
        {
            source.pan = (float) pan.getValue();
            if (onPanChanged)
                onPanChanged (source.id, source.pan);
        };
        addAndMakeVisible (pan);

        mute.setButtonText ("MUTE");
        mute.setTooltip ("Silenzia la sorgente");
        mute.setClickingTogglesState (true);
        mute.setToggleState (source.muted, juce::dontSendNotification);
        mute.setColour (juce::TextButton::buttonOnColourId, colRed());
        mute.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff2a2833));
        mute.onClick = [this]
        {
            source.muted = mute.getToggleState();
            if (onMuteChanged)
                onMuteChanged (source.id, source.muted);
        };
        addAndMakeVisible (mute);

        sendButton.setButtonText ("SEND");
        sendButton.setTooltip ("Includi la sorgente nell invio remoto (SEND)");
        sendButton.setClickingTogglesState (true);
        sendButton.setColour (juce::TextButton::buttonOnColourId, colAccentDark());
        sendButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff2a2833));
        sendButton.onClick = [this]
        {
            if (onRoutingChanged)
                onRoutingChanged (source.id, "send", sendButton.getToggleState());
        };
        addAndMakeVisible (sendButton);

        monitorButton.setButtonText ("MON");
        monitorButton.setTooltip ("Includi la sorgente nel monitor locale (MON)");
        monitorButton.setClickingTogglesState (true);
        monitorButton.setColour (juce::TextButton::buttonOnColourId, colCyan().darker (0.35f));
        monitorButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff2a2833));
        monitorButton.onClick = [this]
        {
            if (onRoutingChanged)
                onRoutingChanged (source.id, "monitor", monitorButton.getToggleState());
        };
        addAndMakeVisible (monitorButton);

        menu.setButtonText ("Opzioni");
        menu.setTooltip ("Modifica, inverti polarita, crea loopback o rimuovi la sorgente");
        menu.onClick = [this]
        {
            juce::PopupMenu m;
            m.addItem (1, "Modifica sorgente...");
            m.addItem (2, source.polarity ? "Polarita': invertita" : "Inverti polarita'", true, source.polarity);
            m.addItem (4, "Crea uscita loopback", onCreateLoopback != nullptr);
            m.addSeparator();
            m.addItem (3, "Rimuovi sorgente");
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&menu),
                             [this] (int result)
                             {
                                 if (result == 1 && onEdit) onEdit (source.id);
                                 else if (result == 2)
                                 {
                                     source.polarity = ! source.polarity;
                                     if (onPolarityChanged) onPolarityChanged (source.id, source.polarity);
                                 }
                                 else if (result == 3 && onRemove) onRemove (source.id);
                                 else if (result == 4 && onCreateLoopback) onCreateLoopback (source.id);
                             });
        };
        addAndMakeVisible (menu);

        updateLabels();
    }

    void setModel (const SourceModel& m)
    {
        source = m;
        fader.setValue (source.gainDb, juce::dontSendNotification);
        pan.setValue (source.pan, juce::dontSendNotification);
        mute.setToggleState (source.muted, juce::dontSendNotification);
        updateLabels();
    }

    void setMeterLevels (float l, float r)
    {
        meterL.setLevel (l);
        meterR.setLevel (r);
    }
    void setDbText (float db)
    {
        const auto text = dbText (db) + " dB";
        if (peakLabel.getText() != text)
            peakLabel.setText (text, juce::dontSendNotification);
    }

    void setRouting (bool hasSend, bool sendOn, bool hasMonitor, bool monitorOn)
    {
        sendButton.setVisible (hasSend);
        monitorButton.setVisible (hasMonitor);
        sendButton.setToggleState (sendOn, juce::dontSendNotification);
        monitorButton.setToggleState (monitorOn, juce::dontSendNotification);
        resized();
    }

    std::function<void (const juce::String&, float)> onGainChanged;
    std::function<void (const juce::String&, bool)> onMuteChanged;
    std::function<void (const juce::String&, const juce::String&, bool)> onRoutingChanged;
    std::function<void (const juce::String&, bool)> onPolarityChanged;
    std::function<void (const juce::String&, float)> onPanChanged;
    std::function<void (const juce::String&)> onEdit, onRemove;
    std::function<void (const juce::String&)> onCreateLoopback;

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (2.0f);
        g.setColour (colPanel());
        g.fillRoundedRectangle (r, 8.0f);
        g.setColour (colPanelAlt().withAlpha (0.65f));
        g.fillRoundedRectangle (r.withHeight (46.0f), 8.0f);
        g.setColour ((source.muted ? colRed() : colCyan()).withAlpha (source.muted ? 0.7f : 0.8f));
        g.fillRoundedRectangle (r.withHeight (3.0f).reduced (8.0f, 0.0f), 1.5f);
        g.setColour (source.muted ? colRed().withAlpha (0.55f) : colLine());
        g.drawRoundedRectangle (r, 8.0f, 1.0f);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (8);
        title.setBounds (r.removeFromTop (18));
        subtitle.setBounds (r.removeFromTop (15));
        r.removeFromTop (5);

        auto bottom = r.removeFromBottom (100);
        auto panRow = bottom.removeFromTop (18);
        panLabel.setBounds (panRow.removeFromLeft (28));
        pan.setBounds (panRow);
        bottom.removeFromTop (2);
        mute.setBounds (bottom.removeFromTop (24).reduced (2, 1));
        auto routing = bottom.removeFromTop (22).reduced (1, 1);
        if (sendButton.isVisible() && monitorButton.isVisible())
        {
            sendButton.setBounds (routing.removeFromLeft (routing.getWidth() / 2).reduced (1, 0));
            monitorButton.setBounds (routing.reduced (1, 0));
        }
        else if (sendButton.isVisible())
        {
            sendButton.setBounds (routing);
        }
        else if (monitorButton.isVisible())
        {
            monitorButton.setBounds (routing);
        }
        bottom.removeFromTop (2);
        menu.setBounds (bottom.removeFromTop (22).reduced (1, 1));

        auto faderArea = r;
        auto meterColumn = faderArea.removeFromRight (34);
        peakLabel.setBounds (meterColumn.removeFromBottom (14));
        auto bars = meterColumn.withTrimmedTop (2).withTrimmedBottom (2);
        const int gap = 2;
        const int barWidth = juce::jmax (6, (bars.getWidth() - gap) / 2);
        meterL.setBounds (bars.removeFromLeft (barWidth));
        bars.removeFromLeft (gap);
        meterR.setBounds (bars);
        fader.setBounds (faderArea.reduced (4, 0));
    }

private:

    void updateLabels()
    {
        title.setText (source.name, juce::dontSendNotification);
        juce::String detail;
        if (source.type == "asio")
            detail = "ASIO - IN " + channelRangeText (source.firstChannel,
                                                       source.channelCount());
        else if (source.type == "capture") detail = "WASAPI capture " + channelRangeText (source.firstChannel, source.channelCount());
        else if (source.type == "loopback") detail = "WASAPI loopback " + channelRangeText (source.firstChannel, source.channelCount());
        else if (source.type == "process") detail = "Applicazione";
        else if (source.type == "driver") detail = "NL Return " + juce::String (source.driverEndpoint + 1);
        else detail = "Tono test 1 kHz";
        subtitle.setText (detail, juce::dontSendNotification);
        sendButton.setVisible (false);
        monitorButton.setVisible (false);
    }

    SourceModel source;
    juce::Label title, subtitle, peakLabel, panLabel;
    juce::Slider fader, pan;
    MeterBar meterL, meterR;
    juce::TextButton mute, sendButton, monitorButton, menu;
};

//==============================================================================
class DestinationStrip : public juce::Component
{
public:
    explicit DestinationStrip (const DestinationModel& model) : destination (model)
    {
        title.setFont (uiFont (13.0f, true));
        title.setColour (juce::Label::textColourId, colText());
        title.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (title);

        subtitle.setFont (uiFont (10.5f));
        subtitle.setColour (juce::Label::textColourId, colMuted());
        subtitle.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (subtitle);

        fader.setSliderStyle (juce::Slider::LinearHorizontal);
        fader.setRange (-60.0, 12.0, 0.1);
        fader.setTextBoxStyle (juce::Slider::TextBoxRight, false, 56, 18);
        fader.setTextValueSuffix (" dB");
        fader.textFromValueFunction = [] (double v)
        {
            return (v > 0.0 ? "+" : "") + juce::String (v, 1);
        };
        fader.setDoubleClickReturnValue (true, 0.0);
        fader.setValue (destination.gainDb, juce::dontSendNotification);
        fader.setColour (juce::Slider::thumbColourId, colAccent());
        fader.setColour (juce::Slider::trackColourId, colAccentDark());
        fader.onValueChange = [this]
        {
            destination.gainDb = (float) fader.getValue();
            if (onGainChanged)
                onGainChanged (destination.id, destination.gainDb);
        };
        addAndMakeVisible (fader);

        addAndMakeVisible (meter);
        meter.setHorizontal (true);
        peakLabel.setFont (uiFont (9.5f));
        peakLabel.setColour (juce::Label::textColourId, colMuted());
        peakLabel.setJustificationType (juce::Justification::centredRight);
        peakLabel.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (peakLabel);

        mute.setButtonText ("MUTE");
        mute.setTooltip ("Silenzia l uscita");
        mute.setClickingTogglesState (true);
        mute.setToggleState (destination.muted, juce::dontSendNotification);
        mute.setColour (juce::TextButton::buttonOnColourId, colRed());
        mute.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff2a2833));
        mute.onClick = [this]
        {
            destination.muted = mute.getToggleState();
            if (onMuteChanged)
                onMuteChanged (destination.id, destination.muted);
        };
        addAndMakeVisible (mute);

        mixMinus.setButtonText ("MIX-MINUS");
        mixMinus.setTooltip ("Scegli le sorgenti da escludere da questa uscita (N-1)");
        mixMinus.setColour (juce::TextButton::textColourOffId, colPink());
        mixMinus.setTooltip ("Mix-minus: scegli le sorgenti da escludere da questa uscita");
        mixMinus.onClick = [this]
        {
            if (onMixMinusRequested)
                onMixMinusRequested (destination.id);
        };
        addAndMakeVisible (mixMinus);

        edit.setButtonText ("Opzioni");
        edit.setTooltip ("Modifica questa uscita");
        edit.onClick = [this]
        {
            if (onEdit) onEdit (destination.id);
        };
        addAndMakeVisible (edit);

        updateLabels();
    }

    void setModel (const DestinationModel& d)
    {
        destination = d;
        fader.setValue (destination.gainDb, juce::dontSendNotification);
        mute.setToggleState (destination.muted, juce::dontSendNotification);
        updateLabels();
    }

    void setMeterLevel (float l) { meter.setLevel (l); }
    void setPeakDb (float db)
    {
        const auto text = dbText (db) + " dB";
        if (peakLabel.getText() != text)
            peakLabel.setText (text, juce::dontSendNotification);
    }

    std::function<void (const juce::String&, float)> onGainChanged;
    std::function<void (const juce::String&, bool)> onMuteChanged;
    std::function<void (const juce::String&)> onEdit, onMixMinusRequested;

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (2.0f);
        g.setColour (colPanel());
        g.fillRoundedRectangle (r, 8.0f);
        g.setColour (colPanelAlt().withAlpha (0.65f));
        g.fillRoundedRectangle (r.withHeight (44.0f), 8.0f);
        g.setColour (destination.muted ? colRed() : colAccent());
        g.fillRoundedRectangle (r.withHeight (3.0f).reduced (8.0f, 0.0f), 1.5f);
        g.setColour (destination.muted ? colRed().withAlpha (0.5f) : colLine());
        g.drawRoundedRectangle (r, 8.0f, 1.0f);
        if (destination.role == "send")
        {
            g.setColour (colAccent());
            g.fillRoundedRectangle (r.removeFromLeft (3.0f), 1.5f);
        }
        else if (destination.role == "monitor")
        {
            g.setColour (colCyan());
            g.fillRoundedRectangle (r.removeFromLeft (3.0f), 1.5f);
        }
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10, 7);
        title.setBounds (r.removeFromTop (19));
        subtitle.setBounds (r.removeFromTop (15));
        r.removeFromTop (2);
        auto buttons = r.removeFromTop (24);
        edit.setBounds (buttons.removeFromRight (66).reduced (2, 1));
        mixMinus.setBounds (buttons.removeFromRight (82).reduced (2, 1));
        mute.setBounds (buttons.removeFromRight (54).reduced (2, 1));
        r.removeFromTop (2);
        auto meterRow = r.removeFromTop (14);
        peakLabel.setBounds (meterRow.removeFromRight (54));
        meter.setBounds (meterRow.reduced (0, 3));
        r.removeFromTop (4);
        fader.setBounds (r.removeFromTop (28));
    }

private:
    void updateLabels()
    {
        title.setText (destination.name, juce::dontSendNotification);
        juce::String detail;
        if (destination.type == "asio")
            detail = "ASIO OUT " + channelRangeText (destination.firstChannel,
                                                       destination.channelCount());
        else if (destination.type == "render")
            detail = "WASAPI render " + channelRangeText (destination.firstChannel,
                                                          destination.channelCount());
        else if (destination.type == "driver")
            detail = "NL Mic " + juce::String (destination.driverEndpoint + 1);
        else
            detail = "Uscita";
        if (destination.role == "send") detail += " - invio remoto";
        else if (destination.role == "monitor") detail += " - monitor";
        if (! destination.excludeSourceIds.isEmpty())
            detail += " - N-1 (" + juce::String (destination.excludeSourceIds.size()) + ")";
        subtitle.setText (detail, juce::dontSendNotification);
    }

    DestinationModel destination;
    juce::Label title, subtitle, peakLabel;
    juce::Slider fader;
    MeterBar meter;
    juce::TextButton mute, mixMinus, edit;
};

//==============================================================================
class SettingsPanel : public juce::Component
{
public:
    std::function<void()> onQuit;

    SettingsPanel (const ProjectModel& p, const Inventory& inv)
        : project (p), inventory (inv)
    {
        title.setText ("Dispositivi e formato audio", juce::dontSendNotification);
        title.setFont (uiFont (17.0f, true));
        title.setColour (juce::Label::textColourId, colText());
        addAndMakeVisible (title);

        subtitle.setText ("Scegli ASIO oppure Solo Windows per cattura e routing senza ASIO. "
                          "Le modifiche a frequenza o buffer riavviano il motore.", juce::dontSendNotification);
        subtitle.setFont (uiFont (10.5f));
        subtitle.setColour (juce::Label::textColourId, colMuted());
        addAndMakeVisible (subtitle);

        auto addField = [this] (juce::Label& label, juce::Component& control, const juce::String& text)
        {
            label.setText (text, juce::dontSendNotification);
            label.setFont (uiFont (11.5f));
            label.setColour (juce::Label::textColourId, colMuted());
            label.setJustificationType (juce::Justification::centredLeft);
            addAndMakeVisible (label);
            addAndMakeVisible (control);
        };

        addField (masterLabel, masterBox, "Driver ASIO principale");
        masterBox.addItem ("Solo Windows (senza ASIO)", 100000);
        for (int i = 0; i < inventory.asioDrivers.size(); ++i)
            masterBox.addItem (inventory.asioDrivers[i], i + 1);
        if (! project.independentClock && ! project.asioDrivers.isEmpty())
            masterBox.setText (project.asioDrivers[0], juce::dontSendNotification);
        else
            masterBox.setSelectedId (100000, juce::dontSendNotification);

        addField (extraLabel, extraBox, "Secondo driver ASIO (opzionale)");
        extraBox.addItem ("Nessuno", 1);
        for (int i = 0; i < inventory.asioDrivers.size(); ++i)
            extraBox.addItem (inventory.asioDrivers[i], i + 2);
        if (project.asioDrivers.size() > 1 && project.asioDrivers[1].isNotEmpty())
            extraBox.setText (project.asioDrivers[1], juce::dontSendNotification);
        else
            extraBox.setSelectedId (1, juce::dontSendNotification);

        addField (rateLabel, rateBox, "Frequenza di campionamento");
        addField (bufferLabel, bufferBox, "Buffer del grafo / ASIO");

        formatInfo.setFont (uiFont (10.5f));
        formatInfo.setColour (juce::Label::textColourId, colMuted());
        formatInfo.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (formatInfo);

        matchButton.setButtonText ("Usa il formato attuale della scheda");
        matchButton.setTooltip ("Blocca frequenza e buffer sui valori che la scheda ASIO ha adesso. "
                                "Con \"Auto\" il motore li segue a ogni avvio.");
        matchButton.onClick = [this] { matchDeviceFormat(); };
        addAndMakeVisible (matchButton);

        masterBox.onChange = [this]
        {
            extraBox.setEnabled (masterBox.getSelectedId() != 100000);
            refreshFormatChoices();
        };
        extraBox.setEnabled (masterBox.getSelectedId() != 100000);
        refreshFormatChoices();

        addField (modeLabel, modeBox, "Buffer del motore");
        modeBox.addItem ("Low latency", 1);
        modeBox.addItem ("Bilanciato", 2);
        modeBox.addItem ("Sicuro", 3);
        modeBox.setSelectedId (project.engineMode == "low" ? 1 : project.engineMode == "safe" ? 3 : 2,
                               juce::dontSendNotification);

        autostart.setButtonText ("Avvia il motore all'apertura");
        autostart.setToggleState (project.engineAutostart, juce::dontSendNotification);
        addAndMakeVisible (autostart);

        tray.setButtonText ("Riduci nella tray alla chiusura (clic destro sull'icona per uscire)");
        tray.setToggleState (project.closeToTray, juce::dontSendNotification);
        tray.setTooltip ("Se attivo, la finestra viene nascosta nella tray. "
                         "Il menu della tray resta sempre disponibile per uscire.");
        addAndMakeVisible (tray);

        quitButton.setColour (juce::TextButton::buttonColourId, colRed().darker (0.45f));
        quitButton.setColour (juce::TextButton::textColourOffId, juce::Colours::white);
        quitButton.setTooltip ("Chiude NL Audio Mixer e ferma il motore audio.");
        quitButton.onClick = [this]
        {
            if (onQuit)
                onQuit();
        };
        addAndMakeVisible (quitButton);

        endpointTitle.setText ("Endpoint Windows rilevati", juce::dontSendNotification);
        endpointTitle.setFont (uiFont (11.0f, true));
        endpointTitle.setColour (juce::Label::textColourId, colMuted());
        addAndMakeVisible (endpointTitle);

        endpoints.setMultiLine (true);
        endpoints.setReadOnly (true);
        endpoints.setScrollbarsShown (true);
        endpoints.setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff17151e));
        endpoints.setColour (juce::TextEditor::textColourId, colMuted());
        endpoints.setFont (uiFont (11.0f));
        addAndMakeVisible (endpoints);

        juce::String info;
        info << "Render (uscite):\n";
        for (const auto& e : inventory.renderEndpoints)
        {
            int ch = 0;
            if (auto it = inventory.renderChannels.find (e); it != inventory.renderChannels.end())
                ch = it->second;
            info << "  - " << e << (ch > 0 ? "  [" + juce::String (ch) + " ch]" : "") << "\n";
        }
        info << "\nCapture (sorgenti):\n";
        for (const auto& e : inventory.captureEndpoints)
        {
            int ch = 0;
            if (auto it = inventory.captureChannels.find (e); it != inventory.captureChannels.end())
                ch = it->second;
            info << "  - " << e << (ch > 0 ? "  [" + juce::String (ch) + " ch]" : "") << "\n";
        }
        endpoints.setText (info, false);
        setSize (620, 800);
    }

    const AsioChannels* formatForSelectedDriver() const
    {
        const auto driver = masterBox.getText().trim();
        if (driver.isEmpty())
            return nullptr;
        auto it = inventory.asioChannels.find (driver);
        return it != inventory.asioChannels.end() ? &it->second : nullptr;
    }

    void refreshFormatChoices()
    {
        const auto* channels = formatForSelectedDriver();
        const int previousRate = rateBox.getSelectedId() == 1 ? 0 : rateBox.getText().getIntValue();
        const int previousBuffer = bufferBox.getSelectedId() == 1 ? 0 : bufferBox.getText().getIntValue();

        juce::Array<double> rates;
        if (channels != nullptr && ! channels->availableRates.isEmpty())
            rates = channels->availableRates;
        else
        {
            rates.add (44100.0); rates.add (48000.0); rates.add (88200.0);
            rates.add (96000.0); rates.add (192000.0);
        }

        rateBox.clear (juce::dontSendNotification);
        const bool independent = masterBox.getSelectedId() == 100000;
        rateBox.addItem (independent ? "Auto - 48000 Hz" : "Auto - segui la scheda", 1);
        for (int i = 0; i < rates.size(); ++i)
            rateBox.addItem (juce::String ((int) rates[i]) + " Hz", i + 2);

        const int wantedRate = project.rateAuto ? 0
                              : (previousRate > 0 ? previousRate : (int) project.sampleRate);
        if (wantedRate > 0)
        {
            int id = 0;
            for (int i = 0; i < rates.size(); ++i)
                if (std::abs (rates[i] - (double) wantedRate) < 1.0)
                    id = i + 2;
            rateBox.setSelectedId (id > 0 ? id : 1, juce::dontSendNotification);
        }
        else
        {
            rateBox.setSelectedId (1, juce::dontSendNotification);
        }

        juce::Array<int> buffers;
        if (channels != nullptr && ! channels->availableBuffers.isEmpty())
            buffers = channels->availableBuffers;
        else
        {
            buffers.add (64); buffers.add (128); buffers.add (256);
            buffers.add (512); buffers.add (1024);
        }

        bufferBox.clear (juce::dontSendNotification);
        bufferBox.addItem (independent ? "Auto - 256 campioni" : "Auto - segui la scheda", 1);
        for (int i = 0; i < buffers.size(); ++i)
            bufferBox.addItem (juce::String (buffers[i]) + " campioni", i + 2);

        const int wantedBuffer = project.bufferAuto ? 0
                               : (previousBuffer > 0 ? previousBuffer : project.bufferSize);
        if (wantedBuffer > 0)
        {
            int id = 0;
            for (int i = 0; i < buffers.size(); ++i)
                if (buffers[i] == wantedBuffer)
                    id = i + 2;
            bufferBox.setSelectedId (id > 0 ? id : 1, juce::dontSendNotification);
        }
        else
        {
            bufferBox.setSelectedId (1, juce::dontSendNotification);
        }

        matchButton.setEnabled (! independent);
        if (independent)
        {
            formatInfo.setText ("Clock indipendente. Gli endpoint Windows mantengono i propri formati; "
                                "il motore ricampiona l'audio fra dispositivi.", juce::dontSendNotification);
        }
        else if (channels != nullptr && (channels->currentRate > 0.0 || channels->defaultBuffer > 0))
        {
            juce::String text;
            text << "Scheda: ";
            if (channels->currentRate > 0.0)
                text << juce::String ((int) channels->currentRate) << " Hz";
            if (channels->defaultBuffer > 0)
                text << "  -  buffer " << channels->defaultBuffer;
            if (! channels->availableRates.isEmpty())
            {
                juce::StringArray names;
                for (auto r : channels->availableRates)
                    names.add (juce::String ((int) r));
                text << "\nFrequenze offerte: " << names.joinIntoString (", ");
            }
            if (! channels->inputs.isEmpty() || ! channels->outputs.isEmpty())
                text << "\nCanali: " << channels->inputs.size() << " ingressi / "
                     << channels->outputs.size() << " uscite";
            const auto pairs = findLoopbackPairs (*channels);
            if (! pairs.empty())
            {
                juce::StringArray pairNames;
                for (const auto& pair : pairs)
                    pairNames.add (pair.name + " (in " + juce::String (pair.inputIndex + 1)
                                   + " / out " + juce::String (pair.outputIndex + 1) + ")");
                text << "\nLoopback interni: " << pairNames.joinIntoString (", ");
            }
            formatInfo.setText (text, juce::dontSendNotification);
        }
        else
        {
            formatInfo.setText ("Formato della scheda non disponibile: driver non rilevato o gia' in uso. "
                                "Con Auto il motore usera' frequenza e buffer correnti all'avvio.",
                                juce::dontSendNotification);
        }
    }

    void matchDeviceFormat()
    {
        const auto* channels = formatForSelectedDriver();
        if (channels == nullptr)
            return;

        // Pin the card's current format.  If the driver reports a value that is
        // not in the offered list, add it rather than silently staying on Auto.
        if (channels->currentRate > 0.0)
        {
            const int wanted = (int) channels->currentRate;
            int id = 0;
            for (int i = 0; i < rateBox.getNumItems(); ++i)
                if (rateBox.getItemId (i) > 1 && rateBox.getItemText (i).getIntValue() == wanted)
                    id = rateBox.getItemId (i);
            if (id == 0)
            {
                id = rateBox.getNumItems() + 2;
                rateBox.addItem (juce::String (wanted) + " Hz", id);
            }
            rateBox.setSelectedId (id, juce::dontSendNotification);
        }
        if (channels->defaultBuffer > 0)
        {
            const int wanted = channels->defaultBuffer;
            int id = 0;
            for (int i = 0; i < bufferBox.getNumItems(); ++i)
                if (bufferBox.getItemId (i) > 1 && bufferBox.getItemText (i).getIntValue() == wanted)
                    id = bufferBox.getItemId (i);
            if (id == 0)
            {
                id = bufferBox.getNumItems() + 2;
                bufferBox.addItem (juce::String (wanted) + " campioni", id);
            }
            bufferBox.setSelectedId (id, juce::dontSendNotification);
        }
    }

    ProjectModel getResult() const
    {
        ProjectModel p = project;
        p.asioDrivers.clear();
        p.independentClock = masterBox.getSelectedId() == 100000;
        const auto master = masterBox.getText().trim();
        if (! p.independentClock && masterBox.getSelectedId() > 0 && master.isNotEmpty())
            p.asioDrivers.add (master);
        if (! p.independentClock && extraBox.getSelectedId() > 1)
        {
            const auto extra = extraBox.getText().trim();
            if (extra.isNotEmpty() && extra != master)
                p.asioDrivers.add (extra);
        }
        if (! p.independentClock && project.asioDrivers.size() > 2)
        {
            while (p.asioDrivers.size() < 2) p.asioDrivers.add (juce::String());
            for (int i = 2; i < project.asioDrivers.size(); ++i) p.asioDrivers.add (project.asioDrivers[i]);
        }

        p.rateAuto = rateBox.getSelectedId() == 1;
        p.bufferAuto = bufferBox.getSelectedId() == 1;
        p.sampleRate = p.rateAuto ? 0.0 : (double) rateBox.getText().getIntValue();
        if (! p.rateAuto && p.sampleRate <= 0.0) p.sampleRate = 48000.0;
        p.bufferSize = p.bufferAuto ? 0 : bufferBox.getText().getIntValue();
        if (! p.bufferAuto && p.bufferSize <= 0) p.bufferSize = 256;
        p.engineMode = modeBox.getSelectedId() == 1 ? "low"
                       : modeBox.getSelectedId() == 3 ? "safe" : "balanced";
        p.engineAutostart = autostart.getToggleState();
        p.closeToTray = tray.getToggleState();

        // Saved device/channel bindings survive settings changes. Invalid
        // bindings are reported, never silently remapped to the first card.
        return p;
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff191720));
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (18);
        title.setBounds (r.removeFromTop (26));
        subtitle.setBounds (r.removeFromTop (18));
        r.removeFromTop (10);

        const int labelWidth = 210;
        const int rowHeight = 30;
        auto row = [&r, labelWidth, rowHeight] (juce::Label& label, juce::Component& control)
        {
            auto area = r.removeFromTop (rowHeight);
            label.setBounds (area.removeFromLeft (labelWidth).withTrimmedTop (6));
            control.setBounds (area.removeFromLeft (350).reduced (0, 2));
            r.removeFromTop (4);
        };

        row (masterLabel, masterBox);
        row (extraLabel, extraBox);
        row (rateLabel, rateBox);
        row (bufferLabel, bufferBox);

        // Format readout + one-click "match the card": both live under the
        // rate/buffer rows so the user sees the interface's real values next
        // to the controls that override them.
        formatInfo.setBounds (r.removeFromTop (34).withTrimmedLeft (labelWidth));
        auto matchRow = r.removeFromTop (28);
        matchButton.setBounds (matchRow.removeFromLeft (labelWidth + 180).reduced (0, 2));
        r.removeFromTop (4);

        row (modeLabel, modeBox);

        r.removeFromTop (8);
        autostart.setBounds (r.removeFromTop (24));
        tray.setBounds (r.removeFromTop (24));

        // Explicit, always-available exit from the main UI: the tray menu is
        // the other way out, but a visible button means a user is never stuck
        // with only a hidden window.
        r.removeFromTop (10);
        quitButton.setBounds (r.removeFromTop (30).reduced (0, 2));

        r.removeFromTop (10);
        endpointTitle.setBounds (r.removeFromTop (18));
        r.removeFromTop (4);
        endpoints.setBounds (r);
    }

private:
    ProjectModel project;
    Inventory inventory;
    juce::Label title, subtitle, endpointTitle;
    juce::Label masterLabel, extraLabel, rateLabel, bufferLabel, modeLabel;
    juce::ComboBox masterBox, extraBox, rateBox, bufferBox, modeBox;
    juce::Label formatInfo;
    juce::TextButton matchButton;
    juce::ToggleButton autostart, tray;
    juce::TextButton quitButton {"Esci da NL Audio Mixer"};
    juce::TextEditor endpoints;
};

//==============================================================================
static juce::StringArray runningProcessNames()
{
    juce::StringArray names;
    const HANDLE snapshot = CreateToolhelp32Snapshot (TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return names;
    PROCESSENTRY32W entry {}; entry.dwSize = sizeof (entry);
    if (Process32FirstW (snapshot, &entry))
        do
        {
            if (entry.th32ProcessID != 0 && entry.th32ProcessID != GetCurrentProcessId())
                names.addIfNotAlreadyThere (juce::String (entry.szExeFile));
        }
        while (Process32NextW (snapshot, &entry));
    CloseHandle (snapshot); names.sort (true); return names;
}

class ProcessPicker : public juce::ComboBox
{
public:
    std::function<void()> onRefresh;
    void showPopup() override
    {
        if (onRefresh) onRefresh();
        juce::ComboBox::showPopup();
    }
};

class SourceEditorPanel : public juce::Component
{
public:
    SourceEditorPanel (const SourceModel* existing, const ProjectModel& p, const Inventory& inv)
        : project (p), inventory (inv)
    {
        setSize (520, 500);

        auto addField = [this] (juce::Label& label, juce::Component& control, const juce::String& text)
        {
            label.setText (text, juce::dontSendNotification);
            label.setFont (uiFont (11.5f));
            label.setColour (juce::Label::textColourId, colMuted());
            label.setJustificationType (juce::Justification::centredLeft);
            addAndMakeVisible (label);
            addAndMakeVisible (control);
        };

        addField (typeLabel, typeBox, "Tipo di sorgente");
        typeBox.addItem ("Ingresso ASIO", 1);
        typeBox.addItem ("Cattura WASAPI", 2);
        typeBox.addItem ("Loopback WASAPI", 3);
        typeBox.addItem ("Applicazione (process loopback)", 4);
        typeBox.addItem ("Tono di test 1 kHz", 5);
        typeBox.addItem ("Uscita NL Return (driver)", 6);
        typeBox.onChange = [this] { updateVisibility(); };

        addField (nameLabel, nameEditor, "Nome");
        nameEditor.setMultiLine (false);
        nameEditor.setReturnKeyStartsNewLine (false);

        addField (driverLabel, driverBox, "Driver ASIO");
        for (int i = 0; i < project.asioDrivers.size(); ++i)
            driverBox.addItem (project.asioDrivers[i], i + 1);
        if (! project.asioDrivers.isEmpty())
            driverBox.setSelectedId (1, juce::dontSendNotification);
        driverBox.onChange = [this] { refreshChannels(); };

        addField (nlPairLabel, nlPairBox, "Coppia NL Return");
        for (int i = 1; i <= kMaxNlEndpoints; ++i)
            nlPairBox.addItem ("NL Return " + juce::String (i), i);
        nlPairBox.setSelectedId (1, juce::dontSendNotification);

        addField (channelLabel, channelBox, "Canali");
        addField (channelsLabel, channelsBox, "Quanti");
        for (int i = 1; i <= 32; ++i)
            channelsBox.addItem (juce::String (i), i);
        channelsBox.setSelectedId (1, juce::dontSendNotification);
        channelsBox.onChange = [this]
        {
            if (typeBox.getSelectedId() == 1)
                refreshChannels();
            else if (typeBox.getSelectedId() == 2 || typeBox.getSelectedId() == 3)
                refreshEndpointChannels();
        };

        addField (endpointLabel, endpointBox, "Endpoint Windows");

        endpointBox.onChange = [this] { refreshEndpointChannels(); };

        addField (processLabel, processEditor, "Processo");
        processEditor.setEditableText (true);
        processEditor.setTextWhenNothingSelected ("Scegli un'app o scrivi es. Zoom.exe");
        processEditor.onRefresh = [this] { refreshProcesses(); };
        refreshProcesses();

        hint.setFont (uiFont (10.0f));
        hint.setColour (juce::Label::textColourId, colMuted());
        hint.setJustificationType (juce::Justification::topLeft);
        hint.setMinimumHorizontalScale (0.85f);
        addAndMakeVisible (hint);

        if (existing != nullptr)
        {
            source = *existing;
            nameEditor.setText (source.name, false);
            driverBox.setText (source.deviceIndex < project.asioDrivers.size()
                                   ? project.asioDrivers[source.deviceIndex] : juce::String(),
                               juce::dontSendNotification);
            channelsBox.setSelectedId (source.channelCount(), juce::dontSendNotification);
            processEditor.setText (source.processName, juce::dontSendNotification);
            endpointBox.setText (source.endpoint, juce::dontSendNotification);
            const int typeId = source.type == "asio" ? 1 : source.type == "capture" ? 2
                             : source.type == "loopback" ? 3 : source.type == "process" ? 4
                             : source.type == "test" ? 5 : 6;
            typeBox.setSelectedId (typeId, juce::dontSendNotification);
            nlPairBox.setSelectedId (juce::jlimit (1, kMaxNlEndpoints, source.driverEndpoint + 1), juce::dontSendNotification);
        }
        else
        {
            source.type = "asio";
            typeBox.setSelectedId (1, juce::dontSendNotification);
        }
        updateVisibility();
        refreshChannels();
        initialising = false;
    }

    void refreshProcesses()
    {
        const auto previous = processEditor.getText();
        const auto names = runningProcessNames();
        processEditor.clear (juce::dontSendNotification);
        for (int i = 0; i < names.size(); ++i)
            processEditor.addItem (names[i], i + 1);
        processEditor.setText (previous, juce::dontSendNotification);
    }

    int selectedCountForTest() const { return channelsBox.getSelectedId(); }
    void setCountForTest (int n) { channelsBox.setSelectedId (n, juce::sendNotificationSync); }

    SourceModel getResult() const
    {
        SourceModel s = source;
        s.name = nameEditor.getText().trim();
        if (s.name.isEmpty())
            s.name = defaultName();
        s.numChannels = channelsBox.getSelectedId() > 0 ? channelsBox.getSelectedId() : 1;
        s.deviceIndex = juce::jmax (0, driverBox.getSelectedId() - 1);
        s.endpoint = endpointBox.getText().trim();
        s.processName = processEditor.getText().trim();
        const int typeId = typeBox.getSelectedId();
        s.type = typeId == 1 ? "asio" : typeId == 2 ? "capture" : typeId == 3 ? "loopback"
                 : typeId == 4 ? "process" : typeId == 6 ? "driver" : "test";
        if (s.type == "driver")
        {
            s.driverEndpoint = juce::jmax (0, nlPairBox.getSelectedId() - 1);
            s.firstChannel = 0;
            s.numChannels = 2;
        }
        else
            s.firstChannel = juce::jmax (0, channelBox.getSelectedId() - 1);
        return s;
    }

    void paint (juce::Graphics& g) override { g.fillAll (juce::Colour (0xff191720)); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (18);
        const int labelWidth = 170;
        const int rowHeight = 30;
        auto row = [&r, labelWidth, rowHeight] (juce::Label& label, juce::Component& control)
        {
            auto area = r.removeFromTop (rowHeight);
            label.setBounds (area.removeFromLeft (labelWidth).withTrimmedTop (6));
            control.setBounds (area.reduced (0, 2));
            r.removeFromTop (4);
        };

        row (typeLabel, typeBox);
        row (nameLabel, nameEditor);
        row (driverLabel, driverBox);
        row (channelLabel, channelBox);
        row (channelsLabel, channelsBox);
        row (endpointLabel, endpointBox);
        row (processLabel, processEditor);
        row (nlPairLabel, nlPairBox);
        r.removeFromTop (6);
        hint.setBounds (r.removeFromTop (44));
    }

private:
    void updateVisibility()
    {
        const int typeId = typeBox.getSelectedId();
        const bool asio = typeId == 1;
        const bool capture = typeId == 2;
        const bool loopback = typeId == 3;
        const bool process = typeId == 4;
        const bool driverType = typeId == 6;
        const bool endpointSource = capture || loopback;

        typeLabel.setVisible (true);
        nameLabel.setVisible (true);
        driverLabel.setVisible (asio);
        driverBox.setVisible (asio);
        channelLabel.setVisible (asio || endpointSource);
        channelBox.setVisible (asio || endpointSource);
        channelsLabel.setVisible (asio || endpointSource);
        channelsBox.setVisible (asio || endpointSource);
        endpointLabel.setVisible (endpointSource);
        endpointBox.setVisible (endpointSource);
        processLabel.setVisible (process);
        processEditor.setVisible (process);
        nlPairLabel.setVisible (driverType);
        nlPairBox.setVisible (driverType);
        channelLabel.setVisible (asio || endpointSource);
        channelBox.setVisible (asio || endpointSource);
        channelsLabel.setVisible (asio || endpointSource);
        channelsBox.setVisible (asio || endpointSource);

        if (endpointSource)
        {
            const auto& list = capture ? inventory.captureEndpoints : inventory.renderEndpoints;
            const auto previous = initialising ? source.endpoint : juce::String();
            endpointBox.clear (juce::dontSendNotification);
            for (int i = 0; i < list.size(); ++i)
                endpointBox.addItem (list[i], i + 1);
            if (previous.isNotEmpty() && ! list.contains (previous))
                endpointBox.addItem (previous, list.size() + 1);
            if (previous.isNotEmpty())
                endpointBox.setText (previous, juce::dontSendNotification);
            if (endpointBox.getSelectedId() == 0 && endpointBox.getNumItems() > 0)
                endpointBox.setSelectedId (1, juce::dontSendNotification);
            refreshEndpointChannels();
        }
        else if (asio)
        {
            refreshChannels();
        }

        hint.setText (asio ? "Scegli il canale e il numero di canali consecutivi dell'endpoint ASIO."
                     : capture ? "Cattura l'ingresso dell'endpoint selezionato (es. il ritorno di un'app o un'uscita virtuale)."
                     : loopback ? "Cattura cio che viene riprodotto sull'endpoint selezionato."
                     : process ? "Acquisisce solo l'audio dell'app indicata, senza catturare il resto del sistema."
                     : driverType ? "NL Return scelto: il router cattura l'audio che un'applicazione invia a questo endpoint virtuale NL."
                     : "Sorgente di prova: un tono a 1 kHz per verificare il percorso senza hardware.",
                   juce::dontSendNotification);

        if (nameEditor.getText().isEmpty())
            nameEditor.setText (defaultName(), false);
        if (asio)
        {
            const auto driver = driverBox.getText();
            auto it = inventory.asioChannels.find (driver);
            if (it == inventory.asioChannels.end() || ! it->second.probed)
                hint.setText ("Driver ASIO non disponibile: apri l'app della scheda o scegli un altro driver.", juce::dontSendNotification);
            else if (it->second.inputs.isEmpty())
                hint.setText ("Il driver non riporta canali di ingresso.", juce::dontSendNotification);
        }
        resized();
    }

    juce::String defaultName() const
    {
        const int typeId = typeBox.getSelectedId();
        if (typeId == 1)
        {
            auto name = channelBox.getText();
            return name.isNotEmpty() ? name : "Ingresso ASIO";
        }
        if (typeId == 2) return "Cattura Windows";
        if (typeId == 3) return "Loopback Windows";
        if (typeId == 4) return "Applicazione";
        if (typeId == 6) return "NL Return " + juce::String (juce::jmax (1, nlPairBox.getSelectedId()));
        return "Tono test";
    }

    void refreshChannelChoices (int maxChannels, const juce::StringArray& names)
    {
        const int selectedCount = channelsBox.getSelectedId();
        const int wantedCount = juce::jlimit (1, juce::jmax (1, maxChannels),
                                              selectedCount > 0 ? selectedCount
                                                                : juce::jmax (1, source.channelCount()));
        channelsBox.clear (juce::dontSendNotification);
        for (int i = 1; i <= juce::jmax (1, maxChannels); ++i)
            channelsBox.addItem (juce::String (i), i);
        channelsBox.setSelectedId (wantedCount, juce::dontSendNotification);

        // One entry per contiguous range ("3-4"): picking both channels of a
        // stereo pair is a single choice, not a start index plus a count.
        const int lastFirst = juce::jmax (0, maxChannels - wantedCount);
        const int previousFirst = juce::jlimit (0, lastFirst, source.firstChannel);
        channelBox.clear (juce::dontSendNotification);
        for (int i = 0; i <= lastFirst; ++i)
        {
            auto label = wantedCount == 1 ? names[i]
                                          : names[i] + " - " + names[i + wantedCount - 1];
            channelBox.addItem (label, i + 1);
        }
        channelBox.setSelectedId (previousFirst + 1, juce::dontSendNotification);
        source.firstChannel = previousFirst;
    }

    void refreshChannels()
    {
        auto driver = driverBox.getText();
        const AsioChannels* channels = nullptr;
        if (auto it = inventory.asioChannels.find (driver); it != inventory.asioChannels.end())
            channels = &it->second;
        const int count = channels != nullptr && ! channels->inputs.isEmpty()
                              ? channels->inputs.size()
                              : juce::jmax (1, source.channelCount());

        juce::StringArray names;
        for (int i = 0; i < count; ++i)
            names.add (channels != nullptr && i < channels->inputs.size()
                           && channels->inputs[i].isNotEmpty()
                           ? channels->inputs[i] : "Ingresso " + juce::String (i + 1));

        if (channels != nullptr)
            for (const auto& pair : findLoopbackPairs (*channels))
                if (pair.inputIndex >= 0 && pair.inputIndex < names.size())
                    names.set (pair.inputIndex, names[pair.inputIndex]
                        + "  [loopback da uscita " + juce::String (pair.outputIndex + 1) + "]");
        refreshChannelChoices (count, names);
    }

    void refreshEndpointChannels()
    {
        const auto endpoint = endpointBox.getText().trim();
        if (endpoint.isEmpty())
            return;

        const bool capture = typeBox.getSelectedId() == 2;
        const int count = endpointChannelCount (inventory, capture, endpoint);

        juce::StringArray names;
        for (int i = 0; i < count; ++i)
            names.add ("Canale " + juce::String (i + 1));

        refreshChannelChoices (count, names);
    }

    ProjectModel project;
    Inventory inventory;
    SourceModel source;
    bool initialising = true;
    juce::Label typeLabel, nameLabel, driverLabel, channelLabel, channelsLabel, endpointLabel, processLabel, nlPairLabel, hint;
    juce::ComboBox typeBox, driverBox, channelBox, channelsBox, endpointBox, nlPairBox;
    ProcessPicker processEditor;
    juce::TextEditor nameEditor;
};

//==============================================================================
class DestinationEditorPanel : public juce::Component
{
public:
    DestinationEditorPanel (const DestinationModel* existing, const ProjectModel& p, const Inventory& inv)
        : project (p), inventory (inv)
    {
        setSize (520, 520);

        auto addField = [this] (juce::Label& label, juce::Component& control, const juce::String& text)
        {
            label.setText (text, juce::dontSendNotification);
            label.setFont (uiFont (11.5f));
            label.setColour (juce::Label::textColourId, colMuted());
            label.setJustificationType (juce::Justification::centredLeft);
            addAndMakeVisible (label);
            addAndMakeVisible (control);
        };

        addField (typeLabel, typeBox, "Tipo di uscita");
        typeBox.addItem ("Uscita WASAPI (render)", 1);
        typeBox.addItem ("Uscita ASIO", 2);
        typeBox.addItem ("Uscita NL Mic (driver)", 3);
        typeBox.onChange = [this] { updateVisibility(); };

        addField (nameLabel, nameEditor, "Nome");
        nameEditor.setMultiLine (false);
        nameEditor.setReturnKeyStartsNewLine (false);

        addField (driverLabel, driverBox, "Driver ASIO");
        for (int i = 0; i < project.asioDrivers.size(); ++i)
            driverBox.addItem (project.asioDrivers[i], i + 1);
        if (! project.asioDrivers.isEmpty())
            driverBox.setSelectedId (1, juce::dontSendNotification);
        driverBox.onChange = [this] { refreshChannels(); };

        addField (nlPairLabel, nlPairBox, "Coppia NL Mic");
        for (int i = 1; i <= kMaxNlEndpoints; ++i)
            nlPairBox.addItem ("NL Mic " + juce::String (i), i);
        nlPairBox.setSelectedId (1, juce::dontSendNotification);

        addField (channelLabel, channelBox, "Canali");
        addField (channelsLabel, channelsBox, "Quanti");
        for (int i = 1; i <= 32; ++i)
            channelsBox.addItem (juce::String (i), i);
        channelsBox.setSelectedId (2, juce::dontSendNotification);
        channelsBox.onChange = [this]
        {
            if (typeBox.getSelectedId() == 2)
                refreshChannels();
            else
                refreshEndpointChannels();
        };

        addField (endpointLabel, endpointBox, "Endpoint Windows");
        for (int i = 0; i < inventory.renderEndpoints.size(); ++i)
            endpointBox.addItem (inventory.renderEndpoints[i], i + 1);
        if (endpointBox.getNumItems() > 0)
            endpointBox.setSelectedId (1, juce::dontSendNotification);
        endpointBox.onChange = [this] { refreshEndpointChannels(); };

        addField (roleLabel, roleBox, "Ruolo nel mixer");
        roleBox.addItem ("Nessun ruolo", 1);
        roleBox.addItem ("Invio remoto (SND)", 2);
        roleBox.addItem ("Monitor (MON)", 3);
        roleBox.setSelectedId (1, juce::dontSendNotification);

        routingLabel.setText ("Sorgenti instradate", juce::dontSendNotification);
        routingLabel.setFont (uiFont (11.5f));
        routingLabel.setColour (juce::Label::textColourId, colMuted());
        addAndMakeVisible (routingLabel);

        allSourcesButton.setButtonText ("Tutte");
        allSourcesButton.onClick = [this] { setAllSources (true); };
        addAndMakeVisible (allSourcesButton);
        noSourcesButton.setButtonText ("Nessuna");
        noSourcesButton.onClick = [this] { setAllSources (false); };
        addAndMakeVisible (noSourcesButton);

        routingViewport.setViewedComponent (&routingHolder, false);
        routingViewport.setScrollBarsShown (true, false);
        addAndMakeVisible (routingViewport);
        buildRoutingList();

        hint.setFont (uiFont (10.0f));
        hint.setColour (juce::Label::textColourId, colMuted());
        hint.setJustificationType (juce::Justification::topLeft);
        hint.setMinimumHorizontalScale (0.85f);
        addAndMakeVisible (hint);

        if (existing != nullptr)
        {
            destination = *existing;
            typeBox.setSelectedId (destination.type == "asio" ? 2 : destination.type == "driver" ? 3 : 1, juce::dontSendNotification);
            nameEditor.setText (destination.name, false);
            driverBox.setText (destination.deviceIndex < project.asioDrivers.size()
                                   ? project.asioDrivers[destination.deviceIndex] : juce::String(),
                               juce::dontSendNotification);
            channelsBox.setSelectedId (destination.channelCount(), juce::dontSendNotification);
            endpointBox.setText (destination.endpoint, juce::dontSendNotification);
            roleBox.setSelectedId (destination.role == "send" ? 2 : destination.role == "monitor" ? 3 : 1,
                                   juce::dontSendNotification);
            nlPairBox.setSelectedId (juce::jlimit (1, kMaxNlEndpoints, destination.driverEndpoint + 1), juce::dontSendNotification);
        }
        else
        {
            typeBox.setSelectedId (1, juce::dontSendNotification);
            roleBox.setSelectedId (1, juce::dontSendNotification);
        }
        updateVisibility();
        if (typeBox.getSelectedId() == 2)
            refreshChannels();
        else
            refreshEndpointChannels();
        initialising = false;
    }

    int selectedCountForTest() const { return channelsBox.getSelectedId(); }
    void setCountForTest (int n) { channelsBox.setSelectedId (n, juce::sendNotificationSync); }

    DestinationModel getResult() const
    {
        DestinationModel d = destination;
        d.name = nameEditor.getText().trim();
        if (d.name.isEmpty()) d.name = typeBox.getSelectedId() == 2 ? "Uscita ASIO"
                                    : typeBox.getSelectedId() == 3 ? "NL Mic " + juce::String (juce::jmax (1, nlPairBox.getSelectedId()))
                                    : "Uscita Windows";
        d.type = typeBox.getSelectedId() == 2 ? "asio" : typeBox.getSelectedId() == 3 ? "driver" : "render";
        d.deviceIndex = juce::jmax (0, driverBox.getSelectedId() - 1);
        if (d.type == "driver")
        {
            d.driverEndpoint = juce::jmax (0, nlPairBox.getSelectedId() - 1);
            d.firstChannel = 0;
            d.numChannels = 2;
        }
        else
        {
            d.firstChannel = juce::jmax (0, channelBox.getSelectedId() - 1);
            d.numChannels = channelsBox.getSelectedId() > 0 ? channelsBox.getSelectedId() : 2;
        }
        d.endpoint = endpointBox.getText().trim();
        d.role = roleBox.getSelectedId() == 2 ? "send" : roleBox.getSelectedId() == 3 ? "monitor" : "none";
        for (int i = 0; i < sourceButtons.size() && i < (int) project.sources.size(); ++i)
        {
            const auto& id = project.sources[(size_t) i].id;
            if (sourceButtons[i]->getToggleState())
                d.excludeSourceIds.removeString (id);
            else if (! d.excludeSourceIds.contains (id))
                d.excludeSourceIds.add (id);
        }
        return d;
    }

    void paint (juce::Graphics& g) override { g.fillAll (juce::Colour (0xff191720)); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (18);
        const int labelWidth = 170;
        const int rowHeight = 30;
        auto row = [&r, labelWidth, rowHeight] (juce::Label& label, juce::Component& control)
        {
            auto area = r.removeFromTop (rowHeight);
            label.setBounds (area.removeFromLeft (labelWidth).withTrimmedTop (6));
            control.setBounds (area.reduced (0, 2));
            r.removeFromTop (4);
        };

        row (typeLabel, typeBox);
        row (nameLabel, nameEditor);
        row (driverLabel, driverBox);
        row (nlPairLabel, nlPairBox);
        row (channelLabel, channelBox);
        row (channelsLabel, channelsBox);
        row (endpointLabel, endpointBox);
        row (roleLabel, roleBox);
        auto routingRow = r.removeFromTop (24);
        routingLabel.setBounds (routingRow.removeFromLeft (140));
        allSourcesButton.setBounds (routingRow.removeFromLeft (64).reduced (2, 1));
        noSourcesButton.setBounds (routingRow.removeFromLeft (74).reduced (2, 1));
        routingViewport.setBounds (r.removeFromTop (110));
        r.removeFromTop (4);
        hint.setBounds (r.removeFromTop (52));
        refreshRoutingLayout();
    }

private:
    void updateVisibility()
    {
        const bool asio = typeBox.getSelectedId() == 2;
        const bool driverType = typeBox.getSelectedId() == 3;
        driverLabel.setVisible (asio);
        driverBox.setVisible (asio);
        nlPairLabel.setVisible (driverType);
        nlPairBox.setVisible (driverType);
        channelLabel.setVisible (! driverType);
        channelBox.setVisible (! driverType);
        channelsLabel.setVisible (! driverType);
        channelsBox.setVisible (! driverType);
        endpointLabel.setVisible (! asio && ! driverType);
        endpointBox.setVisible (! asio && ! driverType);

        if (! asio && initialising && destination.endpoint.isNotEmpty())
        {
            if (! inventory.renderEndpoints.contains (destination.endpoint))
                endpointBox.addItem (destination.endpoint, endpointBox.getNumItems() + 1);
            endpointBox.setText (destination.endpoint, juce::dontSendNotification);
        }

        hint.setText (asio ? "Scrive direttamente sul driver ASIO. Le uscite Apollo restano spente finche non le abiliti qui."
                     : driverType ? "NL Mic scelto: il router alimenta questo endpoint virtuale NL; un'altra applicazione (es. REAPER) lo registra."
                     : "Apre l'endpoint Windows in shared mode: scegli un endpoint virtuale per l'invio remoto e uno fisico per il monitor.",
                   juce::dontSendNotification);

        if (nameEditor.getText().isEmpty())
            nameEditor.setText (asio ? "Uscita ASIO"
                                     : driverType ? "NL Mic " + juce::String (juce::jmax (1, nlPairBox.getSelectedId()))
                                     : "Uscita Windows", false);
        if (asio)
            refreshChannels();
        else if (! driverType)
            refreshEndpointChannels();
        if (asio)
        {
            const auto driver = driverBox.getText();
            auto it = inventory.asioChannels.find (driver);
            if (it == inventory.asioChannels.end() || ! it->second.probed)
                hint.setText ("Driver ASIO non disponibile: apri l'app della scheda o scegli un altro driver.", juce::dontSendNotification);
            else if (it->second.outputs.isEmpty())
                hint.setText ("Il driver non riporta canali di uscita.", juce::dontSendNotification);
        }
        resized();
    }

    void refreshChannelChoices (int maxChannels, const juce::StringArray& names)
    {
        const int wantedCount = juce::jlimit (1, juce::jmax (1, maxChannels),
                                              channelsBox.getSelectedId());
        channelsBox.clear (juce::dontSendNotification);
        for (int i = 1; i <= juce::jmax (1, maxChannels); ++i)
            channelsBox.addItem (juce::String (i), i);
        channelsBox.setSelectedId (wantedCount, juce::dontSendNotification);

        // The channel selector lists every contiguous range that fits, so a
        // stereo pair is one choice ("3-4") instead of a start index the user
        // has to combine mentally with the count.
        const int lastFirst = juce::jmax (0, maxChannels - wantedCount);
        channelBox.clear (juce::dontSendNotification);
        for (int i = 0; i <= lastFirst; ++i)
        {
            auto label = wantedCount == 1 ? names[i]
                                          : names[i] + " - " + names[i + wantedCount - 1];
            channelBox.addItem (label, i + 1);
        }

        const int wantedFirst = juce::jlimit (0, lastFirst, destination.firstChannel);
        channelBox.setSelectedId (wantedFirst + 1, juce::dontSendNotification);
        destination.firstChannel = wantedFirst;
    }

    void refreshEndpointChannels()
    {
        const auto endpoint = endpointBox.getText().trim();
        if (endpoint.isEmpty())
            return;

        const int count = endpointChannelCount (inventory, false, endpoint);
        juce::StringArray names;
        for (int i = 0; i < count; ++i)
            names.add ("Canale " + juce::String (i + 1));

        refreshChannelChoices (count, names);
    }

    void refreshChannels()
    {
        auto driver = driverBox.getText();
        const AsioChannels* channels = nullptr;
        if (auto it = inventory.asioChannels.find (driver); it != inventory.asioChannels.end())
            channels = &it->second;
        const int count = channels != nullptr && ! channels->outputs.isEmpty()
                              ? channels->outputs.size()
                              : juce::jmax (1, destination.channelCount());

        juce::StringArray names;
        for (int i = 0; i < count; ++i)
            names.add (channels != nullptr && i < channels->outputs.size()
                           && channels->outputs[i].isNotEmpty()
                           ? channels->outputs[i] : "Uscita " + juce::String (i + 1));

        if (channels != nullptr)
            for (const auto& pair : findLoopbackPairs (*channels))
                if (pair.outputIndex >= 0 && pair.outputIndex < names.size())
                    names.set (pair.outputIndex, names[pair.outputIndex]
                        + "  [loopback verso ingresso " + juce::String (pair.inputIndex + 1) + "]");
        refreshChannelChoices (count, names);
    }

    void buildRoutingList()
    {
        sourceButtons.clear();
        for (const auto& s : project.sources)
        {
            auto* b = sourceButtons.add (new juce::ToggleButton (s.name));
            b->setToggleState (! destination.excludes (s.id), juce::dontSendNotification);
            b->setColour (juce::ToggleButton::textColourId, colText());
            routingHolder.addAndMakeVisible (b);
        }
        if (sourceButtons.isEmpty())
            routingHolder.addAndMakeVisible (emptyRouting);
        refreshRoutingLayout();
    }

    void setAllSources (bool on)
    {
        for (auto* b : sourceButtons)
            b->setToggleState (on, juce::dontSendNotification);
    }

    void refreshRoutingLayout()
    {
        const int width = juce::jmax (180, routingViewport.getWidth() - 18);
        int y = 2;
        for (auto* b : sourceButtons)
        {
            b->setBounds (4, y, width, 22);
            y += 24;
        }
        if (sourceButtons.isEmpty())
        {
            emptyRouting.setText ("Nessuna sorgente nel progetto.", juce::dontSendNotification);
            emptyRouting.setBounds (4, y, width, 22);
            y += 24;
        }
        routingHolder.setSize (width, juce::jmax (y, 1));
    }

    ProjectModel project;
    Inventory inventory;
    DestinationModel destination;
    bool initialising = true;
    juce::Label typeLabel, nameLabel, driverLabel, channelLabel, channelsLabel, endpointLabel, roleLabel, nlPairLabel, hint;
    juce::ComboBox typeBox, driverBox, channelBox, channelsBox, endpointBox, roleBox, nlPairBox;
    juce::TextEditor nameEditor;
    juce::Label routingLabel, emptyRouting;
    juce::Viewport routingViewport;
    juce::Component routingHolder;
    juce::OwnedArray<juce::ToggleButton> sourceButtons;
    juce::TextButton allSourcesButton, noSourcesButton;
};

//==============================================================================
#include "mixer_remote_setup.h"

class MainComponent : public juce::Component,
                      public juce::Timer
{
public:
    explicit MainComponent (bool offlineTest = false) : offlineMode (offlineTest)
    {
        setLookAndFeel (&lookAndFeel);
        setSize (1180, 720);
        setWantsKeyboardFocus (true);

        title.setText ("NL Audio Mixer", juce::dontSendNotification);
        title.setFont (uiFont (21.0f, true));
        title.setColour (juce::Label::textColourId, colText());
        addAndMakeVisible (title);

        subtitle.setText ("Mixer e routing audio", juce::dontSendNotification);
        subtitle.setFont (uiFont (11.0f));
        subtitle.setColour (juce::Label::textColourId, colMuted());
        addAndMakeVisible (subtitle);

        presetBox.addItem ("Quick Connect", 1);
        presetBox.addItem ("Sessione remota", 2);
        presetBox.addItem ("Personalizzato", 3);
        presetBox.setSelectedId (1, juce::dontSendNotification);
        presetBox.setTooltip ("Profilo rapido: Personalizzato, Remoto o Sessione");
        presetBox.onChange = [this]
        {
            if (loading) return;
            const int id = presetBox.getSelectedId();
            if (id == 1) applyPreset (buildQuickConnect (inventory, preferredDriver));
            else if (id == 2) openRemoteSetup();
        };
        addAndMakeVisible (presetBox);

        startButton.setButtonText ("Avvia");
        startButton.setTooltip ("Avvia o ferma il motore audio");
        startButton.setColour (juce::TextButton::buttonColourId, colAccentDark());
        startButton.setColour (juce::TextButton::textColourOffId, juce::Colours::white);
        startButton.onClick = [this] { toggleEngine(); };
        addAndMakeVisible (startButton);

        settingsButton.setButtonText ("Dispositivi");
        settingsButton.setTooltip ("Scegli driver ASIO, formato e buffer");
        settingsButton.onClick = [this] { openSettings(); };
        addAndMakeVisible (settingsButton);
        refreshButton.setButtonText ("Aggiorna");
        refreshButton.setTooltip ("Rileggi dispositivi e canali");
        refreshButton.setTooltip ("Rileva gli endpoint collegati senza cambiare le rotte o riavviare l'audio.");
        refreshButton.onClick = [this] { refreshInventory (false); };
        addAndMakeVisible (refreshButton);
        setupButton.setButtonText ("Connessione");
        setupButton.setTooltip ("Guida passo-passo per la sessione remota");
        setupButton.onClick = [this] { openRemoteSetup(); };
        addAndMakeVisible (setupButton);
        profileButton.setButtonText ("Profili");
        profileButton.setTooltip ("Salva, carica o gestisci i profili");
        profileButton.onClick = [this] { openProfileMenu(); };
        addAndMakeVisible (profileButton);
        panicButton.setButtonText ("PANIC");
        panicButton.setTooltip ("Silenzia subito tutte le uscite");
        panicButton.setColour (juce::TextButton::buttonColourId, colRed().darker());
        panicButton.onClick = [this]
        {
            for (auto& d : project.destinations) d.muted = true;
            publishLiveChange(); lastLiveWriteMs = 0.0; flushLiveConfig();
            rebuildStrips(); setStatus ("PANIC: tutte le destinazioni sono silenziate", true);
        };
        addAndMakeVisible (panicButton);

        addSourceButton.setButtonText ("+ Sorgente");
        addSourceButton.onClick = [this] { openSourceEditor ({}); };
        addAndMakeVisible (addSourceButton);

        addDestinationButton.setButtonText ("+ Uscita");
        addDestinationButton.onClick = [this] { openDestinationEditor ({}); };
        addAndMakeVisible (addDestinationButton);

        sourceViewport.setScrollBarsShown (true, true);
        sourceViewport.setViewedComponent (&sourceHolder, false);
        addAndMakeVisible (sourceViewport);

        destinationViewport.setScrollBarsShown (true, false);
        destinationViewport.setViewedComponent (&destinationHolder, false);
        addAndMakeVisible (destinationViewport);

        sourceHint.setText ("Nessuna sorgente.\nUsa + Sorgente oppure scegli un preset.",
                            juce::dontSendNotification);
        sourceHint.setFont (uiFont (12.0f));
        sourceHint.setColour (juce::Label::textColourId, colMuted());
        sourceHint.setJustificationType (juce::Justification::centred);
        sourceHint.setInterceptsMouseClicks (false, false);
        sourceHolder.addAndMakeVisible (sourceHint);

        destinationHint.setText ("Nessuna uscita.\nAggiungi un invio o un monitor.",
                                 juce::dontSendNotification);
        destinationHint.setFont (uiFont (11.0f));
        destinationHint.setColour (juce::Label::textColourId, colMuted());
        destinationHint.setJustificationType (juce::Justification::centred);
        destinationHint.setInterceptsMouseClicks (false, false);
        destinationHolder.addAndMakeVisible (destinationHint);

        status.setText ("Ricerca dispositivi audio...", juce::dontSendNotification);
        status.setFont (uiFont (11.5f));
        status.setColour (juce::Label::textColourId, colMuted());
        addAndMakeVisible (status);

        formatLabel.setFont (uiFont (11.0f));
        formatLabel.setColour (juce::Label::textColourId, colMuted());
        formatLabel.setJustificationType (juce::Justification::centredRight);
        addAndMakeVisible (formatLabel);

        sourcesTitle.setText ("SORGENTI", juce::dontSendNotification);
        sourcesTitle.setFont (uiFont (11.0f, true));
        sourcesTitle.setColour (juce::Label::textColourId, colMuted());
        addAndMakeVisible (sourcesTitle);

        destinationsTitle.setText ("USCITE", juce::dontSendNotification);
        destinationsTitle.setFont (uiFont (11.0f, true));
        destinationsTitle.setColour (juce::Label::textColourId, colMuted());
        addAndMakeVisible (destinationsTitle);

        if (! offlineMode)
        {
            createTrayIcon(); loadSession(); refreshInventory(); startTimerHz (30);
        }
    }

    ~MainComponent() override
    {
        stopTimer();
        if (! offlineMode) saveSession();
        engine.stop();
        // Remove the tray icon before the look-and-feel is torn down, otherwise
        // a stale icon can survive the process.
        tray.reset();
        trayReady = false;
        setLookAndFeel (nullptr);
    }

    static bool runUiSelfTest (const juce::File& report)
    {
        report.getParentDirectory().createDirectory();
        dataDirectoryOverride = report.getParentDirectory().getChildFile ("isolated-state");
        MainComponent main (true);
        Inventory inv;
        inv.loaded = true;
        inv.renderEndpoints.add ("Send (Virtual Pair)");
        inv.captureEndpoints.add ("Input (Physical Device)");
        inv.captureEndpoints.add ("Microphone (Virtual Pair)");
        inv.renderChannels[inv.renderEndpoints[0]] = 2;
        inv.captureChannels[inv.captureEndpoints[0]] = 2;
        inv.captureChannels[inv.captureEndpoints[1]] = 2;
        ProjectModel base; base.independentClock = true; base.engineAutostart = false;
        RemoteSetupPanel wizard (base, inv);
        wizard.setLookAndFeel (&main.lookAndFeel);
        ProjectModel ready; juce::String error;
        auto checks = juce::var (new juce::DynamicObject());
        auto* c = checks.getDynamicObject();
        c->setProperty ("wizardDirectReturn", wizard.getResult (ready, error)
            && ready.sources.size() == 1 && ready.destinations.size() == 1 && ready.independentClock);
        // A self-test that claims audioOpened=false must not autostart the engine.
        ready.engineAutostart = false;
        main.inventory = inv; main.project = ready; main.rebuildStrips();
        for (const int width : { 960, 1180, 1600 })
        {
            main.setSize (width, 720);
            bool fits = true;
            for (auto* b : { &main.startButton, &main.settingsButton, &main.refreshButton,
                             &main.setupButton, &main.profileButton, &main.panicButton })
                fits = fits && main.getLocalBounds().contains (b->getBounds()) && b->getWidth() >= 60;
            c->setProperty ("headerFits" + juce::String (width), fits);
        }
        const auto profile = report.getSiblingFile ("ui-profile.json");
        main.saveProfile (profile);
        main.project.sources.clear();
        main.loadProfile (profile);
        c->setProperty ("profileSaveLoadWithoutAudio", main.project.sources.size() == 1
            && main.project.destinations.size() == 1 && ! main.engine.isRunning());
        c->setProperty ("profilePreservesFormat", main.project.rateAuto == ready.rateAuto
            && main.project.bufferAuto == ready.bufferAuto
            && (ready.rateAuto || main.project.sampleRate == ready.sampleRate)
            && (ready.bufferAuto || main.project.bufferSize == ready.bufferSize));
        const auto saved = main.project;
        main.project.sources[0].type = "asio";
        main.project.sources[0].deviceIndex = 7; main.project.sources[0].firstChannel = 9;
        main.project.destinations[0].type = "asio";
        main.project.destinations[0].deviceIndex = 7; main.project.destinations[0].firstChannel = 7;
        main.sanitizeProject();
        c->setProperty ("missingBindingsNotRemapped", main.project.sources[0].deviceIndex == 7
            && main.project.sources[0].firstChannel == 9 && main.project.destinations[0].deviceIndex == 7
            && main.project.destinations[0].firstChannel == 7 && ! main.validateProject (error));
        {
            AsioChannels probe;
            probe.inputs.add ("MIC/LINE/HIZ 1");
            probe.inputs.add ("VIRTUAL 1");
            probe.inputs.add ("VIRTUAL 2");
            probe.outputs.add ("MON L");
            probe.outputs.add ("VIRTUAL 1");
            probe.outputs.add ("VIRTUAL 2");
            const auto pairs = findLoopbackPairs (probe);
            ProjectModel loopProject;
            loopProject.asioDrivers.add ("Test ASIO");
            DestinationModel loopDest;
            const bool loopBuilt = buildLoopbackDestination (loopProject, probe, 0, pairs[0],
                                                             "src-return", loopDest)
                && loopDest.type == "asio" && loopDest.firstChannel == 1
                && loopDest.channelCount() == 1 && loopDest.excludes ("src-return")
                && loopDest.id.isNotEmpty();
            c->setProperty ("loopbackPairsDetected", pairs.size() == 2
                && pairs[0].inputIndex == 1 && pairs[0].outputIndex == 1
                && pairs[1].inputIndex == 2 && pairs[1].outputIndex == 2
                && loopBuilt);
        }
        {
            ProjectModel driverProject;
            driverProject.asioDrivers.add ("Test ASIO");
            SourceModel driverSource;
            driverSource.id = "ds"; driverSource.name = "NL Return 2";
            driverSource.type = "driver"; driverSource.driverEndpoint = 1;
            DestinationModel driverDest;
            driverDest.id = "dd"; driverDest.name = "NL Mic 3";
            driverDest.type = "driver"; driverDest.driverEndpoint = 2;
            SourceEditorPanel sp (&driverSource, driverProject, inv);
            DestinationEditorPanel dp (&driverDest, driverProject, inv);
            const auto sr = sp.getResult();
            const auto dr = dp.getResult();
            ProjectModel driverConfig = driverProject;
            driverConfig.sources.push_back (driverSource);
            driverConfig.destinations.push_back (driverDest);
            juce::String cfgError;
            const auto cfgFile = report.getSiblingFile ("driver-engine.json");
            const bool exported = EngineController::exportConfig (driverConfig, cfgFile, cfgError);
            const auto cfgText = cfgFile.loadFileAsString();
            c->setProperty ("driverEndpointsRoundTrip", sr.type == "driver" && sr.driverEndpoint == 1
                && sr.numChannels == 2 && dr.type == "driver" && dr.driverEndpoint == 2
                && dr.numChannels == 2 && exported && cfgText.contains ("\"driver\"")
                && cfgText.contains ("\"driverEndpoint\""));
        }
        {
            AsioChannels probe;
            for (int i = 1; i <= 8; ++i) probe.inputs.add ("In " + juce::String (i));
            for (int i = 1; i <= 8; ++i) probe.outputs.add ("Out " + juce::String (i));
            Inventory countInv = inv;
            countInv.asioChannels["Test ASIO"] = probe;
            ProjectModel countProject;
            countProject.asioDrivers.add ("Test ASIO");
            SourceModel countSource; countSource.type = "asio"; countSource.numChannels = 1;
            DestinationModel countDest; countDest.type = "asio"; countDest.numChannels = 2;
            SourceEditorPanel sourcePanel (&countSource, countProject, countInv);
            DestinationEditorPanel destPanel (&countDest, countProject, countInv);
            sourcePanel.setCountForTest (4);
            destPanel.setCountForTest (6);
            c->setProperty ("sourceCountPersists", sourcePanel.selectedCountForTest() == 4
                && sourcePanel.getResult().numChannels == 4);
            c->setProperty ("destinationCountPersists", destPanel.selectedCountForTest() == 6
                && destPanel.getResult().numChannels == 6);
        }
        main.project = saved; main.rebuildStrips();
        auto snapshot = [&] (juce::Component& component, const char* filename)
        {
            const auto image = component.createComponentSnapshot (component.getLocalBounds());
            auto stream = report.getSiblingFile (filename).createOutputStream();
            return stream != nullptr && juce::PNGImageFormat().writeImageToStream (image, *stream);
        };
        main.setSize (960, 720);
        c->setProperty ("mainSnapshot", snapshot (main, "mixer-960.png"));
        c->setProperty ("wizardSnapshot", snapshot (wizard, "remote-setup.png"));
        SettingsPanel settings (ready, inv);
        settings.setLookAndFeel (&main.lookAndFeel);
        c->setProperty ("settingsSnapshot", snapshot (settings, "settings.png"));
        bool pass = true;
        for (const auto& value : c->getProperties()) pass = pass && (bool) value.value;
        auto result = juce::var (new juce::DynamicObject());
        result.getDynamicObject()->setProperty ("verdict", pass ? "PASS" : "FAIL");
        result.getDynamicObject()->setProperty ("audioOpened", false);
        result.getDynamicObject()->setProperty ("checks", checks);
        return report.replaceWithText (juce::JSON::toString (result, true)) && pass;
    }

    void paint (juce::Graphics& g) override
    {
        juce::ColourGradient bg (colBackground(), 0.0f, 54.0f, colBackground().brighter (0.035f), 0.0f, (float) getHeight(), false);
        g.setGradientFill (bg);
        g.fillRect (getLocalBounds());
        // Two clear work areas: sources on the left, destinations on the right.
        for (auto* viewport : { &sourceViewport, &destinationViewport })
        {
            const auto panel = viewport->getBounds().toFloat().expanded (4.0f);
            if (! panel.isEmpty())
            {
                g.setColour (colPanel().withAlpha (0.42f));
                g.fillRoundedRectangle (panel, 10.0f);
                g.setColour (colLine().withAlpha (0.55f));
                g.drawRoundedRectangle (panel, 10.0f, 1.0f);
            }
        }
        g.setColour (colPanel().darker (0.35f));
        g.fillRect (0, 0, getWidth(), 54);
        g.setColour (colPanel().darker (0.5f));
        g.fillRect (0, getHeight() - 30, getWidth(), 30);

        juce::ColourGradient headerGlow (colAccent().withAlpha (0.55f), 0.0f, 54.0f,
                                         colPink().withAlpha (0.15f), (float) getWidth(), 54.0f, false);
        g.setGradientFill (headerGlow);
        g.fillRect (0, 52, getWidth(), 2);

        juce::ColourGradient statusGlow (colCyan().withAlpha (0.30f), 0.0f, (float) getHeight() - 30,
                                         colAccent().withAlpha (0.08f), (float) getWidth(),
                                         (float) getHeight() - 30, false);
        g.setGradientFill (statusGlow);
        g.fillRect (0, getHeight() - 32, getWidth(), 2);

        g.setColour (colLine());
        g.drawHorizontalLine (54, 0.0f, (float) getWidth());
        g.drawHorizontalLine (getHeight() - 30, 0.0f, (float) getWidth());
    }

    void resized() override
    {
        auto r = getLocalBounds();
        auto top = r.removeFromTop (54).reduced (14, 0);
        auto brand = top.removeFromLeft (160);
        title.setBounds (brand.removeFromTop (30).withTrimmedTop (8));
        subtitle.setBounds (brand.removeFromTop (16));
        top.removeFromLeft (6);
        presetBox.setBounds (top.removeFromLeft (145).withSizeKeepingCentre (145, 28));
        top.removeFromLeft (8);
        startButton.setBounds (top.removeFromLeft (70).withSizeKeepingCentre (70, 28));
        top.removeFromLeft (6);
        settingsButton.setBounds (top.removeFromLeft (85).withSizeKeepingCentre (85, 28));
        top.removeFromLeft (6);
        refreshButton.setBounds (top.removeFromLeft (75).withSizeKeepingCentre (75, 28));
        top.removeFromLeft (6);
        setupButton.setBounds (top.removeFromLeft (100).withSizeKeepingCentre (100, 28));
        top.removeFromLeft (6);
        profileButton.setBounds (top.removeFromLeft (60).withSizeKeepingCentre (60, 28));
        top.removeFromLeft (6);
        panicButton.setBounds (top.removeFromLeft (60).withSizeKeepingCentre (60, 28));

        auto bottom = r.removeFromBottom (30).reduced (14, 0);
        formatLabel.setBounds (bottom.removeFromRight (330));
        status.setBounds (bottom);

        auto content = r.reduced (12, 8);
        auto sourceHeader = content.removeFromTop (24);
        sourcesTitle.setBounds (sourceHeader.removeFromLeft (90));
        addSourceButton.setBounds (sourceHeader.removeFromLeft (100).reduced (2, 1));

        auto destColumn = content.removeFromRight (330);
        content.removeFromRight (10);

        auto destHeader = destColumn.removeFromTop (24);
        destinationsTitle.setBounds (destHeader.removeFromLeft (90));
        addDestinationButton.setBounds (destHeader.removeFromLeft (100).reduced (2, 1));

        sourceViewport.setBounds (content);
        destinationViewport.setBounds (destColumn);

        layoutStrips();
    }

    void requestClose()
    {
        // The window is hidden, never destroyed: the tray icon is the only way
        // back, and quitting must always be possible from there.  If the tray
        // icon could not be created we quit instead of trapping the user with
        // an invisible window and no way out.
        if (project.closeToTray && trayReady)
        {
            hideToTray();
            return;
        }
        quitApplication();
    }

    void hideToTray()
    {
        if (tray == nullptr)
            return;

        setVisible (false);
        if (auto* window = findParentComponentOfClass<juce::DocumentWindow>())
            window->setVisible (false);

        if (! trayHintShown)
        {
            trayHintShown = true;
            tray->showInfoBubble ("NL Audio Mixer",
                                  "Ridotto nella tray. Clic destro sull'icona NL "
                                  "per riaprire o uscire.");
        }
    }

    void quitApplication()
    {
        // Stop the audio first: the engine is a child process that must not be
        // left running with no GUI to control it.  Then remove the tray icon so
        // no ghost entry survives, and only then leave the dispatch loop.
        if (engine.isRunning() || engine.hasProcess())
            engine.stop();
        saveSession();
        tray.reset();
        trayReady = false;
        juce::JUCEApplication::getInstance()->systemRequestedQuit();
    }

    void showWindow()
    {
        setVisible (true);
        if (auto* window = findParentComponentOfClass<juce::DocumentWindow>())
        {
            window->setVisible (true);
            window->setMinimised (false);
            window->toFront (true);
        }
        if (tray != nullptr)
            tray->hideInfoBubble();
    }

private:
    //==========================================================================
    class DarkLookAndFeel : public juce::LookAndFeel_V4
    {
    public:
        DarkLookAndFeel()
        {
            setColour (juce::ResizableWindow::backgroundColourId, colBackground());
            setColour (juce::TextButton::buttonColourId, colPanelAlt());
            setColour (juce::TextButton::textColourOffId, colText());
            setColour (juce::TextButton::textColourOnId, juce::Colours::white);
            setColour (juce::ComboBox::backgroundColourId, colPanelAlt());
            setColour (juce::ComboBox::textColourId, colText());
            setColour (juce::ComboBox::outlineColourId, colLine());
            setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff2a2438));
            setColour (juce::PopupMenu::textColourId, colText());
            setColour (juce::PopupMenu::highlightedBackgroundColourId, colAccentDark());
            setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
            setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff14111c));
            setColour (juce::TextEditor::textColourId, colText());
            setColour (juce::TextEditor::outlineColourId, colLine());
            setColour (juce::Label::textColourId, colText());
            setColour (juce::ToggleButton::textColourId, colText());
            setColour (juce::ToggleButton::tickColourId, colAccent());
            setColour (juce::AlertWindow::backgroundColourId, juce::Colour (0xff1b1826));
            setColour (juce::AlertWindow::textColourId, colText());
            setColour (juce::AlertWindow::outlineColourId, colLine());
        }
    };

    class TrayIcon : public juce::SystemTrayIconComponent
    {
    public:
        std::function<void()> onLeft, onRight;
        std::function<void()> onDoubleClick;

        void mouseDown (const juce::MouseEvent& e) override
        {
            // JUCE clears the button flags before delivering the UP event, so
            // the button that opened the interaction is remembered here.
            // Without this the right-click branch in mouseUp never runs and the
            // tray menu - the only way back when the window is hidden - is
            // unreachable, which is exactly the bug that trapped the app.
            pressedRight = e.mods.isRightButtonDown();
        }

        void mouseUp (const juce::MouseEvent&) override
        {
            const bool wasRight = pressedRight;
            pressedRight = false;

            if (wasRight)
            {
                if (onRight) onRight();
                return;
            }

            if (onLeft) onLeft();
        }

        void mouseDoubleClick (const juce::MouseEvent&) override
        {
            if (onDoubleClick) onDoubleClick();
            else if (onLeft) onLeft();
        }

    private:
        bool pressedRight = false;
    };

    // Menu shown by the tray button.  It is a member so it stays alive for the
    // whole (asynchronous) popup, and it is the guaranteed way out: "Esci"
    // quits regardless of the close-to-tray setting.
    juce::PopupMenu trayMenu;

    //==========================================================================
    void createTrayIcon()
    {
        tray = std::make_unique<TrayIcon>();
        juce::Image icon (juce::Image::ARGB, 32, 32, true);
        {
            juce::Graphics g (icon);
            g.setColour (juce::Colour (0xff5b4a9e));
            g.fillEllipse (1.0f, 1.0f, 30.0f, 30.0f);
            g.setColour (juce::Colour (0xff8f7ae0));
            g.fillEllipse (6.0f, 6.0f, 20.0f, 20.0f);
            g.setColour (juce::Colour (0xff66b8c4));
            g.drawEllipse (1.0f, 1.0f, 30.0f, 30.0f, 2.0f);
            g.setColour (juce::Colours::white);
            g.setFont (uiFont (12.0f, true));
            g.drawText ("NL", icon.getBounds(), juce::Justification::centred);
        }

        // setIconImage() is what registers the icon with the shell and creates
        // the hidden window that receives tray clicks; getNativeHandle() being
        // non-null afterwards is the proof that hiding the main window will be
        // reversible.
        tray->setIconImage (icon, icon);
        tray->setIconTooltip ("NL Audio Mixer");
        tray->setVisible (true);
        trayReady = tray->getNativeHandle() != nullptr;

        tray->onLeft = [this] { showWindow(); };
        tray->onDoubleClick = [this] { showWindow(); };
        tray->onRight = [this] { showTrayMenu(); };
    }

    // Rebuilt on every right-click so its labels match the live engine state.
    void showTrayMenu()
    {
        if (! trayReady)
            return;

        trayMenu.clear();
        trayMenu.addItem (1, "Mostra NL Audio Mixer");
        trayMenu.addItem (2, engine.isRunning() ? "Ferma motore" : "Avvia motore");
        trayMenu.addSeparator();
        trayMenu.addItem (3, "Esci da NL Audio Mixer");

        // Target the current mouse position instead of a component: a tray
        // icon's JUCE window has no screen bounds, so a target component would
        // place the menu off-screen or refuse to show it at all.  withMousePosition
        // is exactly the documented way to show a tray context menu.
        trayMenu.showMenuAsync (juce::PopupMenu::Options()
                                    .withMousePosition()
                                    .withMinimumWidth (230),
                                [this] (int result)
                                {
                                    if (result == 1)
                                    {
                                        showWindow();
                                    }
                                    else if (result == 2)
                                    {
                                        toggleEngine();
                                    }
                                    else if (result == 3)
                                    {
                                        // Quitting must never depend on the
                                        // setting that hides the window.
                                        quitApplication();
                                    }
                                });
    }

    //==========================================================================
    static ProjectModel buildQuickConnect (const Inventory& inv, const juce::String& driver)
    {
        ProjectModel p;
        p.name = "Quick Connect";
        p.preset = "quick";
        p.asioDrivers.clear();
        if (driver.isNotEmpty()) p.asioDrivers.add (driver);
        p.independentClock = driver.isEmpty();
        p.sampleRate = 48000.0;
        p.bufferSize = 256;

        SourceModel mic;
        mic.id = "s1";
        mic.name = friendlyInputName (inv, driver, 0);
        mic.type = driver.isNotEmpty() ? "asio" : "capture";
        if (driver.isEmpty()) mic.endpoint = findPhysicalEndpoint (inv.captureEndpoints, {});
        mic.firstChannel = 0;
        mic.numChannels = 1;
        p.sources.push_back (mic);

        const auto cable = findVirtualCablePair (inv.renderEndpoints, inv.captureEndpoints);
        if (cable.render.isNotEmpty())
        {
            DestinationModel send;
            send.id = "d1";
            send.name = "Invio remoto";
            send.type = "render";
            send.endpoint = cable.render;
            send.numChannels = juce::jmin (2, endpointChannelCount (inv, false, cable.render));
            send.role = "send";
            p.destinations.push_back (send);
        }
        return p;
    }

    static ProjectModel buildRemoteSession (const Inventory& inv, const juce::String& driver)
    {
        ProjectModel p;
        p.name = "Sessione remota";
        p.preset = "remote";
        p.asioDrivers.clear();
        if (driver.isNotEmpty()) p.asioDrivers.add (driver);
        p.independentClock = driver.isEmpty();
        p.sampleRate = 48000.0;
        p.bufferSize = 256;

        SourceModel mic;
        mic.id = "s1";
        mic.name = friendlyInputName (inv, driver, 0);
        mic.type = driver.isNotEmpty() ? "asio" : "capture";
        if (driver.isEmpty()) mic.endpoint = findPhysicalEndpoint (inv.captureEndpoints, {});
        mic.firstChannel = 0;
        mic.numChannels = 1;
        p.sources.push_back (mic);

        SourceModel remote;
        remote.id = "s2";
        remote.name = "Ritorno remoto";
        // The capture side of the send cable contains our own outgoing mix.
        // Ask for the actual remote app instead of treating that as a return.
        remote.type = "process";
        const auto cable = findVirtualCablePair (inv.renderEndpoints, inv.captureEndpoints);
        remote.numChannels = 2;
        p.sources.push_back (remote);

        DestinationModel send;
        send.id = "d1";
        send.name = "Invio remoto";
        send.type = "render";
        send.endpoint = cable.render;
        send.numChannels = send.endpoint.isEmpty()
                               ? 2 : juce::jmin (2, endpointChannelCount (inv, false, send.endpoint));
        send.role = "send";
        send.excludeSourceIds.add ("s2");
        p.destinations.push_back (send);

        DestinationModel monitor;
        monitor.id = "d2";
        monitor.name = "Monitor cuffie";
        monitor.type = "render";
        monitor.endpoint = findPhysicalEndpoint (inv.renderEndpoints, vendorHintForDriver (driver));
        monitor.numChannels = monitor.endpoint.isEmpty()
                                  ? 2 : juce::jmin (2, endpointChannelCount (inv, false, monitor.endpoint));
        monitor.role = "monitor";
        // Preserve Console/direct hardware monitoring until software monitoring
        // is explicitly enabled, avoiding a duplicate remote return.
        monitor.muted = true;
        p.destinations.push_back (monitor);
        return p;
    }

    //==========================================================================
    void loadSession()
    {
        auto file = appDataDirectory().getChildFile ("session.json");
        if (! file.existsAsFile())
            return;
        auto parsed = juce::JSON::parse (file);
        ProjectModel p;
        juce::String error;
        if (projectFromVar (parsed, p, error))
        {
            project = p;
            loading = true;
            presetBox.setSelectedId (project.preset == "quick" ? 1 : project.preset == "remote" ? 2 : 3,
                                     juce::dontSendNotification);
            loading = false;
        }
    }

    void saveSession()
    {
        auto file = appDataDirectory().getChildFile ("session.json");
        auto temp = appDataDirectory().getChildFile ("session.tmp.json");
        if (temp.replaceWithText (juce::JSON::toString (projectToVar (project), false, 4)))
            temp.replaceFileIn (file);
        sessionDirty = false;
    }

    void refreshInventory (bool initial = true)
    {
        if (inventoryRefreshing)
            return;
        inventoryRefreshing = true;
        refreshButton.setEnabled (false);
        setStatus ("Ricerca dispositivi audio...");
        juce::Component::SafePointer<MainComponent> safe (this);
        auto configuredDrivers = project.asioDrivers;
        auto knownChannels = inventory.asioChannels;
        const bool discoverMaster = initial && project.sources.empty() && project.destinations.empty()
                                    && ! project.independentClock;
        const bool probeConfigured = initial && ! project.independentClock;
        juce::Thread::launch ([safe, configuredDrivers, knownChannels, initial, discoverMaster, probeConfigured]
        {
            Inventory inv;
            inv.asioChannels = knownChannels;
            juce::String output;
            int exitCode = 0;
            if (runRouterCommand ({ "--list" }, 12000, output, exitCode))
            {
                inv.asioDrivers = sectionItems (output, "ASIO devices");
                inv.renderEndpoints = sectionItems (output, "WASAPI render endpoints");
                inv.captureEndpoints = sectionItems (output, "WASAPI capture endpoints");
                inv.loaded = true;
            }

            juce::String endpointInfo;
            if (runRouterCommand ({ "--endpoint-info" }, 12000, endpointInfo, exitCode))
            {
                auto lines = juce::StringArray::fromLines (endpointInfo);
                for (auto line : lines)
                {
                    if (! line.contains ("|"))
                        continue;
                    auto parts = juce::StringArray::fromTokens (line, "|", "");
                    if (parts.size() < 4)
                        continue;
                    auto name = parts[parts.size() - 1].trim();
                    auto channels = parts[1].trim().getIntValue();
                    if (line.startsWith ("render"))
                        inv.renderChannels[name] = channels;
                    else if (line.startsWith ("capture"))
                        inv.captureChannels[name] = channels;
                }
            }

            juce::String driver;
            // Probe the drivers already used by the project first: their channel
            // names are needed to validate the saved routing.
            for (const auto& configured : configuredDrivers)
            {
                if (! probeConfigured || configured.isEmpty() || ! inv.asioDrivers.contains (configured))
                    continue;
                auto channels = probeAsioChannels (configured);
                inv.asioChannels[configured] = channels;
                if (driver.isEmpty() && ! channels.inputs.isEmpty())
                    driver = configured;
            }

            // If the saved master has no I/O (e.g. Apollo disconnected), walk the
            // priority list and pick the first ASIO device that actually reports
            // channels.  Bounded so a machine with many dead ASIO entries cannot
            // stall the UI for minutes.
            if (driver.isEmpty() && discoverMaster)
            {
                int attempts = 0;
                for (const auto& candidate : driverPriority (inv.asioDrivers))
                {
                    if (inv.asioChannels.find (candidate) != inv.asioChannels.end())
                    {
                        if (! inv.asioChannels[candidate].inputs.isEmpty())
                        {
                            driver = candidate;
                            break;
                        }
                        continue;
                    }
                    if (++attempts > 6)
                        break;
                    auto channels = probeAsioChannels (candidate);
                    inv.asioChannels[candidate] = channels;
                    if (! channels.inputs.isEmpty())
                    {
                        driver = candidate;
                        break;
                    }
                }
            }

            if (driver.isEmpty() && discoverMaster)
            {
                for (const auto& candidate : driverPriority (inv.asioDrivers))
                    if (inv.asioChannels.find (candidate) != inv.asioChannels.end()
                        && hasIo (inv.asioChannels[candidate]))
                    {
                        driver = candidate;
                        break;
                    }
            }
            if (driver.isEmpty() && discoverMaster)
                driver = chooseDefaultAsioDriver (inv.asioDrivers);

            juce::MessageManager::callAsync ([safe, inv, driver, initial]() mutable
            {
                if (safe != nullptr)
                    safe->inventoryReady (inv, driver, initial);
            });
        });
    }

    void inventoryReady (Inventory inv, juce::String driver, bool initial)
    {
        inventoryRefreshing = false;
        refreshButton.setEnabled (true);
        if (! inv.loaded)
        {
            setStatus ("Inventario non disponibile. Controlla NLMatrixRouter e riprova Aggiorna.", true);
            return;
        }
        inventory = inv;
        if (! initial)
        {
            setStatus ("Dispositivi aggiornati: " + juce::String (inventory.captureEndpoints.size())
                       + " ingressi, " + juce::String (inventory.renderEndpoints.size()) + " uscite Windows");
            return;
        }
        preferredDriver = driver;
        // Preserve device identities and channel indices when hardware disappears.
        // Substituting another interface would silently retarget saved routes.
        if (project.hasAsio()) preferredDriver = project.asioDrivers[0];
        if (project.independentClock) preferredDriver.clear();
        sanitizeProject();

        if (project.sources.empty() && project.destinations.empty())
        {
            project = buildQuickConnect (inventory, preferredDriver);
            loading = true;
            presetBox.setSelectedId (1, juce::dontSendNotification);
            loading = false;
        }

        if (project.asioDrivers.isEmpty())
        {
            project.independentClock = true;
            setStatus ("Pronto - Solo Windows, clock indipendente");
        }
        else
        {
            juce::String info = "Pronto - " + project.asioDrivers[0];
            if (auto it = inventory.asioChannels.find (project.asioDrivers[0]);
                it != inventory.asioChannels.end())
            {
                if (! it->second.inputs.isEmpty())
                    info << " (" << it->second.inputs.size() << " ingressi)";
                else
                    info << " (nessun ingresso disponibile)";
            }
            info << " - " << inventory.renderEndpoints.size() << " uscite Windows";
            setStatus (info, project.asioDrivers.isEmpty());
        }

        rebuildStrips();
        saveSession();
        if (project.engineAutostart)
            startEngine();
    }

    //==========================================================================
    void sanitizeProject()
    {
        // "Auto" means 0 in the engine config.  Keep the model consistent so a
        // session saved while following the card never pins a stale rate.
        if (project.rateAuto) project.sampleRate = 0.0;
        if (project.bufferAuto) project.bufferSize = 0;

        // Geometry and identities are preserved while offline. Opening an old
        // profile on a smaller interface must not redirect channel 10 to 1.
        for (auto& s : project.sources)
            s.driverEndpoint = juce::jlimit (0, kMaxNlEndpoints - 1, s.driverEndpoint);
        for (auto& d : project.destinations)
        {
            d.driverEndpoint = juce::jlimit (0, kMaxNlEndpoints - 1, d.driverEndpoint);
            for (int i = d.excludeSourceIds.size(); --i >= 0;)
            {
                const auto id = d.excludeSourceIds[i];
                bool found = false;
                for (const auto& s : project.sources)
                    found = found || s.id == id;
                if (! found)
                    d.excludeSourceIds.remove (i);
            }
        }
    }

    bool validateProject (juce::String& error) const
    {
        if (project.sources.empty())
        {
            error = "Aggiungi almeno una sorgente.";
            return false;
        }
        if (project.destinations.empty())
        {
            error = "Aggiungi almeno un'uscita.";
            return false;
        }

        for (const auto& s : project.sources)
        {
            if (s.type == "asio")
            {
                if (s.deviceIndex < 0 || s.deviceIndex >= project.asioDrivers.size()
                    || project.asioDrivers[s.deviceIndex].isEmpty())
                {
                    error = "La sorgente \"" + s.name + "\" usa un driver ASIO non configurato.";
                    return false;
                }
                auto it = inventory.asioChannels.find (project.asioDrivers[s.deviceIndex]);
                if (s.firstChannel < 0 || (it != inventory.asioChannels.end() && ! it->second.inputs.isEmpty()
                    && s.firstChannel + s.channelCount() > it->second.inputs.size()))
                {
                    error = "Canali non disponibili per la sorgente \"" + s.name + "\". Seleziona i canali corretti.";
                    return false;
                }
                if (it != inventory.asioChannels.end() && it->second.inputs.isEmpty())
                {
                    error = "Il driver ASIO \"" + project.asioDrivers[s.deviceIndex]
                            + "\" non riporta ingressi. Controlla il dispositivo e riapri Dispositivi.";
                    return false;
                }
            }
            else if ((s.type == "capture" || s.type == "loopback") && s.endpoint.isEmpty())
            {
                error = "La sorgente \"" + s.name + "\" non ha un endpoint Windows.";
                return false;
            }
            else if (s.type == "process" && s.processName.isEmpty())
            {
                error = "La sorgente \"" + s.name + "\" non indica il processo da catturare.";
                return false;
            }
            else if (s.type == "driver" && (s.driverEndpoint < 0 || s.driverEndpoint >= kMaxNlEndpoints))
            {
                error = "La sorgente \"" + s.name + "\" usa un endpoint NL non valido (1..4).";
                return false;
            }
        }

        for (const auto& d : project.destinations)
        {
            if (d.type == "render" && d.endpoint.isEmpty())
            {
                error = "L'uscita \"" + d.name + "\" non ha un endpoint Windows.";
                return false;
            }
            if (d.type == "driver" && (d.driverEndpoint < 0 || d.driverEndpoint >= kMaxNlEndpoints))
            {
                error = "L'uscita \"" + d.name + "\" usa un endpoint NL non valido (1..4).";
                return false;
            }
            if (d.type == "asio")
            {
                if (d.deviceIndex < 0 || d.deviceIndex >= project.asioDrivers.size()
                    || project.asioDrivers[d.deviceIndex].isEmpty())
                {
                    error = "L'uscita \"" + d.name + "\" usa un driver ASIO non configurato.";
                    return false;
                }
                auto it = inventory.asioChannels.find (project.asioDrivers[d.deviceIndex]);
                if (d.firstChannel < 0 || (it != inventory.asioChannels.end() && ! it->second.outputs.isEmpty()
                    && d.firstChannel + d.channelCount() > it->second.outputs.size()))
                {
                    error = "Canali non disponibili per l'uscita \"" + d.name + "\". Seleziona i canali corretti.";
                    return false;
                }
                if (it != inventory.asioChannels.end() && it->second.outputs.isEmpty())
                {
                    error = "Il driver ASIO \"" + project.asioDrivers[d.deviceIndex]
                            + "\" non riporta uscite. Controlla il dispositivo e riapri Dispositivi.";
                    return false;
                }
            }
        }
        return true;
    }

    //==========================================================================
    void rebuildStrips()
    {
        presetBox.setSelectedId (project.preset == "quick" ? 1 : project.preset == "remote" ? 2 : 3,
                                 juce::dontSendNotification);
        sourceStrips.clear();
        destinationStrips.clear();

        for (auto& s : project.sources)
        {
            auto* strip = new SourceStrip (s);
            strip->onGainChanged = [this] (const juce::String& id, float db) { changeSourceGain (id, db); };
            strip->onMuteChanged = [this] (const juce::String& id, bool muted) { changeSourceMute (id, muted); };
            strip->onPolarityChanged = [this] (const juce::String& id, bool pol) { changeSourcePolarity (id, pol); };
            strip->onPanChanged = [this] (const juce::String& id, float pan) { changeSourcePan (id, pan); };
            strip->onCreateLoopback = [this] (const juce::String& id) { createLoopbackForSource (id); };
            strip->onRoutingChanged = [this] (const juce::String& id, const juce::String& role, bool on)
            {
                changeRouting (id, role, on);
            };
            strip->onEdit = [this] (const juce::String& id) { editSource (id); };
            strip->onRemove = [this] (const juce::String& id) { removeSource (id); };
            sourceStrips.add (strip);
            sourceHolder.addAndMakeVisible (strip);
        }

        for (auto& d : project.destinations)
        {
            auto* strip = new DestinationStrip (d);
            strip->onGainChanged = [this] (const juce::String& id, float db) { changeDestinationGain (id, db); };
            strip->onMuteChanged = [this] (const juce::String& id, bool muted) { changeDestinationMute (id, muted); };
            strip->onEdit = [this] (const juce::String& id) { editDestination (id); };
            strip->onMixMinusRequested = [this] (const juce::String& id) { showMixMinus (id); };
            destinationStrips.add (strip);
            destinationHolder.addAndMakeVisible (strip);
        }

        sourcesTitle.setText ("SORGENTI  -  " + juce::String ((int) project.sources.size()), juce::dontSendNotification);
        destinationsTitle.setText ("USCITE  -  " + juce::String ((int) project.destinations.size()), juce::dontSendNotification);
        updateRoutingButtons();
        layoutStrips();
        resized();
    }

    void updateRoutingButtons()
    {
        for (int i = 0; i < sourceStrips.size() && i < (int) project.sources.size(); ++i)
        {
            const auto& s = project.sources[(size_t) i];
            bool hasSend = false, hasMonitor = false;
            bool sendOn = false, monitorOn = false;
            for (const auto& d : project.destinations)
            {
                if (d.role == "send")
                {
                    hasSend = true;
                    sendOn = sendOn || ! d.excludes (s.id);
                }
                else if (d.role == "monitor")
                {
                    hasMonitor = true;
                    monitorOn = monitorOn || ! d.excludes (s.id);
                }
            }
            sourceStrips[i]->setRouting (hasSend, hasSend && sendOn,
                                         hasMonitor, hasMonitor && monitorOn);
        }
    }

    void layoutStrips()
    {
        const int stripWidth = 152;
        const int gap = 8;
        const int stripHeight = juce::jlimit (380, 560, sourceViewport.getHeight() - gap * 2);
        sourceHolder.setSize (juce::jmax (sourceViewport.getWidth(),
                                          (int) sourceStrips.size() * (stripWidth + gap) + gap),
                              juce::jmax (sourceViewport.getHeight(), stripHeight + gap * 2));
        int x = gap;
        for (auto* strip : sourceStrips)
        {
            strip->setBounds (x, gap, stripWidth, stripHeight);
            x += stripWidth + gap;
        }
        sourceHint.setVisible (sourceStrips.isEmpty());
        sourceHint.setBounds (sourceHolder.getLocalBounds().reduced (20));

        const int destHeight = 132;
        const int destContentHeight = (int) destinationStrips.size() * (destHeight + gap) + gap;
        destinationHolder.setSize (juce::jmax (280, destinationViewport.getWidth() - 10),
                                   juce::jmax (destinationViewport.getHeight(), destContentHeight));
        int y = gap;
        for (auto* strip : destinationStrips)
        {
            strip->setBounds (0, y, destinationHolder.getWidth(), destHeight);
            y += destHeight + gap;
        }
        destinationHint.setVisible (destinationStrips.isEmpty());
        destinationHint.setBounds (destinationHolder.getLocalBounds().reduced (20));
    }

    //==========================================================================
    void applyPreset (const ProjectModel& p)
    {
        project = p;
        project.engineAutostart = true;
        saveSession();
        rebuildStrips();
        restartEngine ("Preset caricato");
    }

    void toggleEngine()
    {
        if (engine.isRunning() || engine.hasProcess())
            stopEngine();
        else
            startEngine();
    }

    void startEngine()
    {
        sanitizeProject();
        juce::String error;
        if (! validateProject (error))
        {
            setStatus (error, true);
            return;
        }
        if (! engine.start (project, error))
        {
            setStatus (error, true);
            return;
        }
        engineErrorShown = false;
        setStatus ("Avvio motore...");
        startButton.setButtonText ("Ferma");
    }

    void stopEngine()
    {
        engine.stop();
        engineWasHealthy = false;
        engineHealthy = false;
        setStatus ("Motore fermo");
        startButton.setButtonText ("Avvia");
        formatLabel.setText ("", juce::dontSendNotification);
        for (auto* strip : sourceStrips) strip->setMeterLevels (0.0f, 0.0f);
        for (auto* strip : destinationStrips) strip->setMeterLevel (0.0f);
    }

    void restartEngine (const juce::String& reason)
    {
        const bool wasRunning = engine.isRunning() || engine.hasProcess();
        engine.stop();
        engineWasHealthy = false;
        engineHealthy = false;
        if (wasRunning || project.engineAutostart)
        {
            sanitizeProject();
            juce::String error;
            if (! validateProject (error))
            {
                setStatus (error, true);
                startButton.setButtonText ("Avvia");
                return;
            }
            if (! engine.start (project, error))
            {
                setStatus (error, true);
                startButton.setButtonText ("Avvia");
                return;
            }
            startButton.setButtonText ("Ferma");
            setStatus (reason + " - avvio motore...");
        }
        else
        {
            setStatus (reason);
        }
    }

    //==========================================================================
    void publishLiveChange()
    {
        // Fader drags fire hundreds of events per second.  Mark the document
        // dirty and let the 30 Hz timer coalesce writes: the router polls the
        // file every 200 ms anyway, so more frequent writes only burn disk.
        liveDirty = true;
        sessionDirty = true;
    }

    void flushLiveConfig()
    {
        if (! liveDirty)
            return;

        const double now = juce::Time::getMillisecondCounterHiRes();
        if (now - lastLiveWriteMs < 45.0)
            return;

        liveDirty = false;
        lastLiveWriteMs = now;
        if (! engine.isRunning())
            return;

        juce::String error;
        if (! engine.writeConfig (project, error))
            setStatus (error, true);
    }

    void changeSourceGain (const juce::String& id, float db)
    {
        for (auto& s : project.sources)
            if (s.id == id) { s.gainDb = db; break; }
        publishLiveChange();
    }

    void changeSourceMute (const juce::String& id, bool muted)
    {
        for (auto& s : project.sources)
            if (s.id == id) { s.muted = muted; break; }
        publishLiveChange();
    }

    void changeSourcePolarity (const juce::String& id, bool polarity)
    {
        for (auto& s : project.sources)
            if (s.id == id) { s.polarity = polarity; break; }
        publishLiveChange();
    }

    void changeSourcePan (const juce::String& id, float pan)
    {
        for (auto& s : project.sources)
            if (s.id == id) { s.pan = juce::jlimit (-1.0f, 1.0f, pan); break; }
        publishLiveChange();
    }

    void createLoopbackForSource (const juce::String& sourceId)
    {
        const SourceModel* src = nullptr;
        for (const auto& s : project.sources)
            if (s.id == sourceId) src = &s;
        if (src == nullptr || src->type != "asio")
        {
            setStatus ("Loopback disponibile solo per sorgenti ASIO.", true);
            return;
        }
        if (inventory.asioChannels.find (project.asioDrivers[src->deviceIndex]) == inventory.asioChannels.end())
        {
            setStatus ("Apri il driver ASIO una volta (Aggiorna) per leggere i canali.", true);
            return;
        }
        const auto& channels = inventory.asioChannels[project.asioDrivers[src->deviceIndex]];
        LoopbackPair pair;
        bool found = false;
        for (const auto& candidate : findLoopbackPairs (channels))
            if (candidate.inputIndex == src->firstChannel)
            {
                pair = candidate;
                found = true;
                break;
            }
        if (! found)
        {
            setStatus ("Questo ingresso non ha un'uscita loopback omonima.", true);
            return;
        }
        for (const auto& d : project.destinations)
            if (d.type == "asio" && d.deviceIndex == src->deviceIndex && d.firstChannel == pair.outputIndex)
            {
                setStatus ("Uscita loopback gia' presente per questo canale.", true);
                return;
            }
        DestinationModel destination;
        if (! buildLoopbackDestination (project, channels, src->deviceIndex, pair, src->id, destination))
        {
            setStatus ("Impossibile creare l'uscita loopback.", true);
            return;
        }
        project.destinations.push_back (destination);
        saveSession();
        rebuildStrips();
        restartEngine ("Loopback creato: " + pair.name);
    }

    void changeDestinationGain (const juce::String& id, float db)
    {
        if (auto* d = project.findDestination (id)) d->gainDb = db;
        publishLiveChange();
    }

    void changeDestinationMute (const juce::String& id, bool muted)
    {
        if (auto* d = project.findDestination (id)) d->muted = muted;
        publishLiveChange();
    }

    void changeRouting (const juce::String& sourceId, const juce::String& role, bool included)
    {
        bool changed = false;
        for (auto& dest : project.destinations)
        {
            if (dest.role != role)
                continue;
            changed = true;
            if (included)
                dest.excludeSourceIds.removeString (sourceId);
            else if (! dest.excludeSourceIds.contains (sourceId))
                dest.excludeSourceIds.add (sourceId);
        }
        if (! changed)
            return;
        for (int i = 0; i < destinationStrips.size() && i < (int) project.destinations.size(); ++i)
            destinationStrips[i]->setModel (project.destinations[(size_t) i]);
        updateRoutingButtons();
        publishLiveChange();
    }

    //==========================================================================
    void openRemoteSetup()
    {
        auto panel = std::make_shared<RemoteSetupPanel> (project, inventory);
        auto* window = new juce::AlertWindow ("Connessione alla piattaforma", {}, juce::MessageBoxIconType::NoIcon);
        window->addCustomComponent (panel.get());
        window->addButton ("Applica connessione", 1, juce::KeyPress (juce::KeyPress::returnKey));
        window->addButton ("Annulla", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        juce::Component::SafePointer<MainComponent> safe (this);
        window->enterModalState (true, juce::ModalCallbackFunction::create ([safe, panel] (int code)
        {
            if (safe == nullptr || code != 1) return;
            ProjectModel next; juce::String error;
            if (! panel->getResult (next, error)) { safe->setStatus (error, true); return; }
            safe->profileFile = {};
            safe->applySettings (std::move (next));
        }), true);
    }

    void openProfileMenu()
    {
        juce::PopupMenu menu;
        menu.addItem (1, "Carica profilo...");
        menu.addItem (2, "Salva profilo con nome...");
        menu.addItem (3, "Salva", profileFile != juce::File());
        menu.addSeparator();
        menu.addItem (4, "Esporta configurazione motore...");
        juce::Component::SafePointer<MainComponent> safe (this);
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&profileButton), [safe] (int choice)
        {
            if (safe == nullptr || choice == 0) return;
            if (choice == 3) { safe->saveProfile (safe->profileFile); return; }
            safe->chooseProfileFile (choice);
        });
    }

    void saveProfile (const juce::File& file)
    {
        juce::TemporaryFile temp (file);
        if (! temp.getFile().replaceWithText (juce::JSON::toString (projectToVar (project), false, 4))
            || ! temp.overwriteTargetFileWithTemporary())
        {
            setStatus ("Impossibile salvare il profilo.", true); return;
        }
        profileFile = file;
        setStatus ("Profilo salvato: " + file.getFileName());
    }

    void loadProfile (const juce::File& file)
    {
        ProjectModel next; juce::String error;
        if (! projectFromVar (juce::JSON::parse (file), next, error))
        {
            setStatus ("Profilo non valido: " + error, true); return;
        }
        juce::Component::SafePointer<MainComponent> safe (this);
        auto apply = [safe, next, file] (int confirmed) mutable
        {
            if (safe == nullptr || ! confirmed) return;
            safe->profileFile = file;
            safe->engine.stop();
            safe->project = std::move (next);
            safe->preferredDriver = safe->project.hasAsio() ? safe->project.asioDrivers[0] : juce::String();
            safe->sanitizeProject(); safe->rebuildStrips(); safe->saveSession();
            // Loading selects a profile; starting it remains a separate action.
            safe->startButton.setButtonText ("Avvia");
            safe->setStatus ("Profilo caricato. Premi Avvia per attivare il routing.");
        };
        const bool outputs = std::any_of (next.destinations.begin(), next.destinations.end(), [] (const auto& d) { return d.type == "asio" && ! d.muted; });
        if (outputs)
            juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::WarningIcon, "Uscite ASIO nel profilo",
                "Questo profilo contiene uscite ASIO abilitate. Controllale prima di premere Avvia.",
                "Carica", "Annulla", this, juce::ModalCallbackFunction::create (std::move (apply)));
        else apply (1);
    }

    void chooseProfileFile (int operation)
    {
        const bool opening = operation == 1;
        const auto presets = juce::File::getSpecialLocation (juce::File::currentExecutableFile)
                                 .getParentDirectory().getChildFile ("Presets");
        const auto start = opening && presets.isDirectory()
                               ? presets
                               : (profileFile != juce::File()
                                      ? profileFile
                                      : juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                                            .getChildFile ("NL-sessione.json"));
        fileChooser = std::make_unique<juce::FileChooser> (opening ? "Carica profilo NL" : "Salva configurazione NL", start, "*.json");
        const int chooserFlags = opening ? juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                                  : juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting;
        juce::Component::SafePointer<MainComponent> safe (this);
        fileChooser->launchAsync (chooserFlags, [safe, operation] (const juce::FileChooser& chooser)
        {
            if (safe == nullptr) return;
            const auto file = chooser.getResult();
            if (file == juce::File()) return;
            if (operation == 1) safe->loadProfile (file);
            else if (operation == 2) safe->saveProfile (file);
            else
            {
                juce::String error;
                const bool ok = EngineController::exportConfig (safe->project, file, error);
                safe->setStatus (ok ? "Configurazione motore esportata." : error, ! ok);
            }
        });
    }

    void openSettings()
    {
        auto panel = std::make_shared<SettingsPanel> (project, inventory);
        panel->onQuit = [this]
        {
            // Close the settings window first, then quit: quitting while a
            // modal alert is open leaves the app hanging in the modal loop.
            if (auto* window = findParentComponentOfClass<juce::AlertWindow>())
                window->exitModalState (0);
            quitApplication();
        };

        auto* window = new juce::AlertWindow ("Dispositivi audio", {}, juce::MessageBoxIconType::NoIcon);
        window->addCustomComponent (panel.get());
        window->addButton ("Applica", 1, juce::KeyPress (juce::KeyPress::returnKey));
        window->addButton ("Annulla", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        window->enterModalState (true,
            juce::ModalCallbackFunction::create ([this, panel] (int result)
            {
                if (result == 1)
                    applySettings (panel->getResult());
            }), true);
    }

    void applySettings (ProjectModel next)
    {
        juce::StringArray missing;
        for (const auto& driver : next.asioDrivers)
            if (driver.isNotEmpty() && inventory.asioChannels.find (driver) == inventory.asioChannels.end())
                missing.add (driver);

        if (missing.isEmpty())
        {
            commitSettings (std::move (next));
            return;
        }

        setStatus ("Lettura canali ASIO...");
        juce::Component::SafePointer<MainComponent> safe (this);
        auto inv = inventory;
        const bool wasRunning = engine.isRunning() || engine.hasProcess();
        if (wasRunning)
            engine.stop();
        engineWasHealthy = false;
        juce::Thread::launch ([safe, next, missing, inv, wasRunning]() mutable
        {
            for (const auto& driver : missing)
                inv.asioChannels[driver] = probeAsioChannels (driver);
            juce::MessageManager::callAsync ([safe, next, inv, wasRunning]() mutable
            {
                if (safe != nullptr)
                {
                    safe->inventory = inv;
                    safe->commitSettings (std::move (next));
                    if (wasRunning && ! safe->engine.isRunning())
                        safe->startEngine();
                }
            });
        });
    }

    void commitSettings (ProjectModel next)
    {
        const bool formatChanged = next.asioDrivers != project.asioDrivers
                                   || next.independentClock != project.independentClock
                                   || std::abs (next.sampleRate - project.sampleRate) > 0.5
                                   || next.bufferSize != project.bufferSize
                                   || next.rateAuto != project.rateAuto
                                   || next.bufferAuto != project.bufferAuto
                                   || next.engineMode != project.engineMode;
        project = std::move (next);
        preferredDriver = project.independentClock || ! project.hasAsio()
                              ? juce::String() : project.asioDrivers[0];
        sanitizeProject();
        saveSession();
        rebuildStrips();
        if (formatChanged)
            restartEngine ("Impostazioni applicate");
        else
        {
            updateRoutingButtons();
            publishLiveChange();
            setStatus ("Impostazioni salvate");
        }
    }

    void openSourceEditor (const juce::String& sourceId)
    {
        const SourceModel* existing = nullptr;
        for (const auto& s : project.sources)
            if (s.id == sourceId)
                existing = &s;

        auto panel = std::make_shared<SourceEditorPanel> (existing, project, inventory);
        auto* window = new juce::AlertWindow (existing == nullptr ? "Nuova sorgente" : "Modifica sorgente",
                                              {}, juce::MessageBoxIconType::NoIcon);
        window->addCustomComponent (panel.get());
        window->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
        window->addButton ("Annulla", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        window->enterModalState (true,
            juce::ModalCallbackFunction::create ([this, panel, sourceId] (int result)
            {
                if (result != 1)
                    return;
                auto next = panel->getResult();
                if (sourceId.isEmpty())
                {
                    next.id = project.uniqueSourceId();
                    project.sources.push_back (next);
                }
                else
                {
                    for (auto& s : project.sources)
                        if (s.id == sourceId) { next.id = s.id; s = next; break; }
                }
                project.preset = "custom";
                loading = true;
                presetBox.setSelectedId (3, juce::dontSendNotification);
                loading = false;
                saveSession();
                rebuildStrips();
                restartEngine ("Sorgente aggiornata");
            }), true);
    }

    void editSource (const juce::String& id) { openSourceEditor (id); }

    void removeSource (const juce::String& id)
    {
        if (project.sources.size() <= 1)
        {
            setStatus ("Rimuovi prima l'uscita o aggiungi un'altra sorgente.", true);
            return;
        }
        project.sources.erase (std::remove_if (project.sources.begin(), project.sources.end(),
                                               [&id] (const SourceModel& s) { return s.id == id; }),
                               project.sources.end());
        for (auto& d : project.destinations)
            d.excludeSourceIds.removeString (id);
        project.preset = "custom";
        loading = true;
        presetBox.setSelectedId (3, juce::dontSendNotification);
        loading = false;
        saveSession();
        rebuildStrips();
        restartEngine ("Sorgente rimossa");
    }

    void openDestinationEditor (const juce::String& destinationId)
    {
        const DestinationModel* existing = nullptr;
        for (const auto& d : project.destinations)
            if (d.id == destinationId)
                existing = &d;

        auto panel = std::make_shared<DestinationEditorPanel> (existing, project, inventory);
        auto* window = new juce::AlertWindow (existing == nullptr ? "Nuova uscita" : "Modifica uscita",
                                              {}, juce::MessageBoxIconType::NoIcon);
        window->addCustomComponent (panel.get());
        window->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
        window->addButton ("Annulla", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        window->enterModalState (true,
            juce::ModalCallbackFunction::create ([this, panel, destinationId] (int result)
            {
                if (result != 1)
                    return;
                auto next = panel->getResult();
                if (destinationId.isEmpty())
                {
                    next.id = project.uniqueDestinationId();
                    project.destinations.push_back (next);
                }
                else
                {
                    for (auto& d : project.destinations)
                        if (d.id == destinationId) { next.id = d.id; d = next; break; }
                }
                project.preset = "custom";
                loading = true;
                presetBox.setSelectedId (3, juce::dontSendNotification);
                loading = false;
                saveSession();
                rebuildStrips();
                restartEngine ("Uscita aggiornata");
            }), true);
    }

    void editDestination (const juce::String& id) { openDestinationEditor (id); }

    void showMixMinus (const juce::String& destinationId)
    {
        auto* dest = project.findDestination (destinationId);
        if (dest == nullptr)
            return;
        juce::PopupMenu menu;
        for (int i = 0; i < (int) project.sources.size(); ++i)
        {
            const auto& s = project.sources[(size_t) i];
            menu.addItem (i + 1, s.name, true, ! dest->excludes (s.id));
        }
        menu.addSeparator();
        menu.addItem (1000, "Includi tutte");
        menu.showMenuAsync (juce::PopupMenu::Options(),
                            [this, destinationId] (int result)
                            {
                                auto* d = project.findDestination (destinationId);
                                if (d == nullptr || result == 0)
                                    return;
                                if (result == 1000)
                                    d->excludeSourceIds.clear();
                                else if (result >= 1 && result <= (int) project.sources.size())
                                {
                                    const auto id = project.sources[(size_t) (result - 1)].id;
                                    if (d->excludeSourceIds.contains (id))
                                        d->excludeSourceIds.removeString (id);
                                    else
                                        d->excludeSourceIds.add (id);
                                }
                                for (int i = 0; i < destinationStrips.size() && i < (int) project.destinations.size(); ++i)
                                    destinationStrips[i]->setModel (project.destinations[(size_t) i]);
                                updateRoutingButtons();
                                publishLiveChange();
                            });
    }

    //==========================================================================
    void setStatus (const juce::String& text, bool isError = false)
    {
        status.setText (text, juce::dontSendNotification);
        status.setColour (juce::Label::textColourId, isError ? colRed() : colMuted());
        lastStatus = text;
        lastStatusError = isError;
    }

    void timerCallback() override
    {
        flushLiveConfig();

        juce::var meters;
        if (engine.telemetry().readLastMeters (meters))
        {
            auto* object = meters.getDynamicObject();
            if (object != nullptr)
            {
                if (auto* nodes = object->getProperty ("nodes").getArray())
                {
                    offlineNodes.clear();
                    for (const auto& nodeVar : *nodes)
                    {
                        if (auto* node = nodeVar.getDynamicObject())
                        {
                            const auto id = node->getProperty ("id").toString();
                            if (! (bool) node->getProperty ("online"))
                            {
                                for (const auto& s : project.sources)
                                    if (s.id == id && s.enabled && ! s.muted) offlineNodes.add (s.name);
                                for (const auto& d : project.destinations)
                                    if (d.id == id && ! d.muted) offlineNodes.add (d.name);
                            }
                            const auto peakL = (float) node->getProperty ("l").toString().getDoubleValue();
                            const auto peakR = (float) node->getProperty ("r").toString().getDoubleValue();
                            const auto rmsL = node->hasProperty ("rmsL")
                                                  ? (float) node->getProperty ("rmsL").toString().getDoubleValue()
                                                  : peakL;
                            const auto rmsR = node->hasProperty ("rmsR")
                                                  ? (float) node->getProperty ("rmsR").toString().getDoubleValue()
                                                  : peakR;
                            const float peak = juce::jmax (peakL, peakR);
                            const float rms = juce::jmax (rmsL, rmsR);
                            // The bar follows true RMS, not the 100 ms peak, so
                            // it holds a stable loudness reading. The number
                            // remains the peak and the peak-hold tick is above.
                            const float level = juce::jlimit (0.0f, 1.0f,
                                meterNormFromDb (rms));
                            meterLevels[id] = level;
                            meterDb[id] = peak;
                            std::array<float, 2> channelLevels { 0.0f, 0.0f };
                            if (auto* channelArray = node->getProperty ("channels").getArray())
                            {
                                for (int ch = 0; ch < 2 && ch < channelArray->size(); ++ch)
                                    channelLevels[(size_t) ch] = meterNormFromDb (
                                        gainToDb ((float) channelArray->getUnchecked (ch)));
                                if (channelArray->size() == 1)
                                    channelLevels[1] = channelLevels[0];
                            }
                            meterChannelLevels[id] = channelLevels;
                        }
                    }
                }
                const auto rate = (double) object->getProperty ("engineRate");
                const auto buffer = (int) object->getProperty ("engineBuffer");
                if (rate > 0.0) actualRate = rate;
                if (buffer > 0) actualBuffer = buffer;
                const auto frames = (juce::int64) object->getProperty ("framesProcessed");
                if (frames != lastTelemetryFrames)
                {
                    lastTelemetryFrames = frames;
                    lastTelemetryProgressMs = juce::Time::getMillisecondCounterHiRes();
                }
                if (auto* devices = object->getProperty ("devices").getArray())
                {
                    for (const auto& dv : *devices)
                    {
                        if (auto* d = dv.getDynamicObject())
                        {
                            if (d->getProperty ("clockMaster").toString() == "1"
                                || d->getProperty ("id").toString() == "main")
                            {
                                const double deviceRate = d->getProperty ("rate").toString().getDoubleValue();
                                const int deviceBuffer = d->getProperty ("buffer").toString().getIntValue();
                                if (deviceRate > 0.0) actualRate = deviceRate;
                                if (deviceBuffer > 0) actualBuffer = deviceBuffer;
                            }
                        }
                    }
                }
                engineHealthy = (bool) object->getProperty ("engineHealthy");
                const auto state = object->getProperty ("engineState").toString();
                if (state.isNotEmpty())
                    engineStateText = state;
            }
        }

        for (int i = 0; i < sourceStrips.size() && i < (int) project.sources.size(); ++i)
        {
            const auto& s = project.sources[(size_t) i];
            auto it = meterChannelLevels.find (s.id);
            sourceStrips[i]->setMeterLevels (it != meterChannelLevels.end() ? it->second[0] : 0.0f,
                                             it != meterChannelLevels.end() ? it->second[1] : 0.0f);
            auto dbit = meterDb.find (s.id);
            if (dbit != meterDb.end()) sourceStrips[i]->setDbText (dbit->second);
        }
        for (int i = 0; i < destinationStrips.size() && i < (int) project.destinations.size(); ++i)
        {
            const auto& d = project.destinations[(size_t) i];
            auto it = meterLevels.find (d.id);
            destinationStrips[i]->setMeterLevel (it != meterLevels.end() ? it->second : 0.0f);
            auto dbit = meterDb.find (d.id);
            if (dbit != meterDb.end()) destinationStrips[i]->setPeakDb (dbit->second);
        }

        if (engine.isRunning() && ! offlineNodes.isEmpty())
            setStatus ("Dispositivo offline: " + offlineNodes.joinIntoString (", ") + ". Riconnessione in corso.", true);
        else if (engine.isRunning() && lastTelemetryProgressMs > 0.0
                 && juce::Time::getMillisecondCounterHiRes() - lastTelemetryProgressMs > 1500.0)
        {
            engineHealthy = false;
            setStatus ("Nessun avanzamento audio: controlla il dispositivo e riavvia il motore.", true);
        }
        else if (engine.isRunning() && engineHealthy && (! engineWasHealthy || wasOffline))
        {
            juce::String ready = "Motore attivo";
            if (actualRate > 0.0)
                ready << " - " << juce::String (actualRate / 1000.0, 1) << " kHz";
            if (! project.asioDrivers.isEmpty())
                ready << " - " << project.asioDrivers[0];
            setStatus (ready);
        }
        engineWasHealthy = engine.isRunning() && engineHealthy;
        wasOffline = ! offlineNodes.isEmpty();

        if (engine.hasProcess() && ! engine.isRunning())
        {
            engineWasHealthy = false;
            const int code = engine.exitCode();
            const auto tail = engine.outputTail (1200);
            engine.stop();
            startButton.setButtonText ("Avvia");
            if (! engineErrorShown)
            {
                engineErrorShown = true;
                juce::String message = "Il motore si e' fermato (codice " + juce::String (code) + ").";
                if (code == 3) message = "Driver ASIO non trovato. Controlla Dispositivi.";
                else if (code == 5) message = "Impossibile aprire il driver ASIO (gia' in uso da un'altra app?).";
                else if (code == 24) message = "Frequenza ASIO non disponibile: scegli un altro formato.";
                else if (code == 7) message = "Configurazione rifiutata dal motore: controlla canali e driver.";
                if (tail.containsIgnoreCase ("ASIO") && message.length() < 40)
                    message += " " + tail.fromLastOccurrenceOf ("\n", false, false).trim();
                setStatus (message, true);
            }
        }

        if (engine.isRunning())
        {
            juce::String fmt;
            if (actualRate > 0.0)
                fmt << juce::String (actualRate / 1000.0, 1) << " kHz - "
                    << (actualBuffer > 0 ? juce::String (actualBuffer) : juce::String ("?")) << " campioni";
            if (! offlineNodes.isEmpty())
                fmt << " - endpoint offline";
            else if (engineHealthy)
                fmt << " - motore attivo";
            else
                fmt << " - avvio";
            if (project.independentClock || ! project.hasAsio())
                fmt << " - clock indipendente";
            else if (project.rateAuto && project.bufferAuto)
                fmt << " - segue la scheda";
            else if (project.rateAuto)
                fmt << " - frequenza auto";
            else if (project.bufferAuto)
                fmt << " - buffer auto";
            formatLabel.setText (fmt, juce::dontSendNotification);
            formatLabel.setTooltip (actualRate > 0.0 && actualBuffer > 0
                ? "Periodo di blocco: " + juce::String (actualBuffer * 1000.0 / actualRate, 2)
                    + " ms. Non e' la latenza totale: si aggiungono hardware, SRC, code degli endpoint e piattaforma."
                : juce::String());
            if (startButton.getButtonText() != "Ferma")
                startButton.setButtonText ("Ferma");
        }
        else
        {
            formatLabel.setText ("", juce::dontSendNotification);
            if (startButton.getButtonText() != "Avvia")
                startButton.setButtonText ("Avvia");
        }

        if (sessionDirty && juce::Time::getMillisecondCounterHiRes() - lastLiveWriteMs > 1500.0)
            saveSession();
    }

    //==========================================================================
    DarkLookAndFeel lookAndFeel;
    juce::Label title, subtitle, status, formatLabel, sourcesTitle, destinationsTitle;
    juce::Label sourceHint, destinationHint;
    juce::ComboBox presetBox;
    juce::TextButton startButton, settingsButton, refreshButton, addSourceButton, addDestinationButton;
    juce::TextButton setupButton, profileButton, panicButton;
    juce::File profileFile;
    std::unique_ptr<juce::FileChooser> fileChooser;
    juce::Viewport sourceViewport, destinationViewport;
    juce::Component sourceHolder, destinationHolder;
    juce::OwnedArray<SourceStrip> sourceStrips;
    juce::OwnedArray<DestinationStrip> destinationStrips;
    std::unique_ptr<TrayIcon> tray;
    EngineController engine;
    ProjectModel project;
    Inventory inventory;
    juce::String preferredDriver;
    std::map<juce::String, float> meterLevels;
    std::map<juce::String, float> meterDb;
    std::map<juce::String, std::array<float, 2>> meterChannelLevels;
    double actualRate = 0.0;
    int actualBuffer = 0;
    bool engineHealthy = false;
    bool engineWasHealthy = false;
    bool wasOffline = false;
    juce::StringArray offlineNodes;
    juce::int64 lastTelemetryFrames = -1;
    double lastTelemetryProgressMs = 0.0;
    juce::String engineStateText;
    juce::String lastStatus;
    bool lastStatusError = false;
    bool engineErrorShown = false;
    bool loading = false;
    bool inventoryRefreshing = false;
    bool offlineMode = false;
    bool liveDirty = false;
    bool sessionDirty = false;
    bool trayReady = false;
    bool trayHintShown = false;
    double lastLiveWriteMs = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};

} // namespace nlmixer

//==============================================================================
class MixerApplication : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return nlmixer::kAppName; }
    const juce::String getApplicationVersion() override { return nlmixer::kAppVersion; }
    bool moreThanOneInstanceAllowed() override
    {
        const auto command = getCommandLineParameters();
        return command.contains ("--export-engine-config") || command.contains ("--create-remote-profile")
               || command.contains ("--ui-selftest");
    }

    void initialise (const juce::String& commandLine) override
    {
        auto args = juce::StringArray::fromTokens (commandLine, true);
        args.removeEmptyStrings();
        for (auto& arg : args) arg = arg.unquoted();
        if (args.contains ("--ui-selftest"))
        {
            const bool ok = args.size() == 2 && args[0] == "--ui-selftest"
                && nlmixer::MainComponent::runUiSelfTest (juce::File::getCurrentWorkingDirectory().getChildFile (args[1]));
            setApplicationReturnValue (ok ? 0 : 2); quit(); return;
        }
        if (args.contains ("--create-remote-profile"))
        {
            bool ok = args.size() == 3 && args[0] == "--create-remote-profile";
            if (ok)
            {
                const auto root = juce::JSON::parse (juce::File::getCurrentWorkingDirectory().getChildFile (args[1]));
                if (auto* object = root.getDynamicObject())
                {
                    nlmixer::RemoteSetupSpec spec;
                    spec.inputBackend = object->getProperty ("inputBackend").toString();
                    spec.inputDevice = object->getProperty ("inputDevice").toString();
                    spec.sendRender = object->getProperty ("sendRender").toString();
                    spec.firstChannel = (int) object->getProperty ("firstChannel");
                    spec.channelCount = object->hasProperty ("channelCount") ? (int) object->getProperty ("channelCount") : 1;
                    spec.sendChannels = object->hasProperty ("sendChannels") ? (int) object->getProperty ("sendChannels") : 2;
                    spec.returnMode = object->hasProperty ("returnMode") ? object->getProperty ("returnMode").toString() : "direct";
                    spec.returnDevice = object->getProperty ("returnDevice").toString();
                    nlmixer::ProjectModel base, result;
                    base.rateAuto = base.bufferAuto = ! (bool) object->getProperty ("manualFormat");
                    base.sampleRate = base.rateAuto ? 0.0 : (double) object->getProperty ("sampleRate");
                    base.bufferSize = base.bufferAuto ? 0 : (int) object->getProperty ("buffer");
                    base.engineAutostart = false;
                    if (object->hasProperty ("engineMode")) base.engineMode = object->getProperty ("engineMode").toString();
                    juce::String error;
                    ok = nlmixer::makeRemoteProject (spec, base, result, error);
                    if (ok)
                    {
                        const auto output = juce::File::getCurrentWorkingDirectory().getChildFile (args[2]);
                        juce::TemporaryFile temp (output);
                        ok = temp.getFile().replaceWithText (juce::JSON::toString (nlmixer::projectToVar (result), false, 4))
                             && temp.overwriteTargetFileWithTemporary();
                    }
                }
                else ok = false;
            }
            setApplicationReturnValue (ok ? 0 : 2); quit(); return;
        }
        if (args.contains ("--export-engine-config"))
        {
            juce::String error;
            nlmixer::ProjectModel p;
            bool ok = args.size() == 3 && args[0] == "--export-engine-config";
            if (ok)
            {
                const auto input = juce::File::getCurrentWorkingDirectory().getChildFile (args[1]);
                const auto output = juce::File::getCurrentWorkingDirectory().getChildFile (args[2]);
                ok = input.existsAsFile()
                     && nlmixer::projectFromVar (juce::JSON::parse (input), p, error)
                     && nlmixer::EngineController::exportConfig (p, output, error);
            }
            setApplicationReturnValue (ok ? 0 : 2);
            quit();
            return;
        }
        mainWindow = std::make_unique<MainWindow> (getApplicationName());
    }

    void shutdown() override
    {
        // The main window owns the mixer, which stops the engine in its
        // destructor.  Clearing it here is what actually ends the process.
        mainWindow = nullptr;
    }

    void systemRequestedQuit() override
    {
        // Reached from the tray "Esci", the window close button when close-to-
        // tray is off, and the OS session end.  The window may already be
        // hidden, so this must never be conditional on it.
        quit();
    }

    void anotherInstanceStarted (const juce::String&) override
    {
        if (mainWindow != nullptr)
        {
            if (auto* content = dynamic_cast<nlmixer::MainComponent*> (mainWindow->getContentComponent()))
                content->showWindow();
        }
    }

private:
    class MainWindow : public juce::DocumentWindow
    {
    public:
        explicit MainWindow (juce::String name)
            : DocumentWindow (name, nlmixer::colBackground(), DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (new nlmixer::MainComponent(), true);
            setResizable (true, true);
            setResizeLimits (960, 620, 2400, 1600);
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
        }

        void closeButtonPressed() override
        {
            if (auto* content = dynamic_cast<nlmixer::MainComponent*> (getContentComponent()))
                content->requestClose();
            else
                juce::JUCEApplication::getInstance()->systemRequestedQuit();
        }
    };

    std::unique_ptr<MainWindow> mainWindow;
};

START_JUCE_APPLICATION (MixerApplication)
