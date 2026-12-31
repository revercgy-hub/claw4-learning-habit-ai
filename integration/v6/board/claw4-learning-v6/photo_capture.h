#pragma once
#include "photo_session.h"
#include "photo_pixels.h"
#include <driver/jpeg_encode.h>
#include <driver/ppa.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <cstring>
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
struct Capture {
    ppa_client_handle_t client=nullptr;
    int64_t last=0;
    MotionGrid grid;
    Burst burst;
    void* best=nullptr;
    Capture() {
        ppa_client_config_t c{};
        c.oper_type=PPA_OPERATION_SRM;
        c.max_pending_trans_num=1;
        auto rc=ppa_register_client(&c,&client);
        ESP_LOGI("Claw4V6","CAMERA_DIAGNOSTIC ppa_register=%d",int(rc));
        if(rc!=ESP_OK) client=nullptr;
    }
    ~Capture(){
        if(client) ppa_unregister_client(client);
        if(best) heap_caps_free(best);
    }
    bool scale(const uint16_t* src,uint16_t* dst) {
        if(!client) return false;
        ppa_srm_oper_config_t op{};
        op.in.buffer=src;
        op.in.pic_w=op.in.block_w=1920;
        op.in.pic_h=op.in.block_h=1080;
        op.in.srm_cm=op.out.srm_cm=PPA_SRM_COLOR_MODE_RGB565;
        op.out.buffer=dst;
        op.out.buffer_size=width*height*2;
        op.out.pic_w=width;
        op.out.pic_h=height;
        // P4 has four fractional bits. Center 600 x 337 in the aligned slot.
        op.scale_x=op.scale_y=5.0f/16;
        op.out.block_offset_x=20;
        op.out.block_offset_y=11;
        op.rotation_angle=PPA_SRM_ROTATION_ANGLE_180;
        // Do not return the V4L2 buffer until DMA has finished reading it.
        op.mode=PPA_TRANS_MODE_BLOCKING;
        auto rc=ppa_do_scale_rotate_mirror(client,&op);
        if(rc==ESP_OK) return true;
        ESP_LOGW("Claw4V6","CAMERA_DIAGNOSTIC ppa_fallback=%d",int(rc));
        ppa_unregister_client(client);
        client=nullptr;
        return false;
    }
    bool select(void*& addr,size_t bytes,int w,int h) {
        if(!burst.seen && heap_caps_get_free_size(MALLOC_CAP_SPIRAM)>bytes+3*limit)
            best=heap_caps_aligned_alloc(128,bytes,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
        auto stats=grid.sample(static_cast<const uint16_t*>(addr),w,h);
        if(burst.consider(stats) && best) std::memcpy(best,addr,bytes);
        if(best && !burst.done()) return false;
        if(best) addr=best;
        ESP_LOGI("Claw4V6","CAMERA_DIAGNOSTIC burst=%u stable=%u selected=%u detail=%u",
                 burst.seen,burst.stable,burst.best,burst.score);
        return true;
    }
};
inline bool consume(Capture& cap,void* addr,size_t len,int w,int h,bool snap, const PaperTone& tone) {
    if(!preview || !addr || len<size_t(w)*h*2) return false;
    auto* src=static_cast<uint16_t*>(addr);
    auto* target=preview+slots.writer*width*height;
    if(!snap) {
        auto now=esp_timer_get_time();
        if(cap.last && now-cap.last<55000) return false;
        cap.last=now;
        cap.grid.sample(src,w,h);
    }
    if(snap || !cap.scale(src,target)) renderPreview(src,w,h,target,width,height,tone);
    if(snap) {
        quality=assess(target,width,height,tone.light);
        if(!cap.burst.bestSteady && quality==Quality::Good) quality=Quality::Motion;
    }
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
