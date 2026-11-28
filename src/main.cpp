#include "game/WonderburgApp.h"
#include <SDL.h>

int main(int argc, char* argv[]) {
    Game::WonderburgApp app;
    app.ParseArgs(argc, argv);
    if (!app.Init()) {
        return 1;
    }
    return app.Run();
}
