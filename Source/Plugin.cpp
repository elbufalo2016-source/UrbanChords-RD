#include "Theory.h"

struct Sound : juce::SynthesiserSound
{
    bool appliesToNote (int) override { return true; }
    bool appliesToChannel (int) override { return true; }
};

// Sonido sencillo de vista previa
struct Voice : juce::SynthesiserVoice
{
    double phase = 0, delta = 0; float level = 0; juce::ADSR env;
    bool canPlaySound (juce::SynthesiserSound*) override { return true; }
    void startNote (int n, float v, juce::SynthesiserSound*, int) override
    {
        phase = 0; level = v * 0.12f;
        delta = juce::MidiMessage::getMidiNoteInHertz (n) * juce::MathConstants<double>::twoPi / getSampleRate();
        env.setSampleRate (getSampleRate());
        env.setParameters ({ 0.005f, 0.3f, 0.4f, 0.1f });
        env.noteOn();
    }
    void stopNote (float, bool tail) override { if (tail) env.noteOff(); else { env.reset(); clearCurrentNote(); } }
    void pitchWheelMoved (int) override {}
    void controllerMoved (int, int) override {}
    void renderNextBlock (juce::AudioBuffer<float>& b, int start, int num) override
    {
        for (int i = start; i < start + num && env.isActive(); ++i)
        {
            const float x = (float) (std::sin (phase) + 0.3 * std::sin (2 * phase)) * level * env.getNextSample();
            for (int c = 0; c < b.getNumChannels(); ++c) b.addSample (c, i, x);
            phase += delta;
        }
        if (! env.isActive()) clearCurrentNote();
    }
};

struct Processor : juce::AudioProcessor
{
    std::array<int, NUM> p { 0, 9, 1, 4, 0, 95, 20, 0, 0, 0, 0, 0 };
    std::atomic<double> shown { 0 };
    Song song; juce::SpinLock lock; juce::Synthesiser synth;
    std::atomic<bool> playing { false }, flush { false };
    double pos = 0;

    Processor() : AudioProcessor (BusesProperties().withOutput ("Out", juce::AudioChannelSet::stereo(), true))
    {
        for (int i = 0; i < 16; ++i) synth.addVoice (new Voice());
        synth.addSound (new Sound());
        rebuild();
    }
    void rebuild()
    {
        auto s = makeSong (p);
        const juce::SpinLock::ScopedLockType l (lock);
        song = std::move (s); flush = true;
    }
    void prepareToPlay (double sr, int) override { synth.setCurrentPlaybackSampleRate (sr); }
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override
    {
        audio.clear(); midi.clear();
        const juce::SpinLock::ScopedTryLockType l (lock);
        if (l.isLocked())
        {
            if (flush.exchange (false)) for (int n = 0; n < 128; ++n) midi.addEvent (juce::MidiMessage::noteOff (1, n), 0);
            if (playing)
            {
                const double inc = p[BPM] / 60.0 / getSampleRate(), span = inc * audio.getNumSamples();
                auto add = [&] (double t, const juce::MidiMessage& m)
                {
                    const double d = std::fmod (t - pos + 16.0, 16.0);
                    if (d < span) midi.addEvent (m, juce::jmin (audio.getNumSamples() - 1, (int) (d / inc)));
                };
                for (auto& n : song.notes)
                {
                    add (n.start, juce::MidiMessage::noteOn (1, n.pitch, (juce::uint8) n.vel));
                    add (n.start + n.len, juce::MidiMessage::noteOff (1, n.pitch));
                }
                pos = std::fmod (pos + span, 16.0);
            }
            else pos = 0;
            shown = pos;
        }
        synth.renderNextBlock (audio, midi, 0, audio.getNumSamples());
    }

    juce::String toText() const { juce::StringArray a; for (int v : p) a.add (juce::String (v)); return a.joinIntoString (","); }
    void fromText (const juce::String& t)
    {
        auto a = juce::StringArray::fromTokens (t, ",", "");
        if (a.size() != NUM && a.size() != 8) return;
        const int lo[NUM] = { 0,0,0,0,0,60,0,0,0,0,0,0 }, hi[NUM] = { 6,11,3,4,2,220,100,1000000,7,7,7,7 };
        for (int i = 0; i < NUM; ++i) p[i] = juce::jlimit (lo[i], hi[i], a[i].getIntValue());
        rebuild();
    }
    void getStateInformation (juce::MemoryBlock& m) override { auto t = toText(); m.replaceAll (t.toRawUTF8(), t.getNumBytesAsUTF8()); }
    void setStateInformation (const void* d, int size) override { fromText (juce::String::fromUTF8 ((const char*) d, size)); }

    bool exportMidi (const juce::File& f)
    {
        juce::MidiMessageSequence seq;
        seq.addEvent (juce::MidiMessage::tempoMetaEvent (60000000 / p[BPM]));
        for (auto& n : song.notes)
        {
            seq.addEvent (juce::MidiMessage::noteOn (1, n.pitch, (juce::uint8) n.vel), n.start * 960);
            seq.addEvent (juce::MidiMessage::noteOff (1, n.pitch), (n.start + n.len) * 960);
        }
        seq.updateMatchedPairs();
        juce::MidiFile file; file.setTicksPerQuarterNote (960); file.addTrack (seq);
        f.deleteFile();
        juce::FileOutputStream out (f);
        return out.openedOk() && file.writeTo (out);
    }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Urban Chords Pro"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    double getTailLengthSeconds() const override { return 0.2; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
};

struct Editor : juce::AudioProcessorEditor, juce::Timer
{
    Processor& proc;
    juce::ComboBox box[5]; juce::Slider slider[2];
    juce::TextButton button[6]; std::unique_ptr<juce::FileChooser> chooser;

    Editor (Processor& pr) : AudioProcessorEditor (pr), proc (pr)
    {
        const char* items[5] = { "Reguetón|Afrobeats|Dancehall|Merengue|Salsa|Hip Hop|Rap",
            "C|C#|D|D#|E|F|F#|G|G#|A|A#|B", "Mayor|Menor|Menor armónica|Dórica",
            "Romántico|Triste|Alegre|Oscuro|Comercial", "Cerrado|Abierto|Extendido" };
        for (int i = 0; i < 5; ++i)
        {
            box[i].addItemList (juce::StringArray::fromTokens (U (items[i]), "|", ""), 1);
            box[i].onChange = [this, i]
            {
                proc.p[i] = box[i].getSelectedItemIndex();
                const int tempo[7] = { 95, 108, 100, 140, 190, 90, 140 };
                if (i == GENRE) { proc.p[BPM] = tempo[proc.p[GENRE]]; slider[0].setValue (proc.p[BPM], juce::dontSendNotification); }
                update();
            };
            addAndMakeVisible (box[i]);
        }
        for (int i = 0; i < 2; ++i)
        {
            slider[i].setRange (i ? 0 : 60, i ? 100 : 220, 1);
            slider[i].setTextValueSuffix (i ? " % Humanize" : " BPM");
            slider[i].setTextBoxStyle (juce::Slider::TextBoxRight, false, 130, 24);
            slider[i].onValueChange = [this, i] { proc.p[BPM + i] = (int) slider[i].getValue(); update(); };
            addAndMakeVisible (slider[i]);
        }
        const char* text[6] = { "Generar", "Aleatorio", "Play / Stop", "Exportar MIDI", "Guardar preset", "Abrir preset" };
        for (int i = 0; i < 6; ++i) { button[i].setButtonText (text[i]); addAndMakeVisible (button[i]); }

        button[0].onClick = [this] { proc.p[SEED] = juce::Random::getSystemRandom().nextInt (1000000); clearBars(); update(); };
        button[1].onClick = [this]
        {
            auto& r = juce::Random::getSystemRandom();
            proc.p[KEY] = r.nextInt (12); proc.p[MOOD] = r.nextInt (5);
            proc.p[VOICING] = r.nextInt (3); proc.p[SEED] = r.nextInt (1000000);
            clearBars(); update(); refresh();
        };
        button[2].onClick = [this] { proc.playing = ! proc.playing; proc.flush = true; };
        button[3].onClick = [this] { choose (true, "*.mid", [this] (juce::File f) { proc.exportMidi (f.withFileExtension ("mid")); }); };
        button[4].onClick = [this] { choose (true, "*.ucp", [this] (juce::File f) { f.withFileExtension ("ucp").replaceWithText (proc.toText()); }); };
        button[5].onClick = [this] { choose (false, "*.ucp", [this] (juce::File f) { proc.fromText (f.loadFileAsString()); refresh(); repaint(); }); };
        refresh();
        setSize (1000, 600);
        startTimerHz (30);
    }
    void choose (bool save, const char* pattern, std::function<void (juce::File)> done)
    {
        auto dir = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Urban Chords Pro");
        dir.createDirectory();
        chooser = std::make_unique<juce::FileChooser> (save ? "Guardar" : "Abrir", dir, pattern);
        const int flags = juce::FileBrowserComponent::canSelectFiles | (save
            ? juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting
            : juce::FileBrowserComponent::openMode);
        chooser->launchAsync (flags, [done] (const juce::FileChooser& c) { if (c.getResult() != juce::File()) done (c.getResult()); });
    }
    void refresh()
    {
        for (int i = 0; i < 5; ++i) box[i].setSelectedItemIndex (proc.p[i], juce::dontSendNotification);
        for (int i = 0; i < 2; ++i) slider[i].setValue (proc.p[BPM + i], juce::dontSendNotification);
    }
    void update() { proc.rebuild(); repaint(); }
    void timerCallback() override { repaint(); }
    const juce::Rectangle<int> roll { 20, 160, 730, 370 };
    juce::Rectangle<int> card (int i) const { return { 20 + i * 184, 62, 178, 82 }; }
    void clearBars() { for (int i = BAR1; i <= BAR4; ++i) proc.p[i] = 0; }
    void mouseDown (const juce::MouseEvent& e) override
    {
        for (int i = 0; i < 4; ++i)
            if (card (i).contains (e.getPosition()))
            {
                proc.p[BAR1 + i] = proc.p[BAR1 + i] % 7 + 1;
                update();
            }
    }
    void paint (juce::Graphics& g) override
    {
        const juce::Colour amber (0xffffb000), panel (0xff2b2138);
        const juce::Colour colours[4] { amber, juce::Colour (0xffc77dff), juce::Colour (0xff80ed99), juce::Colour (0xffff8fab) };
        g.fillAll (juce::Colour (0xff17121f));
        g.setColour (amber);
        g.setFont (28.0f);
        g.drawText ("URBAN CHORDS PRO", 20, 10, 500, 40, juce::Justification::left);
        for (int i = 0; i < proc.song.names.size(); ++i)
        {
            auto r = card (i);
            g.setColour (panel); g.fillRoundedRectangle (r.toFloat(), 16);
            g.setColour (colours[i]); g.fillRect (r.getX() + 16, r.getBottom() - 10, r.getWidth() - 32, 4);
            g.setFont (26.0f); g.drawText (proc.song.names[i], r, juce::Justification::centred);
        }
        g.setColour (panel); g.fillRoundedRectangle (roll.toFloat(), 8);
        int low = 127, high = 0;
        for (auto& n : proc.song.notes) { low = juce::jmin (low, n.pitch); high = juce::jmax (high, n.pitch); }
        low -= 2; high += 2;
        const float row = roll.getHeight() / (float) (high - low + 1), beat = roll.getWidth() / 16.0f;
        for (int i = 0; i <= 16; ++i)
        {
            g.setColour (juce::Colours::white.withAlpha (i % 4 ? 0.05f : 0.2f));
            g.fillRect (roll.getX() + i * beat, (float) roll.getY(), 1.0f, (float) roll.getHeight());
        }
        g.setFont (11.0f);
        for (auto& n : proc.song.notes)
        {
            juce::Rectangle<float> r (roll.getX() + (float) n.start * beat, roll.getY() + (high - n.pitch) * row,
                                      (float) n.len * beat, row - 1.0f);
            g.setColour (colours[juce::jlimit (0, 3, (int) (n.start / 4))]);
            g.fillRoundedRectangle (r, 3);
            g.setColour (juce::Colours::black);
            if (r.getWidth() > 20) g.drawText (juce::MidiMessage::getMidiNoteName (n.pitch, true, false, 4), r, juce::Justification::centred);
        }
        if (proc.playing)
        {
            g.setColour (juce::Colours::white);
            g.fillRect (roll.getX() + (float) proc.shown.load() * beat, (float) roll.getY(), 2.0f, (float) roll.getHeight());
        }
    }
    void resized() override
    {
        for (int i = 0; i < 5; ++i) box[i].setBounds (770, 160 + i * 46, 210, 34);
        for (int i = 0; i < 2; ++i)
        {
            slider[i].setTextBoxStyle (juce::Slider::TextBoxBelow, false, 140, 20);
            slider[i].setBounds (770, 400 + i * 66, 210, 58);
        }
        for (int i = 0; i < 6; ++i) button[i].setBounds (20 + i * 162, 545, 150, 40);
    }
};

juce::AudioProcessorEditor* Processor::createEditor() { return new Editor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Processor(); }
