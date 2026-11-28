#pragma once
#include "SexyTypes.h"
#include <SDL.h>
#include <cstdint>
#include <string>
#include <vector>

namespace Sexy {

class Image {
public:
    SDL_Texture* mTexture = nullptr;
    int mWidth = 0;
    int mHeight = 0;
    int mNumCols = 1;
    int mNumRows = 1;
    std::string mFilePath;
    std::vector<uint8_t> mAlpha;

    Image() = default;
    ~Image();

    bool LoadFromAsset(SDL_Renderer* renderer, const std::string& logicalPath, int cols = 1, int rows = 1);

    int GetWidth() const { return mWidth; }
    int GetHeight() const { return mHeight; }
    int GetCelWidth() const { return mNumCols > 0 ? (mWidth / mNumCols) : mWidth; }
    int GetCelHeight() const { return mNumRows > 0 ? (mHeight / mNumRows) : mHeight; }
    int GetCelCount() const { return mNumCols * mNumRows; }
    bool IsPixelOpaque(int x, int y, int cel = 0) const;
    Rect GetOpaqueBounds(int cel = 0) const;

    Rect GetCelRect(int cel) const {
        int cw = GetCelWidth();
        int ch = GetCelHeight();
        int col = (mNumCols > 0) ? (cel % mNumCols) : 0;
        int row = (mNumCols > 0) ? (cel / mNumCols) : 0;
        return Rect(col * cw, row * ch, cw, ch);
    }

    Rect GetCelRect(int col, int row) const {
        int cw = GetCelWidth();
        int ch = GetCelHeight();
        return Rect(col * cw, row * ch, cw, ch);
    }
};

} // namespace Sexy
