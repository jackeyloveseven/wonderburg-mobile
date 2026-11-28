#include "ImageFont.h"
#include "FileIO.h"
#include "Graphics.h"
#include <cctype>
#include <cstdlib>
#include <vector>

namespace Sexy {

ImageFont::~ImageFont() {
    if (mOwnsImage && mImage) {
        delete mImage;
        mImage = nullptr;
    }
}

namespace {

struct Val {
    enum Kind { NONE, INT, STR, LIST } kind = NONE;
    int intVal = 0;
    std::u16string strVal;
    std::vector<Val> listVal;
};

class FontParser {
public:
    std::u16string src;
    size_t pos = 0;
    std::unordered_map<std::string, Val> defines;

    void SkipWS() {
        while (pos < src.size()) {
            char16_t c = src[pos];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == 0xFEFF) {
                ++pos;
            } else if (c == '/' && pos + 1 < src.size() && src[pos + 1] == '/') {
                while (pos < src.size() && src[pos] != '\n') ++pos;
            } else {
                break;
            }
        }
    }

    std::string ReadIdent() {
        SkipWS();
        std::string id;
        while (pos < src.size()) {
            char16_t c = src[pos];
            if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                (c >= '0' && c <= '9') || c == '_') {
                id.push_back(static_cast<char>(c));
                ++pos;
            } else {
                break;
            }
        }
        return id;
    }

    Val ReadVal() {
        SkipWS();
        if (pos >= src.size()) return {};
        char16_t c = src[pos];
        if (c == '(') {
            ++pos;
            Val v;
            v.kind = Val::LIST;
            while (pos < src.size()) {
                SkipWS();
                if (pos >= src.size()) break;
                if (src[pos] == ')') {
                    ++pos;
                    break;
                }
                if (src[pos] == ',') {
                    ++pos;
                    continue;
                }
                v.listVal.push_back(ReadVal());
            }
            return v;
        }
        if (c == '\'' || c == '"') {
            char16_t quote = c;
            ++pos;
            Val v;
            v.kind = Val::STR;
            while (pos < src.size() && src[pos] != quote) {
                if (src[pos] == '\\' && pos + 1 < src.size()) {
                    ++pos;
                    char16_t esc = src[pos++];
                    if (esc == 'n') v.strVal.push_back('\n');
                    else if (esc == 'r') v.strVal.push_back('\r');
                    else if (esc == 't') v.strVal.push_back('\t');
                    else v.strVal.push_back(esc);
                } else {
                    v.strVal.push_back(src[pos++]);
                }
            }
            if (pos < src.size() && src[pos] == quote) ++pos;
            return v;
        }
        if (c == '-' || (c >= '0' && c <= '9')) {
            std::string num;
            if (c == '-') { num.push_back('-'); ++pos; }
            while (pos < src.size() && src[pos] >= '0' && src[pos] <= '9') {
                num.push_back(static_cast<char>(src[pos++]));
            }
            Val v;
            v.kind = Val::INT;
            v.intVal = std::atoi(num.c_str());
            return v;
        }
        std::string id = ReadIdent();
        auto it = defines.find(id);
        if (it != defines.end()) return it->second;
        Val v;
        v.kind = Val::STR;
        v.strVal = Utf8ToU16(id);
        return v;
    }

    void SkipToSemicolon() {
        while (pos < src.size() && src[pos] != ';') ++pos;
        if (pos < src.size() && src[pos] == ';') ++pos;
    }
};

} // namespace

bool ImageFont::LoadFromAsset(SDL_Renderer* renderer, const std::string& logicalPath) {
    std::vector<uint8_t> bytes;
    if (!ReadAssetBytes(logicalPath, bytes) || bytes.size() < 4) {
        return false;
    }

    FontParser p;
    size_t start = 0;
    if (bytes[0] == 0xFF && bytes[1] == 0xFE) {
        start = 2;
        p.src.reserve((bytes.size() - 2) / 2);
        for (size_t i = start; i + 1 < bytes.size(); i += 2) {
            char16_t ch = static_cast<char16_t>(bytes[i] | (bytes[i + 1] << 8));
            p.src.push_back(ch);
        }
    } else {
        // Check if UTF-16LE without BOM (every odd byte is 0 in ASCII header)
        if (bytes[1] == 0 && bytes[3] == 0) {
            p.src.reserve(bytes.size() / 2);
            for (size_t i = 0; i + 1 < bytes.size(); i += 2) {
                char16_t ch = static_cast<char16_t>(bytes[i] | (bytes[i + 1] << 8));
                p.src.push_back(ch);
            }
        } else {
            p.src = Utf8ToU16(std::string(bytes.begin(), bytes.end()));
        }
    }

    std::string dir;
    size_t slash = logicalPath.find_last_of("/\\");
    if (slash != std::string::npos) dir = logicalPath.substr(0, slash + 1);

    int maxGlyphH = 0;
    while (p.pos < p.src.size()) {
        p.SkipWS();
        if (p.pos >= p.src.size()) break;
        if (p.src[p.pos] == ';') { ++p.pos; continue; }

        std::string cmd = p.ReadIdent();
        if (cmd.empty()) {
            ++p.pos;
            continue;
        }

        if (cmd == "Define") {
            std::string name = p.ReadIdent();
            Val v = p.ReadVal();
            p.defines[name] = std::move(v);
            p.SkipWS();
            if (p.pos < p.src.size() && p.src[p.pos] == ';') ++p.pos;
        } else if (cmd == "LayerSetImage") {
            p.ReadIdent(); // layer name
            Val v = p.ReadVal();
            std::string imgName = U16ToUtf8(v.strVal);
            std::string imgPath = dir + imgName;
            if (!mImage) {
                mImage = new Image();
                mOwnsImage = true;
            }
            if (!mImage->LoadFromAsset(renderer, imgPath)) {
                mImage->LoadFromAsset(renderer, "Fonts/" + imgName);
            }
            p.SkipToSemicolon();
        } else if (cmd == "LayerSetAscent") {
            p.ReadIdent();
            Val v = p.ReadVal();
            mAscent = v.intVal;
            p.SkipToSemicolon();
        } else if (cmd == "LayerSetAscentPadding") {
            p.ReadIdent();
            Val v = p.ReadVal();
            mAscentPadding = v.intVal;
            p.SkipToSemicolon();
        } else if (cmd == "LayerSetLineSpacingOffset") {
            p.ReadIdent();
            Val v = p.ReadVal();
            mLineSpacingOffset = v.intVal;
            p.SkipToSemicolon();
        } else if (cmd == "LayerSetPointSize" || cmd == "SetDefaultPointSize") {
            if (cmd == "LayerSetPointSize") p.ReadIdent();
            Val v = p.ReadVal();
            mPointSize = v.intVal;
            p.SkipToSemicolon();
        } else if (cmd == "LayerSetCharWidths") {
            p.ReadIdent();
            Val chars = p.ReadVal();
            Val widths = p.ReadVal();
            size_t n = std::min(chars.listVal.size(), widths.listVal.size());
            for (size_t i = 0; i < n; ++i) {
                if (!chars.listVal[i].strVal.empty()) {
                    char16_t ch = chars.listVal[i].strVal[0];
                    mGlyphs[ch].mWidth = widths.listVal[i].intVal;
                }
            }
            p.SkipToSemicolon();
        } else if (cmd == "LayerSetImageMap") {
            p.ReadIdent();
            Val chars = p.ReadVal();
            Val rects = p.ReadVal();
            size_t n = std::min(chars.listVal.size(), rects.listVal.size());
            for (size_t i = 0; i < n; ++i) {
                if (!chars.listVal[i].strVal.empty() && rects.listVal[i].listVal.size() >= 4) {
                    char16_t ch = chars.listVal[i].strVal[0];
                    const auto& r = rects.listVal[i].listVal;
                    FontGlyph& g = mGlyphs[ch];
                    g.mImageRect = Rect(r[0].intVal, r[1].intVal, r[2].intVal, r[3].intVal);
                    g.mHasRect = true;
                    if (g.mImageRect.mHeight > maxGlyphH) maxGlyphH = g.mImageRect.mHeight;
                }
            }
            p.SkipToSemicolon();
        } else if (cmd == "LayerSetCharOffsets") {
            p.ReadIdent();
            Val chars = p.ReadVal();
            Val offsets = p.ReadVal();
            size_t n = std::min(chars.listVal.size(), offsets.listVal.size());
            for (size_t i = 0; i < n; ++i) {
                if (!chars.listVal[i].strVal.empty() && offsets.listVal[i].listVal.size() >= 2) {
                    char16_t ch = chars.listVal[i].strVal[0];
                    const auto& o = offsets.listVal[i].listVal;
                    mGlyphs[ch].mOffsetX = o[0].intVal;
                    mGlyphs[ch].mOffsetY = o[1].intVal;
                }
            }
            p.SkipToSemicolon();
        } else {
            p.SkipToSemicolon();
        }
    }

    if (mHeight <= 0 || maxGlyphH > 0) {
        mHeight = std::max(mAscent + 4, maxGlyphH);
    }
    return mImage != nullptr && !mGlyphs.empty();
}

int ImageFont::CharWidth(char16_t c) const {
    auto it = mGlyphs.find(c);
    if (it != mGlyphs.end()) return it->second.mWidth;
    auto sp = mGlyphs.find(u' ');
    if (sp != mGlyphs.end()) return sp->second.mWidth;
    return mPointSize / 2;
}

int ImageFont::StringWidth(const std::u16string& s) const {
    int w = 0;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == u'^' && i + 1 < s.size()) {
            if (s[i + 1] == u'^') {
                w += CharWidth(u'^');
                ++i;
                continue;
            }
            if (i + 7 < s.size() && s[i + 7] == u'^') {
                i += 7;
                continue;
            }
        }
        w += CharWidth(s[i]);
    }
    return w;
}

void ImageFont::DrawString(Graphics* g, const std::u16string& s, int x, int y, const Color& color,
                           int offset, int length) {
    if (!g || !mImage || !mImage->mTexture) return;
    if (offset < 0) offset = 0;
    int end = (length < 0) ? static_cast<int>(s.size()) : std::min<int>(static_cast<int>(s.size()), offset + length);
    if (offset >= end) return;

    g->PushState();
    g->SetColorizeImages(true);
    Color curColor = color;
    g->SetColor(curColor);

    int cx = x;
    for (int i = offset; i < end; ++i) {
        char16_t c = s[i];
        if (c == u'^' && i + 1 < end) {
            if (s[i + 1] == u'^') {
                ++i;
            } else if (i + 7 < end && s[i + 7] == u'^') {
                // ^RRGGBB^
                uint32_t rgb = 0;
                bool ok = true;
                for (int k = 1; k <= 6; ++k) {
                    char16_t h = s[i + k];
                    uint32_t v = 0;
                    if (h >= '0' && h <= '9') v = h - '0';
                    else if (h >= 'a' && h <= 'f') v = 10 + (h - 'a');
                    else if (h >= 'A' && h <= 'F') v = 10 + (h - 'A');
                    else { ok = false; break; }
                    rgb = (rgb << 4) | v;
                }
                if (ok) {
                    curColor = Color((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF, color.mAlpha);
                    g->SetColor(curColor);
                    i += 7;
                    continue;
                }
            }
        }

        auto it = mGlyphs.find(c);
        if (it != mGlyphs.end()) {
            const FontGlyph& gl = it->second;
            if (gl.mHasRect && gl.mImageRect.mWidth > 0 && gl.mImageRect.mHeight > 0) {
                g->DrawImage(mImage, cx + gl.mOffsetX, y - mAscent + gl.mOffsetY, gl.mImageRect);
            }
            cx += gl.mWidth;
        } else {
            cx += CharWidth(c);
        }
    }

    g->PopState();
}

} // namespace Sexy
