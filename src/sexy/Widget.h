#pragma once
#include "SexyTypes.h"
#include "Graphics.h"
#include "Image.h"
#include "ImageFont.h"
#include <string>
#include <vector>

namespace Sexy {

class WidgetManager;

class Widget {
public:
    WidgetManager* mWidgetManager = nullptr;
    int mX = 0;
    int mY = 0;
    int mWidth = 0;
    int mHeight = 0;
    bool mVisible = true;
    bool mDisabled = false;
    bool mMouseVisible = true;
    bool mIsOver = false;
    bool mIsDown = false;
    std::vector<Widget*> mWidgets;

    virtual ~Widget() = default;

    virtual void Resize(int x, int y, int w, int h) {
        mX = x; mY = y; mWidth = w; mHeight = h;
    }
    virtual void AddedToManager(WidgetManager* wm) { mWidgetManager = wm; }
    virtual void RemovedFromManager(WidgetManager*) { mWidgetManager = nullptr; }

    virtual void Update() {}
    virtual void UpdateF(float) {}
    virtual void Draw(Graphics*) {}
    virtual void DrawOverlay(Graphics*) {}

    virtual void MouseEnter() { mIsOver = true; }
    virtual void MouseLeave() { mIsOver = false; mIsDown = false; }
    virtual void MouseMove(int, int) {}
    virtual void MouseDown(int, int, int) { mIsDown = true; }
    virtual void MouseUp(int, int, int) { mIsDown = false; }
    // Returns true when the widget consumed the key, so the manager stops routing it.
    virtual bool KeyDown(int) { return false; }

    bool Contains(int x, int y) const {
        return mVisible && mMouseVisible && !mDisabled &&
               x >= mX && x < mX + mWidth && y >= mY && y < mY + mHeight;
    }
};

class ButtonListener {
public:
    virtual ~ButtonListener() = default;
    virtual void ButtonPress(int) {}
    virtual void ButtonDepress(int) {}
};

class ButtonWidget : public Widget {
public:
    enum {
        COLOR_LABEL = 0,
        COLOR_LABEL_HILITE = 1,
        COLOR_DARK_OUTLINE = 2,
        COLOR_LIGHT_OUTLINE = 3,
        COLOR_MEDIUM_OUTLINE = 4,
        COLOR_BKG = 5
    };

    int mId = 0;
    ButtonListener* mButtonListener = nullptr;
    std::u16string mLabel;
    ImageFont* mFont = nullptr;
    Image* mButtonImage = nullptr;
    Image* mOverImage = nullptr;
    Image* mDownImage = nullptr;
    Color mColors[6];
    int mLabelJustify = 0; // -1=left, 0=center, 1=right
    int mTextOffsetX = 0;
    int mTextOffsetY = 0;
    float mFontScale = 1.0f;
    bool mFrameNoDraw = false;
    bool mDoFinger = true;
    bool mUseImageTint = false;
    Color mImageTint = Color::White;
    // Squash/release spring for touch feedback (0 = rest, 1 = pressed in).
    float mPressPhase = 0.0f;
    float mPressVel = 0.0f;

    ButtonWidget(int id, ButtonListener* listener);

    void SetFont(ImageFont* f) { mFont = f; }
    void SetColor(int idx, const Color& c) {
        if (idx >= 0 && idx < 6) mColors[idx] = c;
    }

    void Draw(Graphics* g) override;
    void UpdateF(float frac) override;
    void MouseDown(int x, int y, int btn) override;
    void MouseUp(int x, int y, int btn) override;
};

class WidgetManager {
public:
    std::vector<Widget*> mWidgets;
    Widget* mOverWidget = nullptr;
    Widget* mDownWidget = nullptr;

    void AddWidget(Widget* w);
    void RemoveWidget(Widget* w);
    void BringToFront(Widget* w);

    void Update();
    void UpdateF(float frac);
    void DrawScreen(Graphics* g);

    void MouseMove(int x, int y);
    void MouseDown(int x, int y, int btn = 0);
    void MouseUp(int x, int y, int btn = 0);
    void KeyDown(int key);
};

} // namespace Sexy
