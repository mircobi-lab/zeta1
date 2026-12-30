#include "Djay.h"
#include "Z1Core.h"
#include <sstream>

/*  Il formato non e' documentato da Algoriddim. Struttura presa da MBStudio91 Consolle (provata con djay), comandi solo
    tra quelli presenti in file salvati da djay (docs/keypaths-verificati.txt, controllati da Tests/check_mapping.py).
    Niente "pickup": lo Z1 ha comandi assoluti e djay deve seguire la posizione vera dei fader.
    CUE MIX resta fuori: il nome del suo comando non e' verificato, si assegna in djay con un movimento.               */
namespace zeta1
{
std::string djayMapping (int midiChannel)
{
    const int ch = midiChannel - 1;                       // nel file i canali partono da 0
    std::ostringstream o;
    auto num = [&] (const char* tabs, const char* key, int v) { o << tabs << "<key>" << key << "</key>\n" << tabs << "<integer>" << v << "</integer>\n"; };
    auto str = [&] (const char* tabs, const char* key, const std::string& v) { o << tabs << "<key>" << key << "</key>\n" << tabs << "<string>" << v << "</string>\n"; };
    auto range = [&] (const char* tabs)
    {
        o << tabs << "<key>midiMaxValue</key>\n" << tabs << "<real>127</real>\n" << tabs << "<key>midiMinValue</key>\n" << tabs << "<real>0</real>\n";
    };
    auto cc = [&] (int index, const std::string& path)
    {
        o << "\t\t<dict>\n";
        str ("\t\t\t", "keyPath", path); num ("\t\t\t", "midiChannel", ch); num ("\t\t\t", "midiData", firstCc + index); num ("\t\t\t", "midiMessageType", 3);
        o << "\t\t</dict>\n";
    };
    auto note = [&] (int button, bool shifted, const std::string& path)
    {
        o << "\t\t<dict>\n";
        str ("\t\t\t", "keyPath", path); num ("\t\t\t", "midiChannel", ch);
        num ("\t\t\t", "midiData", firstNote + button + (shifted ? shiftedOffset : 0)); num ("\t\t\t", "midiMessageType", 1);
        o << "\t\t\t<key>output</key>\n\t\t\t<dict>\n"; range ("\t\t\t\t"); o << "\t\t\t</dict>\n\t\t</dict>\n";
    };

    o << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
         "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
         "<plist version=\"1.0\">\n<dict>\n\t<key>controls</key>\n\t<array>\n";
    cc (crossfader, "mixer.crossfade");
    for (int d = 0; d < 2; ++d)
    {
        const auto n = std::to_string (d + 1), deck = "turntable" + n + ".";
        o << "\t\t<dict>\n"; str ("\t\t\t", "headingTitle", "Zeta1 - deck " + n); o << "\t\t</dict>\n";
        const int first = d == 0 ? gainA : gainB;
        cc (first,     deck + "gain");
        cc (first + 1, deck + "highEQ");
        cc (first + 2, deck + "midEQ");
        cc (first + 3, deck + "lowEQ");
        cc (first + 4, deck + "filter");
        cc (faderA + d, "mixer.lineVolume" + n);
        note (cueA + d, false, "mixer.monitorActive" + n);
        note (cueA + d, true,  deck + "cuePositionOrJumpConsideringPlayState1");
        note (fxA + d,  false, deck + "fx1Enabled");
        note (fxA + d,  true,  deck + "playPause");       // la sua luce e' quella rossa sotto FX
    }
    o << "\t</array>\n";
    str ("\t", "editor", "MBStudio91 Zeta1");
    str ("\t", "endpointName", djayEndpoint);
    o << "\t<key>outputs</key>\n\t<array>\n";
    for (int d = 0; d < 2; ++d)
    {
        o << "\t\t<dict>\n"; str ("\t\t\t", "controlType", "control"); str ("\t\t\t", "keyPath", "turntable" + std::to_string (d + 1) + ".monoMeter");
        num ("\t\t\t", "midiChannel", ch); num ("\t\t\t", "midiData", d == 0 ? vuCcA : vuCcB); num ("\t\t\t", "midiMessageType", 3);
        range ("\t\t\t"); o << "\t\t</dict>\n";
    }
    o << "\t</array>\n";
    num ("\t", "schemeVersion", 1); num ("\t", "version", 0);
    o << "</dict>\n</plist>\n";
    return o.str();
}
}
