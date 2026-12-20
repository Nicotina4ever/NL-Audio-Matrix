#pragma once

// Included inside nlmixer after the project/inventory/editor declarations.
struct RemoteSetupSpec
{
    juce::String inputBackend { "asio" }, inputDevice, sendRender, returnMode { "direct" }, returnDevice;
    int firstChannel = 0, channelCount = 1, sendChannels = 2;
};

static bool makeRemoteProject (const RemoteSetupSpec& spec, const ProjectModel& base,
                               ProjectModel& result, juce::String& error)
{
    if ((spec.inputBackend != "asio" && spec.inputBackend != "capture")
        || spec.inputDevice.isEmpty() || spec.sendRender.isEmpty()
        || spec.firstChannel < 0 || spec.channelCount <= 0 || spec.channelCount > 32
        || spec.sendChannels < 1 || spec.sendChannels > 32)
    {
        error = "Scegli ingresso, canali e destinazione Windows per l'invio.";
        return false;
    }
    if (spec.returnMode != "direct" && spec.returnMode != "process" && spec.returnMode != "capture")
    {
        error = "Modalita' di ritorno non valida.";
        return false;
    }
    if (spec.returnMode != "direct" && spec.returnDevice.isEmpty())
    {
        error = "Scegli il processo o l'endpoint del ritorno, oppure il ritorno diretto.";
        return false;
    }
    result = base;
    result.name = "Sessione remota";
    result.preset = "custom";
    result.sources.clear();
    result.destinations.clear();
    result.asioDrivers.clear();
    result.independentClock = spec.inputBackend != "asio";
    if (! result.independentClock) result.asioDrivers.add (spec.inputDevice);
    SourceModel local;
    local.id = "local"; local.name = "Ingresso locale"; local.type = spec.inputBackend;
    local.firstChannel = spec.firstChannel; local.numChannels = spec.channelCount;
    if (spec.inputBackend == "capture") local.endpoint = spec.inputDevice;
    result.sources.push_back (local);
    DestinationModel send;
    send.id = "send"; send.name = "Invio alla piattaforma"; send.type = "render";
    send.endpoint = spec.sendRender; send.role = "send"; send.numChannels = spec.sendChannels;
    if (spec.returnMode != "direct")
    {
        SourceModel remote;
        remote.id = "remote"; remote.name = "Ritorno remoto"; remote.type = spec.returnMode;
        remote.numChannels = 2;
        if (remote.type == "process") remote.processName = spec.returnDevice;
        else remote.endpoint = spec.returnDevice;
        result.sources.push_back (remote);
        send.excludeSourceIds.add (remote.id);
    }
    // Direct return requires no software monitor and no captured remote source.
    // Users add an explicit monitor/other send using the normal editor if needed.
    result.destinations.push_back (send);
    return true;
}

class RemoteSetupPanel final : public juce::Component
{
public:
    RemoteSetupPanel (const ProjectModel& p, const Inventory& inv) : base (p), inventory (inv)
    {
        setSize (650, 490);
        add (backendLabel, backend, "Ingresso locale");
        backend.addItem ("ASIO", 1); backend.addItem ("Capture Windows (senza ASIO)", 2);
        backend.setSelectedId (base.hasAsio() && ! base.independentClock ? 1 : 2, juce::dontSendNotification);
        add (inputLabel, input, "Dispositivo ingresso");
        add (firstLabel, first, "Primo canale");
        add (countLabel, count, "Numero canali");
        add (sendLabel, send, "Invio: render Windows");
        for (int i = 0; i < inventory.renderEndpoints.size(); ++i) send.addItem (inventory.renderEndpoints[i], i + 1);
        const auto pair = findVirtualCablePair (inventory.renderEndpoints, inventory.captureEndpoints);
        send.setText (pair.render, juce::dontSendNotification);
        add (returnLabel, returnMode, "Ritorno della piattaforma");
        returnMode.addItem ("Diretto alla scheda (nessuna cattura NL)", 1);
        returnMode.addItem ("Cattura applicazione / processo", 2);
        returnMode.addItem ("Capture Windows dedicato", 3);
        returnMode.setSelectedId (1, juce::dontSendNotification);
        add (returnDeviceLabel, returnDevice, "Processo / endpoint ritorno");
        returnDevice.setEditableText (true);
        returnDevice.onRefresh = [this]
        {
            if (returnMode.getSelectedId() != 2) return;
            const auto previous = returnDevice.getText();
            const auto names = runningProcessNames();
            returnDevice.clear (juce::dontSendNotification);
            for (int i = 0; i < names.size(); ++i) returnDevice.addItem (names[i], i + 1);
            returnDevice.setText (previous, juce::dontSendNotification);
        };
        info.setFont (uiFont (11.0f));
        info.setColour (juce::Label::textColourId, colMuted());
        info.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (info);
        backend.onChange = [this] { refreshInputs(); };
        input.onChange = [this] { refreshChannels(); };
        first.onChange = [this] { refreshCount(); };
        returnMode.onChange = [this] { refreshReturn(); };
        send.onChange = [this] { refreshInfo(); };
        refreshInputs(); refreshReturn();
    }
    bool getResult (ProjectModel& result, juce::String& error) const
    {
        RemoteSetupSpec spec;
        spec.inputBackend = backend.getSelectedId() == 1 ? "asio" : "capture";
        spec.inputDevice = input.getText(); spec.sendRender = send.getText();
        spec.firstChannel = juce::jmax (0, first.getSelectedId() - 1);
        spec.channelCount = count.getSelectedId();
        spec.sendChannels = endpointChannelCount (inventory, false, spec.sendRender);
        spec.returnMode = returnMode.getSelectedId() == 1 ? "direct" : returnMode.getSelectedId() == 2 ? "process" : "capture";
        spec.returnDevice = returnDevice.getText().trim();
        if (spec.returnMode == "capture")
        {
            const auto pair = findVirtualCablePair (inventory.renderEndpoints, inventory.captureEndpoints);
            if (pair.render == spec.sendRender && pair.capture == spec.returnDevice && pair.capture.isNotEmpty())
            {
                error = "Il capture del cavo d'invio contiene il tuo mix. Scegli un ritorno distinto.";
                return false;
            }
        }
        return makeRemoteProject (spec, base, result, error);
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (16);
        auto row = [&] (juce::Label& l, juce::Component& c)
        {
            auto line = r.removeFromTop (37); l.setBounds (line.removeFromLeft (185)); c.setBounds (line.reduced (0, 3));
        };
        row (backendLabel, backend); row (inputLabel, input); row (firstLabel, first); row (countLabel, count);
        row (sendLabel, send); row (returnLabel, returnMode); row (returnDeviceLabel, returnDevice);
        r.removeFromTop (10); info.setBounds (r);
    }
    void paint (juce::Graphics& g) override { g.fillAll (colPanel()); }
private:
    void add (juce::Label& l, juce::Component& c, const juce::String& text)
    {
        l.setText (text, juce::dontSendNotification); l.setFont (uiFont (11.5f));
        addAndMakeVisible (l); addAndMakeVisible (c);
    }
    void refreshInputs()
    {
        input.clear (juce::dontSendNotification);
        const auto& names = backend.getSelectedId() == 1 ? inventory.asioDrivers : inventory.captureEndpoints;
        for (int i = 0; i < names.size(); ++i) input.addItem (names[i], i + 1);
        const auto wanted = backend.getSelectedId() == 1 && base.hasAsio() ? base.asioDrivers[0]
                          : findPhysicalEndpoint (inventory.captureEndpoints, {});
        input.setText (wanted, juce::dontSendNotification);
        refreshChannels();
    }
    void refreshChannels()
    {
        first.clear (juce::dontSendNotification);
        int n = 0;
        juce::StringArray names;
        if (backend.getSelectedId() == 1)
        {
            if (auto it = inventory.asioChannels.find (input.getText()); it != inventory.asioChannels.end()) names = it->second.inputs;
            n = names.size();
        }
        else n = endpointChannelCount (inventory, true, input.getText());
        available = n;
        for (int i = 0; i < n; ++i) first.addItem (juce::String (i + 1) + (i < names.size() ? " - " + names[i] : juce::String()), i + 1);
        if (n > 0) first.setSelectedId (1, juce::dontSendNotification);
        refreshCount();
    }
    void refreshCount()
    {
        count.clear (juce::dontSendNotification);
        const int n = juce::jmin (32, available - juce::jmax (0, first.getSelectedId() - 1));
        for (int i = 1; i <= n; ++i) count.addItem (juce::String (i), i);
        if (n > 0) count.setSelectedId (1, juce::dontSendNotification);
    }
    void refreshReturn()
    {
        returnDevice.clear (juce::dontSendNotification);
        returnDevice.setEnabled (returnMode.getSelectedId() != 1);
        if (returnMode.getSelectedId() == 3)
            for (int i = 0; i < inventory.captureEndpoints.size(); ++i) returnDevice.addItem (inventory.captureEndpoints[i], i + 1);
        refreshInfo();
    }
    void refreshInfo()
    {
        const auto pair = findVirtualCablePair (inventory.renderEndpoints, inventory.captureEndpoints);
        juce::String text = "Nella piattaforma scegli il capture corrispondente all'invio NL.\n";
        if (send.getText() == pair.render && pair.capture.isNotEmpty()) text << "Candidato rilevato: " << pair.capture << " (da verificare).\n";
        text << "Frequenza e buffer restano quelli scelti in Dispositivi. Nessuna uscita ASIO viene aggiunta.\n";
        text << (returnMode.getSelectedId() == 1 ? "Imposta il ritorno sulla scheda nella piattaforma. Il monitor software NL resta assente."
                : "Il ritorno viene escluso dall'invio (mix-minus). La cattura processo non isola le singole schede del browser.");
        info.setText (text, juce::dontSendNotification);
    }
    ProjectModel base; Inventory inventory; int available = 0;
    juce::Label backendLabel, inputLabel, firstLabel, countLabel, sendLabel, returnLabel, returnDeviceLabel, info;
    juce::ComboBox backend, input, first, count, send, returnMode;
    ProcessPicker returnDevice;
};
