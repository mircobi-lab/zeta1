#pragma once
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_events/juce_events.h>
#include "Z1Core.h"

struct hid_device_;

/*  Tiene insieme lo Z1 (USB, su un thread suo) e la porta MIDI virtuale "MBStudio91 Z1".
    La porta esiste per tutta la vita dell'app: staccare il cavo non fa perdere la mappatura al programma DJ. */
class Engine : private juce::Thread, private juce::MidiInputCallback
{
public:
    enum class State { searching, connected, otherModel, busy };

    Engine();
    ~Engine() override;
    void start();

    State getState() const              { return state.load(); }
    juce::String getDeviceInfo() const  { const juce::ScopedLock l (infoLock); return deviceInfo; }
    bool hasPort() const                { return midiOut != nullptr; }
    bool portReceives() const           { return midiIn != nullptr; }
    juce::uint32 getReportCount() const { return reports.load(); }
    juce::String getLastMessage() const { const juce::ScopedLock l (infoLock); return lastMessage; }

    zeta1::Snapshot snapshot() const    { return core.snapshot(); }
    zeta1::Settings getSettings() const { return core.getSettings(); }
    void setSettings (zeta1::Settings);
    void setAnalog (int index, float value);
    void setButton (int index, bool down);
    void sendAllPositions();

    static juce::File logFile();
    static constexpr const char* portName = "MBStudio91 Z1";

private:
    void run() override;
    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;
    bool openDevice();
    void closeDevice();
    void setInfo (State, const juce::String&);
    void log (const juce::String&);
    template <typename Fn> void emit (Fn&&);

    zeta1::Translator core;
    std::unique_ptr<juce::MidiOutput> midiOut;
    std::unique_ptr<juce::MidiInput> midiIn;
    juce::CriticalSection sendLock, infoLock, logLock;
    hid_device_* device = nullptr;
    std::atomic<State> state { State::searching };
    std::atomic<juce::uint32> reports { 0 };
    juce::String deviceInfo, lastMessage, lastScan { "?" };
};
