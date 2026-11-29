#include "Graphics.h"
#include <algorithm>
#include <cmath>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace Sexy {

int Graphics::sCanvasW = 1024;
int Graphics::sCanvasH = 768;

void Graphics::PushState() {
    mStateStack.push_back({
        mTransX, mTransY, mScaleX, mScaleY, mScaleOrigX, mScaleOrigY,
        mClipRect, mColor, mDrawMode, mColorizeImages, mFont
    });
}

void Graphics::PopState() {
    if (mStateStack.empty()) return;
    const auto& s = mStateStack.back();
    mTransX = s.mTransX;
    mTransY = s.mTransY;
    mScaleX = s.mScaleX;
    mScaleY = s.mScaleY;
    mScaleOrigX = s.mScaleOrigX;
    mScaleOrigY = s.mScaleOrigY;
    mClipRect = s.mClipRect;
    mColor = s.mColor;
    mDrawMode = s.mDrawMode;
    mColorizeImages = s.mColorizeImages;
    mFont = s.mFont;
    mStateStack.pop_back();
    ApplyClip();
}

void Graphics::SetScale(float sx, float sy, float ox, float oy) {
    mScaleX = sx;
    mScaleY = sy;
    mScaleOrigX = mTransX + ox;
    mScaleOrigY = mTransY + oy;
}

void Graphics::SetClipRect(int x, int y, int w, int h) {
    float rx = static_cast<float>(x) + mTransX;
    float ry = static_cast<float>(y) + mTransY;
    float rw = static_cast<float>(w);
    float rh = static_cast<float>(h);
    if (mScaleX != 1.0f || mScaleY != 1.0f) {
        rx = mScaleOrigX + (rx - mScaleOrigX) * mScaleX;
        ry = mScaleOrigY + (ry - mScaleOrigY) * mScaleY;
        rw *= mScaleX;
        rh *= mScaleY;
    }
    Rect r(static_cast<int>(std::floor(rx)), static_cast<int>(std::floor(ry)),
           static_cast<int>(std::ceil(rw)), static_cast<int>(std::ceil(rh)));
    mClipRect = Rect(0, 0, sCanvasW, sCanvasH).Intersection(r);
    ApplyClip();
}

void Graphics::ClearClipRect() {
    mClipRect = Rect(0, 0, sCanvasW, sCanvasH);
    ApplyClip();
}

void Graphics::ApplyClip() {
    if (!mRenderer) return;
    if (mClipRect.mX <= 0 && mClipRect.mY <= 0 && mClipRect.mWidth >= sCanvasW && mClipRect.mHeight >= sCanvasH) {
        SDL_RenderSetClipRect(mRenderer, nullptr);
    } else {
        SDL_Rect sr{mClipRect.mX, mClipRect.mY, mClipRect.mWidth, mClipRect.mHeight};
        SDL_RenderSetClipRect(mRenderer, &sr);
    }
}

void Graphics::ApplyTexState(SDL_Texture* tex) {
    if (!tex) return;
    SDL_SetTextureBlendMode(tex, mDrawMode == DRAWMODE_ADDITIVE ? SDL_BLENDMODE_ADD : SDL_BLENDMODE_BLEND);
    if (mColorizeImages) {
        SDL_SetTextureColorMod(tex,
            static_cast<Uint8>(Color::Clamp(mColor.mRed)),
            static_cast<Uint8>(Color::Clamp(mColor.mGreen)),
            static_cast<Uint8>(Color::Clamp(mColor.mBlue)));
        SDL_SetTextureAlphaMod(tex, static_cast<Uint8>(Color::Clamp(mColor.mAlpha)));
    } else {
        SDL_SetTextureColorMod(tex, 255, 255, 255);
        SDL_SetTextureAlphaMod(tex, 255);
    }
}

void Graphics::FillRect(const Rect& r) {
    if (!mRenderer || r.mWidth <= 0 || r.mHeight <= 0) return;
    SDL_SetRenderDrawBlendMode(mRenderer, mDrawMode == DRAWMODE_ADDITIVE ? SDL_BLENDMODE_ADD : SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(mRenderer,
        static_cast<Uint8>(Color::Clamp(mColor.mRed)),
        static_cast<Uint8>(Color::Clamp(mColor.mGreen)),
        static_cast<Uint8>(Color::Clamp(mColor.mBlue)),
        static_cast<Uint8>(Color::Clamp(mColor.mAlpha)));
    SDL_FRect dst{
        r.mX + mTransX,
        r.mY + mTransY,
        static_cast<float>(r.mWidth),
        static_cast<float>(r.mHeight)
    };
    if (mScaleX != 1.0f || mScaleY != 1.0f) {
        dst.x = mScaleOrigX + (dst.x - mScaleOrigX) * mScaleX;
        dst.y = mScaleOrigY + (dst.y - mScaleOrigY) * mScaleY;
        dst.w *= mScaleX;
        dst.h *= mScaleY;
    }
    SDL_RenderFillRectF(mRenderer, &dst);
}

void Graphics::DrawRect(const Rect& r) {
    if (!mRenderer || r.mWidth <= 0 || r.mHeight <= 0) return;
    SDL_SetRenderDrawBlendMode(mRenderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(mRenderer,
        static_cast<Uint8>(Color::Clamp(mColor.mRed)),
        static_cast<Uint8>(Color::Clamp(mColor.mGreen)),
        static_cast<Uint8>(Color::Clamp(mColor.mBlue)),
        static_cast<Uint8>(Color::Clamp(mColor.mAlpha)));
    SDL_FRect dst{
        r.mX + mTransX,
        r.mY + mTransY,
        static_cast<float>(r.mWidth),
        static_cast<float>(r.mHeight)
    };
    if (mScaleX != 1.0f || mScaleY != 1.0f) {
        dst.x = mScaleOrigX + (dst.x - mScaleOrigX) * mScaleX;
        dst.y = mScaleOrigY + (dst.y - mScaleOrigY) * mScaleY;
        dst.w *= mScaleX;
        dst.h *= mScaleY;
    }
    SDL_RenderDrawRectF(mRenderer, &dst);
}

void Graphics::DrawImage(Image* img, int x, int y) {
    if (!img) return;
    DrawImageF(img, static_cast<float>(x), static_cast<float>(y), Rect(0, 0, img->mWidth, img->mHeight));
}

void Graphics::DrawImage(Image* img, int x, int y, const Rect& src) {
    DrawImageF(img, static_cast<float>(x), static_cast<float>(y), src);
}

void Graphics::DrawImageF(Image* img, float x, float y) {
    if (!img) return;
    DrawImageF(img, x, y, Rect(0, 0, img->mWidth, img->mHeight));
}

void Graphics::DrawImageF(Image* img, float x, float y, const Rect& src) {
    if (!mRenderer || !img || !img->mTexture || src.mWidth <= 0 || src.mHeight <= 0) return;
    ApplyTexState(img->mTexture);
    SDL_Rect sr{src.mX, src.mY, src.mWidth, src.mHeight};
    float dx = x + mTransX;
    float dy = y + mTransY;
    float dw = static_cast<float>(src.mWidth);
    float dh = static_cast<float>(src.mHeight);
    if (mScaleX != 1.0f || mScaleY != 1.0f) {
        dx = mScaleOrigX + (dx - mScaleOrigX) * mScaleX;
        dy = mScaleOrigY + (dy - mScaleOrigY) * mScaleY;
        dw *= mScaleX;
        dh *= mScaleY;
    }
    SDL_FRect dr{dx, dy, dw, dh};
    SDL_RenderCopyF(mRenderer, img->mTexture, &sr, &dr);
}

void Graphics::DrawImageCel(Image* img, int x, int y, int cel) {
    if (!img) return;
    DrawImageF(img, static_cast<float>(x), static_cast<float>(y), img->GetCelRect(cel));
}

void Graphics::DrawImageCel(Image* img, int x, int y, int col, int row) {
    if (!img) return;
    DrawImageF(img, static_cast<float>(x), static_cast<float>(y), img->GetCelRect(col, row));
}

void Graphics::DrawImageRotated(Image* img, int x, int y, double rot, const Rect* src) {
    DrawImageRotatedF(img, static_cast<float>(x), static_cast<float>(y), rot, src);
}

void Graphics::DrawImageRotatedF(Image* img, float x, float y, double rot, const Rect* src) {
    if (!img) return;
    Rect s = src ? *src : Rect(0, 0, img->mWidth, img->mHeight);
    DrawImageRotatedF(img, x, y, rot, s.mWidth * 0.5f, s.mHeight * 0.5f, &s);
}

void Graphics::DrawImageRotatedF(Image* img, float x, float y, double rot, float rotCenterX, float rotCenterY, const Rect* src) {
    if (!mRenderer || !img || !img->mTexture) return;
    Rect s = src ? *src : Rect(0, 0, img->mWidth, img->mHeight);
    if (s.mWidth <= 0 || s.mHeight <= 0) return;
    ApplyTexState(img->mTexture);
    SDL_Rect sr{s.mX, s.mY, s.mWidth, s.mHeight};
    float dx = x + mTransX;
    float dy = y + mTransY;
    float dw = static_cast<float>(s.mWidth);
    float dh = static_cast<float>(s.mHeight);
    float cx = rotCenterX;
    float cy = rotCenterY;
    if (mScaleX != 1.0f || mScaleY != 1.0f) {
        dx = mScaleOrigX + (dx - mScaleOrigX) * mScaleX;
        dy = mScaleOrigY + (dy - mScaleOrigY) * mScaleY;
        dw *= mScaleX;
        dh *= mScaleY;
        cx *= mScaleX;
        cy *= mScaleY;
    }
    SDL_FRect dr{dx, dy, dw, dh};
    SDL_FPoint center{cx, cy};
    double deg = -rot * (180.0 / M_PI);
    SDL_RenderCopyExF(mRenderer, img->mTexture, &sr, &dr, deg, &center, SDL_FLIP_NONE);
}

void Graphics::DrawImageScaledF(Image* img, float x, float y, float scaleX, float scaleY, const Rect* src) {
    if (!mRenderer || !img || !img->mTexture) return;
    Rect s = src ? *src : Rect(0, 0, img->mWidth, img->mHeight);
    if (s.mWidth <= 0 || s.mHeight <= 0) return;
    Transform tr;
    tr.Scale(scaleX, scaleY);
    DrawImageTransformF(img, tr, x + s.mWidth * 0.5f, y + s.mHeight * 0.5f, &s);
}

void Graphics::DrawImageStretched(Image* img, const Rect& dst, const Rect& src) {
    if (!mRenderer || !img || !img->mTexture || dst.mWidth <= 0 || dst.mHeight <= 0 || src.mWidth <= 0 || src.mHeight <= 0) return;
    ApplyTexState(img->mTexture);
    SDL_Rect sr{src.mX, src.mY, src.mWidth, src.mHeight};
    float dx = dst.mX + mTransX;
    float dy = dst.mY + mTransY;
    float dw = static_cast<float>(dst.mWidth);
    float dh = static_cast<float>(dst.mHeight);
    if (mScaleX != 1.0f || mScaleY != 1.0f) {
        dx = mScaleOrigX + (dx - mScaleOrigX) * mScaleX;
        dy = mScaleOrigY + (dy - mScaleOrigY) * mScaleY;
        dw *= mScaleX;
        dh *= mScaleY;
    }
    SDL_FRect dr{dx, dy, dw, dh};
    SDL_RenderCopyF(mRenderer, img->mTexture, &sr, &dr);
}

void Graphics::DrawImageTransformF(Image* img, Transform& transform, float cx, float cy, const Rect* src) {
    if (!mRenderer || !img || !img->mTexture) return;
    Rect s = src ? *src : Rect(0, 0, img->mWidth, img->mHeight);
    if (s.mWidth <= 0 || s.mHeight <= 0) return;

    float hw = s.mWidth * 0.5f;
    float hh = s.mHeight * 0.5f;
    float lx[4] = {-hw,  hw,  hw, -hw};
    float ly[4] = {-hh, -hh,  hh,  hh};
    float u0 = static_cast<float>(s.mX) / img->mWidth;
    float v0 = static_cast<float>(s.mY) / img->mHeight;
    float u1 = static_cast<float>(s.mX + s.mWidth) / img->mWidth;
    float v1 = static_cast<float>(s.mY + s.mHeight) / img->mHeight;
    float us[4] = {u0, u1, u1, u0};
    float vs[4] = {v0, v0, v1, v1};

    SDL_Color col{255, 255, 255, 255};
    if (mColorizeImages) {
        col.r = static_cast<Uint8>(Color::Clamp(mColor.mRed));
        col.g = static_cast<Uint8>(Color::Clamp(mColor.mGreen));
        col.b = static_cast<Uint8>(Color::Clamp(mColor.mBlue));
        col.a = static_cast<Uint8>(Color::Clamp(mColor.mAlpha));
    }

    SDL_Vertex verts[4];
    for (int i = 0; i < 4; ++i) {
        float tx = 0.0f, ty = 0.0f;
        transform.TransformPoint(lx[i], ly[i], tx, ty);
        float px = tx + cx + mTransX;
        float py = ty + cy + mTransY;
        if (mScaleX != 1.0f || mScaleY != 1.0f) {
            px = mScaleOrigX + (px - mScaleOrigX) * mScaleX;
            py = mScaleOrigY + (py - mScaleOrigY) * mScaleY;
        }
        verts[i].position = {px, py};
        verts[i].color = col;
        verts[i].tex_coord = {us[i], vs[i]};
    }

    SDL_SetTextureBlendMode(img->mTexture, mDrawMode == DRAWMODE_ADDITIVE ? SDL_BLENDMODE_ADD : SDL_BLENDMODE_BLEND);
    SDL_SetTextureColorMod(img->mTexture, 255, 255, 255);
    SDL_SetTextureAlphaMod(img->mTexture, 255);
    int indices[6] = {0, 1, 2, 0, 2, 3};
    SDL_RenderGeometry(mRenderer, img->mTexture, verts, 4, indices, 6);
}

void Graphics::DrawString(const std::u16string& s, int x, int y) {
    if (!mFont) return;
    mFont->DrawString(this, s, x, y, mColor);
}

int Graphics::WriteString(const std::u16string& s, int x, int y, int width, int justification,
                          bool drawString, int offset, int length) {
    if (!mFont) return 0;
    std::u16string sub = (offset == 0 && length < 0)
        ? s
        : s.substr(offset, length < 0 ? std::u16string::npos : static_cast<size_t>(length));
    int strW = mFont->StringWidth(sub);
    int drawX = x;
    if (width >= 0) {
        if (justification == 0) {
            drawX = x + (width - strW) / 2;
        } else if (justification == 1) {
            drawX = x + width - strW;
        }
    } else {
        if (justification == 0) {
            drawX = x + (-1 - strW) / 2;
        } else if (justification == 1) {
            drawX = x - strW;
        }
    }
    if (drawString) {
        mFont->DrawString(this, sub, drawX, y, mColor);
    }
    return strW;
}

int Graphics::WriteWordWrapped(const Rect& rect, const std::u16string& s, int lineSpacing, int justification, bool drawString) {
    if (!mFont) return 0;
    if (lineSpacing < 0) lineSpacing = mFont->GetLineSpacing();
    int y = rect.mY + mFont->GetAscent();

    // Split on explicit newlines, then wrap cleanly on spaces or CJK chars
    size_t pos = 0;
    while (pos <= s.size()) {
        size_t nl = s.find(u'\n', pos);
        if (nl == std::u16string::npos) nl = s.size();
        std::u16string para = s.substr(pos, nl - pos);

        if (para.empty()) {
            y += lineSpacing;
        } else {
            size_t i = 0;
            while (i < para.size()) {
                int w = 0;
                size_t lastSpace = std::u16string::npos;
                size_t j = i;
                while (j < para.size()) {
                    if (para[j] == u' ') lastSpace = j;
                    int cw = mFont->CharWidth(para[j]);
                    if (j > i && w + cw > rect.mWidth) {
                        if (lastSpace != std::u16string::npos && lastSpace > i) {
                            j = lastSpace;
                        } else if (j + 1 <= para.size() && j > i + 1) {
                            // Keep trailing punctuation with the preceding line if possible, or pull 1 char down
                            char16_t ch = para[j];
                            if (ch == u'.' || ch == u',' || ch == u'!' || ch == u'?' ||
                                ch == u'。' || ch == u'，' || ch == u'！' || ch == u'？' || ch == u'、') {
                                if (w + cw <= rect.mWidth + 8) {
                                    w += cw;
                                    ++j;
                                } else {
                                    --j;
                                }
                            }
                        }
                        break;
                    }
                    w += cw;
                    ++j;
                }
                std::u16string line = para.substr(i, j - i);
                if (drawString) {
                    WriteString(line, rect.mX, y, rect.mWidth, justification, true);
                }
                y += lineSpacing;
                i = j;
                while (i < para.size() && para[i] == u' ') ++i;
            }
        }
        if (nl == s.size()) break;
        pos = nl + 1;
    }
    return y - rect.mY;
}

void Graphics::DrawFittedString(const std::u16string& s, int boxX, int boxW, int baselineY,
                                int justification, int padX, float minScale) {
    if (!mFont || s.empty() || boxW <= 0) return;
    int maxW = std::max(8, boxW - padX * 2);
    int tw = mFont->StringWidth(s);
    if (tw <= maxW) {
        WriteString(s, boxX + padX, baselineY, maxW, justification, true);
        return;
    }
    float scale = std::clamp(static_cast<float>(maxW) / static_cast<float>(tw), minScale, 1.0f);
    float ox = static_cast<float>(boxX + padX);
    if (justification == 0) ox = static_cast<float>(boxX) + static_cast<float>(boxW) * 0.5f;
    else if (justification == 1) ox = static_cast<float>(boxX + boxW - padX);
    float oy = static_cast<float>(baselineY) - static_cast<float>(mFont->GetAscent()) * 0.5f;

    PushState();
    SetScale(scale, scale, ox, oy);
    if (justification == 0) {
        mFont->DrawString(this, s, static_cast<int>(ox) - tw / 2, baselineY, mColor);
    } else if (justification == 1) {
        mFont->DrawString(this, s, static_cast<int>(ox) - tw, baselineY, mColor);
    } else {
        mFont->DrawString(this, s, static_cast<int>(ox), baselineY, mColor);
    }
    PopState();
}

} // namespace Sexy
