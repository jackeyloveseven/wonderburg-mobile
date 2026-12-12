#pragma once
#include <string>

namespace Game {

class ProfileMgr {
public:
    static constexpr int TOTAL_LEVELS = 39; // 0..31 story, 32..38 bonus
    static constexpr int SAVE_VERSION = 4;  // v4 = v3 + daily challenge + cumulative meta stats
    std::u16string mPlayerName = u"喵镇长";
    // 0=unplayed/locked, 1=completed normal, 2=completed expert. Load() clamps every decoded
    // slot into exactly this domain, so the in-memory array never carries a corrupt value.
    int mLevelStatus[TOTAL_LEVELS] = {};
    int mJustCompletedLevel = -1;
    bool mHasPlayedBefore = true;
    bool mMeowburgTheme = true;
    bool mMusicEnabled = true;
    bool mSfxEnabled = true;
    int mGameSpeedMul = 1;
    bool mShakeEnabled = true;
    // Set by Load(): when running headless (--self-test / --headless / --script),
    // Save() must never touch the real profile on disk.
    bool mHeadless = false;

    // Daily challenge (save v4). The local date key YYYYMMDD *is* the aiforge seed, so one day =
    // one world for every player and --script aiforge:20261210 replays that exact 喵镇.
    // EnsureDailyToday() rolls these over at midnight (and on the first launch of a new day).
    int mDailyDateKey = 0;      // 20261210
    int mDailySeed = 0;         // == mDailyDateKey
    bool mDailyDone = false;    // today's seed cleared
    int mDailyBestTimeMs = -1;  // fastest clear of today's seed, -1 = none

    // Cumulative meta stats (save v4), merged from GameLogic runs by HarvestLevelStats() so the
    // home milestone popup and the map read them without touching gameplay code.
    // Invariant: [0, INT_MAX]. HarvestLevelStats() saturates instead of wrapping and Load()
    // clamps the decoded tail, so a save can never carry a negative total.
    int mTotalRentCollected = 0;
    int mTotalHousesBuilt = 0;
    int mTotalRepairs = 0;

    static ProfileMgr& Inst();
    void Load(bool headless = false);
    // Atomic write (<path>.tmp + fsync + rename). true = new record on disk; false = nothing
    // was replaced (the previous save is byte-identical) and the reason was logged.
    bool Save(bool headless = false);

    int GetCurrentActiveLevel() const;
    int GetUnlockedBonusCount() const;
    int GetChapterForLevel(int levelIdx) const;
    void SetChapterProgress(int chapter); // 0..7

    // Rolls the daily over when the local date changed; called by Load/Save/Harvest so a session
    // that runs past midnight flips on its next write instead of showing yesterday's seed.
    void EnsureDailyToday();
    int GetDailySeed();          // today's fixed aiforge seed (calls EnsureDailyToday first)
    bool IsDailyDoneToday();     // did the player clear today's seed
    int GetDailyBestTimeMs();    // best clear time today, -1 = not cleared

    // Entrances (map button, home popup) call BeginDailyAttempt() right before
    // app->StartCustomAILevel(ProfileMgr::Inst().GetDailySeed()); a won run is then recorded by
    // HarvestLevelStats()/Save(). Any other level launch must call CancelDailyAttempt() first.
    void BeginDailyAttempt();
    void CancelDailyAttempt();
    bool IsDailyAttemptActive() const { return mDailyAttemptActive; }

    // Folds the live GameLogic counters into the cumulative totals (delta-based, so a mid-level
    // Save -- speed toggle -- and the final win Save cannot double count) and records a won daily
    // run. Idempotent; Save() calls it before writing.
    void HarvestLevelStats();

private:
    int TodayKey() const; // local YYYYMMDD (headless QA can pin it with WBQA_DAYKEY)
    bool mDailyAttemptActive = false;
    int mHarvestedRent = 0;    // last GameLogic counters already folded into the totals
    int mHarvestedHouses = 0;
    int mHarvestedRepairs = 0;
};

} // namespace Game
