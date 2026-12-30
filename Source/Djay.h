#pragma once
#include <string>
namespace zeta1
{
constexpr const char* djayEndpoint = "MBStudio91 Z1";     // deve essere uguale al nome della porta MIDI
std::string djayMapping (int midiChannel);                // testo del file .djayMidiMapping
}
