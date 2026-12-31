#pragma once
#include <cstdint>
#include <cstddef>

namespace photo {
// The lens is mounted upside down. Use the same transform for both paths.
// Estimate paper white inside the central 80% to ignore the desk and borders.
// RGB565 lookup tables avoid floating point and divisions in the pixel loop.
struct PaperTone {
    uint16_t red[32]{}, green[64]{}, blue[32]{};
    int white[3]{};
    int light=0;
    static int map(int x,int peak,int ref) {
        // Compress highlights beyond diffuse white, retain black ink.
        int v=(x*255+peak/2)/peak;
        ref=ref<35?35:(ref>235?235:ref);
        int out=v<=ref ? (v*229+ref/2)/ref
                       : 229+(v-ref)*26/(255-ref);
        return (out*peak+127)/255;
    }
    void meter(const uint16_t* src,int w,int h,bool freeze=false) {
        unsigned hist[3][64]{};
        unsigned count=0;
        for(int y=h/10;y<h-h/10;y+=12)
            for(int x=w/10;x<w-w/10;x+=12) {
                auto p=src[y*w+x];
                ++hist[0][p>>11]; ++hist[1][(p>>5)&63]; ++hist[2][p&31]; ++count;
            }
        int measured[3]{};
        for(int c=0;c<3;++c) {
            int peak=c==1?63:31;
            unsigned n=0;
            for(int i=0;i<=peak;++i){
                n+=hist[c][i];
                if(n*100>=count*88){
                    measured[c]=(i*255+peak/2)/peak;
                    break;
                }
            }
            white[c]=(!white[c] || freeze)?measured[c]:(white[c]+measured[c]+1)/2;
        }
        light=(2*measured[0]+5*measured[1]+measured[2])/8;
        for(int i=0;i<32;++i) {
            red[i]=map(i,31,white[0])<<11;
            blue[i]=map(i,31,white[2]);
        }
        for(int i=0;i<64;++i) green[i]=map(i,63,white[1])<<5;
    }
    int exposure(int current) const {
        if(light<135 && current<156) return current+12;
        if(light>214 && current>60) return current-12;
        return current;
    }
    uint16_t operator()(uint16_t p) const {
        return red[p>>11]|green[(p>>5)&63]|blue[p&31];
    }
};
enum class Quality { Good, Dark, LowDetail, Glare };
inline Quality assess(const uint16_t* preview,int w,int h,int light) {
    if(light<54) return Quality::Dark;
    int strong=0, clipped=0, samples=0;
    for(int y=h/10;y<h-h/10-1;y+=2)
        for(int x=w/10;x<w-w/10-1;x+=2) {
            auto p=preview+y*w+x;
            int v=(p[0]>>5)&63;
            int dx=v-int((p[1]>>5)&63),dy=v-int((p[w]>>5)&63);
            strong+=dx*dx+dy*dy>=225;
            clipped+=v>=62;
            ++samples;
        }
    if(light>240 && clipped>samples/3) return Quality::Glare;
    if(strong*500<samples) return Quality::LowDetail;
    return Quality::Good;
}
// The producer and LVGL only exchange slot indices under preview_lock.
// A slow display discards old previews without blocking the sensor.
struct PreviewSlots {
    unsigned front=0, pending=1, writer=2;
    bool ready=false;
    void publish(){
        unsigned old=pending;
        pending=writer;
        writer=old;
        ready=true;
    }
    bool acquire(){
        if(!ready) return false;
        unsigned old=front;
        front=pending;
        pending=old;
        ready=false;
        return true;
    }
};
inline void renderPreview(const uint16_t* src, int w, int h, uint16_t* dst, int dw, int dh, const PaperTone& paper) {
    if(w==3*dw && h==3*dh) {
        // Downsample at pixel centers without per-pixel division.
        for(int y=0;y<dh;++y) {
            const auto* row=src+(h-2-3*y)*w;
            for(int x=0;x<dw;++x) *dst++=paper(row[w-2-3*x]);
        }
        return;
    }
    for(int y=0;y<dh;++y) {
        int sy=h-1-((2*y+1)*h)/(2*dh);
        for(int x=0;x<dw;++x) {
            int sx=w-1-((2*x+1)*w)/(2*dw);
            dst[y*dw+x]=paper(src[sy*w+sx]);
        }
    }
}
// Only transform a dequeued buffer after CSI has stopped writing to it.
inline void prepareStill(uint16_t* pixels, size_t count, const PaperTone& paper) {
    for(size_t i=0;i<count/2;++i) {
        uint16_t left=pixels[i];
        pixels[i]=paper(pixels[count-1-i]);
        pixels[count-1-i]=paper(left);
    }
    if(count%2) pixels[count/2]=paper(pixels[count/2]);
}
}  // namespace photo
