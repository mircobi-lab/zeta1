#import <AppKit/AppKit.h>
#include "Mac.h"

// Impostazioni di accessibilita' lette dal kit grafico
namespace mbstudio::ui
{
bool systemReducesMotion()     { return [[NSWorkspace sharedWorkspace] accessibilityDisplayShouldReduceMotion]; }
bool systemIncreasesContrast() { return [[NSWorkspace sharedWorkspace] accessibilityDisplayShouldIncreaseContrast]; }
}

// Con la finestra nascosta macOS rallenta le app (App Nap): per un controller vorrebbe dire comandi in ritardo.
static id<NSObject> activity = nil;
void keepAwakeInBackground()
{
    if (activity == nil)
        activity = [[[NSProcessInfo processInfo] beginActivityWithOptions: (NSActivityUserInitiatedAllowingIdleSystemSleep | NSActivityLatencyCritical)
                                                                   reason: @"Controller MIDI attivo"] retain];
}
