#include "FileIO.h"
#include "SexyTypes.h"
#include <SDL.h>
#include <algorithm>
#include <cctype>
#include <unordered_map>

namespace Sexy {

static std::unordered_map<std::string, std::string> g_assetMap;
static std::string g_baseDir;

static std::string NormalizeKey(const std::string& p) {
    std::string k;
    k.reserve(p.size());
    for (char c : p) {
        if (c == '\\') c = '/';
        k.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    while (k.size() >= 2 && k[0] == '.' && k[1] == '/') {
        k.erase(0, 2);
    }
    while (!k.empty() && k[0] == '/') {
        k.erase(0, 1);
    }
    return k;
}

void AssetIndex::SetBaseDir(const std::string& dir) {
    g_baseDir = dir;
    if (!g_baseDir.empty() && g_baseDir.back() != '/' && g_baseDir.back() != '\\') {
        g_baseDir.push_back('/');
    }
}

const std::string& AssetIndex::GetBaseDir() {
    return g_baseDir;
}

static bool ReadRawSDL(const std::string& path, std::vector<uint8_t>& out) {
    std::string full = g_baseDir.empty() ? path : (g_baseDir + path);
    SDL_RWops* rw = SDL_RWFromFile(full.c_str(), "rb");
    if (!rw && !g_baseDir.empty()) {
        rw = SDL_RWFromFile(path.c_str(), "rb");
    }
    if (!rw) return false;
    Sint64 sz = SDL_RWsize(rw);
    if (sz < 0) {
        // Fallback chunked read
        out.clear();
        uint8_t buf[4096];
        size_t n;
        while ((n = SDL_RWread(rw, buf, 1, sizeof(buf))) > 0) {
            out.insert(out.end(), buf, buf + n);
        }
        SDL_RWclose(rw);
        return true;
    }
    out.resize(static_cast<size_t>(sz));
    size_t total = 0;
    while (total < out.size()) {
        size_t n = SDL_RWread(rw, out.data() + total, 1, out.size() - total);
        if (n == 0) break;
        total += n;
    }
    SDL_RWclose(rw);
    out.resize(total);
    return true;
}

bool AssetIndex::Load(const std::string& indexPath) {
    g_assetMap.clear();
    std::vector<uint8_t> bytes;
    if (!ReadRawSDL(indexPath, bytes)) {
        return false;
    }
    std::string text(bytes.begin(), bytes.end());
    size_t pos = 0;
    while (pos < text.size()) {
        size_t nl = text.find('\n', pos);
        if (nl == std::string::npos) nl = text.size();
        std::string line = text.substr(pos, nl - pos);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t tab = line.find('\t');
        if (tab != std::string::npos) {
            std::string key = line.substr(0, tab);
            std::string val = line.substr(tab + 1);
            g_assetMap[key] = val;
        }
        pos = nl + 1;
    }
    return !g_assetMap.empty();
}

std::string AssetIndex::Resolve(const std::string& path) {
    std::string key = NormalizeKey(path);
    auto it = g_assetMap.find(key);
    if (it != g_assetMap.end()) return it->second;
    return path;
}

bool ReadAssetBytes(const std::string& logicalPath, std::vector<uint8_t>& outBytes) {
    std::string resolved = AssetIndex::Resolve(logicalPath);
    if (ReadRawSDL(resolved, outBytes)) return true;
    if (resolved != logicalPath) {
        return ReadRawSDL(logicalPath, outBytes);
    }
    return false;
}

bool ReadAssetText(const std::string& logicalPath, std::string& outText) {
    std::vector<uint8_t> bytes;
    if (!ReadAssetBytes(logicalPath, bytes)) return false;
    outText.assign(bytes.begin(), bytes.end());
    return true;
}

std::u16string Utf8ToU16(const std::string& s) {
    std::u16string out;
    out.reserve(s.size());
    size_t i = 0;
    while (i < s.size()) {
        uint8_t c = static_cast<uint8_t>(s[i]);
        uint32_t cp = 0;
        if (c < 0x80) {
            cp = c;
            i += 1;
        } else if ((c & 0xE0) == 0xC0 && i + 1 < s.size()) {
            cp = ((c & 0x1F) << 6) | (static_cast<uint8_t>(s[i + 1]) & 0x3F);
            i += 2;
        } else if ((c & 0xF0) == 0xE0 && i + 2 < s.size()) {
            cp = ((c & 0x0F) << 12) | ((static_cast<uint8_t>(s[i + 1]) & 0x3F) << 6) | (static_cast<uint8_t>(s[i + 2]) & 0x3F);
            i += 3;
        } else if ((c & 0xF8) == 0xF0 && i + 3 < s.size()) {
            cp = ((c & 0x07) << 18) | ((static_cast<uint8_t>(s[i + 1]) & 0x3F) << 12) | ((static_cast<uint8_t>(s[i + 2]) & 0x3F) << 6) | (static_cast<uint8_t>(s[i + 3]) & 0x3F);
            i += 4;
        } else {
            cp = '?';
            i += 1;
        }
        if (cp <= 0xFFFF) {
            out.push_back(static_cast<char16_t>(cp));
        } else {
            cp -= 0x10000;
            out.push_back(static_cast<char16_t>(0xD800 + (cp >> 10)));
            out.push_back(static_cast<char16_t>(0xDC00 + (cp & 0x3FF)));
        }
    }
    return out;
}

std::string U16ToUtf8(const std::u16string& s) {
    std::string out;
    out.reserve(s.size() * 2);
    for (size_t i = 0; i < s.size(); ++i) {
        uint32_t cp = s[i];
        if (cp >= 0xD800 && cp <= 0xDBFF && i + 1 < s.size()) {
            uint32_t lo = s[i + 1];
            if (lo >= 0xDC00 && lo <= 0xDFFF) {
                cp = 0x10000 + (((cp - 0xD800) << 10) | (lo - 0xDC00));
                ++i;
            }
        }
        if (cp < 0x80) {
            out.push_back(static_cast<char>(cp));
        } else if (cp < 0x800) {
            out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp < 0x10000) {
            out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }
    return out;
}

} // namespace Sexy
