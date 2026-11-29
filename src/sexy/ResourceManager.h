#pragma once
#include "Image.h"
#include "ImageFont.h"
#include "SoundManager.h"
#include <SDL.h>
#include <string>
#include <unordered_map>
#include <vector>

namespace Sexy {

struct ResourceEntry {
    enum Type { IMG, FONT, SOUND } type = IMG;
    std::string id;
    std::string path;
    int cols = 1;
    int rows = 1;
};

class ResourceManager {
public:
    SDL_Renderer* mRenderer = nullptr;
    SoundManager* mSoundMgr = nullptr;

    std::unordered_map<std::string, std::vector<ResourceEntry>> mGroups;
    std::unordered_map<std::string, Image*> mImages;
    std::unordered_map<std::string, ImageFont*> mFonts;
    std::unordered_map<std::string, int> mSounds;

    ~ResourceManager();
    void Clear();

    bool ParseResourcesFile(const std::string& xmlPath);
    bool LoadGroup(const std::string& groupName, int* outLoaded = nullptr, std::vector<std::string>* outMissing = nullptr);
    Image* LoadImageDirect(const std::string& id, const std::string& path, int cols = 1, int rows = 1);
    ImageFont* LoadFontDirect(const std::string& id, const std::string& path);

    Image* GetImage(const std::string& id) const;
    ImageFont* GetFont(const std::string& id) const;
    int GetSound(const std::string& id) const;
};

} // namespace Sexy
