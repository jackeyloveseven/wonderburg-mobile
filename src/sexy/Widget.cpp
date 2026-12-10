#include "Widget.h"
#include <algorithm>
#include <cmath>

namespace Sexy {

ButtonWidget::ButtonWidget(int id, ButtonListener* listener)
    : mId(id), mButtonListener(listener) {
    mColors[COLOR_LABEL] = Color(255, 255, 255, 255);
    mColors[COLOR_LABEL_HILITE] = Color(255, 255, 0, 255);
    mColors[COLOR_DARK_OUTLINE] = Color(0, 0, 0, 255);
    mColors[COLOR_LIGHT_OUTLINE] = Color(255, 255, 255, 255);
    mColors[COLOR_MEDIUM_OUTLINE] = Color(128, 128, 128, 255);
    mColors[COLOR_BKG] = Color(0, 0, 0, 0);
}

void ButtonWidget::UpdateF(float frac) {
    // Lightly damped spring so a tap reads as a real press with a tiny recoil.
    const float target = mIsDown ? 1.0f : 0.0f;
    const float h = 0.01f * std::max(0.01f, frac);
    mPressVel += (-260.0f * (mPressPhase - target) - 26.0f * mPressVel) * h;
    mPressPhase += mPressVel * h;
    if (mPressPhase < -0.06f) { mPressPhase = -0.06f; mPressVel = 0.0f; }
    if (mPressPhase > 1.08f) { mPressPhase = 1.08f; mPressVel = 0.0f; }
}

void ButtonWidget::Draw(Graphics* g) {
    if (!mVisible) return;

    const bool squishing = std::fabs(mPressPhase) > 0.01f;
    if (squishing) {
        // Never changes the widget rect: only the painted art shrinks, so hit-testing
        // and layout stay identical to the untouched v1.9.0 geometry.
        const float s = 1.0f - 0.045f * mPressPhase;
        g->PushState();
        g->SetScale(s, s, mWidth * 0.5f, mHeight * 0.5f);
    }

    if (!mFrameNoDraw) {
        Image* img = mButtonImage;
        if (mIsDown && mDownImage) img = mDownImage;
        else if (mIsOver && mOverImage) img = mOverImage;
        if (img) {
            if (mUseImageTint) {
                g->SetColorizeImages(true);
                g->SetColor(mImageTint);
            }
            int cw = img->GetCelWidth();
            int ch = img->GetCelHeight();
            if (mWidth > 0 && mHeight > 0 && (mWidth != cw || mHeight != ch)) {
                // Stretch a pill/capsule image with three horizontal slices instead of
                // scaling it uniformly. The Meowburg button art is 280x74 and gets drawn
                // into ~86x36 slots, which squashed the rounded caps from r=37 to r=11.
                const bool capsule = (cw >= ch * 2) && (mWidth >= 8) && (ch == mHeight || mHeight >= ch / 2);
                if (capsule) {
                    const int cap = std::min({ch / 2, mWidth / 2, cw / 2});
                    const int midDst = mWidth - cap * 2;
                    const int midSrc = cw - cap * 2;
                    if (cap > 0 && midDst > 0 && midSrc > 0) {
                        g->DrawImageStretched(img, Rect(0, 0, cap, mHeight), Rect(0, 0, cap, ch));
                        g->DrawImageStretched(img, Rect(cap, 0, midDst, mHeight), Rect(cap, 0, midSrc, ch));
                        g->DrawImageStretched(img, Rect(mWidth - cap, 0, cap, mHeight), Rect(cw - cap, 0, cap, ch));
                    } else {
                        g->DrawImageStretched(img, Rect(0, 0, mWidth, mHeight), Rect(0, 0, cw, ch));
                    }
                } else {
                    g->DrawImageStretched(img, Rect(0, 0, mWidth, mHeight), Rect(0, 0, cw, ch));
                }
            } else {
                g->DrawImage(img, 0, 0);
            }
            if (mUseImageTint) {
                g->SetColorizeImages(false);
            }
        }
    }

    if (mFont && !mLabel.empty()) {
        g->SetFont(mFont);
        Color lblCol = mIsOver ? mColors[COLOR_LABEL_HILITE] : mColors[COLOR_LABEL];
        const bool isLightText = (lblCol.mRed + lblCol.mGreen + lblCol.mBlue) > 380;
        const Color shCol = isLightText ? Color(0, 0, 0, 145) : Color(255, 250, 238, 145);
        if (mFontScale != 1.0f) {
            g->PushState();
            g->SetScale(mFontScale, mFontScale, mWidth * 0.5f, mHeight * 0.5f);
            int boxW = std::max(1, (int)std::round((float)mWidth / mFontScale));
            int boxX = (mWidth - boxW) / 2 + mTextOffsetX;
            int ty = (mHeight - mFont->GetAscent()) / 2 + mFont->GetAscent() + (int)std::round((float)mTextOffsetY / mFontScale);
            g->SetColor(shCol);
            g->DrawFittedString(mLabel, boxX + 1, boxW, ty + 1, mLabelJustify, 5, 0.58f);
            g->SetColor(lblCol);
            g->DrawFittedString(mLabel, boxX, boxW, ty, mLabelJustify, 5, 0.58f);
            g->PopState();
        } else {
            int ty = (mHeight - mFont->GetAscent()) / 2 + mFont->GetAscent() + mTextOffsetY;
            g->SetColor(shCol);
            g->DrawFittedString(mLabel, mTextOffsetX + 1, mWidth, ty + 1, mLabelJustify, 6, 0.55f);
            g->SetColor(lblCol);
            g->DrawFittedString(mLabel, mTextOffsetX, mWidth, ty, mLabelJustify, 6, 0.55f);
        }
    }

    if (squishing) {
        g->PopState();
    }
}

void ButtonWidget::MouseDown(int, int, int btn) {
    if (mDisabled) return;
    mIsDown = true;
    if (mButtonListener && btn == 0) {
        mButtonListener->ButtonPress(mId);
    }
}

void ButtonWidget::MouseUp(int x, int y, int btn) {
    bool wasDown = mIsDown;
    mIsDown = false;
    constexpr int kTouchSlop = 16;
    if (!mDisabled && wasDown && btn == 0 &&
        x >= -kTouchSlop && x < mWidth + kTouchSlop &&
        y >= -kTouchSlop && y < mHeight + kTouchSlop) {
        if (mButtonListener) {
            mButtonListener->ButtonDepress(mId);
        }
    }
}

void WidgetManager::AddWidget(Widget* w) {
    if (!w) return;
    if (std::find(mWidgets.begin(), mWidgets.end(), w) == mWidgets.end()) {
        mWidgets.push_back(w);
        w->AddedToManager(this);
    }
}

void WidgetManager::RemoveWidget(Widget* w) {
    if (!w) return;
    if (mOverWidget == w) mOverWidget = nullptr;
    if (mDownWidget == w) mDownWidget = nullptr;
    auto it = std::find(mWidgets.begin(), mWidgets.end(), w);
    if (it != mWidgets.end()) {
        mWidgets.erase(it);
        w->RemovedFromManager(this);
    }
}

void WidgetManager::BringToFront(Widget* w) {
    auto it = std::find(mWidgets.begin(), mWidgets.end(), w);
    if (it != mWidgets.end()) {
        mWidgets.erase(it);
        mWidgets.push_back(w);
    }
}

void WidgetManager::Update() {
    auto copy = mWidgets;
    for (Widget* w : copy) {
        if (w->mVisible) w->Update();
    }
}

void WidgetManager::UpdateF(float frac) {
    auto copy = mWidgets;
    for (Widget* w : copy) {
        if (w->mVisible) w->UpdateF(frac);
    }
}

void WidgetManager::DrawScreen(Graphics* g) {
    for (Widget* w : mWidgets) {
        if (!w->mVisible) continue;
        g->PushState();
        g->Translate(w->mX, w->mY);
        w->Draw(g);
        g->PopState();
    }
    for (Widget* w : mWidgets) {
        if (!w->mVisible) continue;
        g->PushState();
        g->Translate(w->mX, w->mY);
        w->DrawOverlay(g);
        g->PopState();
    }
}

void WidgetManager::MouseMove(int x, int y) {
    Widget* hit = nullptr;
    for (int i = static_cast<int>(mWidgets.size()) - 1; i >= 0; --i) {
        if (mWidgets[i]->Contains(x, y)) {
            hit = mWidgets[i];
            break;
        }
    }
    if (hit != mOverWidget) {
        if (mOverWidget) mOverWidget->MouseLeave();
        mOverWidget = hit;
        if (mOverWidget) mOverWidget->MouseEnter();
    }
    if (mOverWidget) {
        mOverWidget->MouseMove(x - mOverWidget->mX, y - mOverWidget->mY);
    }
}

void WidgetManager::MouseDown(int x, int y, int btn) {
    MouseMove(x, y);
    if (mOverWidget) {
        mDownWidget = mOverWidget;
        mDownWidget->MouseDown(x - mDownWidget->mX, y - mDownWidget->mY, btn);
    }
}

void WidgetManager::MouseUp(int x, int y, int btn) {
    if (mDownWidget) {
        Widget* d = mDownWidget;
        mDownWidget = nullptr;
        d->MouseUp(x - d->mX, y - d->mY, btn);
    }
    MouseMove(x, y);
}

void WidgetManager::KeyDown(int key) {
    // Walk the stack from the top and let the first widget that claims the key consume it.
    // Screens register their buttons with this manager, so mWidgets.back() is always a
    // ButtonWidget -- routing only to back() meant no screen ever saw a key press.
    for (int i = static_cast<int>(mWidgets.size()) - 1; i >= 0; --i) {
        Widget* w = mWidgets[i];
        if (!w || !w->mVisible) continue;
        if (w->KeyDown(key)) return;
    }
}

} // namespace Sexy
