#include "Z1Core.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace zeta1
{
// posizione di ogni valore nel report, nell'ordine di Analog
static constexpr int analogOffset[numAnalog] = { 1, 3, 5, 7, 9,  11, 13, 15, 17, 19,  21, 23, 25, 27 };
static constexpr uint8_t buttonMask[numButtons] = { 0x02, 0x10, 0x01, 0x04, 0x08 };
static constexpr int buttonLed[numButtons] = { 0x13, 0x0f, 0x10, 0x12, 0x15 };   // byte del report 0x80
static constexpr int playLed[2] = { 0x11, 0x14 };                                // luce rossa sotto FX

std::optional<Report> parseReport (const uint8_t* d, size_t n)
{
    if (d == nullptr || n < (size_t) inputSize || d[0] != 0x01) return {};
    Report r;
    for (int i = 0; i < numAnalog; ++i)
        r.analog[(size_t) i] = (uint16_t) std::min (rawMax, d[analogOffset[i]] | (d[analogOffset[i] + 1] << 8));
    for (int i = 0; i < numButtons; ++i)
        r.buttons[(size_t) i] = (d[29] & buttonMask[i]) != 0;
    return r;
}

std::optional<Range> parseCrossfaderRange (const uint8_t* d, size_t n)
{
    if (d == nullptr || n < 33 || d[0] != 0xd2) return {};
    const Range r { d[29] | (d[30] << 8), d[31] | (d[32] << 8) };
    if (r.max > rawMax || r.max - r.min < 2000) return {};      // dati senza senso: si usa la corsa intera
    return r;
}

void Translator::setCrossfaderRange (Range r) { const std::scoped_lock l (lock); xfade = r; }
Settings Translator::getSettings() const { const std::scoped_lock l (lock); return settings; }

void Translator::setSettings (Settings s, Messages& out)
{
    const std::scoped_lock l (lock);
    s.channel = std::clamp (s.channel, 1, 16);
    if (s.channel != settings.channel) releaseAll (out);        // le note vanno chiuse sul canale vecchio
    if (s.highRes != settings.highRes || s.channel != settings.channel) lastSent.fill (-1);
    if (s.leds != settings.leds) on.fill (false);
    settings = s;
}

void Translator::hardware (const Report& r, Messages& out)
{
    const std::scoped_lock l (lock);
    for (int i = 0; i < numAnalog; ++i)
    {
        const int raw = r.analog[(size_t) i];
        const int hyst = settings.highRes ? 3 : 12;             // un passo a 7 bit vale circa 32 unita'
        const bool atEnd = raw == 0 || raw == rawMax;
        auto& last = lastRaw[(size_t) i];
        if (raw == last || (! atEnd && std::abs (raw - last) < hyst)) continue;
        last = raw;

        float v = (float) raw / (float) rawMax;
        if (i == crossfader)
        {
            const float lo = (float) xfade.min + 5.f, hi = (float) xfade.max - 5.f;   // il cursore non arriva mai ai bordi
            v = std::clamp (((float) raw - lo) / (hi - lo), 0.f, 1.f);
        }
        analogMoved (i, v, false, out);
    }
    for (int i = 0; i < numButtons; ++i)                        // MODE e' il primo: vale gia' per gli altri tasti
        if (r.buttons[(size_t) i] != hwDown[(size_t) i])
        {
            hwDown[(size_t) i] = r.buttons[(size_t) i];
            buttonMoved (i, r.buttons[(size_t) i], out);
        }
}

void Translator::setAnalog (int i, float v, Messages& out)
{
    if (i < 0 || i >= numAnalog) return;
    const std::scoped_lock l (lock);
    analogMoved (i, std::clamp (v, 0.f, 1.f), false, out);
}
void Translator::setButton (int i, bool d, Messages& out)
{
    if (i < 0 || i >= numButtons) return;
    const std::scoped_lock l (lock);
    buttonMoved (i, d, out);
}
void Translator::sendAllPositions (Messages& out)
{
    const std::scoped_lock l (lock);
    for (int i = 0; i < numAnalog; ++i)
        if (seen[(size_t) i]) analogMoved (i, value[(size_t) i], true, out);
}
void Translator::disconnected (Messages& out)
{
    const std::scoped_lock l (lock);
    releaseAll (out);
    hwDown.fill (false);
    lastRaw.fill (-1000);
}

void Translator::analogMoved (int i, float v, bool force, Messages& out)
{
    value[(size_t) i] = v;
    seen[(size_t) i] = true;
    const int full = settings.highRes ? 16383 : 127;
    const int q = (int) std::lround (v * (float) full);
    if (! force && q == lastSent[(size_t) i]) return;
    lastSent[(size_t) i] = q;
    const auto status = (uint8_t) (0xb0 | (settings.channel - 1));
    const auto cc = (uint8_t) (firstCc + i);
    if (settings.highRes)
    {
        out.push_back ({ status, cc, (uint8_t) (q >> 7) });
        out.push_back ({ status, (uint8_t) (cc + 32), (uint8_t) (q & 127) });
    }
    else out.push_back ({ status, cc, (uint8_t) q });
}

void Translator::buttonMoved (int i, bool d, Messages& out)
{
    auto& held = heldNote[(size_t) i];
    if (d == (held >= 0)) return;
    down[(size_t) i] = d;
    const auto ch = (uint8_t) (settings.channel - 1);
    if (d)
    {
        const bool shifted = i != mode && heldNote[mode] >= 0;
        held = firstNote + i + (shifted ? shiftedOffset : 0);
        out.push_back ({ (uint8_t) (0x90 | ch), (uint8_t) held, 127 });
        if (! shifted && i != mode && settings.leds == LedSource::local) on[(size_t) i] = ! on[(size_t) i];
    }
    else
    {
        out.push_back ({ (uint8_t) (0x80 | ch), (uint8_t) held, 0 });   // la stessa nota della pressione, anche se MODE e' gia' su
        held = -1;
    }
}

void Translator::releaseAll (Messages& out) { for (int i = 0; i < numButtons; ++i) buttonMoved (i, false, out); }

void Translator::incoming (const uint8_t* d, size_t n)
{
    if (d == nullptr || n < 3) return;
    const std::scoped_lock l (lock);
    if ((d[0] & 0x0f) != settings.channel - 1) return;
    const int type = d[0] & 0xf0, num = d[1], val = d[2];
    if (type == 0x90 || type == 0x80)
    {
        const float level = type == 0x90 ? (float) val / 127.f : 0.f;
        const int b = num - firstNote;
        if (b >= 0 && b < numButtons)
        {
            if (settings.leds == LedSource::program) { on[(size_t) b] = level > 0; if (level > 0) bright[(size_t) b] = level; }
        }
        else if (num == firstNote + fxA + shiftedOffset) play[0] = level;
        else if (num == firstNote + fxB + shiftedOffset) play[1] = level;
    }
    else if (type == 0xb0 && (num == vuCcA || num == vuCcB)) vu[num == vuCcB] = (float) val / 127.f;
}

float Translator::vuLevel (int side) const
{
    return settings.vu == VuSource::faders ? value[(size_t) (side == 0 ? faderA : faderB)] : vu[(size_t) side];
}
float Translator::lampLevel (int i) const
{
    if (down[(size_t) i]) return 1.f;
    if (on[(size_t) i]) return settings.leds == LedSource::program ? std::max (.2f, bright[(size_t) i]) : 1.f;
    return .08f;                                                // tenue: il tasto si trova al buio
}

LedFrame Translator::leds() const
{
    const std::scoped_lock l (lock);
    LedFrame f {};
    f[0] = 0x80;
    auto to = [] (float v) { return (uint8_t) std::lround (std::clamp (v, 0.f, 1.f) * 127.f); };
    for (int side = 0; side < 2; ++side)
    {
        const int lit = (int) std::floor (vuLevel (side) * (float) vuLeds + .001f);
        for (int i = 0; i < vuLeds; ++i) f[(size_t) (1 + side * vuLeds + i)] = i < lit ? 0x7f : 0;
        f[(size_t) playLed[side]] = to (play[(size_t) side]);
    }
    for (int i = 0; i < numButtons; ++i) f[(size_t) buttonLed[i]] = to (lampLevel (i));
    return f;
}

Snapshot Translator::snapshot() const
{
    const std::scoped_lock l (lock);
    Snapshot s;
    s.analog = value; s.pressed = down; s.playLamp = play;
    s.known = seen;
    for (int i = 0; i < numButtons; ++i) s.lamp[(size_t) i] = lampLevel (i);
    for (int i = 0; i < 2; ++i) s.vu[(size_t) i] = vuLevel (i);
    return s;
}
}
