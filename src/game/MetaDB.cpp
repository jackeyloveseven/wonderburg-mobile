#include "MetaDB.h"
#include "sexy/FileIO.h"
#include <algorithm>
#include <cstring>

namespace Game {

namespace {
template <typename T>
T ReadLE(const uint8_t* p) {
    T v{};
    std::memcpy(&v, p, sizeof(T));
    return v;
}
} // namespace

MetaDB& MetaDB::Inst() {
    static MetaDB inst;
    return inst;
}

bool MetaDB::Load(const std::string& logicalPath) {
    std::vector<uint8_t> b;
    if (!Sexy::ReadAssetBytes(logicalPath, b) || b.size() < 16) return false;
    if (std::memcmp(b.data(), "META", 4) != 0) return false;

    size_t off = 8; // skip magic + ver
    auto need = [&](size_t n) { return off + n <= b.size(); };

    if (!need(4)) return false;
    uint32_t c0 = ReadLE<uint32_t>(b.data() + off); off += 4;
    if (!need(4 * c0)) return false;
    mInts.resize(c0);
    std::memcpy(mInts.data(), b.data() + off, 4 * c0);
    off += 4 * c0;

    if (!need(4)) return false;
    uint32_t c1 = ReadLE<uint32_t>(b.data() + off); off += 4;
    if (!need(4 * c1)) return false;
    mFloats.resize(c1);
    std::memcpy(mFloats.data(), b.data() + off, 4 * c1);
    off += 4 * c1;

    if (!need(4)) return false;
    uint32_t c2 = ReadLE<uint32_t>(b.data() + off); off += 4;
    if (!need(8 * c2)) return false;
    mDoubles.resize(c2);
    std::memcpy(mDoubles.data(), b.data() + off, 8 * c2);
    off += 8 * c2;

    if (!need(4)) return false;
    uint32_t c3 = ReadLE<uint32_t>(b.data() + off); off += 4;
    if (!need(c3)) return false;
    mBytes.assign(b.data() + off, b.data() + off + c3);
    off += c3;

    if (!need(8)) return false;
    uint32_t c4 = ReadLE<uint32_t>(b.data() + off); off += 4;
    uint32_t strBytes = ReadLE<uint32_t>(b.data() + off); off += 4;
    if (!need(strBytes)) return false;
    mStrings.clear();
    mStrings.reserve(c4);
    const uint8_t* sb = b.data() + off;
    size_t start = 0;
    for (size_t i = 0; i + 1 < strBytes && mStrings.size() < c4; i += 2) {
        if (sb[i] == 0 && sb[i + 1] == 0) {
            std::u16string s;
            s.reserve((i - start) / 2);
            for (size_t j = start; j < i; j += 2) {
                s.push_back(static_cast<char16_t>(sb[j] | (sb[j + 1] << 8)));
            }
            mStrings.push_back(std::move(s));
            start = i + 2;
        }
    }
    while (mStrings.size() < c4) mStrings.emplace_back();
    off += strBytes;

    if (!need(4)) return false;
    uint32_t c5 = ReadLE<uint32_t>(b.data() + off); off += 4;
    if (!need(8 * c5)) return false;
    mPoints.resize(c5);
    for (uint32_t i = 0; i < c5; ++i) {
        mPoints[i].x = ReadLE<int32_t>(b.data() + off);
        mPoints[i].y = ReadLE<int32_t>(b.data() + off + 4);
        off += 8;
    }

    if (!need(4)) return false;
    uint32_t c6 = ReadLE<uint32_t>(b.data() + off); off += 4;
    if (!need(16 * c6)) return false;
    mFPoints.resize(c6);
    for (uint32_t i = 0; i < c6; ++i) {
        mFPoints[i].x = ReadLE<double>(b.data() + off);
        mFPoints[i].y = ReadLE<double>(b.data() + off + 8);
        off += 16;
    }

    if (!need(4)) return false;
    uint32_t c7 = ReadLE<uint32_t>(b.data() + off); off += 4;
    if (!need(16 * c7)) return false;
    mRects.resize(c7);
    for (uint32_t i = 0; i < c7; ++i) {
        mRects[i].mX = ReadLE<int32_t>(b.data() + off);
        mRects[i].mY = ReadLE<int32_t>(b.data() + off + 4);
        mRects[i].mWidth = ReadLE<int32_t>(b.data() + off + 8);
        mRects[i].mHeight = ReadLE<int32_t>(b.data() + off + 12);
        off += 16;
    }

    if (!need(4)) return false;
    uint32_t c8 = ReadLE<uint32_t>(b.data() + off); off += 4;
    if (!need(32 * c8)) return false;
    mFRects.resize(c8);
    for (uint32_t i = 0; i < c8; ++i) {
        mFRects[i].mX = ReadLE<double>(b.data() + off);
        mFRects[i].mY = ReadLE<double>(b.data() + off + 8);
        mFRects[i].mWidth = ReadLE<double>(b.data() + off + 16);
        mFRects[i].mHeight = ReadLE<double>(b.data() + off + 24);
        off += 32;
    }

    if (!need(4)) return false;
    uint32_t tc = ReadLE<uint32_t>(b.data() + off); off += 4;
    if (!need(12 * tc)) return false;
    mSlices.resize(tc);
    for (uint32_t i = 0; i < tc; ++i) {
        mSlices[i].type = ReadLE<uint32_t>(b.data() + off);
        mSlices[i].start = ReadLE<uint32_t>(b.data() + off + 4);
        mSlices[i].count = ReadLE<uint32_t>(b.data() + off + 8);
        off += 12;
    }

    mLoaded = true;
    return true;
}

int32_t MetaDB::GetInt(int idx) const {
    return (idx >= 0 && idx < static_cast<int>(mInts.size())) ? mInts[idx] : 0;
}
float MetaDB::GetFloat(int idx) const {
    return (idx >= 0 && idx < static_cast<int>(mFloats.size())) ? mFloats[idx] : 0.0f;
}
double MetaDB::GetDouble(int idx) const {
    return (idx >= 0 && idx < static_cast<int>(mDoubles.size())) ? mDoubles[idx] : 0.0;
}
const std::u16string& MetaDB::GetStr(int idx) const {
    static const std::u16string empty;
    return (idx >= 0 && idx < static_cast<int>(mStrings.size())) ? mStrings[idx] : empty;
}
const Sexy::Point& MetaDB::GetPoint(int idx) const {
    static const Sexy::Point zero;
    return (idx >= 0 && idx < static_cast<int>(mPoints.size())) ? mPoints[idx] : zero;
}
const Sexy::FPoint& MetaDB::GetFPoint(int idx) const {
    static const Sexy::FPoint zero;
    return (idx >= 0 && idx < static_cast<int>(mFPoints.size())) ? mFPoints[idx] : zero;
}
const Sexy::Rect& MetaDB::GetRect(int idx) const {
    static const Sexy::Rect zero;
    return (idx >= 0 && idx < static_cast<int>(mRects.size())) ? mRects[idx] : zero;
}
const Sexy::FRect& MetaDB::GetFRect(int idx) const {
    static const Sexy::FRect zero;
    return (idx >= 0 && idx < static_cast<int>(mFRects.size())) ? mFRects[idx] : zero;
}

int MetaDB::GetArrayLen(int sliceIdx) const {
    if (sliceIdx < 0 || sliceIdx >= static_cast<int>(mSlices.size())) return 0;
    const auto& s = mSlices[sliceIdx];
    // Clamp the declared count to what the backing pool actually holds, so callers that
    // do `assign(ptr, ptr + GetArrayLen(i))` can never read past the end of the pool.
    size_t cap = 0;
    switch (s.type) {
        case 1: cap = mInts.size(); break;
        case 2: cap = mFloats.size(); break;
        case 3: cap = mDoubles.size(); break;
        case 4: cap = mBytes.size(); break;
        case 5: cap = mStrings.size(); break;
        case 6: cap = mPoints.size(); break;
        case 7: cap = mFPoints.size(); break;
        case 8: cap = mRects.size(); break;
        case 9: cap = mFRects.size(); break;
        default: return 0;
    }
    if (s.start >= cap) return 0;
    size_t avail = cap - s.start;
    return static_cast<int>(std::min<size_t>(s.count, avail));
}
const int32_t* MetaDB::GetIntArray(int sliceIdx) const {
    if (sliceIdx < 0 || sliceIdx >= static_cast<int>(mSlices.size())) return nullptr;
    const auto& s = mSlices[sliceIdx];
    return (s.type == 1 && s.start < mInts.size()) ? &mInts[s.start] : nullptr;
}
const float* MetaDB::GetFloatArray(int sliceIdx) const {
    if (sliceIdx < 0 || sliceIdx >= static_cast<int>(mSlices.size())) return nullptr;
    const auto& s = mSlices[sliceIdx];
    return (s.type == 2 && s.start < mFloats.size()) ? &mFloats[s.start] : nullptr;
}
const std::u16string* MetaDB::GetStrArray(int sliceIdx) const {
    if (sliceIdx < 0 || sliceIdx >= static_cast<int>(mSlices.size())) return nullptr;
    const auto& s = mSlices[sliceIdx];
    return (s.type == 5 && s.start < mStrings.size()) ? &mStrings[s.start] : nullptr;
}
const Sexy::Point* MetaDB::GetPointArray(int sliceIdx) const {
    if (sliceIdx < 0 || sliceIdx >= static_cast<int>(mSlices.size())) return nullptr;
    const auto& s = mSlices[sliceIdx];
    return (s.type == 6 && s.start < mPoints.size()) ? &mPoints[s.start] : nullptr;
}
const Sexy::FPoint* MetaDB::GetFPointArray(int sliceIdx) const {
    if (sliceIdx < 0 || sliceIdx >= static_cast<int>(mSlices.size())) return nullptr;
    const auto& s = mSlices[sliceIdx];
    return (s.type == 7 && s.start < mFPoints.size()) ? &mFPoints[s.start] : nullptr;
}
const Sexy::Rect* MetaDB::GetRectArray(int sliceIdx) const {
    if (sliceIdx < 0 || sliceIdx >= static_cast<int>(mSlices.size())) return nullptr;
    const auto& s = mSlices[sliceIdx];
    return (s.type == 8 && s.start < mRects.size()) ? &mRects[s.start] : nullptr;
}

} // namespace Game
