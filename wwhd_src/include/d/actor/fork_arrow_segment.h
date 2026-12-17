// The capsule has rounded ends. A reported contact beyond the clipped
// tip must not damage the receiver or displace the wall on the arrow.
#pragma once
namespace hybridArrow {
inline bool onSegment(const cXyz& from, const cXyz& end, const cXyz& p) {
    const float x = end.x - from.x, y = end.y - from.y, z = end.z - from.z;
    if (x == 0 && y == 0 && z == 0)
        return p.x == from.x && p.y == from.y && p.z == from.z;
    return (p.x - end.x)*x + (p.y - end.y)*y + (p.z - end.z)*z <= 0.f &&
           (p.x - from.x)*x + (p.y - from.y)*y + (p.z - from.z)*z >= 0.f;
}
}
