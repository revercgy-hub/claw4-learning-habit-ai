#pragma once
#include <cstdint>
#include <cstddef>

namespace photo {
// The lens is mounted upside down. Use the same transform for both paths.
// Raise midtones without clipping paper whites or lifting black ink.
constexpr unsigned lift(unsigned value, unsigned peak) {
    return value + (value * (peak - value) + peak) / (2 * peak);
}
constexpr uint16_t paper(uint16_t rgb) {
    return static_cast<uint16_t>((lift(rgb >> 11,31) << 11) |
                               (lift((rgb >> 5) & 63,63) << 5) | lift(rgb & 31,31));
}
inline void renderPreview(const uint16_t* src, int w, int h, uint16_t* dst, int dw, int dh) {
    for(int y=0;y<dh;++y) {
        int sy=h-1-((2*y+1)*h)/(2*dh);
        for(int x=0;x<dw;++x) {
            int sx=w-1-((2*x+1)*w)/(2*dw);
            dst[y*dw+x]=paper(src[sy*w+sx]);
        }
    }
}
// Only transform a dequeued buffer after CSI has stopped writing to it.
inline void prepareStill(uint16_t* pixels, size_t count) {
    for(size_t i=0;i<count/2;++i) {
        uint16_t left=pixels[i];
        pixels[i]=paper(pixels[count-1-i]);
        pixels[count-1-i]=paper(left);
    }
    if(count%2) pixels[count/2]=paper(pixels[count/2]);
}
}  // namespace photo
