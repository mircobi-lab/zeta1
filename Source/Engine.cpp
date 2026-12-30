#include "Engine.h"
#include <hidapi.h>
#if JUCE_MAC
 #include <hidapi_darwin.h>
#endif

static juce::String text (const wchar_t* w) { return w != nullptr ? juce::String (w).trim() : juce::String(); }

Engine::Engine() : Thread ("Zeta1 USB") {}
Engine::~Engine()
{
    signalThreadShouldExit();
    stopThread (3000);
    midiIn.reset();
    midiOut.reset();
}

void Engine::start()
{
    logFile().getParentDirectory().createDirectory();
    logFile().deleteFile();
    log ("Zeta1 " ZETA1_VERSION " - " + juce::SystemStats::getOperatingSystemName());
   #if JUCE_MAC || JUCE_LINUX
    midiOut = juce::MidiOutput::createNewDevice (portName);
    midiIn  = juce::MidiInput::createNewDevice (portName, this);
    if (midiIn != nullptr) midiIn->start();
   #endif
    log (juce::String ("Porta MIDI: uscita ") + (midiOut ? "ok" : "NO") + ", ingresso " + (midiIn ? "ok" : "NO"));
    startThread (Priority::high);
}

juce::File Engine::logFile()
{
   #if JUCE_MAC
    const auto dir = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Library/Logs/MBStudio91");
   #else
    const auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("MBStudio91");
   #endif
    return dir.getChildFile ("Zeta1.log");
}
void Engine::log (const juce::String& s)
{
    const juce::ScopedLock l (logLock);
    logFile().appendText (juce::Time::getCurrentTime().formatted ("%H:%M:%S  ") + s + "\n");
}
void Engine::setInfo (State s, const juce::String& info)
{
    { const juce::ScopedLock l (infoLock); deviceInfo = info; }
    state = s;
}

// ---- MIDI: la traduzione e l'invio stanno sotto lo stesso lucchetto, cosi' l'ordine dei messaggi resta quello vero
template <typename Fn> void Engine::emit (Fn&& fn)
{
    zeta1::Messages out;
    const juce::ScopedLock l (sendLock);
    fn (out);
    if (out.empty()) return;
    if (midiOut != nullptr)
        for (const auto& m : out) midiOut->sendMessageNow (juce::MidiMessage (m[0], m[1], m[2]));

    const auto& m = out.back();
    const auto kind = (m[0] & 0xf0) == 0xb0 ? "CC " : "NOTA ";
    const juce::ScopedLock l2 (infoLock);
    lastMessage = kind + juce::String (m[1]) + "  =  " + juce::String (m[2]) + "   CANALE " + juce::String ((m[0] & 15) + 1);
}
void Engine::setSettings (zeta1::Settings s)     { emit ([&] (auto& o) { core.setSettings (s, o); }); }
void Engine::setAnalog (int i, float v)          { emit ([&] (auto& o) { core.setAnalog (i, v, o); }); }
void Engine::setButton (int i, bool d)           { emit ([&] (auto& o) { core.setButton (i, d, o); }); }
void Engine::sendAllPositions()                  { emit ([&] (auto& o) { core.sendAllPositions (o); }); }
void Engine::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& m)
{
    core.incoming (m.getRawData(), (size_t) m.getRawDataSize());
}

// ---- USB
bool Engine::openDevice()
{
    juce::String scan, other;
    std::string path;
    bool vendorPage = false;
    auto* list = hid_enumerate (zeta1::vendorId, 0);
    for (auto* d = list; d != nullptr; d = d->next)
    {
        const auto name = text (d->product_string);
        scan << "  17CC:" << juce::String::toHexString ((int) d->product_id).paddedLeft ('0', 4).toUpperCase() << " " << name
             << " (pagina " << juce::String::toHexString ((int) d->usage_page) << ", interfaccia " << d->interface_number << ")\n";
        if (d->product_id == zeta1::productMk1)
        {
            const bool vendor = d->usage_page >= 0xff00;
            if (path.empty() || (vendor && ! vendorPage)) { path = d->path; vendorPage = vendor; }
        }
        else if (name.containsIgnoreCase ("Z1")) other = name;
    }
    hid_free_enumeration (list);
    if (scan != lastScan) { log (scan.isEmpty() ? juce::String ("Nessun controller Native Instruments collegato") : "Controller visti:\n" + scan.trimEnd()); lastScan = scan; }

    if (path.empty())
    {
        if (other.isNotEmpty()) setInfo (State::otherModel, other); else setInfo (State::searching, {});
        return false;
    }
    device = hid_open_path (path.c_str());
    if (device == nullptr)
    {
        if (state != State::busy) log ("Lo Z1 c'e' ma non si apre: " + text (hid_error (nullptr)));
        setInfo (State::busy, text (hid_error (nullptr)));
        return false;
    }

    unsigned char buf[65] {};
    buf[0] = 0xd2;
    const int n = hid_get_feature_report (device, buf, sizeof (buf));
    const auto range = zeta1::parseCrossfaderRange (buf, n > 0 ? (size_t) n : 0);
    core.setCrossfaderRange (range.value_or (zeta1::Range {}));
    log ("Z1 aperto. Taratura crossfader: " + (range ? juce::String (range->min) + "-" + juce::String (range->max) : "non letta, uso la corsa intera"));

    wchar_t serial[64] {};
    hid_get_serial_number_string (device, serial, 63);
    reports = 0;
    setInfo (State::connected, text (serial));

    unsigned char in[65] {};                                    // posizioni di partenza, senza aspettare che si muova qualcosa
    in[0] = 0x01;
    const int got = hid_get_input_report (device, in, sizeof (in));
    if (auto r = zeta1::parseReport (in, got > 0 ? (size_t) got : 0))
        emit ([&] (auto& o) { core.hardware (*r, o); });
    else log ("Posizioni di partenza non lette: arrivano al primo movimento");
    return true;
}

void Engine::closeDevice()
{
    if (device == nullptr) return;
    hid_close (device);
    device = nullptr;
}

void Engine::run()
{
    hid_init();
   #if JUCE_MAC
    hid_darwin_set_open_exclusive (0);                          // condiviso: Traktor e i servizi del produttore possono restare aperti
   #endif

    zeta1::LedFrame shown {};
    juce::uint32 lastLed = 0;
    bool ledError = false;
    while (! threadShouldExit())
    {
        if (device == nullptr)
        {
            if (! openDevice()) { wait (1500); continue; }
            shown = {}; ledError = false;
        }

        unsigned char buf[65];
        const int n = hid_read_timeout (device, buf, sizeof (buf), 5);
        if (n < 0)
        {
            log ("Z1 scollegato");
            closeDevice();
            emit ([&] (auto& o) { core.disconnected (o); });
            setInfo (State::searching, {});
            continue;
        }
        if (n > 0)
        {
            const auto count = ++reports;
            if (count <= 3) log ("Report " + juce::String (count) + " (" + juce::String (n) + " byte): " + juce::String::toHexString (buf, n));
            if (auto r = zeta1::parseReport (buf, (size_t) n)) emit ([&] (auto& o) { core.hardware (*r, o); });
        }

        const auto now = juce::Time::getMillisecondCounter();   // LED al massimo 60 volte al secondo, e solo se cambiano
        if (now - lastLed >= 16)
        {
            const auto f = core.leds();
            if (f != shown)
            {
                const bool ok = hid_write (device, f.data(), f.size()) >= 0;
                if (! ok && ! ledError) log ("LED non scritti: " + text (hid_error (device)));
                ledError = ! ok;
                shown = f; lastLed = now;
            }
        }
    }

    if (device != nullptr)                                      // si esce: luci spente e tasti rilasciati
    {
        zeta1::LedFrame off {}; off[0] = 0x80;
        hid_write (device, off.data(), off.size());
        closeDevice();
    }
    emit ([&] (auto& o) { core.disconnected (o); });
    hid_exit();
}
