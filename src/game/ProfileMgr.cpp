#include "ProfileMgr.h"

namespace Game {

ProfileMgr& ProfileMgr::Inst() {
    static ProfileMgr inst;
    return inst;
}

void ProfileMgr::Load() {
    // Default single profile for M1; full multi-profile dialog comes with MapScreen/Dialogs
}

void ProfileMgr::Save() {}

} // namespace Game
