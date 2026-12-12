#pragma once

namespace Game {

class WonderburgApp;

namespace QaSuite {

// Mission 4: in-process four-piece QA suite, wired to `--headless --qa-suite`
// (WonderburgApp::RunScriptCommand("qa-suite")). The four pieces are:
//   1. save-file fuzz    -- 15 adversarial profile payloads through ProfileMgr;
//   2. UI geometry       -- 20:9 / 16:9 / 4:3, every visible ButtonWidget;
//   3. screen FSM stress -- 1000 deterministic random screen/level/theme/zoom steps;
//   4. texture audit     -- 5 level round-trips + 3 theme switches, no monotonic growth.
// Prints one `QA ...` evidence line per piece plus a final `QA-SUITE result=...` summary.
// Returns true only when all four pass. Test-only code: it restores profile/theme/aspect/
// screen state before returning and never writes the player save (ProfileMgr is headless).
bool Run(WonderburgApp& app);

} // namespace QaSuite
} // namespace Game
