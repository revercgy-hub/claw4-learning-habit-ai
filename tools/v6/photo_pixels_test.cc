#include "photo_pixels.h"
#include <cassert>
#include <vector>

int main() {
    using namespace photo;
    PreviewSlots slots;
    assert(!slots.acquire());
    for(int i=0;i<500;++i) {
        unsigned displayed=slots.front;
        unsigned newest=slots.writer;
        slots.publish();
        assert(slots.front==displayed && slots.writer!=displayed && slots.writer!=slots.pending);
        if(i%3==0) {
            assert(slots.acquire() && slots.front==newest && !slots.acquire());
            assert(slots.front!=slots.writer && slots.front!=slots.pending);
        }
    }
    static_assert(paper(0) == 0 && paper(0xffff) == 0xffff);
    static_assert(paper(0x8410) > 0x8410);
    for (unsigned peak : {31u, 63u}) {
        for (unsigned i = 1; i <= peak; ++i) {
            assert(lift(i, peak) >= i && lift(i, peak) <= peak);
            assert(lift(i, peak) >= lift(i - 1, peak));
        }
    }
    constexpr int w = 1920, h = 1080, dw = 640, dh = 360;
    std::vector<uint16_t> frame(w * h), preview(dw * dh);
    for (size_t i = 0; i < frame.size(); ++i) frame[i] = uint16_t(i * 101);
    const auto original = frame;
    renderPreview(frame.data(), w, h, preview.data(), dw, dh);
    assert(frame == original);
    prepareStill(frame.data(), frame.size());
    for (size_t i = 0; i < frame.size(); ++i)
        assert(frame[i] == paper(original[frame.size() - 1 - i]));
    for (int y = 0; y < dh; ++y)
        for (int x = 0; x < dw; ++x)
            assert(preview[y*dw+x] == frame[(3*y+1)*w+3*x+1]);
}
