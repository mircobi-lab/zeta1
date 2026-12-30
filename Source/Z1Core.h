#pragma once
#include <array>
#include <cstdint>
#include <cstddef>
#include <mutex>
#include <optional>
#include <vector>

/*  Cuore di Zeta1, senza JUCE e senza USB, cosi' si prova da solo.

    Report d'ingresso 0x01 dello Z1 prima serie (USB 17CC:1210), 30 byte con l'ID:
      byte 1..28  14 valori a 16 bit little endian, utili 0..4095
      byte 29     pulsanti
    Report d'uscita 0x80: ID + 21 byte di luminosita' (0..127), uno per LED.
    Report "feature" 0xD2: taratura; il crossfader e' ai byte 28..31 dopo l'ID (minimo, massimo).
    Le posizioni sono quelle documentate dalla mappatura Mixxx per lo stesso controller.          */
namespace zeta1
{
constexpr uint16_t vendorId = 0x17cc, productMk1 = 0x1210;
constexpr int numAnalog = 14, numButtons = 5, inputSize = 30, ledBytes = 21, vuLeds = 7;
constexpr int rawMax = 4095;

enum Analog { gainA, hiA, midA, lowA, filterA, gainB, hiB, midB, lowB, filterB, cueMix, faderA, faderB, crossfader };
enum Button { mode, cueA, cueB, fxA, fxB };

constexpr int firstCc = 14;          // CC 14..27, nell'ordine di Analog. In alta risoluzione il byte basso e' CC+32
constexpr int firstNote = 36;        // MODE 36, CUE 37 38, FX 39 40
constexpr int shiftedOffset = 4;     // con MODE premuto: CUE 41 42, FX 43 44
constexpr int vuCcA = 60, vuCcB = 61;

struct Report { std::array<uint16_t, numAnalog> analog {}; std::array<bool, numButtons> buttons {}; };
struct Range { int min = 0, max = rawMax; };

std::optional<Report> parseReport (const uint8_t* data, size_t size);
std::optional<Range> parseCrossfaderRange (const uint8_t* data, size_t size);   // data comincia con l'ID 0xD2

using Message = std::array<uint8_t, 3>;
using Messages = std::vector<Message>;
using LedFrame = std::array<uint8_t, ledBytes + 1>;                            // compreso l'ID 0x80

enum class LedSource { program, local };    // chi accende CUE e FX: il programma via MIDI, oppure Zeta1 a ogni pressione
enum class VuSource  { program, faders };

struct Settings { int channel = 1; bool highRes = false; LedSource leds = LedSource::program; VuSource vu = VuSource::program; };

struct Snapshot
{
    std::array<float, numAnalog> analog {};
    std::array<bool, numAnalog> known {};
    std::array<bool, numButtons> pressed {};
    std::array<float, numButtons> lamp {};
    std::array<float, 2> playLamp {}, vu {};
};

class Translator
{
public:
    void setSettings (Settings, Messages& out);
    Settings getSettings() const;
    void setCrossfaderRange (Range);

    void hardware (const Report&, Messages& out);
    void setAnalog (int index, float value01, Messages& out);      // dallo schermo
    void setButton (int index, bool down, Messages& out);          // dallo schermo
    void sendAllPositions (Messages& out);
    void disconnected (Messages& out);                             // rilascia i tasti rimasti giu'
    void incoming (const uint8_t* data, size_t size);              // MIDI dal programma: LED e meter

    LedFrame leds() const;
    Snapshot snapshot() const;

private:
    void analogMoved (int index, float value, bool force, Messages&);
    void buttonMoved (int index, bool down, Messages&);
    void releaseAll (Messages&);
    float vuLevel (int side) const;
    float lampLevel (int button) const;

    mutable std::mutex lock;
    Settings settings;
    Range xfade;
    std::array<int, numAnalog> lastRaw, lastSent;
    std::array<float, numAnalog> value {};
    std::array<bool, numAnalog> seen {};
    std::array<bool, numButtons> hwDown {}, down {}, on {};
    std::array<float, numButtons> bright {};
    std::array<int, numButtons> heldNote { -1, -1, -1, -1, -1 };
    std::array<float, 2> play {}, vu {};
public:
    Translator() { lastRaw.fill (-1000); lastSent.fill (-1); bright.fill (1.f); }
};
}
