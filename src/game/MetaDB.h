#pragma once
#include "sexy/SexyTypes.h"
#include <cstdint>
#include <string>
#include <vector>

namespace Game {

struct MetaSlice {
    uint32_t type = 0;
    uint32_t start = 0;
    uint32_t count = 0;
};

class MetaDB {
public:
    std::vector<int32_t> mInts;
    std::vector<float> mFloats;
    std::vector<double> mDoubles;
    std::vector<uint8_t> mBytes;
    std::vector<std::u16string> mStrings;
    std::vector<Sexy::Point> mPoints;
    std::vector<Sexy::FPoint> mFPoints;
    std::vector<Sexy::Rect> mRects;
    std::vector<Sexy::FRect> mFRects;
    std::vector<MetaSlice> mSlices;
    bool mLoaded = false;

    static MetaDB& Inst();
    bool Load(const std::string& logicalPath = "Project_en.met");

    int32_t GetInt(int idx) const;
    float GetFloat(int idx) const;
    double GetDouble(int idx) const;
    const std::u16string& GetStr(int idx) const;
    const Sexy::Point& GetPoint(int idx) const;
    const Sexy::FPoint& GetFPoint(int idx) const;
    const Sexy::Rect& GetRect(int idx) const;
    const Sexy::FRect& GetFRect(int idx) const;

    int GetArrayLen(int sliceIdx) const;
    const int32_t* GetIntArray(int sliceIdx) const;
    const float* GetFloatArray(int sliceIdx) const;
    const std::u16string* GetStrArray(int sliceIdx) const;
    const Sexy::Point* GetPointArray(int sliceIdx) const;
    const Sexy::FPoint* GetFPointArray(int sliceIdx) const;
    const Sexy::Rect* GetRectArray(int sliceIdx) const;
};

} // namespace Game
