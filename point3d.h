#ifndef POINT3D_H
#define POINT3D_H

struct Point3D {
    float x, y, z;
    float r, g, b;
    
    Point3D() : x(0), y(0), z(0), r(0), g(0), b(0) {}
    Point3D(float _x, float _y, float _z, float _r = 0, float _g = 0, float _b = 0)
        : x(_x), y(_y), z(_z), r(_r), g(_g), b(_b) {}
};

#endif // POINT3D_H