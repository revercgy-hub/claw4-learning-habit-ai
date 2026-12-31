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
    PaperTone paper;
    for(int peak : {31,63}) {
        for(int ref=0;ref<=255;++ref){
            assert(paper.map(0,peak,ref)==0 && paper.map(peak,peak,ref)==peak);
            for(int i=1;i<=peak;++i) assert(paper.map(i,peak,ref)>=paper.map(i-1,peak,ref));
        }
    }
    constexpr uint16_t cast=(4<<11)|(18<<5)|10;
    std::vector<uint16_t> sample(96*96,cast);
    paper.meter(sample.data(),96,96);
    auto corrected=paper(cast);
    assert((corrected>>11)>=26 && ((corrected>>5)&63)>=54 && (corrected&31)>=27);
    assert(paper.exposure(120)>120 && paper.exposure(156)==156);
    assert(assess(sample.data(),96,96,30)==Quality::Dark);
    assert(assess(sample.data(),96,96,110)==Quality::LowDetail);
    sample.assign(96*96,0xffff);
    assert(assess(sample.data(),96,96,252)==Quality::Glare);
    for(int i=0;i<96*96;i+=7) sample[i]=0;
    assert(assess(sample.data(),96,96,155)==Quality::Good);
    constexpr int w = 1920, h = 1080, dw = 640, dh = 360;
    std::vector<uint16_t> frame(w * h), preview(dw * dh);
    MotionGrid grid;
    auto stripes=[&](int shift,int contrast,int base) {
        for(int y=0;y<h;++y) for(int x=0;x<w;++x)
            frame[y*w+x]=(base+(((x+shift)/9)%2)*contrast)<<5;
        return grid.sample(frame.data(),w,h);
    };
    assert(!stripes(0,22,10).steady);
    auto sharp=stripes(0,22,16);
    assert(sharp.steady && sharp.detail>0);
    auto moved=stripes(6,22,16);
    assert(!moved.steady);
    stripes(6,6,16);
    auto soft=stripes(6,6,16);
    assert(soft.steady && sharp.detail>soft.detail);
    Burst burst;
    assert(burst.consider(moved));
    assert(burst.consider(soft));
    assert(burst.consider(sharp));
    assert(!burst.done());
    assert(!burst.consider(soft));
    assert(burst.done() && burst.best==3 && burst.bestSteady);
    Burst shake;
    for(unsigned n=1;n<=7;n++) {
        assert(!shake.done());
        assert(shake.consider({n,200,false}));
    }
    assert(shake.done() && shake.best==7 && !shake.bestSteady);
    for (size_t i = 0; i < frame.size(); ++i) frame[i] = uint16_t(i * 101);
    const auto original = frame;
    paper.meter(frame.data(),w,h,true);
    renderPreview(frame.data(), w, h, preview.data(), dw, dh, paper);
    assert(frame == original);
    prepareStill(frame.data(), frame.size(), paper);
    for (size_t i = 0; i < frame.size(); ++i)
        assert(frame[i] == paper(original[frame.size() - 1 - i]));
    for (int y = 0; y < dh; ++y)
        for (int x = 0; x < dw; ++x)
            assert(preview[y*dw+x] == frame[(3*y+1)*w+3*x+1]);
}
