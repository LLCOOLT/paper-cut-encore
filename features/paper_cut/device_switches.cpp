// The switches of listed features that this game leaves out (gPortLabNotHere: device_not_here.cpp, itself_rows.cpp,
// runs_not_here.cpp). Paper Cut adds each listed feature's own switch before those lists are asked, so they are hidden here:
// otherwise the switch would stand alone, without the feature it switches.
#include "framework/kit.h"
#include "port/labs.h"
#include "port/settings.h"

namespace {

pce::features::EachFrame s_Frame([] {
    static int s_Frames = 0;
    if (s_Frames < 4 && ++s_Frames == 4) {  // (after the last of the lists has taken its place)
        for (int i = 0; i < portLabCount(); i++) {
            const PortLabInfo* const feature = portLabAt(i);
            if (feature->optIn && portLabStashed(feature->id)) {
                portSettingsSetShown(feature->key, [] { return 0; });
            }
        }
    }
});

}  // namespace
