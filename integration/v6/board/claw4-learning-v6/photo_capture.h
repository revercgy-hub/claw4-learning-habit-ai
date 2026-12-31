#pragma once
#include "photo_session.h"
#include "photo_pixels.h"
#include <driver/jpeg_encode.h>
namespace photo {
inline bool encode(uint8_t* pixels,int w,int h) {
    jpeg_encode_engine_cfg_t cfg{};
    cfg.timeout_ms=2000;
    jpeg_encoder_handle_t engine=nullptr;
    if(jpeg_new_encoder_engine(&cfg,&engine)!=ESP_OK) return false;
    jpeg_encode_cfg_t fmt{};
    fmt.width=w; fmt.height=h;
    fmt.src_type=JPEG_ENCODE_IN_FORMAT_RGB565;
    fmt.sub_sample=JPEG_DOWN_SAMPLING_YUV422;
    fmt.image_quality=79;
    auto* out=static_cast<uint8_t*>(heap_caps_aligned_alloc(128,limit,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    uint32_t bytes=0;
    bool ok=out && jpeg_encoder_process(engine,&fmt,pixels,w*h*2,out,limit,&bytes)==ESP_OK
        && bytes>4 && bytes<=limit && out[0]==255 && out[1]==216;
    if(ok) jpeg.assign(reinterpret_cast<char*>(out),bytes);
    heap_caps_free(out);
    jpeg_del_encoder_engine(engine);
    return ok;
}
inline bool consume(void* addr,size_t len,int w,int h,bool snap, const PaperTone& tone) {
    if(!preview || !addr || len<size_t(w)*h*2) return false;
    auto* src=static_cast<uint16_t*>(addr);
    auto* target=preview+slots.writer*width*height;
    renderPreview(src,w,h,target,width,height,tone);
    if(snap) quality=assess(target,width,height,tone.light);
    {
        std::lock_guard guard(preview_lock);
        slots.publish();
    }
    if(phase==Phase::Starting) phase=Phase::Live;
    if(!snap || stop) return false;
    prepareStill(src,size_t(w)*h,tone);
    return !stop && encode(static_cast<uint8_t*>(addr),w,h);
}
} // namespace photo
