#pragma once
#include "SexyTypes.h"
#include "Image.h"
#include "ImageFont.h"
#include <SDL.h>
#include <string>
#include <vector>

namespace Sexy {

enum DrawMode {
    DRAWMODE_NORMAL = 0,
    DRAWMODE_ADDITIVE = 1
};

struct GraphicsState {
    float mTransX = 0.0f;
    float mTransY = 0.0f;
    float mScaleX = 1.0f;
    float mScaleY = 1.0f;
    float mScaleOrigX = 0.0f;
    float mScaleOrigY = 0.0f;
    Rect mClipRect = {0, 0, 1024, 768};
    Color mColor = Color::White;
    DrawMode mDrawMode = DRAWMODE_NORMAL;
    bool mColorizeImages = false;
    ImageFont* mFont = nullptr;
};

class Graphics {
public:
    static int sCanvasW;
    static int sCanvasH;
    SDL_Renderer* mRenderer = nullptr;
    float mTransX = 0.0f;
    float mTransY = 0.0f;
    float mScaleX = 1.0f;
    float mScaleY = 1.0f;
    float mScaleOrigX = 0.0f;
    float mScaleOrigY = 0.0f;
    Rect mClipRect = {0, 0, sCanvasW, sCanvasH};
    Color mColor = Color::White;
    DrawMode mDrawMode = DRAWMODE_NORMAL;
    bool mColorizeImages = false;
    ImageFont* mFont = nullptr;
    std::vector<GraphicsState> mStateStack;

    explicit Graphics(SDL_Renderer* renderer = nullptr) : mRenderer(renderer), mClipRect(0, 0, sCanvasW, sCanvasH) {}
    Graphics(const Graphics& o)
        : mRenderer(o.mRenderer),
          mTransX(o.mTransX), mTransY(o.mTransY),
          mScaleX(o.mScaleX), mScaleY(o.mScaleY),
          mScaleOrigX(o.mScaleOrigX), mScaleOrigY(o.mScaleOrigY),
          mClipRect(o.mClipRect), mColor(o.mColor),
          mDrawMode(o.mDrawMode), mColorizeImages(o.mColorizeImages),
          mFont(o.mFont) {}

    void PushState();
    void PopState();

    void Translate(int dx, int dy) { mTransX += static_cast<float>(dx); mTransY += static_cast<float>(dy); }
    void TranslateF(float dx, float dy) { mTransX += dx; mTransY += dy; }
    void SetScale(float sx, float sy, float ox, float oy);
    void SetColor(const Color& c) { mColor = c; }
    const Color& GetColor() const { return mColor; }
    void SetColorizeImages(bool en) { mColorizeImages = en; }
    void SetDrawMode(DrawMode m) { mDrawMode = m; }
    void SetFont(ImageFont* f) { mFont = f; }
    ImageFont* GetFont() const { return mFont; }
    void SetClipRect(int x, int y, int w, int h);
    void ClearClipRect();

    void FillRect(const Rect& r);
    void DrawRect(const Rect& r);

    void DrawImage(Image* img, int x, int y);
    void DrawImage(Image* img, int x, int y, const Rect& src);
    void DrawImageF(Image* img, float x, float y);
    void DrawImageF(Image* img, float x, float y, const Rect& src);
    void DrawImageCel(Image* img, int x, int y, int cel);
    void DrawImageCel(Image* img, int x, int y, int col, int row);
    void DrawImageRotated(Image* img, int x, int y, double rot, const Rect* src = nullptr);
    void DrawImageRotatedF(Image* img, float x, float y, double rot, const Rect* src = nullptr);
    void DrawImageRotatedF(Image* img, float x, float y, double rot, float rotCenterX, float rotCenterY, const Rect* src = nullptr);
    void DrawImageScaledF(Image* img, float x, float y, float scaleX, float scaleY, const Rect* src = nullptr);
    void DrawImageStretched(Image* img, const Rect& dst, const Rect& src);
    void DrawImageTransformF(Image* img, Transform& transform, float cx, float cy, const Rect* src = nullptr);

    void DrawString(const std::u16string& s, int x, int y);
    int WriteString(const std::u16string& s, int x, int y, int width = -1, int justification = -1,
                    bool drawString = true, int offset = 0, int length = -1);
    int WriteWordWrapped(const Rect& rect, const std::u16string& s, int lineSpacing = -1,
                         int justification = -1, bool drawString = true);
    void DrawFittedString(const std::u16string& s, int boxX, int boxW, int baselineY,
                          int justification = 0, int padX = 4, float minScale = 0.58f);

private:
    void ApplyTexState(SDL_Texture* tex);
    void ApplyClip();
};

} // namespace Sexy
