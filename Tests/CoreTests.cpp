#include "../Source/Z1Core.h"
#include <cstdio>
using namespace zeta1;
static int failed = 0, total = 0;
#define CHECK(x) do { ++total; if (! (x)) { ++failed; std::printf ("NO  riga %d: %s\n", __LINE__, #x); } } while (0)

static std::array<uint8_t, 30> raw (int fill = 0) { std::array<uint8_t, 30> d {}; d[0] = 1; for (int i = 0; i < 14; ++i) { d[(size_t) (1 + 2 * i)] = (uint8_t) (fill & 255); d[(size_t) (2 + 2 * i)] = (uint8_t) (fill >> 8); } return d; }
static void put (std::array<uint8_t, 30>& d, int off, int v) { d[(size_t) off] = (uint8_t) (v & 255); d[(size_t) off + 1] = (uint8_t) (v >> 8); }
static Messages feed (Translator& t, const std::array<uint8_t, 30>& d) { Messages m; t.hardware (*parseReport (d.data(), d.size()), m); return m; }

int main()
{
    {   // lettura del report
        auto d = raw();
        put (d, 0x01, 4095); put (d, 0x0b, 100); put (d, 0x1b, 2048); d[29] = 0x02 | 0x01;
        auto r = parseReport (d.data(), d.size());
        CHECK (r && r->analog[gainA] == 4095 && r->analog[gainB] == 100 && r->analog[crossfader] == 2048);
        CHECK (r->buttons[mode] && r->buttons[cueB] && ! r->buttons[cueA] && ! r->buttons[fxA] && ! r->buttons[fxB]);
        CHECK (! parseReport (d.data(), 29)); d[0] = 2; CHECK (! parseReport (d.data(), 30)); CHECK (! parseReport (nullptr, 30));
    }
    {   // prima lettura: tutte le posizioni; poi solo cio' che si muove, senza tremolio
        Translator t; auto d = raw (2000);
        CHECK (feed (t, d).size() == 14);
        CHECK (feed (t, d).empty());
        put (d, 0x17, 2006); CHECK (feed (t, d).empty());
        put (d, 0x17, 4095); auto m = feed (t, d);
        CHECK (m.size() == 1 && m[0] == (Message { 0xb0, 25, 127 }));
        put (d, 0x17, 0); m = feed (t, d); CHECK (m.size() == 1 && m[0][2] == 0);
    }
    {   // una corsa lenta tocca tutti i 128 valori
        Translator t; auto d = raw(); feed (t, d); int seen = 0;
        for (int v = 1; v <= 4095; ++v) { put (d, 1, v); seen += (int) feed (t, d).size(); }
        CHECK (seen == 127);
    }
    {   // 14 bit
        Translator t; Messages m; Settings s; s.highRes = true; s.channel = 3; t.setSettings (s, m);
        auto d = raw(); feed (t, d); put (d, 1, 4095); m = feed (t, d);
        CHECK (m.size() == 2 && m[0] == (Message { 0xb2, 14, 127 }) && m[1] == (Message { 0xb2, 46, 127 }));
    }
    {   // cambio risoluzione, poi INVIA POSIZIONI
        Translator t; Messages m; feed (t, raw (4095)); Settings s; s.highRes = true; t.setSettings (s, m);
        t.sendAllPositions (m); CHECK (m.size() == 28 && t.snapshot().known[gainA]);
    }
    {   // taratura del crossfader
        std::array<uint8_t, 33> c {}; c[0] = 0xd2; c[29] = 60; c[31] = 0xa0; c[32] = 0x0f;
        auto r = parseCrossfaderRange (c.data(), c.size()); CHECK (r && r->min == 60 && r->max == 4000);
        c[32] = 0; CHECK (! parseCrossfaderRange (c.data(), c.size()));
        Translator t; t.setCrossfaderRange (*r); auto d = raw (2000); feed (t, d);
        put (d, 0x1b, 62); CHECK (feed (t, d).back()[2] == 0);
        put (d, 0x1b, 3997); CHECK (feed (t, d).back()[2] == 127);
    }
    {   // tasti, MODE come shift, rilascio della nota giusta
        Translator t; auto d = raw(); feed (t, d);
        d[29] = 0x10; CHECK (feed (t, d) == (Messages { { 0x90, 37, 127 } }));
        d[29] = 0;    CHECK (feed (t, d) == (Messages { { 0x80, 37, 0 } }));
        d[29] = 0x02 | 0x04; CHECK (feed (t, d) == (Messages { { 0x90, 36, 127 }, { 0x90, 43, 127 } }));
        d[29] = 0x04; CHECK (feed (t, d) == (Messages { { 0x80, 36, 0 } }));
        Messages m; t.disconnected (m); CHECK (m == (Messages { { 0x80, 43, 0 } }));
        CHECK (feed (t, raw()).empty());     // ricollegato, stessa posizione: niente doppioni
    }
    {   // cambio canale con un tasto giu': la nota si chiude sul canale vecchio
        Translator t; Messages m; t.setButton (cueA, true, m); m.clear();
        Settings s; s.channel = 2; t.setSettings (s, m); CHECK (m == (Messages { { 0x80, 37, 0 } }));
    }
    {   // LED dal programma
        Translator t; auto f = t.leds(); CHECK (f[0] == 0x80 && f.size() == 22 && f[0x0f] == 10 && f[0x13] == 10 && f[0x11] == 0);
        const uint8_t on[] { 0x90, 37, 127 }, play[] { 0x90, 44, 127 }, vu[] { 0xb0, 60, 127 }, half[] { 0xb0, 61, 64 }, other[] { 0x91, 38, 127 };
        t.incoming (on, 3); t.incoming (play, 3); t.incoming (vu, 3); t.incoming (half, 3); t.incoming (other, 3); t.incoming (on, 1);
        f = t.leds();
        CHECK (f[0x0f] == 127 && f[0x14] == 127 && f[0x10] == 10);
        CHECK (f[1] == 127 && f[7] == 127 && f[8] == 127 && f[10] == 127 && f[11] == 0);
        const uint8_t off[] { 0x80, 37, 0 }; t.incoming (off, 3); CHECK (t.leds()[0x0f] == 10);
    }
    {   // LED locali e meter dai fader
        Translator t; Messages m; Settings s; s.leds = LedSource::local; s.vu = VuSource::faders; t.setSettings (s, m);
        t.setButton (fxA, true, m); t.setButton (fxA, false, m); CHECK (t.leds()[0x12] == 127);
        t.setButton (fxA, true, m); t.setButton (fxA, false, m); CHECK (t.leds()[0x12] == 10);
        t.setAnalog (faderA, 1.f, m); CHECK (t.leds()[7] == 127 && t.leds()[8] == 0);
    }
    std::printf ("%d controlli, %d falliti\n", total, failed);
    return failed != 0;
}
