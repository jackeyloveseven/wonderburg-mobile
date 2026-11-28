#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace Sexy {

class AssetIndex {
public:
    static bool Load(const std::string& indexPath = "asset_index.txt");
    static std::string Resolve(const std::string& path);
    static void SetBaseDir(const std::string& dir);
    static const std::string& GetBaseDir();
};

bool ReadAssetBytes(const std::string& logicalPath, std::vector<uint8_t>& outBytes);
bool ReadAssetText(const std::string& logicalPath, std::string& outText);

} // namespace Sexy
