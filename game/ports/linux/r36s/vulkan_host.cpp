#include <cstdlib>
#include "display.h"
#include "../../../render/vulkan/presentation_pacer.h"
#include "../../../render/vulkan/render_preferences.h"
#include "../../../render/vulkan/scene_sampling.h"
#include "../../../render/vulkan/vulkan_host.h"
#include "../../../render/vulkan/vulkan_host_memory.h"

#include <chrono>
#include "../../../core/base/frame_worker.h"
#include <cstdio>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace pal4::vulkan {
namespace {
using Clock = std::chrono::steady_clock;
constexpr VkExtent2D size{640, 480};
constexpr VkImageUsageFlags usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;

void Check(VkResult result, const char* what) {
    if (result != VK_SUCCESS)
        throw std::runtime_error(std::string("R36S Vulkan ") + what + ": VkResult " + std::to_string(result));
}

VkFormat OutputFormat(VkPhysicalDevice gpu) {
    // Vulkan 1.0 lacks the transfer feature bits; query the combined usage instead.
    for (auto format : {VK_FORMAT_B8G8R8A8_UNORM, VK_FORMAT_R8G8B8A8_UNORM}) {
        VkFormatProperties caps{};
        vkGetPhysicalDeviceFormatProperties(gpu, format, &caps);
        if (!(caps.optimalTilingFeatures & VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT)) continue;
        VkImageFormatProperties image{};
        const auto result = vkGetPhysicalDeviceImageFormatProperties(gpu, format, VK_IMAGE_TYPE_2D,
            VK_IMAGE_TILING_OPTIMAL, usage, 0, &image);
        if (result == VK_ERROR_FORMAT_NOT_SUPPORTED) continue;
        Check(result, "query output format");
        if (image.maxExtent.width >= size.width && image.maxExtent.height >= size.height &&
            (image.sampleCounts & VK_SAMPLE_COUNT_1_BIT)) return format;
    }
    return VK_FORMAT_UNDEFINED;
}

// ArkOS r13p0 provides Vulkan rendering without a usable presentation surface.
// A single persistent color attachment and readback buffer serve every frame.
class R36sHost final : public Host {
public:
    void Initialize(RenderPreferences preferences);
    ~R36sHost() override;
    bool BeginFrame() override { Begin(Frame::Main); return true; }
    void SubmitAndPresent() override;
    void DiscardFrame() override;
    void BeginOffscreen() override { Begin(Frame::Auxiliary); }
    void SubmitOffscreen() override {
        if (frame_ != Frame::Auxiliary) throw std::logic_error("no active auxiliary frame");
        Submit();
    }
    void Resize() override {}
    void SetUncappedPresentation(bool) override {}
    VkPresentModeKHR presentationMode() const noexcept override { return VK_PRESENT_MODE_FIFO_KHR; }
    float sceneAnisotropy() const noexcept override { return sceneAnisotropy_; }
    void WaitIdle() override { DrainDisplay(); Check(vkDeviceWaitIdle(device_), "wait idle"); pending_ = false; }
    void WaitFrameSubmission() override;
    std::uint32_t frameSlotCount() const noexcept override { return 2; }
    bool queuedShadowPasses() const noexcept override { return true; }
    std::uint32_t frameSlot() const noexcept override { return slot_; }
    void BindSwapchainRetirement(std::function<void()> callback) override {
        if (!callback || frame_ != Frame::Idle || retire_) throw std::logic_error("invalid retirement binding");
        retire_ = std::move(callback);
    }
    void UnbindSwapchainRetirement() noexcept override { retire_ = {}; }
    VkDevice device() const noexcept override { return device_; }
    VkPhysicalDevice physicalDevice() const noexcept override { return gpu_; }
    VkQueue queue() const override { return queue_; }
    std::uint32_t queueFamily() const noexcept override { return family_; }
    VkCommandBuffer commandBuffer() const noexcept override { return frame_ == Frame::Idle ? VK_NULL_HANDLE : cmd_; }
    VkImage currentImage() const noexcept override { return frame_ == Frame::Main ? image_ : VK_NULL_HANDLE; }
    VkImageView currentImageView() const noexcept override { return frame_ == Frame::Main ? view_ : VK_NULL_HANDLE; }
    VkFormat format() const noexcept override { return format_; }
    VkExtent2D extent() const noexcept override { return size; }

private:
    enum class Frame { Idle, Main, Auxiliary };
    void SelectGpu(std::uint32_t requestedAnisotropy);
    void CreateTarget();
    void Begin(Frame frame);
    void Submit();
    void RecordReadback();
    void CompleteDisplay(Clock::time_point,std::uint32_t);
    portable::FrameWorker displayJobs_[3];
    std::mutex orderMutex_;
    std::condition_variable orderChanged_;
    std::uint64_t submitted_{},displayed_{};
    void DrainDisplay(){
        std::exception_ptr error;
        for(auto& job:displayJobs_)try{job.Wait();}catch(...){error=std::current_exception();}
        if(error)std::rethrow_exception(error);
    }
    void OrderedDisplay(Clock::time_point start,std::uint32_t index,std::uint64_t ticket){
        std::unique_lock lock(orderMutex_);
        orderChanged_.wait(lock,[&]{return displayed_==ticket;});
        std::exception_ptr error;
        try{CompleteDisplay(start,index);}catch(...){error=std::current_exception();}
        ++displayed_;
        lock.unlock();
        orderChanged_.notify_all();
        if(error)std::rethrow_exception(error);
    }
    std::unique_ptr<Display> display_;
    PresentationPacer pacer_;
    float sceneAnisotropy_{1.f};
    VkInstance instance_{};
    VkPhysicalDevice gpu_{};
    VkDevice device_{};
    VkQueue queue_{};
    std::uint32_t family_{};
    VkFormat format_{};
    VkImage image_{};
    VkImageView view_{};
    struct Output {
        VkBuffer buffer{};
        VkDeviceMemory memory{};
        VkFence fence{};
        void* pixels{};
        bool coherent{};
    } outputs_[3];
    VkDeviceMemory colorMemory_{};
    bool pending_{}, measuring_{},pace60_{};
    Clock::time_point nextDisplay_{};
    unsigned over18_{},over20_{};
    VkCommandPool pool_{};
    VkCommandBuffer cmd_{}, commands_[2]{};
    std::uint32_t slot_{}, lastSubmitted_{1};
    // Readback buffers can outlive GPU use of the two command slots.
    std::uint32_t output_{},lastOutput_{2};
    VkFence auxiliaryFence_{},lastFence_{};
    std::uint32_t auxiliaryCount_{},mainCount_{};
    Clock::time_point cpuStart_{};
    double cpuMs_{};
    bool extraSlot_{};
    Clock::time_point previousPresent_{};
    unsigned slowFrames_{},lateFrames_{};
    double worst_{};

    Frame frame_{};
    std::function<void()> retire_;
    Clock::time_point interval_{};
    Clock::duration submitTime_{}, displayTime_{};
    unsigned frames_{};
};

R36sHost::~R36sHost() {
    try{DrainDisplay();}catch(...){}
    if (device_) vkDeviceWaitIdle(device_);
    if (retire_) retire_();
    if (pool_) vkDestroyCommandPool(device_, pool_, nullptr);
    if(auxiliaryFence_)vkDestroyFence(device_,auxiliaryFence_,nullptr);
    for(auto& slot:outputs_){
        if(slot.fence)vkDestroyFence(device_,slot.fence,nullptr);
        if(slot.pixels)vkUnmapMemory(device_,slot.memory);
        if(slot.buffer)vkDestroyBuffer(device_,slot.buffer,nullptr);
        if(slot.memory)vkFreeMemory(device_,slot.memory,nullptr);
    }
    if (view_) vkDestroyImageView(device_, view_, nullptr);
    if (image_) vkDestroyImage(device_, image_, nullptr);
    if (colorMemory_) vkFreeMemory(device_, colorMemory_, nullptr);
    if (device_) vkDestroyDevice(device_, nullptr);
    if (instance_) vkDestroyInstance(instance_, nullptr);
}

void R36sHost::SelectGpu(std::uint32_t requestedAnisotropy) {
    std::uint32_t count{};
    Check(vkEnumeratePhysicalDevices(instance_, &count, nullptr), "count GPUs");
    std::vector<VkPhysicalDevice> devices(count);
    Check(vkEnumeratePhysicalDevices(instance_, &count, devices.data()), "enumerate GPUs");
    for (auto gpu : devices) {
        VkPhysicalDeviceProperties props{};
        vkGetPhysicalDeviceProperties(gpu, &props);
        std::fprintf(stderr, "R36S Vulkan: %s API %u.%u.%u driver 0x%x type %d\n", props.deviceName,
            VK_VERSION_MAJOR(props.apiVersion), VK_VERSION_MINOR(props.apiVersion),
            VK_VERSION_PATCH(props.apiVersion), props.driverVersion, int(props.deviceType));
        if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU) continue;
        const auto format = OutputFormat(gpu);
        if (format == VK_FORMAT_UNDEFINED) continue;
        std::uint32_t n{};
        vkGetPhysicalDeviceQueueFamilyProperties(gpu, &n, nullptr);
        std::vector<VkQueueFamilyProperties> families(n);
        vkGetPhysicalDeviceQueueFamilyProperties(gpu, &n, families.data());
        constexpr auto required = VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT;
        for (std::uint32_t i = 0; i < n; ++i) {
            if (!families[i].queueCount || (families[i].queueFlags & required) != required) continue;
            gpu_ = gpu;
            family_ = i;
            format_ = format;
            if (requestedAnisotropy > 1) {
                VkPhysicalDeviceFeatures supported{};
                vkGetPhysicalDeviceFeatures(gpu, &supported);
                sceneAnisotropy_ = ResolveSceneAnisotropy(requestedAnisotropy,
                    supported.samplerAnisotropy, props.limits.maxSamplerAnisotropy);
            }
            return;
        }
    }
    throw std::runtime_error("R36S: no Vulkan hardware with graphics, compute and readable color output");
}

void R36sHost::Initialize(RenderPreferences preferences) {
    const auto start = Clock::now();
    // On BananaOS the Mali Vulkan driver may open card0 during initialization.
    // Reserve the display first so that our scanout descriptor owns DRM master.
    if (std::getenv("PAL4_RGDS_PANEL")) display_ = std::make_unique<Display>();
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.pApplicationName = "OpenPAL4";
    app.apiVersion = VK_API_VERSION_1_0;
    VkInstanceCreateInfo instance{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    instance.pApplicationInfo = &app;
    Check(vkCreateInstance(&instance, nullptr, &instance_), "create instance");
    pacer_ = PresentationPacer(preferences.frameRateLimit);
    const auto* pace=std::getenv("PAL4_RGDS_PACE");
    pace60_=preferences.frameRateLimit==60 || (!preferences.frameRateLimit && pace && *pace=='1');
    SelectGpu(preferences.anisotropy);
    const float priority = 1;
    VkDeviceQueueCreateInfo queue{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    queue.queueFamilyIndex = family_;
    queue.queueCount = 1;
    queue.pQueuePriorities = &priority;
    VkDeviceCreateInfo device{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    device.queueCreateInfoCount = 1;
    device.pQueueCreateInfos = &queue;
    VkPhysicalDeviceFeatures features{};
    if (sceneAnisotropy_ > 1.f) {
        features.samplerAnisotropy = VK_TRUE;
        device.pEnabledFeatures = &features;
    }
    Check(vkCreateDevice(gpu_, &device, nullptr, &device_), "create device");
    vkGetDeviceQueue(device_, family_, 0, &queue_);
    VkCommandPoolCreateInfo pool{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    pool.queueFamilyIndex = family_;
    pool.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    Check(vkCreateCommandPool(device_, &pool, nullptr, &pool_), "create command pool");
    VkCommandBufferAllocateInfo command{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    command.commandPool = pool_;
    command.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    command.commandBufferCount = frameSlotCount();
    Check(vkAllocateCommandBuffers(device_, &command, commands_), "allocate command buffer");
    VkFenceCreateInfo fence{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    Check(vkCreateFence(device_, &fence, nullptr, &auxiliaryFence_), "create offscreen fence");
    for(auto& slot:outputs_)Check(vkCreateFence(device_, &fence, nullptr, &slot.fence), "create fence");
    CreateTarget();
    if (!display_) display_ = std::make_unique<Display>();
    std::fprintf(stderr, "R36S Vulkan: %ux%u %s readback=%s startup=%.1fms\n", size.width, size.height,
        format_ == VK_FORMAT_R8G8B8A8_UNORM ? "RGBA" : "BGRA", outputs_[0].coherent ? "coherent" : "invalidate",
        std::chrono::duration<double, std::milli>(Clock::now() - start).count());
}

void R36sHost::CreateTarget() {
    VkPhysicalDeviceMemoryProperties memory{};
    vkGetPhysicalDeviceMemoryProperties(gpu_, &memory);
    VkImageCreateInfo image{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    image.imageType = VK_IMAGE_TYPE_2D;
    image.format = format_;
    image.extent = {size.width, size.height, 1};
    image.mipLevels = image.arrayLayers = 1;
    image.samples = VK_SAMPLE_COUNT_1_BIT;
    image.tiling = VK_IMAGE_TILING_OPTIMAL;
    image.usage = usage;
    Check(vkCreateImage(device_, &image, nullptr, &image_), "create color attachment");
    VkMemoryRequirements req{};
    vkGetImageMemoryRequirements(device_, image_, &req);
    VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    alloc.allocationSize = req.size;
    for (; alloc.memoryTypeIndex < memory.memoryTypeCount; ++alloc.memoryTypeIndex) {
        if ((req.memoryTypeBits & (1u << alloc.memoryTypeIndex)) &&
            (memory.memoryTypes[alloc.memoryTypeIndex].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) break;
    }
    if (alloc.memoryTypeIndex == memory.memoryTypeCount) throw std::runtime_error("no Vulkan device-local color memory");
    Check(vkAllocateMemory(device_, &alloc, nullptr, &colorMemory_), "allocate color memory");
    Check(vkBindImageMemory(device_, image_, colorMemory_, 0), "bind color memory");
    VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    view.image = image_;
    view.format = format_;
    view.viewType = VK_IMAGE_VIEW_TYPE_2D;
    view.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    Check(vkCreateImageView(device_, &view, nullptr, &view_), "create color view");

    for(auto& slot:outputs_){
        VkBufferCreateInfo buffer{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        buffer.size = size.width * size.height * 4;
        buffer.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        Check(vkCreateBuffer(device_, &buffer, nullptr, &slot.buffer), "create readback buffer");
        vkGetBufferMemoryRequirements(device_, slot.buffer, &req);
        alloc.allocationSize = req.size;
        alloc.memoryTypeIndex = HostVisibleMemoryType(memory, req.memoryTypeBits);
        // CPU reads every pixel; prefer cached memory even when it needs invalidation.
        constexpr auto cached = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_CACHED_BIT;
        for (std::uint32_t i = 0; i < memory.memoryTypeCount; ++i) {
            if ((req.memoryTypeBits & (1u << i)) && (memory.memoryTypes[i].propertyFlags & cached) == cached) {
                alloc.memoryTypeIndex = i;
                break;
            }
        }
        slot.coherent = memory.memoryTypes[alloc.memoryTypeIndex].propertyFlags & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        Check(vkAllocateMemory(device_, &alloc, nullptr, &slot.memory), "allocate readback memory");
        Check(vkBindBufferMemory(device_, slot.buffer, slot.memory, 0), "bind readback memory");
        Check(vkMapMemory(device_, slot.memory, 0, VK_WHOLE_SIZE, 0, &slot.pixels), "map readback memory");
    }
}

// Both threads can wait on the same fence. Only the main thread owns pending_.
// Recording the next frame can overlap CPU presentation of the previous one.
void R36sHost::WaitFrameSubmission() {
    if (!pending_) return;
    Check(vkWaitForFences(device_, 1, &lastFence_, VK_TRUE, UINT64_MAX), "wait frame");
    pending_ = false;
}

void R36sHost::Begin(Frame frame) {
    if (frame_ != Frame::Idle) throw std::logic_error("frame already active");
    // Build the next command list using a distinct upload/descriptor slot.
    // The single shared target is not written until Submit joins the last fence.
    // Submit retires the preceding GPU submission before queueing the next.
    // The alternate command slot is therefore safe for either kind of pass.
    slot_=lastSubmitted_^1u;
    output_=(lastOutput_+1u)%(pace60_?3u:2u);
    cmd_=commands_[slot_];
    Check(vkResetCommandBuffer(cmd_, 0), "reset command buffer");
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    Check(vkBeginCommandBuffer(cmd_, &begin), "begin frame");
    frame_ = frame;
    if (frame == Frame::Main && !measuring_) { interval_ = Clock::now(); measuring_=true; }
}

void R36sHost::DiscardFrame() {
    if (frame_ == Frame::Idle) throw std::logic_error("no active frame");
    Check(vkResetCommandBuffer(cmd_, 0), "discard frame");
    frame_ = Frame::Idle;
}

void R36sHost::Submit() {
    Check(vkEndCommandBuffer(cmd_), "end frame");
    // The last render must retire before reusing color/depth. Display can
    // continue reading its own slot while the next render is already in flight.
    WaitFrameSubmission();
    // Offscreen passes never read back pixels. Their fence is retired by
    // WaitFrameSubmission above, independently of the display workers.
    const bool main=frame_==Frame::Main;
    const auto fence=main?outputs_[output_].fence:auxiliaryFence_;
    if(main){
        displayJobs_[output_].Wait();
        if(pace60_ && !extraSlot_)displayJobs_[(output_+1u)%3u].Wait();
    }
    Check(vkResetFences(device_, 1, &fence), "reset fence");
    VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &cmd_;
    Check(vkQueueSubmit(queue_, 1, &submit, fence), "submit frame");
    lastSubmitted_=slot_;lastFence_=fence;
    if(main){
        lastOutput_=output_;
        if(++mainCount_==300){
            if(std::getenv("PAL4_RGDS_QA"))std::fprintf(stderr,"RGDS offscreen per 300 frames: %u\n",auxiliaryCount_);
            auxiliaryCount_=mainCount_=0;
        }
    }else ++auxiliaryCount_;
    pending_ = true;
    frame_ = Frame::Idle;
}

void R36sHost::RecordReadback() {
    // The main render pass already transitioned the color image to TRANSFER_SRC.
    VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    barrier.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    vkCmdPipelineBarrier(cmd_, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
        0, 1, &barrier, 0, nullptr, 0, nullptr);
    VkBufferImageCopy copy{};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {size.width, size.height, 1};
    vkCmdCopyImageToBuffer(cmd_, image_, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, outputs_[output_].buffer, 1, &copy);
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
    vkCmdPipelineBarrier(cmd_, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT,
        0, 1, &barrier, 0, nullptr, 0, nullptr);
}

void R36sHost::SubmitAndPresent() {
    if (frame_ != Frame::Main) throw std::logic_error("no active main frame");
    const auto start = Clock::now();
    if(pace60_ && cpuStart_!=Clock::time_point{}){
        const double elapsed=std::chrono::duration<double,std::milli>(start-cpuStart_).count();
        if(elapsed>50.){cpuMs_=0;extraSlot_=false;}
        else {
            cpuMs_+=(elapsed-cpuMs_)/16.;
            if(cpuMs_>14.6)extraSlot_=true;
            if(cpuMs_<13.7)extraSlot_=false;
        }
    }
    RecordReadback();
    Submit();
    cpuStart_=Clock::now();
    const char* async=std::getenv("PAL4_RGDS_ASYNC");
    const auto ticket=submitted_;
    auto job=[this,start,index=output_,ticket]{OrderedDisplay(start,index,ticket);};
    if(async && *async=='1' && displayJobs_[output_].Submit(job)){++submitted_;return;}
    ++submitted_;
    job();
}
void R36sHost::CompleteDisplay(Clock::time_point start,std::uint32_t index) {
    auto& slot=outputs_[index];
    Check(vkWaitForFences(device_,1,&slot.fence,VK_TRUE,UINT64_MAX),"wait for display");

    if (!slot.coherent) InvalidateHostMemory(device_, slot.memory);
    const auto ready = Clock::now();
    if(pace60_ && display_->VSync()){
        // The DRM event already paces this worker. Do not wait twice.
        nextDisplay_=ready;
    }else if(pace60_){
        constexpr auto period=std::chrono::nanoseconds(16666667);
        // Recover short wake-up jitter, never burst through missed deadlines.
        if(ready>nextDisplay_+std::chrono::milliseconds(5))nextDisplay_=ready;
        // Recover small misses gradually without presenting two frames back to back.
        const auto target=std::max(nextDisplay_,previousPresent_+std::chrono::milliseconds(15));
        if(ready<target)std::this_thread::sleep_until(target);
        nextDisplay_+=period;
    }else pacer_.Wait();
    const auto present = Clock::now();
    display_->Present(slot.pixels, format_ == VK_FORMAT_R8G8B8A8_UNORM);
    const auto end = Clock::now();
    submitTime_ += ready - start;
    displayTime_ += end - present;
    if(previousPresent_!=Clock::time_point{}){
        const double gap=std::chrono::duration<double,std::milli>(end-previousPresent_).count();
        worst_=std::max(worst_,gap);
        if(gap>1000./60.)++slowFrames_;
        if(gap>18.)++over18_;
        if(gap>20.)++over20_;
        if(gap>25.)++lateFrames_;
    }
    previousPresent_=end;
    ++frames_;
    if (end - interval_ >= std::chrono::seconds(5)) {
        using Millis = std::chrono::duration<double, std::milli>;
        std::fprintf(stderr, "R36S Vulkan: %.2f fps (%u frames), submit+wait+readback %.2fms, display %.2fms\n",
            frames_ * 1000.0 / Millis(end - interval_).count(), frames_,
            Millis(submitTime_).count() / frames_, Millis(displayTime_).count() / frames_);
        std::fprintf(stderr,"RGDS timing: over16.67=%u over25=%u worst=%.2fms\n",slowFrames_,lateFrames_,worst_);
        std::fprintf(stderr,"RGDS jitter: over18=%u over20=%u\n",over18_,over20_);
        over18_=over20_=0;
        slowFrames_=lateFrames_=0;worst_=0.;
        interval_ = end;
        submitTime_ = displayTime_ = {};
        frames_ = 0;
    }
}
}  // namespace

std::unique_ptr<Host> CreateR36sHost(RenderPreferences preferences) {
    auto host = std::make_unique<R36sHost>();
    host->Initialize(preferences);
    return host;
}
}  // namespace pal4::vulkan
