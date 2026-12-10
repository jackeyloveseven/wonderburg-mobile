#pragma once
#include "sexy/Widget.h"
#include <string>
#include <vector>

namespace Game {

class WonderburgApp;

class ComicsScreen : public Sexy::Widget, public Sexy::ButtonListener {
public:
    WonderburgApp* mApp = nullptr;
    int mComicIdx = 0;      // 0..19
    int mNextLevelIdx = -1; // >=0: StartLevel on finish; <0: ShowMapScreen
    int mStep = 0;
    float mSkyScroll[3] = {0.0f, 0.0f, 0.0f};
    float mPulseTime = 0.0f;

    std::vector<std::u16string> mLines;
    Sexy::ButtonWidget* mSkipBtn = nullptr;

    ComicsScreen(WonderburgApp* app, int comicIdx, int nextLevelIdx);
    ~ComicsScreen() override;

    void AddedToManager(Sexy::WidgetManager* wm) override;
    void RemovedFromManager(Sexy::WidgetManager* wm) override;
    void UpdateF(float dtFrac) override;
    void Draw(Sexy::Graphics* g) override;
    void MouseDown(int x, int y, int btn) override;
    bool KeyDown(int keyCode) override;
    void ButtonDepress(int id) override;

    // Re-park 「跳过」 with the same paper-relative rule the constructor and UpdateF use.
    // WonderburgApp::OnWindowResized calls this right after it re-centres the sheet.
    void LayoutSkipButton();

private:
    void Finish();
};

} // namespace Game
