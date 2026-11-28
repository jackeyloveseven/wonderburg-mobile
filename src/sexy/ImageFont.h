#pragma once
#include "SexyTypes.h"
#include "Image.h"
#include <SDL.h>
#include <string>
#include <unordered_map>
#include <vector>

namespace Sexy {

class Graphics;

struct FontGlyph {
    Rect mImageRect;
    int mOffsetX = 0;
    int mOffsetY = 0;
    int mWidth = 0;
    bool mHasRect = false;
};

class ImageFont {
public:
    Image* mImage = nullptr;
    bool mOwnsImage = false;
    int mAscent = 20;
    int mAscentPadding = 0;
    int mHeight = 24;
    int mLineSpacingOffset = 0;
    int mPointSize = 20;
    std::unordered_map<char16_t, FontGlyph> mGlyphs;

    ImageFont() = default;
    ~ImageFont();

    bool LoadFromAsset(SDL_Renderer* renderer, const std::string& logicalPath);

    int GetAscent() const { return mAscent; }
    int GetAscentPadding() const { return mAscentPadding; }
    int GetHeight() const { return mHeight > 0 ? mHeight : (mAscent + 6); }
    int GetLineSpacingOffset() const { return mLineSpacingOffset; }
    int GetLineSpacing() const { return GetHeight() + mLineSpacingOffset; }

    int CharWidth(char16_t c) const;
    int StringWidth(const std::u16string& s) const;

    void DrawString(Graphics* g, const std::u16string& s, int x, int y, const Color& color,
                    int offset = 0, int length = -1);
};

} // namespace Sexy
