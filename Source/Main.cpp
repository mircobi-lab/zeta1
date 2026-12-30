#include <juce_gui_extra/juce_gui_extra.h>
#include "MBStudioLookAndFeel.h"
#include "Engine.h"
#include "Djay.h"
#include "Mac.h"

namespace ui = mbstudio::ui;
namespace C = mbstudio::ui::colours;
using namespace zeta1;

#if ! JUCE_MAC
bool mbstudio::ui::systemReducesMotion()     { return false; }
bool mbstudio::ui::systemIncreasesContrast() { return false; }
void keepAwakeInBackground() {}
#endif

static juce::String u8 (const char* s) { return juce::String::fromUTF8 (s); }

static const char* analogNames[numAnalog] { "GAIN", "HI", "MID", "LOW", "FILTER", "GAIN", "HI", "MID", "LOW", "FILTER", "CUE MIX", "VOLUME", "VOLUME", "CROSSFADER" };
static const char* buttonNames[numButtons] { "MODE", "CUE", "CUE", "FX", "FX" };

//==============================================================================
struct PadButton : juce::Button
{
    PadButton (int i, Engine& e) : Button (buttonNames[i]), index (i), engine (e)
    {
        const bool b = i == cueB || i == fxB;
        setTitle (juce::String (buttonNames[i]) + (i == mode ? "" : b ? " canale B" : " canale A"));
    }
    void buttonStateChanged() override
    {
        if (const bool d = isDown(); d != wasDown) { wasDown = d; engine.setButton (index, d); }
    }
    void paintButton (juce::Graphics& g, bool, bool) override
    {
        auto r = getLocalBounds().toFloat().reduced (1.f);
        g.setGradientFill (juce::ColourGradient (pressed ? C::key : C::keyTop, 0, r.getY(), C::key, 0, r.getBottom(), false));
        g.fillRoundedRectangle (r, 3.f);
        g.setColour (hasKeyboardFocus (true) ? C::ledBlue : C::keyEdge); g.drawRoundedRectangle (r, 3.f, hasKeyboardFocus (true) ? 2.f : 1.f);
        ui::paintLed (g, { r.getX() + 11.f, r.getCentreY() }, 3.5f, index == mode ? C::ledGreen : C::ledBlue, lamp);
        if (play > 0) ui::paintLed (g, { r.getRight() - 9.f, r.getCentreY() }, 3.5f, C::ledRed, play);
        ui::paintPrinted (g, r.withTrimmedLeft (15.f), buttonNames[index], 17.f, juce::Justification::centred);
    }
    int index; Engine& engine; bool wasDown = false, pressed = false; float lamp = 0, play = 0;
};

struct VuStrip : juce::Component
{
    VuStrip() { setInterceptsMouseClicks (false, false); }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        ui::paintRecess (g, r, 2.f);
        r = r.reduced (3.f);
        const int lit = (int) std::floor (level * (float) vuLeds + .001f);
        const float h = r.getHeight() / (float) vuLeds;
        for (int i = 0; i < vuLeds; ++i)
        {
            const auto seg = juce::Rectangle<float> (r.getX(), r.getBottom() - h * (float) (i + 1), r.getWidth(), h).reduced (0, 1.5f);
            g.setColour (i >= lit ? C::ledOff : i == vuLeds - 1 ? C::ledRed : C::ledBlue);
            g.fillRoundedRectangle (seg, 1.f);
        }
    }
    float level = 0;
};

//==============================================================================
class Panel : public juce::Component, private juce::Timer
{
public:
    Panel (Engine& e, juce::PropertiesFile& p) : engine (e), props (p)
    {
        for (int i = 0; i < numAnalog; ++i)
        {
            auto& s = sliders[(size_t) i];
            s.setSliderStyle (i == crossfader ? juce::Slider::LinearHorizontal : i == faderA || i == faderB ? juce::Slider::LinearVertical
                                                                                                          : juce::Slider::RotaryHorizontalVerticalDrag);
            s.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
            s.setRange (0, 1);
            const bool eq = i != faderA && i != faderB;
            s.getProperties().set ("bipolar", eq);
            s.setValue (eq ? .5 : 0., juce::dontSendNotification);
            if (eq) s.setDoubleClickReturnValue (true, .5);
            s.setTitle (juce::String (analogNames[i]) + (i <= filterA || i == faderA ? " canale A" : i <= filterB || i == faderB ? " canale B" : ""));
            s.setWantsKeyboardFocus (true); s.setMouseClickGrabsKeyboardFocus (false);
            s.onValueChange = [this, i] { engine.setAnalog (i, (float) sliders[(size_t) i].getValue()); };
            addAndMakeVisible (s);
        }
        for (int i = 0; i < numButtons; ++i)
        {
            pads[(size_t) i] = std::make_unique<PadButton> (i, engine);
            pads[(size_t) i]->setMouseClickGrabsKeyboardFocus (false);
            addAndMakeVisible (*pads[(size_t) i]);
        }
        for (auto& v : vus) addAndMakeVisible (v);

        for (int i = 1; i <= 16; ++i) channel.addItem (juce::String (i), i);
        resolution.addItemList ({ "7 BIT", "14 BIT" }, 1);
        lights.addItemList ({ "DAL PROGRAMMA", "LOCALI" }, 1);
        meters.addItemList ({ "DAL PROGRAMMA", "DAI FADER" }, 1);
        const auto s = engine.getSettings();
        channel.setSelectedId (s.channel, juce::dontSendNotification);
        resolution.setSelectedId (s.highRes ? 2 : 1, juce::dontSendNotification);
        lights.setSelectedId (s.leds == LedSource::local ? 2 : 1, juce::dontSendNotification);
        meters.setSelectedId (s.vu == VuSource::faders ? 2 : 1, juce::dontSendNotification);
        const char* titles[] { "Canale MIDI", "Risoluzione", "Luci dei tasti", "Meter" };
        int n = 0;
        for (auto* c : { &channel, &resolution, &lights, &meters }) { c->setTitle (titles[n++]); c->onChange = [this] { store(); }; addAndMakeVisible (c); }

        send.onClick = [this] { engine.sendAllPositions(); };
        logButton.onClick = [] { Engine::logFile().revealToUser(); };
        djay.onClick = [this] { installDjay(); };
        djay.getProperties().set ("led", true);
        addAndMakeVisible (djay); addAndMakeVisible (send); addAndMakeVisible (logButton);
        setSize (900, 690);
        startTimerHz (30);
        timerCallback();
    }

    void paint (juce::Graphics& g) override
    {
        ui::paintChassis (g, getLocalBounds());
        ui::paintBrand (g, { 24, 18, 330, 26 }, "ZETA1");
        ui::paintEngravedLine (g, { 20, 58 }, { 880, 58 });
        ui::paintEngravedLine (g, { 540, 72 }, { 540, 670 });

        ui::paintChip (g, { 24, 72, 70, 20 }, "CANALE A");
        ui::paintChip (g, { 446, 72, 70, 20 }, "CANALE B");
        for (int i = 0; i < numAnalog; ++i)
        {
            const auto b = sliders[(size_t) i].getBounds().toFloat();
            const auto cc = "CC " + juce::String (firstCc + i);
            const bool known = snap.known[(size_t) i];
            juce::Rectangle<float> row (b.getCentreX() - 50, b.getBottom() - 1, 100, 17);
            if (i == crossfader) row = { b.getCentreX() - 80, b.getBottom() - 2, 160, 17 };
            ui::paintPrinted (g, row, juce::String (analogNames[i]) + "  " + cc, 14.f, juce::Justification::centred, known ? C::print : C::printDim);
        }
        for (int i = 0; i < numButtons; ++i)
        {
            const auto b = pads[(size_t) i]->getBounds().toFloat();
            juce::String t = "NOTA " + juce::String (firstNote + i);
            if (i != mode) t << " / " << (firstNote + i + shiftedOffset);
            ui::paintPrinted (g, { b.getCentreX() - 50, b.getBottom() + 1, 100, 17 }, t, 14.f, juce::Justification::centred, C::printDim);
        }

        // --- colonna destra
        const float x = 562, w = 318;
        ui::paintChip (g, { x, 72, 104, 20 }, "COLLEGAMENTO");
        ui::paintRecess (g, { x, 100, w, 132 });
        auto line = [&] (float y, juce::Colour c, bool on, const juce::String& a, const juce::String& b)
        {
            ui::paintLed (g, { x + 16, y + 11 }, 4.f, c, on ? 1.f : 0.f);
            ui::paintPrinted (g, { x + 30, y, w - 40, 22 }, a, 18.f);
            ui::paintPrinted (g, { x + 30, y + 21, w - 40, 17 }, b, 14.f, juce::Justification::centredLeft, C::printDim);
        };
        line (106, ledColour, true, status, detail);
        line (148, engine.hasPort() ? C::ledGreen : C::ledRed, true,
              engine.hasPort() ? juce::String ("PORTA MIDI: ") + Engine::portName : juce::String ("PORTA MIDI NON CREATA"),
              engine.portReceives() ? u8 ("VISIBILE A TUTTI I PROGRAMMI MIDI") : u8 ("LE LUCI NON RICEVONO COMANDI"));
        line (190, C::ledBlue, activity > 0, last.isEmpty() ? juce::String ("NESSUN MESSAGGIO") : last, "ULTIMO MESSAGGIO INVIATO");

        ui::paintChip (g, { x, 250, 86, 20 }, "OPZIONI");
        const char* names[] { "CANALE MIDI", "RISOLUZIONE", "LUCI DEI TASTI", "METER" };
        for (int i = 0; i < 4; ++i) ui::paintPrinted (g, { x, 280.f + (float) i * 34.f, 120, 26 }, names[i], 16.f);

        ui::paintChip (g, { x, 506, 128, 20 }, "LUCI DA PROGRAMMA");
        const char* help[] { "NOTE 36-40     MODE, CUE A, CUE B, FX A, FX B",
                             "NOTE 43 E 44     LUCE ROSSA SOTTO FX A E FX B",
                             "CC 60 E 61     METER A E METER B",
                             "TENENDO MODE, CUE E FX MANDANO LA SECONDA NOTA" };
        for (int i = 0; i < 4; ++i) ui::paintPrinted (g, { x, 532.f + (float) i * 20.f, w, 19 }, help[i], 14.f, juce::Justification::centredLeft, C::printDim);
        ui::paintPrinted (g, { x, 614, w, 19 }, "MAIN E CUE VOL REGOLANO LA SCHEDA AUDIO, NON MANDANO MIDI", 14.f, juce::Justification::centredLeft, C::printDim);
        ui::paintLogo (g, { 700, 640, 180, 24 }, false, ui::Imprint::debossed, juce::Justification::right);
    }

    void resized() override
    {
        auto put = [this] (int i, int cx, int y, int size) { sliders[(size_t) i].setBounds (cx - size / 2, y, size, size); };
        for (int side = 0; side < 2; ++side)
        {
            const int cx = side == 0 ? 80 : 460, base = side * 5;
            for (int k = 0; k < 5; ++k) put (base + k, cx, 100 + k * 80, 58);
            pads[(size_t) (fxA + side)]->setBounds (cx + (side == 0 ? 62 : -62) - 30 + (side == 0 ? 14 : -14), 432, 64, 30);
            pads[(size_t) (cueA + side)]->setBounds (cx - 32, 508, 64, 30);
            sliders[(size_t) (faderA + side)].setBounds (side == 0 ? 172 : 318, 226, 50, 170);
            vus[(size_t) side].setBounds (side == 0 ? 242 : 280, 226, 18, 170);
        }
        put (cueMix, 270, 100, 64);
        pads[mode]->setBounds (238, 432, 64, 30);
        sliders[crossfader].setBounds (160, 580, 220, 40);

        int y = 280;
        for (auto* c : { &channel, &resolution, &lights, &meters }) { c->setBounds (694, y, 186, 26); y += 34; }
        djay.setBounds (562, 420, 318, 32);
        send.setBounds (562, 460, 154, 30);
        logButton.setBounds (726, 460, 154, 30);
    }

private:
    static juce::File djayFile (bool& ready)
    {
        const auto name = juce::String (djayEndpoint) + ".djayMidiMapping";
        const auto dir = juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("djay");
        ready = dir.isDirectory();
        return ready ? dir.getChildFile ("MIDI Mappings").getChildFile (name)
                     : juce::File::getSpecialLocation (juce::File::userDesktopDirectory).getChildFile (name);
    }
    static void say (const char* title, const juce::String& message)
    {
        juce::NativeMessageBox::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, title, message);
    }

    void installDjay()
    {
        bool ready = false;
        const auto f = djayFile (ready);
        const juce::String mapping (djayMapping (engine.getSettings().channel));
        auto write = [f, mapping, ready]
        {
            if (f.existsAsFile() && f.loadFileAsString() != mapping)     // le modifiche fatte in djay non si buttano
            {
                const auto keep = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                                     #if JUCE_MAC
                                      .getChildFile ("Application Support")
                                     #endif
                                      .getChildFile ("MBStudio91/Zeta1 copie");
                keep.createDirectory();
                const auto copy = keep.getChildFile (juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H.%M.%S") + ".djayMidiMapping");
                if (! f.copyFileTo (copy)) { say ("Non installata", u8 ("Non riesco a salvare una copia della mappatura che c'è già, quindi non l'ho toccata.")); return; }
            }
            f.getParentDirectory().createDirectory();
            if (! f.replaceWithText (mapping, false, false, "\n")) { say ("Non installata", "Non riesco a scrivere in " + f.getParentDirectory().getFullPathName()); return; }
            if (ready) say ("Mappatura installata", u8 ("Chiudi djay Pro e riaprilo: legge le mappature solo all'avvio.\n\nServe l'abbonamento PRO."));
            else { f.revealToUser(); say ("Mappatura sulla Scrivania", u8 ("Non trovo la cartella di djay. Fai doppio clic sul file che ho messo sulla Scrivania.")); }
        };
        if (! f.existsAsFile() || f.loadFileAsString() == mapping) { write(); return; }
        juce::NativeMessageBox::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "Sostituire la mappatura?",
            u8 ("In djay c'è già una mappatura per lo Z1, diversa da questa. Se la sostituisci ne tengo una copia, ma le assegnazioni fatte a mano in djay andranno rifatte."),
            nullptr, juce::ModalCallbackFunction::create ([write] (int r) { if (r == 1) write(); }));
    }

    void store()
    {
        const int oldChannel = engine.getSettings().channel;
        Settings s;
        s.channel = channel.getSelectedId();
        s.highRes = resolution.getSelectedId() == 2;
        s.leds = lights.getSelectedId() == 2 ? LedSource::local : LedSource::program;
        s.vu = meters.getSelectedId() == 2 ? VuSource::faders : VuSource::program;
        engine.setSettings (s);
        props.setValue ("channel", s.channel); props.setValue ("highRes", s.highRes);
        props.setValue ("ledsLocal", s.leds == LedSource::local); props.setValue ("vuFaders", s.vu == VuSource::faders);
        props.saveIfNeeded();
        bool ready = false;
        if (s.channel != oldChannel && djayFile (ready).existsAsFile())
            say ("Canale MIDI cambiato", u8 ("La mappatura di djay usa ancora il canale di prima. Premi INSTALLA IN DJAY PRO per aggiornarla."));
    }

    void timerCallback() override
    {
        const auto old = std::exchange (snap, engine.snapshot());
        for (int i = 0; i < numAnalog; ++i)
            if (snap.known[(size_t) i] && ! sliders[(size_t) i].isMouseButtonDown())
                sliders[(size_t) i].setValue (snap.analog[(size_t) i], juce::dontSendNotification);
        for (int i = 0; i < numButtons; ++i)
        {
            auto& p = *pads[(size_t) i];
            const float play = i == fxA ? snap.playLamp[0] : i == fxB ? snap.playLamp[1] : 0.f;
            if (p.lamp != snap.lamp[(size_t) i] || p.play != play || p.pressed != snap.pressed[(size_t) i])
            { p.lamp = snap.lamp[(size_t) i]; p.play = play; p.pressed = snap.pressed[(size_t) i]; p.repaint(); }
        }
        for (int i = 0; i < 2; ++i) if (auto& v = vus[(size_t) i]; v.level != snap.vu[(size_t) i]) { v.level = snap.vu[(size_t) i]; v.repaint(); }

        juce::String s, d; juce::Colour c;
        const auto info = engine.getDeviceInfo();
        switch (engine.getState())
        {
            case Engine::State::connected:
                s = "Z1 COLLEGATO"; c = C::ledGreen;
                d = engine.getReportCount() == 0 ? u8 ("MUOVI UN COMANDO. SE NON SUCCEDE NIENTE, È IN MODALITÀ MIDI")
                                                 : info.isEmpty() ? juce::String ("RICEVO I COMANDI") : "NUMERO DI SERIE " + ui::upper (info);
                break;
            case Engine::State::otherModel:
                s = "MODELLO DIVERSO: " + ui::upper (info); c = C::ledAmber; d = u8 ("USA LA SUA MODALITÀ MIDI, QUI NON È GESTITO"); break;
            case Engine::State::busy:
                s = u8 ("Z1 OCCUPATO DA UN ALTRO PROGRAMMA"); c = C::ledRed; d = u8 ("CHIUDI TRAKTOR, RIPROVO DA SOLO"); break;
            case Engine::State::searching:
                s = "CERCO LO Z1"; c = C::ledAmber; d = u8 ("COLLEGA IL CAVO USB"); break;
        }
        const auto l = engine.getLastMessage();
        const int act = l != last ? 6 : juce::jmax (0, activity - 1);
        const bool right = s != status || d != detail || l != last || (act > 0) != (activity > 0);
        status = s; detail = d; ledColour = c; last = l; activity = act;
        if (right) repaint (545, 60, 355, 180);
        if (old.known != snap.known) repaint();
    }

    Engine& engine; juce::PropertiesFile& props;
    std::array<juce::Slider, numAnalog> sliders;
    std::array<std::unique_ptr<PadButton>, numButtons> pads;
    std::array<VuStrip, 2> vus;
    juce::ComboBox channel, resolution, lights, meters;
    juce::TextButton djay { "INSTALLA IN DJAY PRO" }, send { "INVIA POSIZIONI" }, logButton { "MOSTRA REGISTRO" };
    Snapshot snap;
    juce::String status, detail, last; juce::Colour ledColour; int activity = 0;
};

//==============================================================================
class Zeta1App : public juce::JUCEApplication, private juce::MenuBarModel
{
public:
    const juce::String getApplicationName() override    { return "Zeta1"; }
    const juce::String getApplicationVersion() override { return ZETA1_VERSION; }
    bool moreThanOneInstanceAllowed() override          { return false; }
    void anotherInstanceStarted (const juce::String&) override { if (window) { window->setMinimised (false); window->toFront (true); } }

    void initialise (const juce::String& args) override
    {
        juce::PropertiesFile::Options o;
        o.applicationName = "Zeta1"; o.folderName = "MBStudio91"; o.filenameSuffix = ".settings"; o.osxLibrarySubFolder = "Application Support";
        props = std::make_unique<juce::PropertiesFile> (o);
        look = std::make_unique<ui::HardwareLookAndFeel>();
        juce::LookAndFeel::setDefaultLookAndFeel (look.get());

        engine = std::make_unique<Engine>();
        Settings s;
        s.channel = props->getIntValue ("channel", 1);
        s.highRes = props->getBoolValue ("highRes", false);
        s.leds = props->getBoolValue ("ledsLocal", false) ? LedSource::local : LedSource::program;
        s.vu = props->getBoolValue ("vuFaders", false) ? VuSource::faders : VuSource::program;
        engine->setSettings (s);
        engine->start();
        keepAwakeInBackground();

        window = std::make_unique<Window> (*engine, *props);
       #if JUCE_MAC
        juce::MenuBarModel::setMacMainMenu (this);
       #endif
        if (args.contains ("--prova"))                          // per la compilazione automatica: parte, fotografa, esce
        {
            juce::Timer::callAfterDelay (1500, [this]
            {
                engine->setAnalog (gainA, .7f); engine->setAnalog (filterB, .3f); engine->setAnalog (faderA, .8f); engine->setAnalog (faderB, .45f);
                engine->setAnalog (crossfader, .35f); engine->setButton (cueA, true);
                juce::Timer::callAfterDelay (300, [this]
                {
                    const auto img = window->getContentComponent()->createComponentSnapshot (window->getContentComponent()->getLocalBounds(), true, 2.f);
                    juce::FileOutputStream f (juce::File::getCurrentWorkingDirectory().getChildFile ("zeta1-prova.png"));
                    f.setPosition (0); f.truncate();
                    juce::PNGImageFormat().writeImageToStream (img, f);
                    setApplicationReturnValue (engine->hasPort() && engine->portReceives() ? 0 : 3);
                    quit();
                });
            });
        }
    }
    void shutdown() override
    {
       #if JUCE_MAC
        juce::MenuBarModel::setMacMainMenu (nullptr);
       #endif
        window.reset(); engine.reset();
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        look.reset(); props.reset();
    }

private:
    struct Window : juce::DocumentWindow
    {
        Window (Engine& e, juce::PropertiesFile& p) : DocumentWindow ("Zeta1", C::chassisBottom, minimiseButton | closeButton)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (new Panel (e, p), true);
            setResizable (false, false);
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
        }
        void closeButtonPressed() override
        {
           #if JUCE_MAC
            setMinimised (true);                                // la porta MIDI resta viva: si esce con Cmd+Q
           #else
            JUCEApplication::getInstance()->systemRequestedQuit();
           #endif
        }
    };

    juce::StringArray getMenuBarNames() override { return { "Window" }; }
    juce::PopupMenu getMenuForIndex (int, const juce::String&) override
    {
        juce::PopupMenu m;
        m.addItem ("Mostra Zeta1", [this] { window->setMinimised (false); window->toFront (true); });
        return m;
    }
    void menuItemSelected (int, int) override {}

    std::unique_ptr<juce::PropertiesFile> props;
    std::unique_ptr<ui::HardwareLookAndFeel> look;
    std::unique_ptr<Engine> engine;
    std::unique_ptr<Window> window;
};
START_JUCE_APPLICATION (Zeta1App)
