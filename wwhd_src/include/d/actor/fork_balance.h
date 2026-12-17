// FORK: sample the suspended deck without spending either lift's shared load.
// calc_weight and calc_quat integrate velocity before displacement. At half
// time x(t) = x0 + t*v0 + t*(t+1)/2*(v1-v0). The rotations use shortest arcs.
#pragma once
namespace fork60::balance {
inline float half(float x, float v0, float v1) {
    return x + .5f*v0 + .375f*(v1-v0);
}
struct Point {
    float x,y,z;
    Point(const cXyz& v) : x(v.x), y(v.y), z(v.z) {}
    void restore(cXyz& v) const { v.set(x,y,z); }
};
inline void copyQuat(BalanceQuat& dst, const BalanceQuat& src) {
    dst.x = src.x; dst.y = src.y; dst.z = src.z; dst.w = src.w;
}
inline void halfVector(cXyz& dest, Point start, Point v0, const cXyz& v1) {
    dest.x = half(start.x, v0.x, v1.x);
    dest.y = half(start.y, v0.y, v1.y);
    dest.z = half(start.z, v0.z, v1.z);
}

template<class A>
void midpoint(A* a) {
    be<s16>* weights = a->mSharedWeight;
    be<s16>* flags = a->mSharedFlags;
    gabi::Local<be<s16>> load, consumed;
    *load.get() = *weights;
    *consumed.get() = 0;
    a->mSharedWeight = load.get();
    a->mSharedFlags = consumed.get();
    const float length = a->mChainLength, speed = a->mVerticalSpeed;
    const Point chain = a->mChainPosition, cv = a->mChainVelocity;
    const Point pivot = a->mPivot, pv = a->mPivotVelocity, anchor = a->mAnchorTop;
    gabi::Local<BalanceQuat> support, platform, result;
    copyQuat(*support.get(), a->mSupportRotation);
    copyQuat(*platform.get(), a->mPlatformRotation);
    a->calc_weight();
    a->mSharedWeight = weights;
    a->mSharedFlags = flags;
    a->calc_quat();
    a->mChainLength = half(length, speed, a->mVerticalSpeed);
    halfVector(a->mChainPosition, chain, cv, a->mChainVelocity);
    halfVector(a->mPivot, pivot, pv, a->mPivotVelocity);
    balanceQuatSlerp(support.get(), &a->mSupportRotation, result.get(), .5f);
    copyQuat(a->mSupportRotation, *result.get());
    balanceQuatSlerp(platform.get(), &a->mPlatformRotation, result.get(), .5f);
    copyQuat(a->mPlatformRotation, *result.get());
    a->set_mtx();
    // Keep the actual collision matrix, platform center and chain vertices.
    // Restore only the integrator so the close sees genuine intervening loads.
    copyQuat(a->mSupportRotation, *support.get());
    copyQuat(a->mPlatformRotation, *platform.get());
    a->mChainLength = length;
    a->mVerticalSpeed = speed;
    chain.restore(a->mChainPosition);
    cv.restore(a->mChainVelocity);
    pivot.restore(a->mPivot);
    pv.restore(a->mPivotVelocity);
    anchor.restore(a->mAnchorTop);
}
} // namespace fork60::balance
