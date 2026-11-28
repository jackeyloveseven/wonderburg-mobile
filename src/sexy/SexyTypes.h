#pragma once
#include <cstdint>
#include <cmath>
#include <string>

namespace Sexy {

struct Point {
    int x = 0;
    int y = 0;
    Point() = default;
    Point(int x_, int y_) : x(x_), y(y_) {}
    Point operator+(const Point& o) const { return {x + o.x, y + o.y}; }
    Point operator-(const Point& o) const { return {x - o.x, y - o.y}; }
};

struct FPoint {
    double x = 0.0;
    double y = 0.0;
    FPoint() = default;
    FPoint(double x_, double y_) : x(x_), y(y_) {}
};

struct Rect {
    int mX = 0;
    int mY = 0;
    int mWidth = 0;
    int mHeight = 0;
    Rect() = default;
    Rect(int x, int y, int w, int h) : mX(x), mY(y), mWidth(w), mHeight(h) {}

    bool Contains(int x, int y) const {
        return x >= mX && x < mX + mWidth && y >= mY && y < mY + mHeight;
    }
    Rect Intersection(const Rect& o) const {
        int x1 = mX > o.mX ? mX : o.mX;
        int y1 = mY > o.mY ? mY : o.mY;
        int x2 = (mX + mWidth) < (o.mX + o.mWidth) ? (mX + mWidth) : (o.mX + o.mWidth);
        int y2 = (mY + mHeight) < (o.mY + o.mHeight) ? (mY + mHeight) : (o.mY + o.mHeight);
        if (x2 <= x1 || y2 <= y1) return {0, 0, 0, 0};
        return {x1, y1, x2 - x1, y2 - y1};
    }
};

struct FRect {
    double mX = 0.0;
    double mY = 0.0;
    double mWidth = 0.0;
    double mHeight = 0.0;
};

struct Color {
    int mRed = 255;
    int mGreen = 255;
    int mBlue = 255;
    int mAlpha = 255;

    static const Color White;
    static const Color Black;

    Color() = default;
    Color(int r, int g, int b, int a = 255) : mRed(r), mGreen(g), mBlue(b), mAlpha(a) {}
    explicit Color(uint32_t argb) {
        mAlpha = (argb >> 24) & 0xFF;
        mRed   = (argb >> 16) & 0xFF;
        mGreen = (argb >> 8)  & 0xFF;
        mBlue  = (argb)       & 0xFF;
    }
    static int Clamp(int v) { return v < 0 ? 0 : (v > 255 ? 255 : v); }
};

inline const Color Color::White{255, 255, 255, 255};
inline const Color Color::Black{0, 0, 0, 255};

// 2D 3x3 Affine Transform matching PopCap SexyMatrix3 / Transform
struct SexyMatrix3 {
    float m[3][3] = {
        {1.0f, 0.0f, 0.0f},
        {0.0f, 1.0f, 0.0f},
        {0.0f, 0.0f, 1.0f}
    };
    void LoadIdentity() {
        m[0][0] = 1; m[0][1] = 0; m[0][2] = 0;
        m[1][0] = 0; m[1][1] = 1; m[1][2] = 0;
        m[2][0] = 0; m[2][1] = 0; m[2][2] = 1;
    }
    SexyMatrix3 operator*(const SexyMatrix3& o) const {
        SexyMatrix3 r;
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j)
                r.m[i][j] = m[i][0]*o.m[0][j] + m[i][1]*o.m[1][j] + m[i][2]*o.m[2][j];
        return r;
    }
};

struct Transform {
    SexyMatrix3 mMatrix;
    bool mNeedCalcMatrix = true;
    bool mComplex = false;
    bool mHaveRot = false;
    bool mHaveScale = false;
    float mTransX1 = 0.0f, mTransY1 = 0.0f;
    float mTransX2 = 0.0f, mTransY2 = 0.0f;
    float mScaleX = 1.0f, mScaleY = 1.0f;
    float mRot = 0.0f; // radians

    void Reset() {
        mNeedCalcMatrix = true;
        mComplex = false;
        mHaveRot = false;
        mHaveScale = false;
        mTransX1 = mTransY1 = 0.0f;
        mTransX2 = mTransY2 = 0.0f;
        mScaleX = mScaleY = 1.0f;
        mRot = 0.0f;
        mMatrix.LoadIdentity();
    }
    void Translate(float tx, float ty) {
        if (!mComplex) {
            mTransX2 += tx;
            mTransY2 += ty;
        } else {
            SexyMatrix3 t;
            t.m[0][2] = tx;
            t.m[1][2] = ty;
            mMatrix = t * mMatrix;
        }
    }
    void Scale(float sx, float sy) {
        if (!mComplex && !mHaveRot) {
            mScaleX *= sx;
            mScaleY *= sy;
            mTransX2 *= sx;
            mTransY2 *= sy;
            mHaveScale = true;
        } else {
            MakeComplex();
            SexyMatrix3 s;
            s.m[0][0] = sx;
            s.m[1][1] = sy;
            mMatrix = s * mMatrix;
        }
    }
    void RotateRad(float rot) {
        if (!mComplex && !mHaveScale) {
            mRot += rot;
            float s = std::sin(rot);
            float c = std::cos(rot);
            float nx = mTransX2 * c - mTransY2 * s;
            float ny = mTransX2 * s + mTransY2 * c;
            mTransX2 = nx;
            mTransY2 = ny;
            mHaveRot = true;
        } else {
            MakeComplex();
            SexyMatrix3 r;
            float s = std::sin(rot);
            float c = std::cos(rot);
            r.m[0][0] = c;  r.m[0][1] = -s;
            r.m[1][0] = s;  r.m[1][1] = c;
            mMatrix = r * mMatrix;
        }
    }
    void MakeComplex() {
        if (mComplex) return;
        CalcMatrix();
        mComplex = true;
    }
    void CalcMatrix() {
        if (!mNeedCalcMatrix || mComplex) return;
        mMatrix.LoadIdentity();
        if (mTransX1 != 0.0f || mTransY1 != 0.0f) {
            SexyMatrix3 t;
            t.m[0][2] = mTransX1;
            t.m[1][2] = mTransY1;
            mMatrix = t * mMatrix;
        }
        if (mHaveScale) {
            SexyMatrix3 s;
            s.m[0][0] = mScaleX;
            s.m[1][1] = mScaleY;
            mMatrix = s * mMatrix;
        }
        if (mHaveRot) {
            SexyMatrix3 r;
            float s = std::sin(mRot);
            float c = std::cos(mRot);
            r.m[0][0] = c; r.m[0][1] = -s;
            r.m[1][0] = s; r.m[1][1] = c;
            mMatrix = r * mMatrix;
        }
        if (mTransX2 != 0.0f || mTransY2 != 0.0f) {
            SexyMatrix3 t;
            t.m[0][2] = mTransX2;
            t.m[1][2] = mTransY2;
            mMatrix = t * mMatrix;
        }
        mNeedCalcMatrix = false;
    }
    void TransformPoint(float x, float y, float& ox, float& oy) {
        CalcMatrix();
        ox = mMatrix.m[0][0]*x + mMatrix.m[0][1]*y + mMatrix.m[0][2];
        oy = mMatrix.m[1][0]*x + mMatrix.m[1][1]*y + mMatrix.m[1][2];
    }
};

std::u16string Utf8ToU16(const std::string& s);
std::string U16ToUtf8(const std::u16string& s);

} // namespace Sexy
