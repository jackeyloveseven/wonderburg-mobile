#include "Image.h"
#include "FileIO.h"
#include "stb_image.h"
#include <vector>

namespace Sexy {

Image::~Image() {
    if (mTexture) {
        SDL_DestroyTexture(mTexture);
        mTexture = nullptr;
    }
}

bool Image::LoadFromAsset(SDL_Renderer* renderer, const std::string& logicalPath, int cols, int rows) {
    std::vector<uint8_t> bytes;
    if (!ReadAssetBytes(logicalPath, bytes) || bytes.empty()) {
        return false;
    }
    int w = 0, h = 0, comp = 0;
    stbi_uc* pixels = stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()), &w, &h, &comp, 4);
    if (!pixels) {
        return false;
    }
    SDL_Texture* tex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, w, h);
    if (!tex) {
        stbi_image_free(pixels);
        return false;
    }
    SDL_UpdateTexture(tex, nullptr, pixels, w * 4);
    SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);

    mAlpha.resize(static_cast<size_t>(w) * h);
    for (size_t i = 0; i < mAlpha.size(); ++i) {
        mAlpha[i] = pixels[i * 4 + 3];
    }
    stbi_image_free(pixels);

    if (mTexture) SDL_DestroyTexture(mTexture);
    mTexture = tex;
    mWidth = w;
    mHeight = h;
    mNumCols = cols > 0 ? cols : 1;
    mNumRows = rows > 0 ? rows : 1;
    mFilePath = logicalPath;
    return true;
}

bool Image::IsPixelOpaque(int x, int y, int cel) const {
    if (mAlpha.empty()) return false;
    Rect r = GetCelRect(cel);
    if (x < 0 || y < 0 || x >= r.mWidth || y >= r.mHeight) return false;
    int ax = r.mX + x;
    int ay = r.mY + y;
    if (ax < 0 || ay < 0 || ax >= mWidth || ay >= mHeight) return false;
    return mAlpha[static_cast<size_t>(ay) * mWidth + ax] > 16;
}

} // namespace Sexy
