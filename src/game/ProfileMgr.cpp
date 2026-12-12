#include "ProfileMgr.h"
#include "GameLogic.h"     // live per-run counters + level outcome (daily record / cumulative totals)
#include "MeowburgTheme.h" // mIsCustomAILevel: only an actual aiforge run can be the daily seed
#include "sexy/SexyTypes.h"
#include <SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <limits>
#ifdef _WIN32
#include <io.h>
#ifndef NOMINMAX
#define NOMINMAX // windows.h min/max macros would break the std::clamp/min/max calls below
#endif
#include <windows.h> // MoveFileExA: replace the save file in one atomic rename
#else
#include <unistd.h>  // fsync
#endif

namespace Game {

static constexpr int CHAPTER_THRESHOLDS[7] = {2, 6, 11, 16, 21, 26, 32};

// Save-v4 field domains. Cumulative meta stats saturate at INT_MAX (fold() clamps there and
// Load() rejects anything outside [0, INT_MAX]); a level slot is 0 = unplayed, 1 = normal clear,
// 2 = expert clear, and anything else is a corrupt record. Naming them keeps HarvestLevelStats(),
// Load() and Save() on one contract without changing the v4 byte layout.
static constexpr int32_t kTotalStatMax = std::numeric_limits<int32_t>::max();
static constexpr int kLevelStatusMax = 2;

ProfileMgr& ProfileMgr::Inst() {
    static ProfileMgr inst;
    return inst;
}

namespace {

// Strict YYYYMMDD parse for the QA date pin; anything else ("", "2026-12-10", "123") is
// rejected so a typo cannot silently freeze the profile on a bogus day.
int ParseDateKey(const char* s) {
    if (!s || !*s) return 0;
    int v = 0;
    int digits = 0;
    for (const char* p = s; *p; ++p) {
        if (*p < '0' || *p > '9' || digits >= 8) return 0;
        v = v * 10 + (*p - '0');
        ++digits;
    }
    return (digits == 8) ? v : 0;
}

} // namespace

int ProfileMgr::TodayKey() const {
    // QA hook: --headless runs may pin the local date (WBQA_DAYKEY=20261210) so the cross-day
    // rollover is testable without touching the machine clock. Windowed play ignores it.
    if (mHeadless) {
        const int qa = ParseDateKey(std::getenv("WBQA_DAYKEY"));
        if (qa > 0) return qa;
    }
    const std::time_t now = std::time(nullptr);
    std::tm lt{};
#ifdef _WIN32
    localtime_s(&lt, &now);
#else
    localtime_r(&now, &lt);
#endif
    return (lt.tm_year + 1900) * 10000 + (lt.tm_mon + 1) * 100 + lt.tm_mday;
}

void ProfileMgr::EnsureDailyToday() {
    const int today = TodayKey();
    if (today <= 0) return;
    if (mDailyDateKey == today && mDailySeed != 0) return;
    // Seed == date key: same day = same world for every player, and the exact layout can be
    // replayed headlessly with --script aiforge:<YYYYMMDD> (procedural-gen: one seed, one world).
    mDailyDateKey = today;
    mDailySeed = today;
    mDailyDone = false;
    mDailyBestTimeMs = -1;
    mDailyAttemptActive = false;
}

int ProfileMgr::GetDailySeed() {
    EnsureDailyToday();
    return mDailySeed;
}

bool ProfileMgr::IsDailyDoneToday() {
    EnsureDailyToday();
    return mDailyDone;
}

int ProfileMgr::GetDailyBestTimeMs() {
    EnsureDailyToday();
    return mDailyBestTimeMs;
}

void ProfileMgr::BeginDailyAttempt() {
    EnsureDailyToday();
    mDailyAttemptActive = true;
}

void ProfileMgr::CancelDailyAttempt() {
    mDailyAttemptActive = false;
}

void ProfileMgr::HarvestLevelStats() {
    EnsureDailyToday();
    auto& gl = GameLogic::Inst();
    // Delta-based merge: the same counters are read again by the next Save (speed toggle,
    // win settlement, map entry), so only the unseen increment may be added. A level restart
    // resets the counters to 0, which yields a negative delta and just re-bases the snapshot.
    // Saturating fold: the totals are monotone counters, so INT_MAX is a legitimate long-run
    // cap. Both the subtraction and the addition are done in int64_t because the old
    // "int total += delta" silently wrapped (signed overflow = UB): a player sitting at
    // INT_MAX rent who collected 5000 more stored -2147478649, which Load()'s max(0, ...)
    // then flattened to 0 -- the whole cumulative counter was lost without any error.
    auto fold = [](int cur, int& last, int& total) {
        const int64_t delta = static_cast<int64_t>(cur) - static_cast<int64_t>(last);
        if (delta > 0) {
            const int64_t sum = static_cast<int64_t>(total) + delta;
            total = (sum >= static_cast<int64_t>(kTotalStatMax)) ? static_cast<int>(kTotalStatMax)
                                                                    : static_cast<int>(sum);
        }
        last = cur;
    };
    fold(gl.mTotalRentCollected, mHarvestedRent, mTotalRentCollected);
    fold(gl.mTotalBuiltCount, mHarvestedHouses, mTotalHousesBuilt);
    fold(gl.mTotalRepairs, mHarvestedRepairs, mTotalRepairs);

    // Daily record: only a cleared aiforge run counts, and only when an entrance started it.
    // Idempotent -- a second Save while the victory screen is still up re-reads the same numbers.
    if (!mDailyAttemptActive || !MeowburgTheme::Inst().mIsCustomAILevel) return;
    if (gl.mOutcome != LevelOutcome::WON_GOLD && gl.mOutcome != LevelOutcome::WON_SILVER) return;
    const int ms = static_cast<int>(std::lround(gl.mElapsedTime * 1000.0f));
    if (ms <= 0) return;
    mDailyDone = true;
    if (mDailyBestTimeMs < 0 || ms < mDailyBestTimeMs) mDailyBestTimeMs = ms;
}

int ProfileMgr::GetCurrentActiveLevel() const {
    for (int i = 0; i < 32; ++i) {
        if (mLevelStatus[i] < 1) return i;
    }
    return 32; // All 32 story levels completed
}

int ProfileMgr::GetUnlockedBonusCount() const {
    int active = GetCurrentActiveLevel();
    int cnt = 0;
    for (int i = 0; i < 7; ++i) {
        if (active >= CHAPTER_THRESHOLDS[i]) ++cnt;
    }
    return cnt;
}

int ProfileMgr::GetChapterForLevel(int levelIdx) const {
    if (levelIdx >= 32) return levelIdx - 32;
    for (int ch = 0; ch < 7; ++ch) {
        if (levelIdx < CHAPTER_THRESHOLDS[ch]) return ch;
    }
    return 6;
}

void ProfileMgr::SetChapterProgress(int chapter) {
    if (chapter <= 0) {
        std::memset(mLevelStatus, 0, sizeof(mLevelStatus));
        return;
    }
    int upTo = (chapter >= 7) ? 32 : CHAPTER_THRESHOLDS[chapter - 1];
    for (int i = 0; i < 32; ++i) {
        mLevelStatus[i] = (i < upTo) ? 2 : 0;
    }
    int bonuses = (chapter >= 7) ? 7 : chapter;
    for (int i = 0; i < 7; ++i) {
        mLevelStatus[32 + i] = (i < bonuses) ? 1 : 0;
    }
}

void ProfileMgr::Load(bool headless) {
    mHeadless = headless;
    std::memset(mLevelStatus, 0, sizeof(mLevelStatus));
    mPlayerName = u"喵镇长";
    mMeowburgTheme = true;
    mMusicEnabled = true;
    mSfxEnabled = true;
    mGameSpeedMul = 1;
    mShakeEnabled = true;
    mDailyDateKey = 0;
    mDailySeed = 0;
    mDailyDone = false;
    mDailyBestTimeMs = -1;
    mTotalRentCollected = 0;
    mTotalHousesBuilt = 0;
    mTotalRepairs = 0;
    mDailyAttemptActive = false;
    mHarvestedRent = 0;
    mHarvestedHouses = 0;
    mHarvestedRepairs = 0;
    // QA hook: a headless run with WBQA_PROFILE=<path> reads that file instead of the player
    // save, so old-version migration is checked against real bytes. Save() is already a no-op
    // when headless, so a QA file is never written back; windowed behaviour is unchanged.
    const char* qaFile = headless ? std::getenv("WBQA_PROFILE") : nullptr;
    const bool qa = (qaFile != nullptr && *qaFile != '\0');
    std::string path;
    if (qa) {
        path = qaFile;
    } else if (headless) {
        return;
    } else {
        char* pref = SDL_GetPrefPath("Wonderburg", "WonderburgMobile");
        if (!pref) return;
        path = std::string(pref) + "profile.dat";
        SDL_free(pref);
    }

    // Parse into temporaries and commit only a complete record: a truncated or unknown-version
    // file falls back to the defaults instead of leaving a half-applied profile behind.
    int32_t ver = 0;
    bool ok = false;
    bool badName = false; // v4 record with a valid nameLen but invalid UTF-8 bytes
    FILE* f = std::fopen(path.c_str(), "rb");
    const bool existed = (f != nullptr);
    if (f) {
        int32_t lv[TOTAL_LEVELS] = {};
        uint8_t flags[5] = {1, 1, 1, 1, 1};
        uint32_t nameLen = 0;
        std::string utf8;
        ok = std::fread(&ver, sizeof(ver), 1, f) == 1 && ver >= 1 && ver <= SAVE_VERSION &&
             std::fread(lv, sizeof(int32_t), TOTAL_LEVELS, f) == (size_t)TOTAL_LEVELS;
        if (ok && ver >= 2) {
            ok = std::fread(flags, (ver >= 3) ? 5u : 4u, 1, f) == 1 &&
                 std::fread(&nameLen, sizeof(nameLen), 1, f) == 1 && nameLen <= 128;
            if (ok && nameLen > 0) {
                utf8.resize(nameLen);
                ok = std::fread(&utf8[0], 1, nameLen, f) == nameLen;
            }
        }
        // v4 tail: daily challenge + cumulative meta stats. A v1/v2/v3 record simply does not
        // reach this block and keeps the defaults above (lossless old-profile migration).
        int32_t dailyDate = 0, dailySeed = 0, dailyBest = -1;
        uint8_t dailyDone = 0;
        int32_t totalRent = 0, totalHouses = 0, totalRepairs = 0;
        if (ok && ver >= 4) {
            ok = std::fread(&dailyDate, sizeof(dailyDate), 1, f) == 1 &&
                 std::fread(&dailySeed, sizeof(dailySeed), 1, f) == 1 &&
                 std::fread(&dailyBest, sizeof(dailyBest), 1, f) == 1 &&
                 std::fread(&dailyDone, sizeof(dailyDone), 1, f) == 1 &&
                 std::fread(&totalRent, sizeof(totalRent), 1, f) == 1 &&
                 std::fread(&totalHouses, sizeof(totalHouses), 1, f) == 1 &&
                 std::fread(&totalRepairs, sizeof(totalRepairs), 1, f) == 1;
        }
        std::fclose(f);
        if (ok) {
            // Values outside 0 (unplayed) / 1 (normal clear) / 2 (expert clear) used to be taken
            // at face value: a record with INT_MAX in every slot loaded as cleared=39 while the
            // map's gold-medal counter (== 2) still read 0 -- "39/39 通关 / 0 枚奖章" -- and the
            // bogus value was then written straight back by the next Save. Clamp at the single
            // decoding point so the in-memory profile always honours the documented domain.
            for (int i = 0; i < TOTAL_LEVELS; ++i) {
                mLevelStatus[i] = std::clamp(lv[i], 0, kLevelStatusMax);
            }
            if (ver >= 2) {
                mMeowburgTheme = (flags[0] != 0);
                mMusicEnabled = (flags[1] != 0);
                mSfxEnabled = (flags[2] != 0);
                mGameSpeedMul = std::clamp((int)flags[3], 1, 3);
                // v2 has no shake byte: such a save must migrate to the shake default (on).
                if (ver >= 3) mShakeEnabled = (flags[4] != 0);
                if (nameLen > 0) {
                    std::u16string u16 = Sexy::Utf8ToU16(utf8);
                    // M4 fuzz: a corrupt name must fall back to the default instead of leaving
                    // replacement glyphs in the HUD. Canonical UTF-8 round-trips byte-for-byte,
                    // so the round-trip rejects truncated / overlong / invalid sequences without
                    // adding a second decoder. Save() keeps writing the same byte layout.
                    if (!u16.empty() && Sexy::U16ToUtf8(u16) == utf8) {
                        mPlayerName = std::move(u16);
                    } else {
                        badName = true;
                    }
                }
            }
            if (ver >= 4) {
                mDailyDateKey = dailyDate;
                mDailySeed = dailySeed;
                mDailyDone = (dailyDone != 0);
                mDailyBestTimeMs = (dailyBest > 0) ? dailyBest : -1;
                // Cumulative counters are unsigned-in-practice: negative tails are corrupt and
                // the upper end is the saturation cap fold() enforces, so a full [0, INT_MAX]
                // clamp is exactly the representable domain.
                mTotalRentCollected = std::clamp<int32_t>(totalRent, 0, kTotalStatMax);
                mTotalHousesBuilt = std::clamp<int32_t>(totalHouses, 0, kTotalStatMax);
                mTotalRepairs = std::clamp<int32_t>(totalRepairs, 0, kTotalStatMax);
            }
        }
    }
    if (!existed) std::printf("PROFILE: cannot open '%s', using defaults\n", path.c_str());
    else if (!ok) std::printf("PROFILE: '%s' ver=%d corrupt or truncated, using defaults\n",
                              path.c_str(), ver);
    else if (badName) std::printf("PROFILE: '%s' bad player name (invalid UTF-8), using default\n",
                                  path.c_str());
    // First launch of a new local day: pin today's seed and clear "done / best time".
    EnsureDailyToday();
    if (qa) {
        int cleared = 0;
        for (int i = 0; i < TOTAL_LEVELS; ++i) if (mLevelStatus[i] > 0) ++cleared;
        const int active = GetCurrentActiveLevel();
        std::printf("PROFILE_QA file=%s ver=%d ok=%d theme=%d music=%d sfx=%d speed=%d shake=%d "
                    "cleared=%d active=%d chapter=%d bonus=%d name=%s "
                    "dailyDate=%d dailySeed=%d dailyDone=%d dailyBestMs=%d "
                    "totalRent=%d houses=%d repairs=%d\n",
                    path.c_str(), ver, ok ? 1 : 0, mMeowburgTheme ? 1 : 0, mMusicEnabled ? 1 : 0,
                    mSfxEnabled ? 1 : 0, mGameSpeedMul, mShakeEnabled ? 1 : 0, cleared, active,
                    GetChapterForLevel(active), GetUnlockedBonusCount(),
                    Sexy::U16ToUtf8(mPlayerName).c_str(),
                    mDailyDateKey, mDailySeed, mDailyDone ? 1 : 0, mDailyBestTimeMs,
                    mTotalRentCollected, mTotalHousesBuilt, mTotalRepairs);
    }
}

bool ProfileMgr::Save(bool headless) {
    // Fold the live run before writing: level completion, the pause-menu speed toggle and the
    // map entry all funnel through Save(), so the cumulative totals and a won daily run are
    // persisted even on a session that never reaches the settlement screen a second time.
    HarvestLevelStats();

    std::string path;
    if (headless || mHeadless) {
        // Headless stays read-only by default. WBQA_SAVE=<path> opts a QA run into an explicit
        // write target (v3 -> v4 round-trip proof) and never touches the real player save.
        const char* qaSave = std::getenv("WBQA_SAVE");
        if (!qaSave || *qaSave == '\0') return true; // read-only QA run: nothing to write, not a failure
        path = qaSave;
    } else {
        char* pref = SDL_GetPrefPath("Wonderburg", "WonderburgMobile");
        if (!pref) {
            std::printf("PROFILE: save FAIL reason=no-pref-path\n");
            return false;
        }
        path = std::string(pref) + "profile.dat";
        SDL_free(pref);
    }

    // Atomic save: the whole record goes to "<path>.tmp" in the same directory, is flushed and
    // fsynced, and only then renamed over <path>. A crash can only truncate the .tmp (Load never
    // reads it), so the previous record survives instead of "corrupt -> defaults". Layout unchanged.
    const std::string tmpPath = path + ".tmp";
    FILE* f = std::fopen(tmpPath.c_str(), "wb");
    if (!f) { std::printf("PROFILE: save FAIL path=%s reason=open-tmp\n", path.c_str()); return false; }
    const char* fail = nullptr;
    long bytes = 0;
    auto put = [&](const void* data, size_t n) {
        if (fail) return;
        if (std::fwrite(data, 1, n, f) != n) fail = "fwrite";
        else bytes += (long)n;
    };
    int32_t ver = SAVE_VERSION;
    put(&ver, sizeof(ver));
    put(mLevelStatus, sizeof(int32_t) * TOTAL_LEVELS);
    uint8_t flags[5] = {
        mMeowburgTheme ? (uint8_t)1 : (uint8_t)0,
        mMusicEnabled ? (uint8_t)1 : (uint8_t)0,
        mSfxEnabled ? (uint8_t)1 : (uint8_t)0,
        (uint8_t)std::clamp(mGameSpeedMul, 1, 3),
        mShakeEnabled ? (uint8_t)1 : (uint8_t)0
    };
    put(flags, sizeof(flags));
    std::string utf8 = Sexy::U16ToUtf8(mPlayerName);
    uint32_t nameLen = (uint32_t)std::min<size_t>(utf8.size(), 128);
    put(&nameLen, sizeof(nameLen));
    if (nameLen > 0) put(utf8.data(), nameLen);
    // v4 tail (mirrored by Load): daily date/seed/best/done, then the cumulative meta stats.
    int32_t dailyDate = mDailyDateKey;
    int32_t dailySeed = mDailySeed;
    int32_t dailyBest = (mDailyBestTimeMs > 0) ? mDailyBestTimeMs : -1;
    uint8_t dailyDone = mDailyDone ? (uint8_t)1 : (uint8_t)0;
    int32_t totalRent = mTotalRentCollected;
    int32_t totalHouses = mTotalHousesBuilt;
    int32_t totalRepairs = mTotalRepairs;
    put(&dailyDate, sizeof(dailyDate));
    put(&dailySeed, sizeof(dailySeed));
    put(&dailyBest, sizeof(dailyBest));
    put(&dailyDone, sizeof(dailyDone));
    put(&totalRent, sizeof(totalRent));
    put(&totalHouses, sizeof(totalHouses));
    put(&totalRepairs, sizeof(totalRepairs));
    if (!fail && std::fflush(f) != 0) fail = "fflush";
#ifdef _WIN32
    if (!fail && _commit(_fileno(f)) != 0) fail = "fsync";
#else
    if (!fail && fsync(fileno(f)) != 0) fail = "fsync";
#endif
    if (std::fclose(f) != 0 && !fail) fail = "fclose";
    // QA hook (headless only): simulate a power cut at the worst instant -- the complete .tmp is
    // on disk but the rename never happens. The old save must stay byte-identical, and a later
    // Save simply overwrites the stray .tmp.
    if (!fail && mHeadless && std::getenv("WBQA_SAVE_FAULT")) {
        std::printf("PROFILE: save FAULT before-rename path=%s tmp=%s (old save untouched)\n",
                    path.c_str(), tmpPath.c_str());
        return false;
    }
#ifdef _WIN32
    if (!fail && !MoveFileExA(tmpPath.c_str(), path.c_str(),
                            MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        fail = "replace";
#else
    if (!fail && std::rename(tmpPath.c_str(), path.c_str()) != 0) fail = "replace";
#endif
    if (fail) {
        // Red line: never delete player files. This removes only the .tmp this very call created
        // (path + ".tmp"); the real save is still byte-for-byte the previous record.
        const int cleaned = std::remove(tmpPath.c_str());
        std::printf("PROFILE: save FAIL path=%s reason=%s after=%ldB tmp_cleanup=%s\n", path.c_str(),
                    fail, bytes, (cleaned == 0) ? "removed" : "stray");
        return false;
    }
    std::printf("PROFILE: save ok path=%s bytes=%ld atomic=1\n", path.c_str(), bytes);
    return true;
}

} // namespace Game
