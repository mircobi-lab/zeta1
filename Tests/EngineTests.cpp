// Prova del motore con uno Z1 finto al posto della libreria USB: collegamento, comandi, luci, cavo staccato, ricollegamento.
#include "../Source/Engine.h"
#include <hidapi.h>
#include <cstdio>
#include <cstring>
#include <deque>
#include <mutex>
struct hid_device_ {};
static std::mutex mx; static bool plugged = false, openFails = false; static int pid = 0x1210;
static std::deque<std::vector<unsigned char>> in; static std::vector<unsigned char> led; static int writes = 0; static hid_device_ dev;
static wchar_t product[] = L"Traktor Kontrol Z1"; static char path[] = "finto";
extern "C" {
int hid_init() { return 0; } int hid_exit() { return 0; }
#if defined(__APPLE__)
void hid_darwin_set_open_exclusive (int) {}
#endif
hid_device_info* hid_enumerate (unsigned short, unsigned short) { std::scoped_lock l (mx); if (! plugged) return nullptr; auto* d = new hid_device_info(); d->path = path; d->vendor_id = 0x17cc; d->product_id = (unsigned short) pid; d->product_string = product; d->usage_page = 0xff01; return d; }
void hid_free_enumeration (hid_device_info* d) { delete d; }
hid_device* hid_open_path (const char*) { return openFails ? nullptr : &dev; }
void hid_close (hid_device*) {}
const wchar_t* hid_error (hid_device*) { return L"finto"; }
int hid_get_feature_report (hid_device*, unsigned char* b, size_t) { std::memset (b + 1, 0, 32); b[29] = 60; b[31] = 0xa0; b[32] = 0x0f; return 33; }
int hid_get_input_report (hid_device*, unsigned char* b, size_t) { std::memset (b + 1, 0, 29); return 30; }
int hid_get_serial_number_string (hid_device*, wchar_t* s, size_t) { s[0] = L'7'; s[1] = 0; return 0; }
int hid_read_timeout (hid_device*, unsigned char* b, size_t, int ms) { { std::scoped_lock l (mx); if (! plugged) return -1; if (! in.empty()) { auto r = in.front(); in.pop_front(); std::memcpy (b, r.data(), r.size()); return (int) r.size(); } } juce::Thread::sleep (ms); return 0; }
int hid_write (hid_device*, const unsigned char* d, size_t n) { std::scoped_lock l (mx); led.assign (d, d + n); ++writes; return (int) n; }
}
static int failed = 0;
#define CHECK(x) do { if (! (x)) { ++failed; std::printf ("NO  riga %d: %s\n", __LINE__, #x); } } while (0)
template <typename F> static bool until (F f) { for (int i = 0; i < 400; ++i) { if (f()) return true; juce::Thread::sleep (10); } return false; }
static void report (int fader, int buttons) { std::vector<unsigned char> r (30); r[0] = 1; r[0x17] = (unsigned char) (fader & 255); r[0x18] = (unsigned char) (fader >> 8); r[29] = (unsigned char) buttons; std::scoped_lock l (mx); in.push_back (r); }
static int ledAt (size_t i) { std::scoped_lock l (mx); return i < led.size() ? led[i] : -1; }

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    {
        Engine e; e.start();
        juce::Thread::sleep (100); CHECK (e.getState() == Engine::State::searching);
        { std::scoped_lock l (mx); plugged = true; }
        CHECK (until ([&] { return e.getState() == Engine::State::connected; }));
        CHECK (e.getDeviceInfo() == "7" && until ([&] { return e.snapshot().known[0]; }));
        CHECK (until ([] { return ledAt (0x0f) == 10; }));            // tasti tenui appena collegato
        report (4095, 0x10);
        CHECK (until ([] { return ledAt (0x0f) == 127; }));
        CHECK (e.snapshot().analog[zeta1::faderA] > .99f && e.getLastMessage().startsWith ("NOTA 37"));
        juce::Thread::sleep (50); const int w = writes; juce::Thread::sleep (200); CHECK (writes == w);   // fermo: niente traffico
        { std::scoped_lock l (mx); plugged = false; }
        CHECK (until ([&] { return e.getState() == Engine::State::searching; }));
        CHECK (! e.snapshot().pressed[zeta1::cueA]);
        { std::scoped_lock l (mx); plugged = true; openFails = true; }
        CHECK (until ([&] { return e.getState() == Engine::State::busy; }));
        { std::scoped_lock l (mx); openFails = false; }
        CHECK (until ([&] { return e.getState() == Engine::State::connected; }));
    }
    for (size_t i = 1; i < 22; ++i) CHECK (ledAt (i) == 0);           // uscita: tutto spento
    { std::scoped_lock l (mx); pid = 0x9999; }
    { Engine e; e.start(); CHECK (until ([&] { return e.getState() == Engine::State::otherModel; })); }
    std::printf ("Motore con Z1 finto: %d falliti\n", failed);
    return failed != 0;
}
