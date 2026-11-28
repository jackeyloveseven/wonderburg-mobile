#pragma once
#include "sexy/Widget.h"
#include "game/GameLogic.h"
#include <vector>

namespace Game {

class WonderburgApp;

struct ActionSlotBtn {
    Sexy::ButtonWidget* btn = nullptr;
    int id = 0;
    std::u16string titleLabel;
    std::u16string subLabel;
    std::u16string hintText;
    Sexy::Image* icon = nullptr;
    int iconCel = -1;
    bool locked = false;
};

class Board : public Sexy::Widget, public Sexy::ButtonListener {
public:
    WonderburgApp* mApp = nullptr;
    float mGearAngle = 0.0f;
    float mBounceTime = 0.0f;

    Sexy::ButtonWidget* mMenuBtn = nullptr;
    Sexy::ButtonWidget* mSkipTutBtn = nullptr;
    Sexy::ButtonWidget* mTabBtns[4] = {};

    std::vector<ActionSlotBtn> mActionBtns;
    Sexy::ButtonWidget* mModalBtns[3] = {};
    bool mShowPauseModal = false;
    int mHoveredBtnId = -1;

    Board(WonderburgApp* app, int levelIdx, bool skipTutorial = false);
    ~Board() override;

    void AddedToManager(Sexy::WidgetManager* wm) override;
    void RemovedFromManager(Sexy::WidgetManager* wm) override;
    void UpdateF(float dt) override;
    void Draw(Sexy::Graphics* g) override;
    void DrawOverlay(Sexy::Graphics* g) override;

    void MouseMove(int x, int y) override;
    void MouseDown(int x, int y, int btn) override;
    void KeyDown(int keyCode) override;
    void ButtonDepress(int id) override;

    void RebuildActionButtons();
    void UpdateTabPositions();
    void UpdateLeftPanelInfo();

private:
    int HitTestPlot(int x, int y) const;
    void UpdateModalButtons();
    void ClearActionButtons();
    ActionSlotBtn& AddActionBtn(int id, const std::u16string& label, const std::u16string& sub,
                                const std::u16string& hint, Sexy::Image* bgNorm, Sexy::Image* bgOver,
                                Sexy::Image* bgDown, Sexy::Image* icon, int iconCel, int x, int y,
                                bool locked = false);
};

} // namespace Game
