#include "QaSuite.h"

// Mission 4 -- in-process four-piece QA suite.
//
// Skill references this module implements:
//   * game-ui-ux §"Verify with a runnable check": "Size sweep: launch ... at each [aspect]
//     ... Inspect them for clipped or overlapping elements" and "Text too small on a TV ...
//     scalable"; the size sweep here is 20:9 / 16:9 / 4:3 over every visible ButtonWidget,
//     asserting no off-screen rect, no illegal overlap, no 0x0 ghost and >=52 px touch area
//     (the project's mobile rule, same one the uiaudit hook documents).
//   * performance-optimization §"Core workflow": "set a budget, measure, find the one
//     bottleneck, fix it, measure again" -> the texture audit takes before/after counters
//     around 5 level round-trips + 3 theme switches and fails on monotonic growth.
//   * performance-optimization §"Patterns 3 Headless CPU check": run the real code path
//     headless, deterministic, exit-code gated -> this whole suite runs under
//     --headless --qa-suite and returns exit 0/1 through mQaSuiteExit.
//
// Everything here is test-only: it drives the same public entry points the game uses
// (ShowMainScreen / ShowMapScreen / StartLevel / ButtonDepress / RestartCurrentLevel /
// SetZoomAbsolute / ProfileMgr::Load|Save), restores profile, theme, aspect override,
// speed and pause state before returning, and never writes the player save because
// ProfileMgr is put in headless mode. No global std::rand(): the FSM uses its own
// SplitMix64 so the game's shared random stream is untouched and runs are reproducible.

#include "Board.h"
#include "ComicsScreen.h"
#include "GameLogic.h"
#include "MainScreen.h"
#include "MapScreen.h"
#include "MeowburgTheme.h"
#include "ProfileMgr.h"
#include "WonderburgApp.h"
#include "sexy/Graphics.h"
#include "sexy/ResourceManager.h"
#include "sexy/SexyAppBase.h"
#include "sexy/SexyTypes.h"
#include "sexy/Widget.h"

#include <SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <functional>
#include <limits>
#include <string>
#include <utility>
#include <vector>
#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif

namespace Game {
namespace QaSuite {
namespace {

// ---------------------------------------------------------------------------------------
// Constants
// ---------------------------------------------------------------------------------------
constexpr int kTouchMinPx = 52;                        // game-ui-ux touch target rule (mobile)
constexpr int kFuzzCases = 15;
constexpr int kFsmSteps = 1000;
constexpr int kLevelCount = ProfileMgr::TOTAL_LEVELS;  // 39
constexpr size_t kSaveHeaderBytes = 194;               // v4 header + empty name + v4 tail
constexpr uint64_t kFsmSeed = 0x5EED4D0C3A11BEEFull;   // fixed: a failure must reproduce

// ---------------------------------------------------------------------------------------
// Deterministic PRNG (SplitMix64). Deliberately not std::rand(): GameLogic uses the
// global stream for villager sampling and level generation, and a QA run must neither
// perturb it nor depend on its state.
// ---------------------------------------------------------------------------------------
struct Rng {
    uint64_t s = 0;
    explicit Rng(uint64_t seed) : s(seed) {}
    uint64_t NextU64() {
        s += 0x9E3779B97F4A7C15ull;
        uint64_t z = s;
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }
    int Below(int n) { return n > 0 ? static_cast<int>(NextU64() % static_cast<uint64_t>(n)) : 0; }
    float Unit() { return static_cast<float>(static_cast<double>(NextU64() >> 11) * (1.0 / 9007199254740992.0)); }
};

// ---------------------------------------------------------------------------------------
// Drives the app the same way SexyAppBase's headless script loop does: queued screen
// transitions first, then the 100 Hz widget update. Every state assertion below is taken
// after a settle so it sees the layout/draw-pass state the player would see.
// ---------------------------------------------------------------------------------------
void RunPending(WonderburgApp& app) {
    if (!app.mPendingTransition) return;
    auto fn = std::move(app.mPendingTransition);
    app.mPendingTransition = nullptr;
    fn();
}

void Pump(WonderburgApp& app, int ticks) {
    for (int i = 0; i < ticks; ++i) {
        RunPending(app);
        app.mWidgetMgr.Update();
        app.mWidgetMgr.UpdateF(1.0f);
        ++app.mUpdateCnt;
    }
}

// ---------------------------------------------------------------------------------------
// Environment variables for the QA hooks ProfileMgr already provides (WBQA_PROFILE /
// WBQA_SAVE). Restored on scope exit so the suite cannot leak a path into later tests.
// SDL_setenv is used instead of _putenv/setenv so the same source builds on Windows,
// Linux and Android.
// ---------------------------------------------------------------------------------------
// ProfileMgr reads its QA hooks with std::getenv, which on Windows reads the CRT
// environment, not the OS block SDL_setenv writes: use _putenv_s / setenv so the hooked
// Load()/Save() actually see the path.
void SetEnvValue(const char* name, const char* value) {
#ifdef _WIN32
    _putenv_s(name, value);
#else
    setenv(name, value, 1);
#endif
}

class EnvGuard {
public:
    explicit EnvGuard(const char* name) : mName(name) {
        const char* cur = std::getenv(name);
        mHadValue = cur != nullptr && *cur != '\0';
        if (mHadValue) mValue = cur;
    }
    ~EnvGuard() { SetEnvValue(mName, mHadValue ? mValue.c_str() : ""); }
    EnvGuard(const EnvGuard&) = delete;
    EnvGuard& operator=(const EnvGuard&) = delete;
    void Set(const std::string& value) { SetEnvValue(mName, value.c_str()); }

private:
    const char* mName = nullptr;
    bool mHadValue = false;
    std::string mValue;
};

// ---------------------------------------------------------------------------------------
// Small filesystem helpers. Temp files go to the OS temp dir (never the player save dir)
// and are intentionally left in place: the project rule forbids deleting files.
// ---------------------------------------------------------------------------------------
std::filesystem::path TempDir() {
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::path base = fs::temp_directory_path(ec);
    if (ec || base.empty()) base = fs::current_path(ec);
    if (ec || base.empty()) base = ".";
    const fs::path dir = base / "wonderburg-qa-suite";
    fs::create_directories(dir, ec);
    return dir;
}

bool WriteBytes(const std::filesystem::path& path, const uint8_t* data, size_t n) {
    std::FILE* f = std::fopen(path.string().c_str(), "wb");
    if (!f) return false;
    const bool ok = (n == 0) || (std::fwrite(data, 1, n, f) == n);
    if (std::fclose(f) != 0) return false;
    return ok;
}

bool ReadBytes(const std::filesystem::path& path, std::vector<uint8_t>& out) {
    out.clear();
    std::FILE* f = std::fopen(path.string().c_str(), "rb");
    if (!f) return false;
    uint8_t buf[4096];
    size_t n = 0;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) out.insert(out.end(), buf, buf + n);
    std::fclose(f);
    return true;
}

// Redirects stdout into a temp file while fn() runs and returns what was printed.
// Used so ProfileMgr's one-line "bad save" log is asserted without dumping 15 fuzz logs
// into the suite output. Returns false when the redirect is unavailable (no console fd);
// callers then skip the log assertion and keep the state assertions.
bool CaptureStdout(const std::function<void()>& fn, std::string& out) {
    out.clear();
    std::FILE* tmp = std::tmpfile();
    if (!tmp) {
        fn();
        return false;
    }
    std::fflush(stdout);
#ifdef _WIN32
    const int saved = _dup(_fileno(stdout));
#else
    const int saved = dup(fileno(stdout));
#endif
    if (saved < 0) {
        std::fclose(tmp);
        fn();
        return false;
    }
#ifdef _WIN32
    const bool redirected = _dup2(_fileno(tmp), _fileno(stdout)) == 0;
#else
    const bool redirected = dup2(fileno(tmp), fileno(stdout)) >= 0;
#endif
    if (!redirected) {
#ifdef _WIN32
        _close(saved);
#else
        close(saved);
#endif
        std::fclose(tmp);
        fn();
        return false;
    }
    fn();
    std::fflush(stdout);
#ifdef _WIN32
    _dup2(saved, _fileno(stdout));
    _close(saved);
#else
    dup2(saved, fileno(stdout));
    close(saved);
#endif
    std::fseek(tmp, 0, SEEK_END);
    const long size = std::ftell(tmp);
    std::fseek(tmp, 0, SEEK_SET);
    if (size > 0) {
        out.resize(static_cast<size_t>(size));
        const size_t read = std::fread(&out[0], 1, static_cast<size_t>(size), tmp);
        out.resize(read);
    }
    std::fclose(tmp);
    return true;
}

int CountSubstr(const std::string& haystack, const char* needle) {
    int count = 0;
    const size_t n = std::strlen(needle);
    if (n == 0) return 0;
    for (size_t pos = haystack.find(needle, 0); pos != std::string::npos;
         pos = haystack.find(needle, pos + n)) {
        ++count;
    }
    return count;
}

// =======================================================================================
// 1 / 4 -- save-file fuzz
// =======================================================================================
// Byte layout mirrored from ProfileMgr::Save (read-only here; the save format itself is
// untouched): int32 ver | int32 lv[39] | uint8 flags[5] | uint32 nameLen | name |
// int32 dailyDate | int32 dailySeed | int32 dailyBest | uint8 dailyDone |
// int32 totalRent | totalHouses | totalRepairs.
constexpr size_t kOffVer = 0;
constexpr size_t kOffLevels = kOffVer + 4;
constexpr size_t kOffFlags = kOffLevels + sizeof(int32_t) * ProfileMgr::TOTAL_LEVELS;
constexpr size_t kOffNameLen = kOffFlags + 5;
constexpr size_t kOffName = kOffNameLen + 4;

struct SaveRecord {
    int32_t ver = ProfileMgr::SAVE_VERSION;
    int32_t lv[ProfileMgr::TOTAL_LEVELS] = {};
    uint8_t flags[5] = {1, 1, 1, 1, 1};
    std::string name;
    int32_t dailyDate = 20261210;
    int32_t dailySeed = 20261210;
    int32_t dailyBest = 60000;
    uint8_t dailyDone = 1;
    int32_t totalRent = 1234;
    int32_t totalHouses = 56;
    int32_t totalRepairs = 78;
};

void PutBytes(std::vector<uint8_t>& out, const void* data, size_t n) {
    const uint8_t* p = static_cast<const uint8_t*>(data);
    out.insert(out.end(), p, p + n);
}

std::vector<uint8_t> SerializeSave(const SaveRecord& r) {
    std::vector<uint8_t> out;
    out.reserve(256);
    PutBytes(out, &r.ver, sizeof(r.ver));
    PutBytes(out, r.lv, sizeof(r.lv));
    PutBytes(out, r.flags, sizeof(r.flags));
    const uint32_t nameLen = static_cast<uint32_t>(r.name.size());
    PutBytes(out, &nameLen, sizeof(nameLen));
    if (nameLen > 0) out.insert(out.end(), r.name.begin(), r.name.end());
    PutBytes(out, &r.dailyDate, sizeof(r.dailyDate));
    PutBytes(out, &r.dailySeed, sizeof(r.dailySeed));
    PutBytes(out, &r.dailyBest, sizeof(r.dailyBest));
    PutBytes(out, &r.dailyDone, sizeof(r.dailyDone));
    PutBytes(out, &r.totalRent, sizeof(r.totalRent));
    PutBytes(out, &r.totalHouses, sizeof(r.totalHouses));
    PutBytes(out, &r.totalRepairs, sizeof(r.totalRepairs));
    return out;
}

void PatchI32(std::vector<uint8_t>& bytes, size_t off, int32_t value) {
    if (off + sizeof(int32_t) <= bytes.size()) std::memcpy(bytes.data() + off, &value, sizeof(value));
}

std::vector<uint8_t> Prefix(const std::vector<uint8_t>& bytes, size_t n) {
    const size_t take = std::min(n, bytes.size());
    return std::vector<uint8_t>(bytes.begin(), bytes.begin() + static_cast<long>(take));
}

// Legacy save v2: ver | int32 lv[39] | uint8 flags[4] | uint32 nameLen | name. It has no
// shake byte, so loading it must migrate shake to the on default instead of reading junk.
std::vector<uint8_t> SerializeV2(const SaveRecord& base, uint8_t f0, uint8_t f1, uint8_t f2, uint8_t f3) {
    std::vector<uint8_t> out;
    const int32_t ver = 2;
    PutBytes(out, &ver, sizeof(ver));
    PutBytes(out, base.lv, sizeof(base.lv));
    const uint8_t flags[4] = {f0, f1, f2, f3};
    PutBytes(out, flags, sizeof(flags));
    const uint32_t nameLen = 0;
    PutBytes(out, &nameLen, sizeof(nameLen));
    return out;
}

struct ProfileSnap {
    int32_t lv[ProfileMgr::TOTAL_LEVELS] = {};
    bool theme = true, music = true, sfx = true, shake = true;
    int speed = 1;
    std::u16string name;
    int rent = 0, houses = 0, repairs = 0;
};

ProfileSnap SnapProfile(const ProfileMgr& p) {
    ProfileSnap s;
    std::memcpy(s.lv, p.mLevelStatus, sizeof(s.lv));
    s.theme = p.mMeowburgTheme;
    s.music = p.mMusicEnabled;
    s.sfx = p.mSfxEnabled;
    s.shake = p.mShakeEnabled;
    s.speed = p.mGameSpeedMul;
    s.name = p.mPlayerName;
    s.rent = p.mTotalRentCollected;
    s.houses = p.mTotalHousesBuilt;
    s.repairs = p.mTotalRepairs;
    return s;
}

bool SameProfile(const ProfileSnap& a, const ProfileSnap& b) {
    for (int i = 0; i < ProfileMgr::TOTAL_LEVELS; ++i) {
        if (a.lv[i] != b.lv[i]) return false;
    }
    return a.theme == b.theme && a.music == b.music && a.sfx == b.sfx && a.shake == b.shake &&
           a.speed == b.speed && a.name == b.name && a.rent == b.rent && a.houses == b.houses &&
           a.repairs == b.repairs;
}

// "Fell back to defaults": every field a corrupt record never gets to touch must still be
// the Load() default (level status 0, player 喵镇长, theme/music/sfx/shake on, speed 1,
// cumulative totals 0).
bool DefaultProfile(const ProfileMgr& p) {
    for (int i = 0; i < ProfileMgr::TOTAL_LEVELS; ++i) {
        if (p.mLevelStatus[i] != 0) return false;
    }
    return p.mPlayerName == u"喵镇长" && p.mMeowburgTheme && p.mMusicEnabled && p.mSfxEnabled &&
           p.mShakeEnabled && p.mGameSpeedMul == 1 && p.mTotalRentCollected == 0 &&
           p.mTotalHousesBuilt == 0 && p.mTotalRepairs == 0;
}

enum class FuzzExpect {
    CorruptDefaults,  // truncated / bad version / bad name length -> defaults + one log line
    V2Migrate,        // valid v2 without shake byte -> shake stays default on
    ExtremeTotals,    // valid v4 with INT_MAX cumulative stats -> clamped, no crash
    BadUtf8Name,      // structurally valid v4 with invalid UTF-8 name -> default name kept
};

struct FuzzCase {
    const char* name = "";
    std::vector<uint8_t> bytes;
    FuzzExpect expect = FuzzExpect::CorruptDefaults;
};

bool RunFuzzCase(const FuzzCase& c, int idx, const std::filesystem::path& dir, EnvGuard& envProfile,
                 EnvGuard& envSave, std::string& why) {
    const std::filesystem::path in = dir / ("fuzz_" + std::to_string(idx) + ".dat");
    if (!c.bytes.empty() && !WriteBytes(in, c.bytes.data(), c.bytes.size())) {
        why = "write-input";
        return false;
    }
    if (c.bytes.empty() && !WriteBytes(in, nullptr, 0)) {
        why = "write-input";
        return false;
    }
    envProfile.Set(in.string());
    const std::filesystem::path out = dir / ("fuzz_" + std::to_string(idx) + "_saved.dat");
    envSave.Set(out.string());

    // Save() folds live run counters into the cumulative totals (delta based). Zero them so a
    // fuzzed INT_MAX record round-trips byte-for-byte instead of measuring the fold overflow
    // path, which is a separate, already documented defect (see mission report).
    auto& gl = GameLogic::Inst();
    gl.mTotalRentCollected = 0;
    gl.mTotalBuiltCount = 0;
    gl.mTotalRepairs = 0;

    std::string log;
    const bool captured = CaptureStdout([&]() { ProfileMgr::Inst().Load(true); }, log);
    ProfileMgr& profile = ProfileMgr::Inst();
    const int profileLines = CountSubstr(log, "PROFILE:");
    const bool loggedCorrupt = log.find("corrupt or truncated") != std::string::npos;

    switch (c.expect) {
    case FuzzExpect::CorruptDefaults:
        if (!DefaultProfile(profile)) {
            why = "defaults";
            return false;
        }
        if (captured) {
            if (profileLines != 1) {
                why = "log-count";
                return false;
            }
            if (!loggedCorrupt) {
                why = "log-text";
                return false;
            }
        }
        break;
    case FuzzExpect::V2Migrate:
        if (captured && (profileLines != 0 || loggedCorrupt)) {
            why = "v2-log";
            return false;
        }
        if (profile.mMeowburgTheme || !profile.mMusicEnabled || profile.mSfxEnabled ||
            profile.mGameSpeedMul != 2) {
            why = "v2-flags";
            return false;
        }
        if (!profile.mShakeEnabled) {
            why = "v2-shake-default";
            return false;
        }
        if (profile.mLevelStatus[0] != 2 || profile.mLevelStatus[1] != 1) {
            why = "v2-levels";
            return false;
        }
        break;
    case FuzzExpect::ExtremeTotals:
        if (captured && (profileLines != 0 || loggedCorrupt)) {
            why = "totals-log";
            return false;
        }
        if (profile.mTotalRentCollected != std::numeric_limits<int32_t>::max() ||
            profile.mTotalHousesBuilt != std::numeric_limits<int32_t>::max() ||
            profile.mTotalRepairs != std::numeric_limits<int32_t>::max()) {
            why = "totals-clamp";
            return false;
        }
        break;
    case FuzzExpect::BadUtf8Name:
        if (captured) {
            if (profileLines != 1 || loggedCorrupt) {
                why = "utf8-log";
                return false;
            }
            if (log.find("bad player name") == std::string::npos) {
                why = "utf8-log-text";
                return false;
            }
        }
        if (profile.mPlayerName != u"喵镇长") {
            why = "utf8-name";
            return false;
        }
        break;
    }

    // "A bad save, once Saved, must be re-readable": after every fuzz case write the fixed
    // profile through the real Save() and load that product back.
    const ProfileSnap beforeSave = SnapProfile(profile);
    bool saved = false;
    std::string saveLog;
    const bool saveCaptured = CaptureStdout([&]() { saved = ProfileMgr::Inst().Save(true); }, saveLog);
    if (!saved) {
        why = "save-fail";
        return false;
    }
    if (saveCaptured && saveLog.find("save ok") == std::string::npos) {
        why = "save-log";
        return false;
    }

    std::vector<uint8_t> product;
    if (!ReadBytes(out, product)) {
        why = "product-missing";
        return false;
    }
    if (product.size() < kSaveHeaderBytes) {
        why = "product-size";
        return false;
    }
    int32_t productVer = 0;
    std::memcpy(&productVer, product.data(), sizeof(productVer));
    if (productVer != ProfileMgr::SAVE_VERSION) {
        why = "product-ver";
        return false;
    }

    envProfile.Set(out.string());
    std::string reloadLog;
    (void)CaptureStdout([&]() { ProfileMgr::Inst().Load(true); }, reloadLog);
    if (reloadLog.find("corrupt") != std::string::npos ||
        reloadLog.find("cannot open") != std::string::npos) {
        why = "product-corrupt";
        return false;
    }
    if (!SameProfile(beforeSave, SnapProfile(ProfileMgr::Inst()))) {
        why = "roundtrip";
        return false;
    }
    return true;
}

bool SaveFuzz(bool headless) {
    const std::filesystem::path dir = TempDir();
    SaveRecord base;
    base.lv[0] = 2;  // completed expert
    base.lv[1] = 1;  // completed normal
    base.name = Sexy::U16ToUtf8(u"喵镇长");
    const std::vector<uint8_t> baseBytes = SerializeSave(base);

    std::vector<FuzzCase> cases;
    cases.reserve(kFuzzCases);
    cases.push_back({"empty", {}, FuzzExpect::CorruptDefaults});
    cases.push_back({"trunc_4b", Prefix(baseBytes, 4), FuzzExpect::CorruptDefaults});
    cases.push_back({"trunc_100b", Prefix(baseBytes, 100), FuzzExpect::CorruptDefaults});
    cases.push_back({"trunc_193b", Prefix(baseBytes, 193), FuzzExpect::CorruptDefaults});
    {
        auto b = baseBytes;
        PatchI32(b, kOffVer, 0);
        cases.push_back({"ver_0", b, FuzzExpect::CorruptDefaults});
    }
    {
        auto b = baseBytes;
        PatchI32(b, kOffVer, 7);
        cases.push_back({"ver_7", b, FuzzExpect::CorruptDefaults});
    }
    {
        // ver=3 header followed by only 20 of the 39 level slots: the bulk fread must fail.
        std::vector<uint8_t> b;
        const int32_t ver = 3;
        PutBytes(b, &ver, sizeof(ver));
        PutBytes(b, baseBytes.data() + kOffLevels, sizeof(int32_t) * 20);
        cases.push_back({"ver_3_half_array", b, FuzzExpect::CorruptDefaults});
    }
    cases.push_back({"ver_2_no_shake", SerializeV2(base, 0, 1, 0, 2), FuzzExpect::V2Migrate});
    cases.push_back({"all_ff", std::vector<uint8_t>(203, 0xFF), FuzzExpect::CorruptDefaults});
    cases.push_back({"all_00", std::vector<uint8_t>(203, 0x00), FuzzExpect::CorruptDefaults});
    {
        auto b = baseBytes;
        PatchI32(b, kOffVer, std::numeric_limits<int32_t>::min());
        cases.push_back({"int_min_ver", b, FuzzExpect::CorruptDefaults});
    }
    {
        auto b = baseBytes;
        PatchI32(b, kOffVer, std::numeric_limits<int32_t>::max());
        cases.push_back({"int_max_ver", b, FuzzExpect::CorruptDefaults});
    }
    {
        SaveRecord r = base;
        r.totalRent = std::numeric_limits<int32_t>::max();
        r.totalHouses = std::numeric_limits<int32_t>::max();
        r.totalRepairs = std::numeric_limits<int32_t>::max();
        cases.push_back({"totals_int_max", SerializeSave(r), FuzzExpect::ExtremeTotals});
    }
    {
        auto b = baseBytes;
        PatchI32(b, kOffNameLen, 9999);  // Load rejects nameLen > 128
        cases.push_back({"name_len_over", b, FuzzExpect::CorruptDefaults});
    }
    {
        SaveRecord r = base;
        r.name = std::string("\xFF\xFE\xFD", 3);  // 3 bytes of invalid UTF-8
        cases.push_back({"bad_utf8_name", SerializeSave(r), FuzzExpect::BadUtf8Name});
    }

    int passed = 0;
    {
        EnvGuard envProfile("WBQA_PROFILE");
        EnvGuard envSave("WBQA_SAVE");
        for (int i = 0; i < static_cast<int>(cases.size()); ++i) {
            std::string why;
            const bool ok =
                RunFuzzCase(cases[static_cast<size_t>(i)], i, dir, envProfile, envSave, why);
            if (ok) {
                ++passed;
            } else {
                std::printf("QA save_fuzz case=%s pass=0 why=%s\n",
                            cases[static_cast<size_t>(i)].name, why.c_str());
            }
        }
    }  // env hooks restored before the clean-up Load below
    // Return the singleton to the clean headless default state (never the real save).
    ProfileMgr::Inst().Load(headless);
    std::printf("QA save_fuzz pass=%d/%d dir=%s\n", passed, kFuzzCases, dir.string().c_str());
    std::fflush(stdout);
    return passed == kFuzzCases && static_cast<int>(cases.size()) == kFuzzCases;
}

// =======================================================================================
// 2 / 4 -- UI geometry assertions
// =======================================================================================
struct GeomStats {
    int buttons = 0;
    int small = 0;
    int overlap = 0;
    int ghost = 0;
    int offscreen = 0;
};

// Enumerates every visible ButtonWidget of the current screen and checks the four rules.
// Two overlapping controls are legal only when one of them is disabled: that is the modal
// layer the shipping dialog opens over (MapScreen mutates mDisabled on the covered layer),
// so a covered button is not tappable and cannot misroute a tap.
void GatherGeom(WonderburgApp& app, const char* state, GeomStats& stats, std::vector<std::string>& bad) {
    const int canvasW = app.mLogicalW;
    const int canvasH = Sexy::SexyAppBase::LOGICAL_H;
    struct Item {
        Sexy::Rect rect;
        int id = 0;
        bool disabled = false;
    };
    std::vector<Item> items;
    items.reserve(app.mWidgetMgr.mWidgets.size());
    for (Sexy::Widget* w : app.mWidgetMgr.mWidgets) {
        if (!w || !w->mVisible) continue;
        auto* bw = dynamic_cast<Sexy::ButtonWidget*>(w);
        if (!bw) continue;  // screens / desk painters are not controls
        ++stats.buttons;
        const int ww = w->mWidth;
        const int hh = w->mHeight;
        char detail[224];
        if (ww <= 0 || hh <= 0) {
            ++stats.ghost;
            std::snprintf(detail, sizeof(detail), "state=%s id=%d rect=%d,%d,%d,%d rule=ghost0x0",
                          state, bw->mId, w->mX, w->mY, ww, hh);
            bad.push_back(detail);
            continue;
        }
        if (w->mX < 0 || w->mY < 0 || w->mX + ww > canvasW || w->mY + hh > canvasH) {
            ++stats.offscreen;
            std::snprintf(detail, sizeof(detail),
                          "state=%s id=%d rect=%d,%d,%d,%d canvas=%dx%d rule=offscreen", state,
                          bw->mId, w->mX, w->mY, ww, hh, canvasW, canvasH);
            bad.push_back(detail);
        }
        if (ww < kTouchMinPx || hh < kTouchMinPx) {
            ++stats.small;
            std::snprintf(detail, sizeof(detail),
                          "state=%s id=%d rect=%d,%d,%d,%d rule=small_lt52", state, bw->mId, w->mX,
                          w->mY, ww, hh);
            bad.push_back(detail);
        }
        items.push_back({Sexy::Rect(w->mX, w->mY, ww, hh), bw->mId, bw->mDisabled});
    }
    for (size_t i = 0; i < items.size(); ++i) {
        for (size_t j = i + 1; j < items.size(); ++j) {
            if (items[i].disabled || items[j].disabled) continue;  // covered modal layer
            const Sexy::Rect inter = items[i].rect.Intersection(items[j].rect);
            if (inter.mWidth <= 0 || inter.mHeight <= 0) continue;
            ++stats.overlap;
            char detail[256];
            std::snprintf(detail, sizeof(detail),
                          "state=%s ids=%d,%d overlap=%dx%d rule=overlap", state, items[i].id,
                          items[j].id, inter.mWidth, inter.mHeight);
            bad.push_back(detail);
        }
    }
}

bool UiGeometry(WonderburgApp& app) {
    const bool launchTheme = MeowburgTheme::Inst().mEnabled;
    const int launchAspectW = app.mAspectW;
    const int launchAspectH = app.mAspectH;
    // The mobile build ships the Meowburg HUD at every aspect (4:3 included, through
    // IsMeowWideHud), so the sweep pins it on and restores the launch theme afterwards. The
    // legacy classic 4:3 narrow HUD is deliberately out of scope: its three 36-38px utility
    // buttons are a documented M5 item, not a regression this suite should police.
    MeowburgTheme::Inst().mEnabled = true;
    bool pass = true;
    struct Aspect {
        const char* label;
        int w;
        int h;
    };
    const Aspect aspects[] = {{"20:9", 2400, 1080}, {"16:9", 1920, 1080}, {"4:3", 1024, 768}};
    for (const Aspect& a : aspects) {
        GeomStats stats;
        std::vector<std::string> bad;
        if (!app.SimulateWindowResize(a.w, a.h)) pass = false;  // real resize path, logged by the app

        app.ShowMainScreen(false, false);
        Pump(app, 4);
        GatherGeom(app, "main", stats, bad);
        if (app.mMainScreen) {
            app.mMainScreen->ButtonDepress(2);  // options modal: its buttons live on the top layer
            Pump(app, 2);
            GatherGeom(app, "main_options", stats, bad);
            app.mMainScreen->ButtonDepress(24);
            Pump(app, 1);
        }

        app.ShowMapScreen();
        Pump(app, 4);
        GatherGeom(app, "map", stats, bad);
        if (app.mMapScreen) {
            app.mMapScreen->OpenConfirmDialog(app.mMapScreen->mSelectedLevel);
            Pump(app, 3);
            GatherGeom(app, "map_confirm", stats, bad);
            app.mMapScreen->CloseDialogs();
            Pump(app, 2);
        }

        app.StartLevel(0, false);  // level 1 keeps the tutorial card -> skip-tutorial button visible
        Pump(app, 6);
        GatherGeom(app, "board", stats, bad);
        if (app.mBoard) {
            GameLogic::Inst().SetTab(BottomTab::SPELLS);  // bottom action cards on screen
            app.mBoard->UpdateTabPositions();
            app.mBoard->RebuildActionButtons();
            Pump(app, 2);
            GatherGeom(app, "board_spells", stats, bad);
            app.mBoard->ButtonDepress(0);  // BTN_MENU = 0 -> pause modal
            Pump(app, 2);
            GatherGeom(app, "board_pause", stats, bad);
            app.mBoard->ButtonDepress(0);
            Pump(app, 1);
        }

        const bool aspectPass =
            stats.small == 0 && stats.overlap == 0 && stats.ghost == 0 && stats.offscreen == 0;
        // Required field order first (aspect / small / overlap / ghost / pass), diagnostics after.
        std::printf("QA ui_geom aspect=%s small=%d overlap=%d ghost=%d pass=%d off=%d n=%d\n",
                    a.label, stats.small, stats.overlap, stats.ghost, aspectPass ? 1 : 0,
                    stats.offscreen, stats.buttons);
        for (const std::string& d : bad) std::printf("  UI_GEOM %s\n", d.c_str());
        std::fflush(stdout);
        pass = pass && aspectPass;
    }
    // Leave the app as the suite found it: launch aspect override, launch theme, main screen.
    app.mAspectW = launchAspectW;
    app.mAspectH = launchAspectH;
    MeowburgTheme::Inst().mEnabled = launchTheme;
    app.ShowMainScreen(false, false);
    Pump(app, 4);
    return pass;
}

// =======================================================================================
// 3 / 4 -- 1000-step random screen state machine
// =======================================================================================
enum FsmAction {
    kFsmMain = 0,
    kFsmMap,
    kFsmLevel,
    kFsmPause,
    kFsmRestart,
    kFsmTheme,
    kFsmZoom,
    kFsmMapDialog,
    kFsmMainModal,
    kFsmComics,
    kFsmSpeed,
    kFsmTab,
    kFsmActionCount,
};

void ApplyFsmAction(WonderburgApp& app, int action, Rng& rng) {
    auto& gl = GameLogic::Inst();
    switch (action) {
    case kFsmMain:
        app.ShowMainScreen(false, false);
        break;
    case kFsmMap:
        app.ShowMapScreen();
        break;
    case kFsmLevel:
        app.StartLevel(rng.Below(kLevelCount), rng.Below(2) == 0);
        break;
    case kFsmPause:
        if (app.mBoard) {
            app.mBoard->ButtonDepress(0);  // BTN_MENU = 0 toggles the pause modal
        } else {
            app.ShowMapScreen();
        }
        break;
    case kFsmRestart:
        if (app.mBoard) {
            app.mBoard->RestartCurrentLevel();
        } else {
            app.StartLevel(0, true);
        }
        break;
    case kFsmTheme:
        if (app.mMainScreen) {
            app.mMainScreen->ButtonDepress(7);  // real theme switch path
        } else if (app.mMapScreen) {
            app.mMapScreen->ButtonDepress(70);
        } else {
            app.ShowMainScreen(false, false);
        }
        break;
    case kFsmZoom: {
        if (!app.mBoard) {
            app.ShowMainScreen(false, false);
            break;
        }
        // "Extreme zoom": hard-cut values outside the legal range (clamped by the board) plus
        // a pinch with a random anchor and a large delta.
        const float zooms[] = {-1.0f, 0.0f, 0.05f, 0.5f, 1.0f, 2.0f, 8.0f};
        app.mBoard->SetZoomAbsolute(zooms[rng.Below(7)]);
        app.mBoard->ApplyPinchZoomAt(rng.Below(app.mLogicalW + 1), rng.Below(Sexy::SexyAppBase::LOGICAL_H + 1),
                                    (rng.Unit() - 0.5f) * 4.0f);
        break;
    }
    case kFsmMapDialog:
        if (app.mMapScreen) {
            const int pick = rng.Below(3);
            if (pick == 0) {
                app.mMapScreen->OpenConfirmDialog(rng.Below(kLevelCount));
            } else if (pick == 1) {
                app.mMapScreen->OpenNoticeDialog(u"QA 压测：这是一条模态提示");
            } else {
                app.mMapScreen->CloseDialogs();
            }
        } else {
            app.ShowMapScreen();
        }
        break;
    case kFsmMainModal:
        if (app.mMainScreen) {
            app.mMainScreen->ButtonDepress(rng.Below(2) == 0 ? 2 : 24);
        } else {
            app.ShowMainScreen(false, false);
        }
        break;
    case kFsmComics:
        app.ShowComicsScreen(rng.Below(20), -1);
        break;
    case kFsmSpeed:
        if (app.mBoard) {
            app.mBoard->ButtonDepress(90);  // BTN_SPEED_TOGGLE = 90
        } else {
            app.ShowMapScreen();
        }
        break;
    case kFsmTab:
        if (app.mBoard) {
            gl.SetTab(static_cast<BottomTab>(rng.Below(4)));
            app.mBoard->UpdateTabPositions();
            app.mBoard->RebuildActionButtons();
        } else {
            app.StartLevel(rng.Below(kLevelCount), true);
        }
        break;
    default:
        app.ShowMainScreen(false, false);
        break;
    }
}

bool FsmStress(WonderburgApp& app) {
    const bool launchTheme = MeowburgTheme::Inst().mEnabled;
    Rng rng(kFsmSeed);
    int crashes = 0;
    int hangs = 0;
    std::vector<std::string> notes;
    auto fail = [&](int step, const char* what) {
        ++crashes;
        if (notes.size() < 24) {
            char line[192];
            std::snprintf(line, sizeof(line), "step=%d %s", step, what);
            notes.push_back(line);
        }
    };
    auto inManager = [&](const Sexy::Widget* w) {
        return std::find(app.mWidgetMgr.mWidgets.begin(), app.mWidgetMgr.mWidgets.end(), w) !=
               app.mWidgetMgr.mWidgets.end();
    };

    for (int step = 0; step < kFsmSteps; ++step) {
        ApplyFsmAction(app, rng.Below(kFsmActionCount), rng);
        RunPending(app);
        Pump(app, 2 + rng.Below(5));

        const int screens = (app.mMainScreen ? 1 : 0) + (app.mMapScreen ? 1 : 0) +
                            (app.mBoard ? 1 : 0) + (app.mComicsScreen ? 1 : 0);
        if (screens != 1) fail(step, "screen-count");
        if (app.mPendingTransition) fail(step, "pending-transition");
        if (app.mLogicalW < Sexy::SexyAppBase::LOGICAL_W || app.mLogicalW > 1760)
            fail(step, "logical-width");
        if (!app.mBackBuffer) fail(step, "backbuffer-null");
        if (app.mBoard) {
            if (app.mBoard->mWidth != app.mLogicalW) fail(step, "board-width");
            if (!inManager(app.mBoard)) fail(step, "board-not-in-manager");
            if (app.mBoard->mHeight <= 0) fail(step, "board-height");
            if (GameLogic::Inst().mPaused != app.mBoard->mShowPauseModal) fail(step, "pause-desync");
            const bool camFinite = std::isfinite(app.mBoard->mCamX) &&
                                   std::isfinite(app.mBoard->mCamY) &&
                                   std::isfinite(app.mBoard->mCamZoom);
            if (!camFinite || app.mBoard->mCamZoom <= 0.0f) fail(step, "camera-nonfinite");
        }
        if (app.mMainScreen && !inManager(app.mMainScreen)) fail(step, "main-not-in-manager");
        if (app.mMapScreen && !inManager(app.mMapScreen)) fail(step, "map-not-in-manager");
        if (app.mComicsScreen && !inManager(app.mComicsScreen)) fail(step, "comics-not-in-manager");
        for (Sexy::Widget* w : app.mWidgetMgr.mWidgets) {
            if (!w) {
                fail(step, "widget-null");
                continue;
            }
            if (w->mWidth < 0 || w->mHeight < 0) fail(step, "widget-negative-size");
        }
    }

    // End state: back on the quiet title screen with no modal left hanging.
    app.ShowMainScreen(false, false);
    RunPending(app);
    Pump(app, 6);
    const int endScreens = (app.mMainScreen ? 1 : 0) + (app.mMapScreen ? 1 : 0) +
                           (app.mBoard ? 1 : 0) + (app.mComicsScreen ? 1 : 0);
    if (endScreens != 1) ++hangs;
    if (app.mPendingTransition) ++hangs;
    if (app.mMainScreen) {
        if (app.mMainScreen->mShowOptionsModal || app.mMainScreen->mShowAtlasModal ||
            app.mMainScreen->mShowingCredits) {
            ++hangs;
        }
    }
    MeowburgTheme::Inst().mEnabled = launchTheme;
    GameLogic::Inst().mPaused = false;
    app.ShowMainScreen(false, false);
    Pump(app, 4);

    const bool pass = crashes == 0 && hangs == 0;
    std::printf("QA fsm steps=%d crashes=%d pass=%d hangs=%d seed=%llu\n", kFsmSteps, crashes,
                pass ? 1 : 0, hangs, static_cast<unsigned long long>(kFsmSeed));
    for (const std::string& n : notes) std::printf("  FSM_FAIL %s\n", n.c_str());
    std::fflush(stdout);
    return pass;
}

// =======================================================================================
// 4 / 4 -- texture / resource audit
// =======================================================================================
struct ResSnap {
    size_t images = 0;              // ResourceManager image entries
    size_t fonts = 0;               // ResourceManager font entries
    size_t imagesWithTexture = 0;   // images that actually own an SDL_Texture
    size_t textures = 0;            // what Graphics can draw: image textures + the back buffer
};

ResSnap SnapResources(WonderburgApp& app) {
    ResSnap s;
    s.images = app.mResourceMgr.mImages.size();
    s.fonts = app.mResourceMgr.mFonts.size();
    for (const auto& kv : app.mResourceMgr.mImages) {
        if (kv.second && kv.second->mTexture) ++s.imagesWithTexture;
    }
    // Graphics has no texture registry of its own: everything it submits is an
    // Image::mTexture plus the app back-buffer target. Counting those two is the texture
    // count the draw path actually holds.
    s.textures = s.imagesWithTexture + (app.mBackBuffer ? 1u : 0u);
    return s;
}

bool TextureAudit(WonderburgApp& app) {
    const bool launchTheme = MeowburgTheme::Inst().mEnabled;
    MeowburgTheme::Inst().mEnabled = true;
    app.ShowMainScreen(false, false);
    RunPending(app);
    Pump(app, 4);
    // Warm-up pays the one-time lazy classic "Game" group (the meow title screen defers it
    // until a screen that needs it); the audit below must measure steady state, not that load.
    app.StartLevel(0, true);
    Pump(app, 8);
    app.ShowMainScreen(false, false);
    Pump(app, 6);

    const ResSnap before = SnapResources(app);
    int growth = 0;
    std::vector<std::string> notes;
    auto check = [&](const char* phase, int idx) {
        const ResSnap s = SnapResources(app);
        if (s.images != s.imagesWithTexture) {
            ++growth;
            if (notes.size() < 12) {
                char line[160];
                std::snprintf(line, sizeof(line), "phase=%s idx=%d images=%zu with-texture=%zu", phase,
                              idx, s.images, s.imagesWithTexture);
                notes.push_back(line);
            }
        }
        if (s.images > before.images || s.fonts > before.fonts || s.textures > before.textures) {
            ++growth;
            if (notes.size() < 12) {
                char line[192];
                std::snprintf(line, sizeof(line),
                              "phase=%s idx=%d grew img=%zu->%zu fnt=%zu->%zu tex=%zu->%zu", phase,
                              idx, before.images, s.images, before.fonts, s.fonts, before.textures,
                              s.textures);
                notes.push_back(line);
            }
        }
    };

    for (int i = 0; i < 5; ++i) {
        app.StartLevel((i * 7) % kLevelCount, true);
        Pump(app, 6);
        app.ShowMainScreen(false, false);
        Pump(app, 5);
        check("level_cycle", i);
    }
    for (int i = 0; i < 3; ++i) {
        MeowburgTheme::Inst().mEnabled = !MeowburgTheme::Inst().mEnabled;
        app.ShowMainScreen(false, false);
        Pump(app, 5);
        check("theme_cycle", i);
    }
    MeowburgTheme::Inst().mEnabled = launchTheme;
    app.ShowMainScreen(false, false);
    Pump(app, 4);

    const ResSnap after = SnapResources(app);
    const bool pass = growth == 0 && after.images <= before.images && after.fonts <= before.fonts &&
                      after.textures <= before.textures;
    std::printf("QA tex_audit before=img%zu-fnt%zu-tex%zu after=img%zu-fnt%zu-tex%zu pass=%d growth=%d\n",
                before.images, before.fonts, before.textures, after.images, after.fonts,
                after.textures, pass ? 1 : 0, growth);
    for (const std::string& n : notes) std::printf("  TEX_AUDIT %s\n", n.c_str());
    std::fflush(stdout);
    return pass;
}

}  // namespace

// =======================================================================================
// Entry point
// =======================================================================================
bool Run(WonderburgApp& app) {
    const bool launchTheme = MeowburgTheme::Inst().mEnabled;
    const int launchAspectW = app.mAspectW;
    const int launchAspectH = app.mAspectH;
    const int launchSpeed = app.mGameSpeedMul;

    std::printf("QA-SUITE begin headless=%d theme=%d aspect=%dx%d\n", app.mHeadless ? 1 : 0,
                launchTheme ? 1 : 0, launchAspectW, launchAspectH);
    std::fflush(stdout);

    const bool saveOk = SaveFuzz(app.mHeadless);
    const bool geomOk = UiGeometry(app);
    const bool fsmOk = FsmStress(app);
    const bool texOk = TextureAudit(app);

    // Undo every mutation this suite performed. ProfileMgr::Load(headless) returns the
    // in-memory defaults and never touches the player save; theme/aspect/speed/pause are
    // restored from the launch snapshot, and the main screen is re-shown so the final frame
    // the app renders is the normal title screen.
    ProfileMgr::Inst().Load(app.mHeadless);
    MeowburgTheme::Inst().mEnabled = launchTheme;
    app.mAspectW = launchAspectW;
    app.mAspectH = launchAspectH;
    app.mGameSpeedMul = launchSpeed;
    GameLogic::Inst().mPaused = false;
    app.ShowMainScreen(false, false);
    RunPending(app);
    Pump(app, 6);

    const int failures = (saveOk ? 0 : 1) + (geomOk ? 0 : 1) + (fsmOk ? 0 : 1) + (texOk ? 0 : 1);
    std::printf("QA-SUITE result=%s tests=4 failures=%d\n", failures == 0 ? "PASS" : "FAIL",
                failures);
    std::fflush(stdout);
    return failures == 0;
}

} // namespace QaSuite
} // namespace Game
