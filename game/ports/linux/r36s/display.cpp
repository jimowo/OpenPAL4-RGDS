#include "display.h"
#include "../rgds/panel_art.h"
#include "../rgds/cursor.h"
#include <xf86drm.h>
#include <xf86drmMode.h>
#include <drm.h>
#include <drm_mode.h>
#include <sys/mman.h>
#include <sys/ioctl.h>
#include <fcntl.h>
#include <unistd.h>
#include <cerrno>
#include <atomic>
#include <poll.h>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <cstdio>
#include <stdexcept>
#include <string>

namespace pal4::vulkan {
namespace {
constexpr unsigned width = 640, height = 480;
std::runtime_error Error(const char* what) { return std::runtime_error(std::string(what) + ": " + std::strerror(errno)); }
}
struct Display::Impl {
    int fd = -1;
    uint32_t handle = 0, fb = 0, pitch = 0, connector = 0;
    uint64_t size = 0;
    void* map = MAP_FAILED;
    drmModeCrtc* old = nullptr;
    bool active = false, headless = false;
    unsigned frames = 0;
    std::string capture;
    drmModeCrtc* lower=nullptr;
    uint32_t lowerId=0, panelHandle=0, panelFb=0;
    uint64_t panelSize=0;
    void* panelMap=MAP_FAILED;
    std::atomic<bool> field{false};
    uint32_t backHandle=0,backFb=0;
    void* backMap=MAP_FAILED;
    bool flipReady=false,backVisible=false,reported=false;
    void prepareFlip(){
        if(const auto* v=std::getenv("PAL4_RGDS_VSYNC");v && *v=='0')return;
        drm_mode_create_dumb d{};
        d.width=width;d.height=height;d.bpp=32;
        if(ioctl(fd,DRM_IOCTL_MODE_CREATE_DUMB,&d)<0)return;
        backHandle=d.handle;
        if(d.pitch!=pitch || d.size!=size ||
           drmModeAddFB(fd,width,height,24,32,d.pitch,d.handle,&backFb))return;
        drm_mode_map_dumb m{};m.handle=d.handle;
        if(ioctl(fd,DRM_IOCTL_MODE_MAP_DUMB,&m)<0)return;
        backMap=mmap(nullptr,size,PROT_READ|PROT_WRITE,MAP_SHARED,fd,m.offset);
        flipReady=backMap!=MAP_FAILED;
    }
    // Only OrderedDisplay accesses the flip state. The main thread selects
    // the lower CRTC independently and publishes its mode via field.
    bool vsync() const {return flipReady && (field.load() || backVisible);}
    void flip(){
        const auto target=backVisible?fb:backFb;
        bool done=false;
        drmEventContext events{};
        events.version=2;
        events.page_flip_handler=[](int,unsigned,unsigned,unsigned,void* data){
            *static_cast<bool*>(data)=true;
        };
        if(!drmModePageFlip(fd,old->crtc_id,target,DRM_MODE_PAGE_FLIP_EVENT,&done)){
            pollfd event{fd,POLLIN,0};
            int result;
            do{result=poll(&event,1,120);}while(result<0 && errno==EINTR);
            if(result>0 && (event.revents&POLLIN))drmHandleEvent(fd,&events);
        }
        if(done){
            backVisible=!backVisible;
            if(!reported)std::fprintf(stderr,"RGDS upper vblank flip verified fb=%u/%u\n",fb,backFb);
            reported=true;
            return;
        }
        // No subsequent event reads after disabling flips. Rebind the
        // original shared FB even if a queued flip lost its completion.
        flipReady=false;
        std::fprintf(stderr,"RGDS upper flip unavailable, restoring shared FB\n");
        if(drmModeSetCrtc(fd,old->crtc_id,fb,0,0,&connector,1,&upperMode))
            throw Error("restore upper scanout");
        backVisible=false;
    }
    drmModeModeInfo upperMode{};
    uint32_t spareHandle=0,spareFb=0;
    void* spareMap=MAP_FAILED;
    void prepareSpare(unsigned stride){
        drm_mode_create_dumb d{};
        d.width=width;d.height=height;d.bpp=32;
        if(ioctl(fd,DRM_IOCTL_MODE_CREATE_DUMB,&d)<0)return;
        spareHandle=d.handle;
        if(d.pitch!=stride || d.size!=panelSize ||
           drmModeAddFB(fd,width,height,24,32,d.pitch,d.handle,&spareFb))return;
        drm_mode_map_dumb m{};m.handle=d.handle;
        if(ioctl(fd,DRM_IOCTL_MODE_MAP_DUMB,&m)<0)return;
        spareMap=mmap(nullptr,panelSize,PROT_READ|PROT_WRITE,MAP_SHARED,fd,m.offset);
        if(spareMap==MAP_FAILED)return;
        rgds::lowerPanel.spare=static_cast<uint8_t*>(spareMap);
        rgds::lowerPanel.publish=[](void* ctx){
            auto& p=*static_cast<Impl*>(ctx);
            // No event on this fd: the upper display worker owns event reads.
            if(drmModePageFlip(p.fd,p.lower->crtc_id,p.spareFb,0,nullptr)){
                if(errno==EBUSY)return false;
                if(drmModeSetCrtc(p.fd,p.lower->crtc_id,p.spareFb,0,0,&p.lowerId,1,&p.lower->mode))
                    return false;
            }
            std::swap(p.panelFb,p.spareFb);
            return true;
        };
    }
    void preparePanel(){
        if(const char* v=std::getenv("PAL4_RGDS_MAP");v && !std::strcmp(v,"0"))return;
        drm_mode_create_dumb d{};
        d.width=width;d.height=height;d.bpp=32;
        if(ioctl(fd,DRM_IOCTL_MODE_CREATE_DUMB,&d)<0)return;
        panelHandle=d.handle;panelSize=d.size;
        if(drmModeAddFB(fd,width,height,24,32,d.pitch,d.handle,&panelFb))return;
        drm_mode_map_dumb m{};m.handle=d.handle;
        if(ioctl(fd,DRM_IOCTL_MODE_MAP_DUMB,&m)<0)return;
        panelMap=mmap(nullptr,d.size,PROT_READ|PROT_WRITE,MAP_SHARED,fd,m.offset);
        if(panelMap==MAP_FAILED)return;
        rgds::lowerPanel={this,[](void* ctx,bool on){
            auto& p=*static_cast<Impl*>(ctx);
            if(drmModeSetCrtc(p.fd,p.lower->crtc_id,on?p.panelFb:p.fb,0,0,&p.lowerId,1,&p.lower->mode)){
                std::perror("RGDS map switch");return false;
            }
            p.field.store(on);
            return true;
        },static_cast<uint8_t*>(panelMap),d.pitch};
        rgds::PanelArt::standby();
        prepareSpare(d.pitch);
        std::fprintf(stderr,"RGDS map fb=%u pitch=%u\n",panelFb,d.pitch);
    }
    void mirror(uint32_t mainCrtc) {
        if(!std::getenv("PAL4_RGDS_TOUCH"))return;
        FILE* id=std::fopen("/sys/class/drm/card0-DSI-1/connector_id","r");
        if(!id)return;
        const bool found=std::fscanf(id,"%u",&lowerId)==1;
        std::fclose(id);
        if(!found || lowerId==connector)return;
        auto* c=drmModeGetConnector(fd,lowerId);
        if(!c)return;
        auto* e=c->encoder_id?drmModeGetEncoder(fd,c->encoder_id):nullptr;
        drmModeFreeConnector(c);
        if(!e)return;
        const auto target=e->crtc_id;
        drmModeFreeEncoder(e);
        if(!target || target==mainCrtc)return;
        auto* previous=drmModeGetCrtc(fd,target);
        if(!previous)return;
        if(!previous->mode_valid || previous->width!=width || previous->height!=height){
            drmModeFreeCrtc(previous);return;
        }
        lower=previous;
        preparePanel();
        auto& panel=rgds::lowerPanel;
        if(panel.pixels)panel.show(true);
        if(panel.showing)prepareFlip();
        else if(drmModeSetCrtc(fd,target,fb,0,0,&lowerId,1,&previous->mode)){
            panel={};drmModeFreeCrtc(lower);lower=nullptr;return;
        }
        const auto initial=panel.showing?panelFb:fb;
        auto* current=drmModeGetCrtc(fd,target);
        std::fprintf(stderr,"RGDS lower connector=%u crtc=%u fb=%u verified=%d\n",
                     lowerId,target,initial,int(current && current->mode_valid && current->buffer_id==initial));
        if(current)drmModeFreeCrtc(current);
    }
    void restore(drmModeCrtc* saved,uint32_t id) {
        if(saved->mode_valid && saved->buffer_id){
            if(!drmModeSetCrtc(fd,saved->crtc_id,saved->buffer_id,saved->x,saved->y,&id,1,&saved->mode))return;
            if(errno!=ENOENT)std::perror("restore DRM framebuffer");
        }
        // BananaOS may have removed its framebuffer while relinquishing DRM.
        // Detach our scanout before freeing it; the menu recreates its own.
        if(drmModeSetCrtc(fd,saved->crtc_id,0,0,0,nullptr,0,nullptr))
            std::perror("detach DRM framebuffer");
        else std::fprintf(stderr,"RGDS released connector=%u to menu\n",id);
    }
    ~Impl() {
        if(lower){restore(lower,lowerId);drmModeFreeCrtc(lower);}
        if(rgds::lowerPanel.owner==this)rgds::lowerPanel={};
        if(spareMap!=MAP_FAILED)munmap(spareMap,panelSize);
        if(spareFb)drmModeRmFB(fd,spareFb);
        if(spareHandle){drm_mode_destroy_dumb d{};d.handle=spareHandle;ioctl(fd,DRM_IOCTL_MODE_DESTROY_DUMB,&d);}
        if(panelMap!=MAP_FAILED)munmap(panelMap,panelSize);
        if(panelFb)drmModeRmFB(fd,panelFb);
        if(panelHandle){drm_mode_destroy_dumb d{};d.handle=panelHandle;ioctl(fd,DRM_IOCTL_MODE_DESTROY_DUMB,&d);}
        if (active && old) restore(old,connector);
        if(backMap!=MAP_FAILED)munmap(backMap,size);
        if(backFb)drmModeRmFB(fd,backFb);
        if(backHandle){drm_mode_destroy_dumb d{};d.handle=backHandle;ioctl(fd,DRM_IOCTL_MODE_DESTROY_DUMB,&d);}
        if (old) drmModeFreeCrtc(old);
        if (map != MAP_FAILED) munmap(map, size);
        if (fb) drmModeRmFB(fd, fb);
        if (handle) { drm_mode_destroy_dumb d{}; d.handle = handle; ioctl(fd, DRM_IOCTL_MODE_DESTROY_DUMB, &d); }
        if (fd >= 0) close(fd);
    }
    void init() {
        const char* h = std::getenv("PAL4_R36S_HEADLESS");
        headless = h && std::strcmp(h, "1") == 0;
        if (const char* p = std::getenv("PAL4_R36S_CAPTURE")) capture = p;
        if (headless) return;
        fd = open("/dev/dri/card0", O_RDWR | O_CLOEXEC);
        if (fd < 0) throw Error("open DRM card");
        if (std::getenv("PAL4_RGDS_PANEL") && !drmIsMaster(fd) && drmSetMaster(fd))
            throw Error("acquire DRM master via BananaOS Ports");
        drmModeRes* resources = drmModeGetResources(fd);
        if (!resources) throw Error("get DRM resources");
        unsigned selected = 0;
        if (const char* panel = std::getenv("PAL4_RGDS_PANEL")) {
            if (std::strcmp(panel, "DSI-2") && std::strcmp(panel, "DSI-1")) {
                drmModeFreeResources(resources);
                throw std::runtime_error("invalid RGDS panel");
            }
            const auto path = std::string("/sys/class/drm/card0-") + panel + "/connector_id";
            FILE* file = std::fopen(path.c_str(), "r");
            if (file) {
                if (std::fscanf(file, "%u", &selected) != 1) selected = 0;
                std::fclose(file);
            }
            if (!selected) {
                drmModeFreeResources(resources);
                throw std::runtime_error("RGDS panel unavailable");
            }
        }
        drmModeConnector* conn = nullptr;
        drmModeModeInfo mode{};
        for (int i = 0; i < resources->count_connectors && !conn; ++i) {
            if (selected && resources->connectors[i] != selected) continue;
            auto* candidate = drmModeGetConnector(fd, resources->connectors[i]);
            if (candidate && candidate->connection == DRM_MODE_CONNECTED) {
                for (int j = 0; j < candidate->count_modes; ++j) {
                    if (candidate->modes[j].hdisplay == width && candidate->modes[j].vdisplay == height) { mode = candidate->modes[j]; conn = candidate; break; }
                }
            }
            if (candidate && candidate != conn) drmModeFreeConnector(candidate);
        }
        if (!conn) { drmModeFreeResources(resources); throw std::runtime_error("no connected DRM connector with 640x480 mode"); }
        connector = conn->connector_id;
        drmModeEncoder* encoder = conn->encoder_id ? drmModeGetEncoder(fd, conn->encoder_id) : nullptr;
        uint32_t crtc = encoder ? encoder->crtc_id : 0;
        if (!crtc) {
            for (int i = 0; i < conn->count_encoders && !crtc; ++i) {
                auto* e = drmModeGetEncoder(fd, conn->encoders[i]);
                if (e) { for (int j = 0; j < resources->count_crtcs; ++j) if (e->possible_crtcs & (1u << j)) { crtc = resources->crtcs[j]; break; } drmModeFreeEncoder(e); }
            }
        }
        if (encoder) drmModeFreeEncoder(encoder);
        drmModeFreeConnector(conn);
        drmModeFreeResources(resources);
        if (!crtc || !(old = drmModeGetCrtc(fd, crtc))) throw std::runtime_error("cannot find DRM CRTC");
        drm_mode_create_dumb create{}; create.width = width; create.height = height; create.bpp = 32;
        if (ioctl(fd, DRM_IOCTL_MODE_CREATE_DUMB, &create) < 0) throw Error("create DRM dumb buffer");
        handle = create.handle; pitch = create.pitch; size = create.size;
        if (drmModeAddFB(fd, width, height, 24, 32, pitch, handle, &fb)) throw Error("create DRM framebuffer");
        drm_mode_map_dumb m{}; m.handle = handle;
        if (ioctl(fd, DRM_IOCTL_MODE_MAP_DUMB, &m) < 0) throw Error("map DRM dumb buffer");
        map = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, m.offset);
        if (map == MAP_FAILED) throw Error("mmap DRM buffer");
        std::memset(map, 0, size);
        if (drmModeSetCrtc(fd, crtc, fb, 0, 0, &connector, 1, &mode)) throw Error("set DRM CRTC");
        active = true;
        upperMode=mode;
        if (selected) {
            auto* current = drmModeGetCrtc(fd, crtc);
            bool ok = current && current->buffer_id == fb && current->mode_valid;
            if (current) drmModeFreeCrtc(current);
            if (!ok) throw std::runtime_error("RGDS scanout verification failed");
            std::fprintf(stderr, "RGDS DRM master=%d connector=%u crtc=%u fb=%u %ux%u\n",
                         drmIsMaster(fd), connector, crtc, fb, width, height);
            mirror(crtc);
        }
    }
    void present(const void* pixels, bool rgba) {
        if (!pixels) throw std::invalid_argument("null display pixels");
        const auto* src = static_cast<const uint8_t*>(pixels);
        const bool swap=vsync();
        void* output=swap && !backVisible?backMap:map;
        if (!headless) for (unsigned y = 0; y < height; ++y) {
            auto* row = static_cast<uint8_t*>(output) + y * pitch;
            // DRM XRGB8888 ignores alpha. The preferred Vulkan BGRA format
            // already has the correct byte order on this little-endian CPU.
            if (!rgba) {
                std::memcpy(row, src + y * width * 4, width * 4);
                continue;
            }
            for (unsigned x = 0; x < width; ++x) {
                const auto* p = src + (y * width + x) * 4;
                row[4*x] = p[2]; row[4*x+1] = p[1]; row[4*x+2] = p[0]; row[4*x+3] = 0xff;
            }
        }
        if (!headless) pal4::rgds::drawCursor(output,pitch);
        if(swap)flip();
        if (!capture.empty() && frames++ % 60 == 0) {
            const std::string tmp = capture + ".tmp";
            FILE* f = std::fopen(tmp.c_str(), "wb");
            if (!f) throw Error("open capture");
            bool ok = std::fprintf(f, "P6\n%u %u\n255\n", width, height) > 0;
            for (unsigned i = 0; ok && i < width * height; ++i) {
                const auto* p = src + i * 4;
                const uint8_t rgb[] = {p[rgba ? 0 : 2], p[1], p[rgba ? 2 : 0]};
                ok = std::fwrite(rgb, 1, 3, f) == 3;
            }
            if (std::fclose(f) != 0) ok = false;
            if (!ok || std::rename(tmp.c_str(), capture.c_str()) != 0) { std::remove(tmp.c_str()); throw Error("write capture"); }
        }
    }
};
Display::Display() : impl_(std::make_unique<Impl>()) { impl_->init(); }
Display::~Display() = default;
bool Display::VSync() const {return impl_->vsync();}
void Display::Present(const void* pixels, bool rgba) { impl_->present(pixels, rgba); }
}
