#pragma once
#include <cstdint>

// Control motion shared by the devices, measured on Multipass and Snap Heap:
//  - A changed control moves its NORMALISED value in a straight line across one
//    whole host block of n samples, whatever n is.
//  - The block is cut into ceil(n/64) nearly equal segments, with borders at
//    floor(j*n/count). Coefficients are computed for the END of each segment
//    from the value at that sample position, and interpolated linearly inside it.
//  - The first segment after prepare() starts at its end value (snap).
//  - Switches such as mute and solo fade over one segment: give their Ramp the
//    new target directly, without a Motion.
//  - The same segments are the sub-blocks of the tail sleep (pw::TailSleep).
// Measure before using it on another device: its reference may differ.
//
//   freq.block(p(freqId));                           // once per host block
//   pw::segments(n, [&](int start, int length) {
//       g.to(coefficient(freq.at(start+length, n)), length, snap); snap=false;
//       for (int i=0; i<length; ++i) use(g.at(i));
//   });
namespace pw {
// The normalised value of one control over one host block.
struct Motion
{
    float from=0, to=0;
    bool known=false;
    void block(float target) { from=known?to:target; to=target; known=true; }
    void jump(float value) { from=to=value; known=true; }
    // Value at the border after `sample` of `total` samples.
    float at(int sample,int total) const
    {
        return from==to || sample>=total ? to
             : float(double(from)+(double(to)-double(from))*sample/total);
    }
    bool moving() const { return from!=to; }
};
// A coefficient inside one segment.
template<class T> struct RampT
{
    T a=0, b=0, d=0;
    void to(T target,int length,bool snap) { a=snap?target:b; b=target; d=(b-a)/T(length); }
    T at(int i) const { return a+d*T(i); }
    bool active() const { return a!=0 || b!=0; }
};
using Ramp=RampT<float>;

constexpr int segmentSize=64;
inline int segmentCount(int total) { return (total+segmentSize-1)/segmentSize; }
inline int segmentStart(int j,int total) { return int(std::int64_t(total)*j/segmentCount(total)); }
// Calls f(start, length) for every segment of a host block.
template<class F> void segments(int total,F&& f)
{
    const int count=segmentCount(total);
    for (int j=0;j<count;++j) {
        const int start=segmentStart(j,total);
        f(start,segmentStart(j+1,total)-start);
    }
}
}
