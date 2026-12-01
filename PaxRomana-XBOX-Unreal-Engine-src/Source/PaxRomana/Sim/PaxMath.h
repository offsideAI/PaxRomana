// Vectors, matrices and colours for the game core. The core is plain C++ with no Unreal types in it, so that it
// can be compiled and tested without the engine. Conventions are those of the C# edition it was ported from:
// right-handed, +Y up, metres, radians, row vectors (a point is transformed as p * M, so A * B applies A first).
// The Unreal layer converts at the boundary (see PaxConvert.h).
#pragma once
#include <cmath>
#include <cstdint>

namespace pax
{
    struct Vector2
    {
        float X = 0, Y = 0;
        Vector2() {}
        Vector2(float x, float y) : X(x), Y(y) {}
        static Vector2 Zero() { return Vector2(0, 0); }
        float Length() const { return (float)std::sqrt((double)(X * X + Y * Y)); }
        static Vector2 Normalize(Vector2 v) { float l = v.Length(); return l > 0 ? Vector2(v.X / l, v.Y / l) : v; }
    };
    inline Vector2 operator+(Vector2 a, Vector2 b) { return Vector2(a.X + b.X, a.Y + b.Y); }
    inline Vector2 operator-(Vector2 a, Vector2 b) { return Vector2(a.X - b.X, a.Y - b.Y); }
    inline Vector2 operator*(Vector2 a, float s) { return Vector2(a.X * s, a.Y * s); }

    struct Matrix;
    struct Quaternion;

    struct Vector3
    {
        float X = 0, Y = 0, Z = 0;
        Vector3() {}
        Vector3(float x, float y, float z) : X(x), Y(y), Z(z) {}
        explicit Vector3(float v) : X(v), Y(v), Z(v) {}

        static Vector3 Zero() { return Vector3(0, 0, 0); }
        static Vector3 One() { return Vector3(1, 1, 1); }
        static Vector3 Up() { return Vector3(0, 1, 0); }
        static Vector3 UnitX() { return Vector3(1, 0, 0); }
        static Vector3 Right() { return Vector3(1, 0, 0); }
        static Vector3 Forward() { return Vector3(0, 0, -1); }
        static Vector3 Backward() { return Vector3(0, 0, 1); }

        float LengthSquared() const { return X * X + Y * Y + Z * Z; }
        float Length() const { return (float)std::sqrt((double)(X * X + Y * Y + Z * Z)); }
        void Normalize() { float l = Length(); if (l > 0) { X /= l; Y /= l; Z /= l; } }

        Vector3& operator+=(Vector3 b) { X += b.X; Y += b.Y; Z += b.Z; return *this; }
        Vector3& operator-=(Vector3 b) { X -= b.X; Y -= b.Y; Z -= b.Z; return *this; }
        Vector3& operator*=(float s) { X *= s; Y *= s; Z *= s; return *this; }
        Vector3& operator/=(float s) { X /= s; Y /= s; Z /= s; return *this; }

        static Vector3 Normalize(Vector3 v) { v.Normalize(); return v; }
        static float Dot(Vector3 a, Vector3 b) { return a.X * b.X + a.Y * b.Y + a.Z * b.Z; }
        static Vector3 Cross(Vector3 a, Vector3 b) { return Vector3(a.Y * b.Z - a.Z * b.Y, a.Z * b.X - a.X * b.Z, a.X * b.Y - a.Y * b.X); }
        static float Distance(Vector3 a, Vector3 b) { return Vector3(a.X - b.X, a.Y - b.Y, a.Z - b.Z).Length(); }
        static Vector3 Lerp(Vector3 a, Vector3 b, float t) { return Vector3(a.X + (b.X - a.X) * t, a.Y + (b.Y - a.Y) * t, a.Z + (b.Z - a.Z) * t); }
        static Vector3 Min(Vector3 a, Vector3 b) { return Vector3(a.X < b.X ? a.X : b.X, a.Y < b.Y ? a.Y : b.Y, a.Z < b.Z ? a.Z : b.Z); }
        static Vector3 Max(Vector3 a, Vector3 b) { return Vector3(a.X > b.X ? a.X : b.X, a.Y > b.Y ? a.Y : b.Y, a.Z > b.Z ? a.Z : b.Z); }
        static Vector3 Transform(Vector3 p, const Matrix& m);            // as a point
        static Vector3 TransformNormal(Vector3 n, const Matrix& m);      // as a direction (no translation)
    };
    inline Vector3 operator+(Vector3 a, Vector3 b) { return Vector3(a.X + b.X, a.Y + b.Y, a.Z + b.Z); }
    inline Vector3 operator-(Vector3 a, Vector3 b) { return Vector3(a.X - b.X, a.Y - b.Y, a.Z - b.Z); }
    inline Vector3 operator-(Vector3 a) { return Vector3(-a.X, -a.Y, -a.Z); }
    inline Vector3 operator*(Vector3 a, float s) { return Vector3(a.X * s, a.Y * s, a.Z * s); }
    inline Vector3 operator*(float s, Vector3 a) { return Vector3(a.X * s, a.Y * s, a.Z * s); }
    inline Vector3 operator*(Vector3 a, Vector3 b) { return Vector3(a.X * b.X, a.Y * b.Y, a.Z * b.Z); }
    inline Vector3 operator/(Vector3 a, float s) { return Vector3(a.X / s, a.Y / s, a.Z / s); }
    inline bool operator==(Vector3 a, Vector3 b) { return a.X == b.X && a.Y == b.Y && a.Z == b.Z; }
    inline bool operator!=(Vector3 a, Vector3 b) { return !(a == b); }

    struct Quaternion
    {
        float X = 0, Y = 0, Z = 0, W = 1;
        Quaternion() {}
        Quaternion(float x, float y, float z, float w) : X(x), Y(y), Z(z), W(w) {}
        void Normalize()
        {
            float l = (float)std::sqrt((double)(X * X + Y * Y + Z * Z + W * W));
            if (l > 0) { X /= l; Y /= l; Z /= l; W /= l; }
        }
    };

    // 4 x 4, row-major, row vectors: the translation is in M41, M42, M43.
    struct Matrix
    {
        float M11 = 1, M12 = 0, M13 = 0, M14 = 0;
        float M21 = 0, M22 = 1, M23 = 0, M24 = 0;
        float M31 = 0, M32 = 0, M33 = 1, M34 = 0;
        float M41 = 0, M42 = 0, M43 = 0, M44 = 1;

        static Matrix Identity() { return Matrix(); }
        static Matrix CreateTranslation(float x, float y, float z) { Matrix m; m.M41 = x; m.M42 = y; m.M43 = z; return m; }
        static Matrix CreateTranslation(Vector3 p) { return CreateTranslation(p.X, p.Y, p.Z); }
        static Matrix CreateScale(float x, float y, float z) { Matrix m; m.M11 = x; m.M22 = y; m.M33 = z; return m; }
        static Matrix CreateScale(float s) { return CreateScale(s, s, s); }
        static Matrix CreateScale(Vector3 s) { return CreateScale(s.X, s.Y, s.Z); }
        static Matrix CreateRotationX(float a)
        {
            float c = (float)std::cos((double)a), s = (float)std::sin((double)a);
            Matrix m; m.M22 = c; m.M23 = s; m.M32 = -s; m.M33 = c; return m;
        }
        static Matrix CreateRotationY(float a)
        {
            float c = (float)std::cos((double)a), s = (float)std::sin((double)a);
            Matrix m; m.M11 = c; m.M13 = -s; m.M31 = s; m.M33 = c; return m;
        }
        static Matrix CreateRotationZ(float a)
        {
            float c = (float)std::cos((double)a), s = (float)std::sin((double)a);
            Matrix m; m.M11 = c; m.M12 = s; m.M21 = -s; m.M22 = c; return m;
        }
        static Matrix CreateFromAxisAngle(Vector3 axis, float angle)
        {
            float x = axis.X, y = axis.Y, z = axis.Z;
            float s = (float)std::sin((double)angle), c = (float)std::cos((double)angle);
            float xx = x * x, yy = y * y, zz = z * z, xy = x * y, xz = x * z, yz = y * z;
            Matrix m;
            m.M11 = xx + c * (1 - xx); m.M12 = xy - c * xy + s * z; m.M13 = xz - c * xz - s * y;
            m.M21 = xy - c * xy - s * z; m.M22 = yy + c * (1 - yy); m.M23 = yz - c * yz + s * x;
            m.M31 = xz - c * xz + s * y; m.M32 = yz - c * yz - s * x; m.M33 = zz + c * (1 - zz);
            return m;
        }
        static Matrix CreateFromQuaternion(Quaternion q)
        {
            float xx = q.X * q.X, yy = q.Y * q.Y, zz = q.Z * q.Z, xy = q.X * q.Y, zw = q.Z * q.W, zx = q.Z * q.X, yw = q.Y * q.W, yz = q.Y * q.Z, xw = q.X * q.W;
            Matrix m;
            m.M11 = 1 - 2 * (yy + zz); m.M12 = 2 * (xy + zw); m.M13 = 2 * (zx - yw);
            m.M21 = 2 * (xy - zw); m.M22 = 1 - 2 * (zz + xx); m.M23 = 2 * (yz + xw);
            m.M31 = 2 * (zx + yw); m.M32 = 2 * (yz - xw); m.M33 = 1 - 2 * (yy + xx);
            return m;
        }
        // An object at position, looking along forward, with the given up.
        static Matrix CreateWorld(Vector3 position, Vector3 forward, Vector3 up)
        {
            Vector3 z = Vector3::Normalize(forward), x = Vector3::Normalize(Vector3::Cross(forward, up)), y = Vector3::Normalize(Vector3::Cross(x, forward));
            Matrix m;
            m.M11 = x.X; m.M12 = x.Y; m.M13 = x.Z;
            m.M21 = y.X; m.M22 = y.Y; m.M23 = y.Z;
            m.M31 = -z.X; m.M32 = -z.Y; m.M33 = -z.Z;
            m.M41 = position.X; m.M42 = position.Y; m.M43 = position.Z;
            return m;
        }
        Vector3 Translation() const { return Vector3(M41, M42, M43); }
        Vector3 Forward() const { return Vector3(-M31, -M32, -M33); }
        Vector3 Right() const { return Vector3(M11, M12, M13); }
        Vector3 Up() const { return Vector3(M21, M22, M23); }

        // Inverse of a general 4 x 4 matrix (the identity if it has none).
        static Matrix Invert(const Matrix& a)
        {
            const float* m = &a.M11;
            float inv[16];
            inv[0] = m[5] * m[10] * m[15] - m[5] * m[11] * m[14] - m[9] * m[6] * m[15] + m[9] * m[7] * m[14] + m[13] * m[6] * m[11] - m[13] * m[7] * m[10];
            inv[4] = -m[4] * m[10] * m[15] + m[4] * m[11] * m[14] + m[8] * m[6] * m[15] - m[8] * m[7] * m[14] - m[12] * m[6] * m[11] + m[12] * m[7] * m[10];
            inv[8] = m[4] * m[9] * m[15] - m[4] * m[11] * m[13] - m[8] * m[5] * m[15] + m[8] * m[7] * m[13] + m[12] * m[5] * m[11] - m[12] * m[7] * m[9];
            inv[12] = -m[4] * m[9] * m[14] + m[4] * m[10] * m[13] + m[8] * m[5] * m[14] - m[8] * m[6] * m[13] - m[12] * m[5] * m[10] + m[12] * m[6] * m[9];
            inv[1] = -m[1] * m[10] * m[15] + m[1] * m[11] * m[14] + m[9] * m[2] * m[15] - m[9] * m[3] * m[14] - m[13] * m[2] * m[11] + m[13] * m[3] * m[10];
            inv[5] = m[0] * m[10] * m[15] - m[0] * m[11] * m[14] - m[8] * m[2] * m[15] + m[8] * m[3] * m[14] + m[12] * m[2] * m[11] - m[12] * m[3] * m[10];
            inv[9] = -m[0] * m[9] * m[15] + m[0] * m[11] * m[13] + m[8] * m[1] * m[15] - m[8] * m[3] * m[13] - m[12] * m[1] * m[11] + m[12] * m[3] * m[9];
            inv[13] = m[0] * m[9] * m[14] - m[0] * m[10] * m[13] - m[8] * m[1] * m[14] + m[8] * m[2] * m[13] + m[12] * m[1] * m[10] - m[12] * m[2] * m[9];
            inv[2] = m[1] * m[6] * m[15] - m[1] * m[7] * m[14] - m[5] * m[2] * m[15] + m[5] * m[3] * m[14] + m[13] * m[2] * m[7] - m[13] * m[3] * m[6];
            inv[6] = -m[0] * m[6] * m[15] + m[0] * m[7] * m[14] + m[4] * m[2] * m[15] - m[4] * m[3] * m[14] - m[12] * m[2] * m[7] + m[12] * m[3] * m[6];
            inv[10] = m[0] * m[5] * m[15] - m[0] * m[7] * m[13] - m[4] * m[1] * m[15] + m[4] * m[3] * m[13] + m[12] * m[1] * m[7] - m[12] * m[3] * m[5];
            inv[14] = -m[0] * m[5] * m[14] + m[0] * m[6] * m[13] + m[4] * m[1] * m[14] - m[4] * m[2] * m[13] - m[12] * m[1] * m[6] + m[12] * m[2] * m[5];
            inv[3] = -m[1] * m[6] * m[11] + m[1] * m[7] * m[10] + m[5] * m[2] * m[11] - m[5] * m[3] * m[10] - m[9] * m[2] * m[7] + m[9] * m[3] * m[6];
            inv[7] = m[0] * m[6] * m[11] - m[0] * m[7] * m[10] - m[4] * m[2] * m[11] + m[4] * m[3] * m[10] + m[8] * m[2] * m[7] - m[8] * m[3] * m[6];
            inv[11] = -m[0] * m[5] * m[11] + m[0] * m[7] * m[9] + m[4] * m[1] * m[11] - m[4] * m[3] * m[9] - m[8] * m[1] * m[7] + m[8] * m[3] * m[5];
            inv[15] = m[0] * m[5] * m[10] - m[0] * m[6] * m[9] - m[4] * m[1] * m[10] + m[4] * m[2] * m[9] + m[8] * m[1] * m[6] - m[8] * m[2] * m[5];
            float det = m[0] * inv[0] + m[1] * inv[4] + m[2] * inv[8] + m[3] * inv[12];
            Matrix r;
            if (det == 0) return r;
            float k = 1 / det;
            float* o = &r.M11;
            for (int i = 0; i < 16; i++) o[i] = inv[i] * k;
            return r;
        }
    };

    inline Matrix operator*(const Matrix& a, const Matrix& b)
    {
        Matrix r;
        r.M11 = a.M11 * b.M11 + a.M12 * b.M21 + a.M13 * b.M31 + a.M14 * b.M41;
        r.M12 = a.M11 * b.M12 + a.M12 * b.M22 + a.M13 * b.M32 + a.M14 * b.M42;
        r.M13 = a.M11 * b.M13 + a.M12 * b.M23 + a.M13 * b.M33 + a.M14 * b.M43;
        r.M14 = a.M11 * b.M14 + a.M12 * b.M24 + a.M13 * b.M34 + a.M14 * b.M44;
        r.M21 = a.M21 * b.M11 + a.M22 * b.M21 + a.M23 * b.M31 + a.M24 * b.M41;
        r.M22 = a.M21 * b.M12 + a.M22 * b.M22 + a.M23 * b.M32 + a.M24 * b.M42;
        r.M23 = a.M21 * b.M13 + a.M22 * b.M23 + a.M23 * b.M33 + a.M24 * b.M43;
        r.M24 = a.M21 * b.M14 + a.M22 * b.M24 + a.M23 * b.M34 + a.M24 * b.M44;
        r.M31 = a.M31 * b.M11 + a.M32 * b.M21 + a.M33 * b.M31 + a.M34 * b.M41;
        r.M32 = a.M31 * b.M12 + a.M32 * b.M22 + a.M33 * b.M32 + a.M34 * b.M42;
        r.M33 = a.M31 * b.M13 + a.M32 * b.M23 + a.M33 * b.M33 + a.M34 * b.M43;
        r.M34 = a.M31 * b.M14 + a.M32 * b.M24 + a.M33 * b.M34 + a.M34 * b.M44;
        r.M41 = a.M41 * b.M11 + a.M42 * b.M21 + a.M43 * b.M31 + a.M44 * b.M41;
        r.M42 = a.M41 * b.M12 + a.M42 * b.M22 + a.M43 * b.M32 + a.M44 * b.M42;
        r.M43 = a.M41 * b.M13 + a.M42 * b.M23 + a.M43 * b.M33 + a.M44 * b.M43;
        r.M44 = a.M41 * b.M14 + a.M42 * b.M24 + a.M43 * b.M34 + a.M44 * b.M44;
        return r;
    }

    inline Vector3 Vector3::Transform(Vector3 p, const Matrix& m)
    {
        return Vector3(p.X * m.M11 + p.Y * m.M21 + p.Z * m.M31 + m.M41, p.X * m.M12 + p.Y * m.M22 + p.Z * m.M32 + m.M42, p.X * m.M13 + p.Y * m.M23 + p.Z * m.M33 + m.M43);
    }
    inline Vector3 Vector3::TransformNormal(Vector3 n, const Matrix& m)
    {
        return Vector3(n.X * m.M11 + n.Y * m.M21 + n.Z * m.M31, n.X * m.M12 + n.Y * m.M22 + n.Z * m.M32, n.X * m.M13 + n.Y * m.M23 + n.Z * m.M33);
    }

    // 8 bits a channel, straight alpha.
    struct Color
    {
        uint8_t R = 0, G = 0, B = 0, A = 255;
        Color() {}
        Color(int r, int g, int b, int a = 255) : R((uint8_t)r), G((uint8_t)g), B((uint8_t)b), A((uint8_t)a) {}
        static Color White() { return Color(255, 255, 255, 255); }
        static Color Black() { return Color(0, 0, 0, 255); }
        static Color Transparent() { return Color(0, 0, 0, 0); }
    };
    inline bool operator==(Color a, Color b) { return a.R == b.R && a.G == b.G && a.B == b.B && a.A == b.A; }
    inline bool operator!=(Color a, Color b) { return !(a == b); }
}
