#include "ResourceManager.h"
#include "FileIO.h"
#include "pugixml.hpp"

namespace Sexy {

ResourceManager::~ResourceManager() {
    Clear();
}

void ResourceManager::Clear() {
    for (auto& kv : mImages) delete kv.second;
    for (auto& kv : mFonts) delete kv.second;
    mImages.clear();
    mFonts.clear();
    mSounds.clear();
}

bool ResourceManager::ParseResourcesFile(const std::string& xmlPath) {
    std::string xmlText;
    if (!ReadAssetText(xmlPath, xmlText)) return false;

    pugi::xml_document doc;
    if (!doc.load_string(xmlText.c_str())) return false;

    mGroups.clear();
    pugi::xml_node root = doc.child("ResourceManifest");
    for (pugi::xml_node resNode : root.children("Resources")) {
        std::string groupId = resNode.attribute("id").as_string();
        std::string defaultPath;
        std::string idPrefix;
        auto& vec = mGroups[groupId];

        for (pugi::xml_node ch : resNode.children()) {
            std::string tag = ch.name();
            if (tag == "SetDefaults") {
                if (ch.attribute("path")) defaultPath = ch.attribute("path").as_string();
                if (ch.attribute("idprefix")) idPrefix = ch.attribute("idprefix").as_string();
            } else if (tag == "Image" || tag == "Font" || tag == "Sound") {
                ResourceEntry e;
                if (tag == "Image") e.type = ResourceEntry::IMG;
                else if (tag == "Font") e.type = ResourceEntry::FONT;
                else e.type = ResourceEntry::SOUND;

                std::string rawId = ch.attribute("id").as_string();
                // Note: In Wonderburg's resources.xml, Sound id already starts with SOUND_ even when idprefix="IMAGE_"
                if (e.type == ResourceEntry::SOUND && rawId.rfind("SOUND_", 0) == 0) {
                    e.id = rawId;
                } else {
                    e.id = idPrefix + rawId;
                }

                std::string rel = ch.attribute("path").as_string();
                if (!defaultPath.empty()) {
                    e.path = defaultPath + "/" + rel;
                } else {
                    e.path = rel;
                }
                e.cols = ch.attribute("cols").as_int(1);
                e.rows = ch.attribute("rows").as_int(1);
                vec.push_back(std::move(e));
            }
        }
    }
    return !mGroups.empty();
}

bool ResourceManager::LoadGroup(const std::string& groupName, int* outLoaded, std::vector<std::string>* outMissing) {
    auto it = mGroups.find(groupName);
    if (it == mGroups.end()) return false;
    int loaded = 0;
    for (const auto& e : it->second) {
        if (e.type == ResourceEntry::IMG) {
            if (mImages.count(e.id)) { ++loaded; continue; }
            auto* img = new Image();
            if (img->LoadFromAsset(mRenderer, e.path, e.cols, e.rows)) {
                mImages[e.id] = img;
                ++loaded;
            } else {
                delete img;
                if (outMissing) outMissing->push_back(e.id + " -> " + e.path);
            }
        } else if (e.type == ResourceEntry::FONT) {
            if (mFonts.count(e.id)) { ++loaded; continue; }
            auto* fnt = new ImageFont();
            if (fnt->LoadFromAsset(mRenderer, e.path)) {
                mFonts[e.id] = fnt;
                ++loaded;
            } else {
                delete fnt;
                if (outMissing) outMissing->push_back(e.id + " -> " + e.path);
            }
        } else if (e.type == ResourceEntry::SOUND) {
            if (mSounds.count(e.id)) { ++loaded; continue; }
            int sid = mSoundMgr ? mSoundMgr->LoadSound(e.id, e.path) : 1;
            if (sid >= 0) {
                mSounds[e.id] = sid;
                ++loaded;
            } else {
                if (outMissing) outMissing->push_back(e.id + " -> " + e.path);
            }
        }
    }
    if (outLoaded) *outLoaded = loaded;
    return outMissing ? outMissing->empty() : true;
}

Image* ResourceManager::LoadImageDirect(const std::string& id, const std::string& path, int cols, int rows) {
    auto it = mImages.find(id);
    if (it != mImages.end()) return it->second;
    auto* img = new Image();
    if (img->LoadFromAsset(mRenderer, path, cols, rows)) {
        mImages[id] = img;
        return img;
    }
    delete img;
    return nullptr;
}

ImageFont* ResourceManager::LoadFontDirect(const std::string& id, const std::string& path) {
    auto it = mFonts.find(id);
    if (it != mFonts.end()) return it->second;
    auto* fnt = new ImageFont();
    if (fnt->LoadFromAsset(mRenderer, path)) {
        mFonts[id] = fnt;
        return fnt;
    }
    delete fnt;
    return nullptr;
}

Image* ResourceManager::GetImage(const std::string& id) const {
    auto it = mImages.find(id);
    return it != mImages.end() ? it->second : nullptr;
}

ImageFont* ResourceManager::GetFont(const std::string& id) const {
    auto it = mFonts.find(id);
    return it != mFonts.end() ? it->second : nullptr;
}

int ResourceManager::GetSound(const std::string& id) const {
    auto it = mSounds.find(id);
    return it != mSounds.end() ? it->second : -1;
}

} // namespace Sexy
