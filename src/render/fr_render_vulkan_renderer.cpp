#include "render/fr_render_vulkan_renderer.h"
#include "render/fr_render_opengl_renderer.h"
#include "render/fr_render_vulkan_pointer_index.h"
#include "render/fr_render_stream_compaction.h"
#include "render/fr_render_cpu_profile.h"
#include "render/fr_render_frame_worker.h"
#include "render/fr_render_vulkan_shaders.h"
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#define VK_NO_PROTOTYPES
#define VK_USE_PLATFORM_WIN32_KHR
#include <vulkan/vulkan.h>
#include <array>
#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <system_error>
#include <string>
#include <cstdlib>
#include <cstdio>
#include <ppl.h>
#include <unordered_map>

namespace fr {
namespace {
void check(VkResult r, const char* what) {
    if (r != VK_SUCCESS)
        throw std::runtime_error(std::string(what) + ": VkResult " + std::to_string(r));
}
// clang-format off
#define VK_FUNCTIONS(X) \
    X(vkDestroyInstance) \
    X(vkEnumeratePhysicalDevices) \
    X(vkGetPhysicalDeviceProperties) \
    X(vkGetPhysicalDeviceFeatures) \
    X(vkGetPhysicalDeviceQueueFamilyProperties) \
    X(vkGetPhysicalDeviceMemoryProperties) \
    X(vkGetPhysicalDeviceFormatProperties) \
    X(vkCreateDevice) \
    X(vkDestroyDevice) \
    X(vkGetDeviceQueue) \
    X(vkDeviceWaitIdle) \
    X(vkCreateCommandPool) \
    X(vkDestroyCommandPool) \
    X(vkAllocateCommandBuffers) \
    X(vkResetCommandBuffer) \
    X(vkBeginCommandBuffer) \
    X(vkEndCommandBuffer) \
    X(vkQueueSubmit) \
    X(vkQueueWaitIdle) \
    X(vkCreateImage) \
    X(vkDestroyImage) \
    X(vkGetImageMemoryRequirements) \
    X(vkAllocateMemory) \
    X(vkFreeMemory) \
    X(vkBindImageMemory) \
    X(vkCreateImageView) \
    X(vkDestroyImageView) \
    X(vkCreateBuffer) \
    X(vkDestroyBuffer) \
    X(vkGetBufferMemoryRequirements) \
    X(vkBindBufferMemory) \
    X(vkMapMemory) \
    X(vkUnmapMemory) \
    X(vkCreateRenderPass) \
    X(vkDestroyRenderPass) \
    X(vkCreateFramebuffer) \
    X(vkDestroyFramebuffer) \
    X(vkCreateDescriptorSetLayout) \
    X(vkDestroyDescriptorSetLayout) \
    X(vkCreateDescriptorPool) \
    X(vkDestroyDescriptorPool) \
    X(vkAllocateDescriptorSets) \
    X(vkUpdateDescriptorSets) \
    X(vkCreateSampler) \
    X(vkDestroySampler) \
    X(vkCreatePipelineLayout) \
    X(vkDestroyPipelineLayout) \
    X(vkCreateShaderModule) \
    X(vkDestroyShaderModule) \
    X(vkCreateGraphicsPipelines) \
    X(vkCreateComputePipelines) \
    X(vkCmdDispatch) \
    X(vkDestroyPipeline) \
    X(vkCmdPipelineBarrier) \
    X(vkCmdCopyBuffer) \
    X(vkCmdCopyBufferToImage) \
    X(vkCmdCopyImageToBuffer) \
    X(vkCmdBeginRenderPass) \
    X(vkCmdExecuteCommands) \
    X(vkCmdEndRenderPass) \
    X(vkCmdBindPipeline) \
    X(vkCmdBindVertexBuffers) \
    X(vkCmdBindDescriptorSets) \
    X(vkCmdSetViewport) \
    X(vkCmdSetScissor) \
    X(vkCmdClearAttachments) \
    X(vkCmdPushConstants) \
    X(vkCmdDraw) \
    X(vkCmdBindIndexBuffer) \
    X(vkCmdDrawIndexed) \
    X(vkCmdDrawIndexedIndirect) \
    X(vkCreateFence) \
    X(vkDestroyFence) \
    X(vkWaitForFences) \
    X(vkGetFenceStatus) \
    X(vkResetFences) \
    X(vkCreateQueryPool) \
    X(vkDestroyQueryPool) \
    X(vkCmdResetQueryPool) \
    X(vkCmdWriteTimestamp) \
    X(vkGetQueryPoolResults)
// clang-format on
} // namespace
struct VulkanRenderer::Impl {
    uint32_t backgroundColor = 0;
    HMODULE loader = nullptr;
    PFN_vkGetInstanceProcAddr getProc = nullptr;
#define DECLARE(name) PFN_##name name = nullptr;
    VK_FUNCTIONS(DECLARE)
#undef DECLARE
    // clang-format off
#define WSI_FUNCTIONS(X) \
    X(vkCreateWin32SurfaceKHR) \
    X(vkDestroySurfaceKHR) \
    X(vkGetPhysicalDeviceSurfaceSupportKHR) \
    X(vkGetPhysicalDeviceSurfaceCapabilitiesKHR) \
    X(vkGetPhysicalDeviceSurfaceFormatsKHR) \
    X(vkCreateSwapchainKHR) \
    X(vkDestroySwapchainKHR) \
    X(vkGetSwapchainImagesKHR) \
    X(vkAcquireNextImageKHR) \
    X(vkQueuePresentKHR) \
    X(vkCreateSemaphore) \
    X(vkDestroySemaphore) \
    X(vkCmdBlitImage)
// clang-format on
#define DECLARE_WSI(name) PFN_##name name = nullptr;
    WSI_FUNCTIONS(DECLARE_WSI)
#undef DECLARE_WSI
    HWND window = nullptr;
    bool vsync = false, presentModeDirty = false;
    PFN_vkGetPhysicalDeviceSurfacePresentModesKHR vkGetPhysicalDeviceSurfacePresentModesKHR = nullptr;
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    VkSwapchainKHR swapchain = VK_NULL_HANDLE;
    VkExtent2D swapExtent{};
    VkSurfaceCapabilitiesKHR surfaceCaps{};
    VkExtent2D clientExtent{};
    bool surfaceCapsValid = false;
    std::vector<VkImage> swapImages;
    VkSemaphore acquired = VK_NULL_HANDLE, finished = VK_NULL_HANDLE;
    std::vector<VkSemaphore> presentSemaphores;
    VkFence frameFence = VK_NULL_HANDLE;
    bool pending = false, recording = false;
    VkQueryPool timestamps = VK_NULL_HANDLE;
    uint32_t timestampBits = 0;
    bool timestampRecorded = false;
    double gpuMilliseconds = 0;
    unsigned gpuSamples = 0;
    VkInstance instance = VK_NULL_HANDLE;
    VkPhysicalDevice gpu = VK_NULL_HANDLE;
    VkPhysicalDeviceProperties properties{};
    VkPhysicalDeviceMemoryProperties memory{};
    VkDevice device = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    // At most one present can overlap CPU preparation of the next frame.
    // Only the main thread acquires images, submits work and rebuilds the swapchain.
    std::unique_ptr<FrameWorker> presenter;
    HANDLE presentDone = nullptr;
    bool presenting = false, presenterUnavailable = false;
    uint32_t presentIndex = 0;
    VkResult presentResult = VK_SUCCESS;

    VkResult presentImage(uint32_t index) {
        VkPresentInfoKHR info{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
        info.waitSemaphoreCount = 1;
        info.pWaitSemaphores = &presentSemaphores[index];
        info.swapchainCount = 1;
        info.pSwapchains = &swapchain;
        info.pImageIndices = &index;
        return vkQueuePresentKHR(queue, &info);
    }

    void finishPresent(bool shuttingDown = false) {
        if (!presenting)
            return;
        // Win32 WSI may synchronously send messages to the window owner.
        // Dispatch sent messages without consuming queued game input.
        // Include messages already noticed by the game event pump.
        while (MsgWaitForMultipleObjectsEx(1, &presentDone, INFINITE, QS_SENDMESSAGE, MWMO_INPUTAVAILABLE) ==
               WAIT_OBJECT_0 + 1) {
            MSG msg;
            PeekMessageW(&msg, nullptr, 0, 0, PM_NOREMOVE | PM_QS_SENDMESSAGE);
        }
        presenting = false;
        if (shuttingDown)
            return; // The worker destructor joins without propagating errors.
        presenter->finish();
        if (presentResult == VK_ERROR_OUT_OF_DATE_KHR || presentResult == VK_SUBOPTIMAL_KHR)
            presentModeDirty = true;
        else
            check(presentResult, "present");
    }

    bool startPresent(uint32_t index) {
        static const bool serial = std::getenv("FREEVOLT_SERIAL_PRESENT") != nullptr;
        if (vsync || serial || presenterUnavailable)
            return false;
        if (!presenter) {
            presenterUnavailable = true;
            presentDone = CreateEventW(nullptr, FALSE, FALSE, nullptr);
            if (!presentDone)
                return false;
            try {
                presenter = std::make_unique<FrameWorker>([this] {
                    // Always wake the window thread, including on profiling errors.
                    struct Signal {
                        HANDLE done;
                        ~Signal() { SetEvent(done); }
                    } signal{presentDone};
                    static thread_local CpuProfile<1> timing("presentWorker", {"driver"});
                    timing.begin();
                    presentResult = presentImage(presentIndex);
                    timing.mark(0);
                    timing.end();
                });
            } catch (const std::system_error&) {
                return false;
            }
            presenterUnavailable = false;
        }
        presentIndex = index;
        presenting = true;
        presenter->start();
        return true;
    }
    uint32_t family = 0, width = 0, height = 0;
    float logicalWidth = 0, logicalHeight = 0;
    VkCommandPool pool = VK_NULL_HANDLE;
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    using CommandKey = std::array<uint32_t, 21>;
    struct CommandChunk {
        VkCommandPool pool = VK_NULL_HANDLE;
        VkCommandBuffer cmd = VK_NULL_HANDLE;
        std::vector<CommandKey> keys;
        uint64_t revision = 0;
        uint32_t width = 0, height = 0;
        float screen[2]{};
    };
    std::vector<CommandKey> commandKeys;
    std::vector<std::pair<size_t, size_t>> commandKeyRanges;
    std::vector<VkDrawIndexedIndirectCommand> argumentScratch;
    std::vector<VkCommandBuffer> commandScratch;
    std::vector<size_t> dirtyScratch, cameraUseScratch;
    std::vector<const VulkanCamera*> cameraKeyScratch;
    std::vector<CommandChunk> commandChunks;
    unsigned commandProbeFrame = 0;
    uint64_t bufferRevision = 1;
    struct Image {
        VkImage handle = VK_NULL_HANDLE;
        VkDeviceMemory mem = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
    };
    struct Buffer {
        VkBuffer handle = VK_NULL_HANDLE;
        VkDeviceMemory mem = VK_NULL_HANDLE;
        VkDeviceSize size = 0;
        void* mapped = nullptr;
        std::vector<unsigned char> snapshot;
    };
    struct Texture {
        Image image;
        VkDescriptorSet set[2]{};
        uint32_t width = 0, height = 0;
        uint64_t hash = 0;
        std::vector<uint8_t> pixels;
        bool dynamic = false, dirty = false, smoothAlpha = false;
        Buffer staging[2];
    };
    // color is always single-sampled: the render target without MSAA, the
    // resolve target with it, and the FXAA source. msColor exists only with
    // MSAA and post only with FXAA; output() names the presented image.
    Image color, depth, msColor, post;
    VkDescriptorSet postSet = VK_NULL_HANDLE;
    // Applied settings and pending requests; see applyGraphicsSettings().
    uint32_t msaaSamples = 1, requestedSamples = 1, maxSamples = 1;
    bool fxaa = false, requestedFxaa = false, fxaaAvailable = false;
    bool trilinear = true, requestedTrilinear = true;
    float anisotropy = 1, requestedAnisotropy = 1, anisotropyLimit = 1;
    VkDescriptorSetLayout postLayout = VK_NULL_HANDLE;
    VkPipelineLayout postPipelineLayout = VK_NULL_HANDLE;
    VkPipeline postPipeline = VK_NULL_HANDLE;
    VkDescriptorPool postPool = VK_NULL_HANDLE;
    VkSampler postSampler = VK_NULL_HANDLE;
    Buffer vertices, streamIndices, pixels, geometryUpload;
    Buffer cameras, models, draws, modelVertices, lights;
    size_t cachedAttributeCount = 0;
    static constexpr size_t attributeReserve = 16 * 1024 * 1024 / 32;
    std::vector<std::array<float, 8>> retainedAttributeValues;
    struct AttributeEntry {
        std::shared_ptr<const std::vector<std::array<float, 8>>> owner;
        uint32_t offset;
    };
    std::unordered_map<const void*, AttributeEntry> retainedAttributeOffsets;
    Buffer indirect;
    struct DrawRecord {
        std::array<uint32_t, 4> range{};
        std::array<float, 4> centre{}, extent{};
    };
    std::vector<DrawRecord> records{1};
    std::vector<uint32_t> recordGeometry{0};
    std::vector<std::array<float, 24>> lightScratch;
    PointerIndex vertexOffsetScratch, modelIndexScratch, lightOffsetScratch;
    std::vector<uint32_t> freeRecords;
    std::vector<std::array<uint32_t, 2>> packetRecords{1};
    std::vector<VulkanBatch> packetSources{1}, expandedBatches;
    std::vector<VulkanBatch> compactedBatches;
    std::vector<uint32_t> streamIndexScratch;
    std::vector<std::pair<uint32_t, uint32_t>> freePackets;
    std::vector<uint32_t> drawStarts, drawCounts;
    std::vector<std::pair<size_t, size_t>> chunkRanges;
    std::vector<size_t> batchChunks;
    std::vector<std::pair<uint32_t, uint32_t>> drawSlabs;
    uint32_t drawSlabExtent = 0;
    uint64_t packetRevision = 1;
    uint64_t recordRevision = 1;
    bool gpuDraws = false, computeQueue = false;
    bool shaderCulling = false;
    bool hybridCulling = false;
    bool bindless = false;
    uint32_t textureCapacity = 0;
    VkDescriptorSetLayout bindlessLayout = VK_NULL_HANDLE;
    VkDescriptorPool bindlessPool = VK_NULL_HANDLE;
    VkDescriptorSet bindlessSet = VK_NULL_HANDLE;
    size_t boundTextures = 0;
    Buffer sceneRecords;
    uint64_t uploadedRecords = 0;
    Buffer inputs, packets;
    uint64_t uploadedPackets = 0;
    VkDescriptorSetLayout cullLayout = VK_NULL_HANDLE;
    VkPipelineLayout cullPipelineLayout = VK_NULL_HANDLE;
    VkPipeline cullPipeline = VK_NULL_HANDLE;
    VkDescriptorPool cullPool = VK_NULL_HANDLE;
    VkDescriptorSet cullSet = VK_NULL_HANDLE;
    std::array<VkBuffer, 6> cullBuffers{};
    uint64_t cullBufferRevision = 0;
    bool multiDraw = false;
    VkDescriptorSetLayout cameraLayout = VK_NULL_HANDLE;
    VkDescriptorPool cameraPool = VK_NULL_HANDLE;
    VkDescriptorSet cameraSet = VK_NULL_HANDLE;
    struct Range {
        VkDeviceSize offset, size;
    };
    struct GeometryPage {
        Buffer buffer;
        uint32_t stride;
        std::vector<Range> free;
    };
    std::vector<GeometryPage> geometryPages;
    struct Geometry {
        uint32_t page = UINT32_MAX, stride = sizeof(VulkanVertex);
        Range allocation{};
        VkDeviceSize vertexBytes = 0, indexOffset = 0;
        std::vector<VulkanVertex> pendingVertices;
        std::vector<uint32_t> pendingIndices;
        size_t count = 0;
        uint64_t revision = 0;
        VkDeviceSize uploadOffset = 0;
        bool dirty = false, queued = false;
        std::vector<uint32_t> records;
        std::vector<std::pair<uint32_t, uint32_t>> packets;
        std::array<float, 4> centre{}, extent{};
    };
    std::vector<Geometry> geometry{1}; // Zero denotes the per-frame stream.
    std::vector<uint32_t> uniqueVertexTable;
    std::vector<uint32_t> retiredGeometry;
    std::vector<uint32_t> pendingGeometry;
    VkRenderPass pass = VK_NULL_HANDLE;
    VkFramebuffer frame = VK_NULL_HANDLE;
    VkDescriptorSetLayout setLayout = VK_NULL_HANDLE;
    VkDescriptorPool descriptors = VK_NULL_HANDLE;
    std::vector<VkDescriptorPool> descriptorPools;
    uint32_t descriptorSetsAvailable = 0;
    VkSampler sampler[2]{};
    VkPipelineLayout pipelineLayout = VK_NULL_HANDLE;
    std::array<VkPipeline, 96> pipelines{};
    std::vector<Texture> textures;
    std::vector<std::array<float, 20>> cameraScratch;
    std::vector<std::array<float, 48>> modelScratch;
    std::vector<std::array<float, 8>> attributeScratch;
    std::vector<std::array<uint32_t, 8>> drawScratch;
    std::vector<uint32_t> cameraIndexScratch;
    struct FrameResources {
        VkCommandPool pool = VK_NULL_HANDLE;
        VkCommandBuffer cmd = VK_NULL_HANDLE;
        VkFence fence = VK_NULL_HANDLE;
        VkSemaphore acquired = VK_NULL_HANDLE, finished = VK_NULL_HANDLE;
        VkQueryPool timestamps = VK_NULL_HANDLE;
        VkDescriptorPool cameraPool = VK_NULL_HANDLE;
        VkDescriptorSet cameraSet = VK_NULL_HANDLE;
        bool pending = false, timestampRecorded = false;
        uint64_t revision = 1;
        Image color, depth, msColor, post;
        VkFramebuffer frame = VK_NULL_HANDLE;
        VkDescriptorSet postSet = VK_NULL_HANDLE;
        Buffer vertices, streamIndices, pixels, geometryUpload, cameras, models, draws, modelVertices, lights, indirect;
        size_t cachedAttributeCount = 0;
        std::vector<CommandChunk> chunks;
        std::vector<Geometry> retired;
        Buffer sceneRecords;
        uint64_t uploadedRecords = 0;
        Buffer inputs, packets;
        uint64_t uploadedPackets = 0;
        VkDescriptorPool cullPool = VK_NULL_HANDLE;
        VkDescriptorSet cullSet = VK_NULL_HANDLE;
        std::array<VkBuffer, 6> cullBuffers{};
        uint64_t cullBufferRevision = 0;
        VkDescriptorPool bindlessPool = VK_NULL_HANDLE;
        VkDescriptorSet bindlessSet = VK_NULL_HANDLE;
        size_t boundTextures = 0;
    } other;
    std::vector<Geometry> retiredRanges;
    unsigned frameIndex = 0;
    bool advanceFrame = false;
    void exchangeFrames() {
        using std::swap;
        swap(pool, other.pool);
        swap(cmd, other.cmd);
        swap(frameFence, other.fence);
        swap(acquired, other.acquired);
        swap(finished, other.finished);
        swap(timestamps, other.timestamps);
        swap(timestampRecorded, other.timestampRecorded);
        swap(pending, other.pending);
        swap(cameraPool, other.cameraPool);
        swap(cameraSet, other.cameraSet);
        swap(bufferRevision, other.revision);
        swap(color, other.color);
        swap(depth, other.depth);
        swap(msColor, other.msColor);
        swap(post, other.post);
        swap(postSet, other.postSet);
        swap(frame, other.frame);
        swap(vertices, other.vertices);
        swap(streamIndices, other.streamIndices);
        swap(pixels, other.pixels);
        swap(geometryUpload, other.geometryUpload);
        swap(cameras, other.cameras);
        swap(models, other.models);
        swap(draws, other.draws);
        swap(modelVertices, other.modelVertices);
        swap(lights, other.lights);
        swap(cachedAttributeCount, other.cachedAttributeCount);
        swap(indirect, other.indirect);
        swap(commandChunks, other.chunks);
        swap(retiredRanges, other.retired);
        frameIndex ^= 1;
        swap(sceneRecords, other.sceneRecords);
        swap(uploadedRecords, other.uploadedRecords);
        swap(cullPool, other.cullPool);
        swap(cullSet, other.cullSet);
        swap(cullBuffers, other.cullBuffers);
        swap(cullBufferRevision, other.cullBufferRevision);
        swap(inputs, other.inputs);
        swap(packets, other.packets);
        swap(uploadedPackets, other.uploadedPackets);
        swap(bindlessPool, other.bindlessPool);
        swap(bindlessSet, other.bindlessSet);
        swap(boundTextures, other.boundTextures);
    }
    void prepareFrame() {
        if (!pool) {
            VkCommandPoolCreateInfo pi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
            pi.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
            pi.queueFamilyIndex = family;
            check(vkCreateCommandPool(device, &pi, nullptr, &pool), "frame command pool");
            VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
            ai.commandPool = pool;
            ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
            ai.commandBufferCount = 1;
            check(vkAllocateCommandBuffers(device, &ai, &cmd), "frame commands");
            VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
            check(vkCreateFence(device, &fi, nullptr, &frameFence), "frame fence");
            VkDescriptorPoolSize size[] = {{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 5},
                                           {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1}};
            VkDescriptorPoolCreateInfo dpi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
            dpi.maxSets = 1;
            dpi.poolSizeCount = 2;
            dpi.pPoolSizes = size;
            check(vkCreateDescriptorPool(device, &dpi, nullptr, &cameraPool), "frame descriptor pool");
            VkDescriptorSetAllocateInfo dai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
            dai.descriptorPool = cameraPool;
            dai.descriptorSetCount = 1;
            dai.pSetLayouts = &cameraLayout;
            check(vkAllocateDescriptorSets(device, &dai, &cameraSet), "frame descriptor");
            if (std::getenv("FREEVOLT_PROFILE") && timestampBits) {
                VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
                qi.queryType = VK_QUERY_TYPE_TIMESTAMP;
                qi.queryCount = 2;
                check(vkCreateQueryPool(device, &qi, nullptr, &timestamps), "frame timing");
            }
        }
        if (!frame)
            createTargets();
    }
    Image& output() {
        return fxaa ? post : color;
    }
    // Creates the current frame's attachments for the applied sample count.
    void createTargets() {
        const auto samples = VkSampleCountFlagBits(msaaSamples);
        color = image(width, height, VK_FORMAT_R8G8B8A8_UNORM,
                      VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                          (fxaa ? VK_IMAGE_USAGE_SAMPLED_BIT : 0),
                      VK_IMAGE_ASPECT_COLOR_BIT);
        depth = image(width, height, VK_FORMAT_D32_SFLOAT, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                      VK_IMAGE_ASPECT_DEPTH_BIT, 1, samples);
        if (msaaSamples > 1)
            msColor = image(width, height, VK_FORMAT_R8G8B8A8_UNORM,
                            VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT,
                            VK_IMAGE_ASPECT_COLOR_BIT, 1, samples);
        if (fxaa) {
            post = image(width, height, VK_FORMAT_R8G8B8A8_UNORM,
                         VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
            if (!postSet) {
                VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
                ai.descriptorPool = postPool;
                ai.descriptorSetCount = 1;
                ai.pSetLayouts = &postLayout;
                check(vkAllocateDescriptorSets(device, &ai, &postSet), "FXAA descriptor");
            }
            // This frame's previous targets were destroyed after its fence, so
            // the set is not referenced by pending work.
            VkDescriptorImageInfo images[] = {
                {postSampler, color.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
                {VK_NULL_HANDLE, post.view, VK_IMAGE_LAYOUT_GENERAL}};
            VkWriteDescriptorSet writes[2]{};
            for (uint32_t i = 0; i < 2; ++i) {
                writes[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
                writes[i].dstSet = postSet;
                writes[i].dstBinding = i;
                writes[i].descriptorCount = 1;
                writes[i].descriptorType =
                    i ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
                writes[i].pImageInfo = &images[i];
            }
            vkUpdateDescriptorSets(device, 2, writes, 0, nullptr);
        }
        VkImageView views[] = {msaaSamples > 1 ? msColor.view : color.view, depth.view, color.view};
        VkFramebufferCreateInfo fi{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
        fi.renderPass = pass;
        fi.attachmentCount = msaaSamples > 1 ? 3 : 2;
        fi.pAttachments = views;
        fi.width = width;
        fi.height = height;
        fi.layers = 1;
        check(vkCreateFramebuffer(device, &fi, nullptr, &frame), "frame target");
    }
    void destroyTargets() {
        if (frame)
            vkDestroyFramebuffer(device, frame, nullptr);
        frame = VK_NULL_HANDLE;
        destroy(color);
        destroy(depth);
        destroy(msColor);
        destroy(post);
    }
    // Multisampled rendering resolves attachment 0 into attachment 2, so the
    // single-sampled colour target keeps one layout for blits and readback.
    void createRenderPass() {
        const bool multisampled = msaaSamples > 1;
        const auto samples = VkSampleCountFlagBits(msaaSamples);
        VkAttachmentDescription attachments[3]{};
        attachments[0].format = VK_FORMAT_R8G8B8A8_UNORM;
        attachments[0].samples = samples;
        attachments[0].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        attachments[0].storeOp = multisampled ? VK_ATTACHMENT_STORE_OP_DONT_CARE : VK_ATTACHMENT_STORE_OP_STORE;
        attachments[0].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        attachments[0].finalLayout =
            multisampled ? VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL : VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        attachments[1].format = VK_FORMAT_D32_SFLOAT;
        attachments[1].samples = samples;
        attachments[1].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        attachments[1].storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        attachments[1].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        attachments[1].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        attachments[2].format = VK_FORMAT_R8G8B8A8_UNORM;
        attachments[2].samples = VK_SAMPLE_COUNT_1_BIT;
        attachments[2].loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        attachments[2].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        attachments[2].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        attachments[2].finalLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        VkAttachmentReference cr{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL},
            dr{1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL},
            rr{2, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        VkSubpassDescription sub{};
        sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        sub.colorAttachmentCount = 1;
        sub.pColorAttachments = &cr;
        sub.pResolveAttachments = multisampled ? &rr : nullptr;
        sub.pDepthStencilAttachment = &dr;
        VkSubpassDependency deps[2]{};
        deps[0].srcSubpass = VK_SUBPASS_EXTERNAL;
        deps[0].dstSubpass = 0;
        deps[0].srcStageMask = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
        deps[0].dstStageMask =
            VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
        deps[0].dstAccessMask =
            VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        deps[1].srcSubpass = 0;
        deps[1].dstSubpass = VK_SUBPASS_EXTERNAL;
        deps[1].srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        deps[1].dstStageMask = VK_PIPELINE_STAGE_TRANSFER_BIT;
        deps[1].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        deps[1].dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        VkRenderPassCreateInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
        rp.attachmentCount = multisampled ? 3 : 2;
        rp.pAttachments = attachments;
        rp.subpassCount = 1;
        rp.pSubpasses = &sub;
        rp.dependencyCount = 2;
        rp.pDependencies = deps;
        check(vkCreateRenderPass(device, &rp, nullptr, &pass), "create render pass");
    }
    // Bilinear selects the nearest mip level; trilinear blends two levels.
    void createSamplers() {
        for (auto& s : sampler)
            if (s) {
                vkDestroySampler(device, s, nullptr);
                s = VK_NULL_HANDLE;
            }
        VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        si.magFilter = si.minFilter = VK_FILTER_LINEAR;
        si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        si.mipmapMode = trilinear ? VK_SAMPLER_MIPMAP_MODE_LINEAR : VK_SAMPLER_MIPMAP_MODE_NEAREST;
        si.maxLod = VK_LOD_CLAMP_NONE;
        si.anisotropyEnable = anisotropy > 1 ? VK_TRUE : VK_FALSE;
        si.maxAnisotropy = anisotropy;
        check(vkCreateSampler(device, &si, nullptr, &sampler[1]), "create repeat sampler");
        si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        check(vkCreateSampler(device, &si, nullptr, &sampler[0]), "create clamp sampler");
    }
    // Settings change rarely, so a full device wait keeps every rebuilt object
    // free of in-flight references. Retained secondary command buffers record
    // the render pass, pipelines and descriptor sets, so both frames re-record.
    void applyGraphicsSettings() {
        const bool targets = requestedSamples != msaaSamples || requestedFxaa != fxaa;
        const bool filters = requestedTrilinear != trilinear || requestedAnisotropy != anisotropy;
        if (!targets && !filters)
            return;
        finishPresent();
        check(vkDeviceWaitIdle(device), "graphics settings wait");
        if (targets) {
            exchangeFrames();
            destroyTargets();
            exchangeFrames();
            destroyTargets();
            for (auto& pipeline : pipelines) {
                if (pipeline)
                    vkDestroyPipeline(device, pipeline, nullptr);
                pipeline = VK_NULL_HANDLE;
            }
            vkDestroyRenderPass(device, pass, nullptr);
            msaaSamples = requestedSamples;
            fxaa = requestedFxaa;
            createRenderPass();
        }
        if (filters) {
            trilinear = requestedTrilinear;
            anisotropy = requestedAnisotropy;
            createSamplers();
            for (auto& texture : textures)
                for (unsigned addressing = 0; addressing < 2; ++addressing) {
                    VkDescriptorImageInfo info{sampler[addressing], texture.image.view,
                                               VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
                    VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
                    write.dstSet = texture.set[addressing];
                    write.descriptorCount = 1;
                    write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
                    write.pImageInfo = &info;
                    vkUpdateDescriptorSets(device, 1, &write, 0, nullptr);
                }
            boundTextures = other.boundTextures = 0;
        }
        ++bufferRevision;
        ++other.revision;
    }
    void recordFxaa() {
        VkImageMemoryBarrier barriers[2]{};
        for (auto& b : barriers) {
            b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
            b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        }
        barriers[0].image = color.handle;
        barriers[0].oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        barriers[0].newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        barriers[0].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        barriers[0].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        barriers[1].image = post.handle;
        barriers[1].oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        barriers[1].newLayout = VK_IMAGE_LAYOUT_GENERAL;
        barriers[1].srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        barriers[1].dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT,
                             VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 2, barriers);
        struct {
            float texel[2];
            int32_t size[2];
        } params{{1.f / width, 1.f / height}, {int32_t(width), int32_t(height)}};
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, postPipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, postPipelineLayout, 0, 1, &postSet, 0,
                                nullptr);
        vkCmdPushConstants(cmd, postPipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(params), &params);
        vkCmdDispatch(cmd, (width + 7) / 8, (height + 7) / 8, 1);
        barriers[1].oldLayout = VK_IMAGE_LAYOUT_GENERAL;
        barriers[1].newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        barriers[1].srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        barriers[1].dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0,
                             nullptr, 0, nullptr, 1, &barriers[1]);
    }
    // Device-level FXAA objects. The pass reads the resolved colour image and
    // writes a storage image of the same format, which is then presented.
    void createFxaa() {
        VkFormatProperties format{};
        vkGetPhysicalDeviceFormatProperties(gpu, VK_FORMAT_R8G8B8A8_UNORM, &format);
        const VkFormatFeatureFlags needed = VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT |
                                            VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT |
                                            VK_FORMAT_FEATURE_BLIT_SRC_BIT;
        fxaaAvailable = computeQueue && (format.optimalTilingFeatures & needed) == needed;
        if (!fxaaAvailable)
            return;
        VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        si.magFilter = si.minFilter = VK_FILTER_LINEAR;
        si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        check(vkCreateSampler(device, &si, nullptr, &postSampler), "FXAA sampler");
        VkDescriptorSetLayoutBinding bindings[] = {
            {0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
            {1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}};
        VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        li.bindingCount = 2;
        li.pBindings = bindings;
        check(vkCreateDescriptorSetLayout(device, &li, nullptr, &postLayout), "FXAA layout");
        VkPushConstantRange range{VK_SHADER_STAGE_COMPUTE_BIT, 0, 16};
        VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pl.setLayoutCount = 1;
        pl.pSetLayouts = &postLayout;
        pl.pushConstantRangeCount = 1;
        pl.pPushConstantRanges = &range;
        check(vkCreatePipelineLayout(device, &pl, nullptr, &postPipelineLayout), "FXAA pipeline layout");
        VkShaderModuleCreateInfo sm{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        sm.codeSize = sizeof(fxaa_comp);
        sm.pCode = fxaa_comp;
        VkShaderModule shader = VK_NULL_HANDLE;
        check(vkCreateShaderModule(device, &sm, nullptr, &shader), "FXAA shader");
        VkComputePipelineCreateInfo cp{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
        cp.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        cp.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        cp.stage.module = shader;
        cp.stage.pName = "main";
        cp.layout = postPipelineLayout;
        check(vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &cp, nullptr, &postPipeline), "FXAA pipeline");
        vkDestroyShaderModule(device, shader, nullptr);
        // One set per frame resource; frames swap their sets with their images.
        VkDescriptorPoolSize sizes[] = {{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2},
                                        {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 2}};
        VkDescriptorPoolCreateInfo dp{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        dp.maxSets = 2;
        dp.poolSizeCount = 2;
        dp.pPoolSizes = sizes;
        check(vkCreateDescriptorPool(device, &dp, nullptr, &postPool), "FXAA descriptor pool");
    }
    void growDescriptorPool() {
        VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2048};
        VkDescriptorPoolCreateInfo info{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        info.maxSets = 2048;
        info.poolSizeCount = 1;
        info.pPoolSizes = &size;
        VkDescriptorPool next = VK_NULL_HANDLE;
        check(vkCreateDescriptorPool(device, &info, nullptr, &next), "create texture descriptor pool");
        descriptorPools.push_back(next);
        descriptors = next;
        descriptorSetsAvailable = 2048;
    }
    uint32_t memoryType(uint32_t bits, VkMemoryPropertyFlags flags) {
        for (uint32_t i = 0; i < memory.memoryTypeCount; ++i)
            if ((bits & (1u << i)) && (memory.memoryTypes[i].propertyFlags & flags) == flags)
                return i;
        throw std::runtime_error("No compatible Vulkan memory type");
    }
    Buffer buffer(VkDeviceSize size, VkBufferUsageFlags usage, bool deviceLocal = false) {
        Buffer b{};
        b.size = size;
        VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        info.size = size;
        info.usage = usage;
        check(vkCreateBuffer(device, &info, nullptr, &b.handle), "create buffer");
        VkMemoryRequirements req{};
        vkGetBufferMemoryRequirements(device, b.handle, &req);
        VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        alloc.allocationSize = req.size;
        alloc.memoryTypeIndex =
            memoryType(req.memoryTypeBits, deviceLocal ? VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT
                                                       : VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                                             VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        check(vkAllocateMemory(device, &alloc, nullptr, &b.mem), "allocate buffer");
        check(vkBindBufferMemory(device, b.handle, b.mem, 0), "bind buffer");
        return b;
    }
    void destroy(Buffer& b) {
        if (b.mapped)
            vkUnmapMemory(device, b.mem);
        if (b.handle)
            vkDestroyBuffer(device, b.handle, nullptr);
        if (b.mem)
            vkFreeMemory(device, b.mem, nullptr);
        b = {};
    }
    void freeGeometry(Geometry& mesh) {
        if (mesh.page == UINT32_MAX)
            return;
        auto& free = geometryPages[mesh.page].free;
        free.push_back(mesh.allocation);
        std::sort(free.begin(), free.end(),
                  [](const Range& a, const Range& b) { return a.offset < b.offset; });
        size_t out = 0;
        for (const auto range : free) {
            if (out && free[out - 1].offset + free[out - 1].size == range.offset)
                free[out - 1].size += range.size;
            else
                free[out++] = range;
        }
        free.resize(out);
        mesh.page = UINT32_MAX;
        mesh.allocation = {};
    }
    void retireRange(Geometry& mesh) {
        if (mesh.page == UINT32_MAX)
            return;
        if (other.pending) {
            Geometry old;
            old.page = mesh.page;
            old.allocation = mesh.allocation;
            other.retired.push_back(std::move(old));
            mesh.page = UINT32_MAX;
            mesh.allocation = {};
        } else
            freeGeometry(mesh);
        ++mesh.revision;
    }
    void allocateGeometry(Geometry& mesh, VkDeviceSize bytes) {
        bytes = (bytes + 239) / 240 * 240;
        if (mesh.page != UINT32_MAX && mesh.allocation.size >= bytes &&
            geometryPages[mesh.page].stride == mesh.stride)
            return;
        freeGeometry(mesh);
        ++mesh.revision;
        for (uint32_t page = 0;; ++page) {
            if (page == geometryPages.size()) {
                const auto size = std::max<VkDeviceSize>(12 * 1024 * 1024, bytes);
                geometryPages.push_back(
                    {buffer(size,
                            VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT |
                                VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                            true),
                     mesh.stride,
                     {{0, size}}});
            }
            if (geometryPages[page].stride != mesh.stride)
                continue;
            auto& free = geometryPages[page].free;
            for (size_t i = 0; i < free.size(); ++i)
                if (free[i].size >= bytes) {
                    mesh.page = page;
                    mesh.allocation = {free[i].offset, bytes};
                    free[i].offset += bytes;
                    free[i].size -= bytes;
                    if (!free[i].size)
                        free.erase(free.begin() + i);
                    return;
                }
        }
    }
    void destroy(Image& i) {
        if (i.view)
            vkDestroyImageView(device, i.view, nullptr);
        if (i.handle)
            vkDestroyImage(device, i.handle, nullptr);
        if (i.mem)
            vkFreeMemory(device, i.mem, nullptr);
        i = {};
    }
    Image image(uint32_t w, uint32_t h, VkFormat format, VkImageUsageFlags usage, VkImageAspectFlags aspect,
                uint32_t levels = 1, VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT) {
        Image i{};
        VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        info.imageType = VK_IMAGE_TYPE_2D;
        info.format = format;
        info.extent = {w, h, 1};
        info.mipLevels = levels;
        info.arrayLayers = 1;
        info.samples = samples;
        info.tiling = VK_IMAGE_TILING_OPTIMAL;
        info.usage = usage;
        check(vkCreateImage(device, &info, nullptr, &i.handle), "create image");
        VkMemoryRequirements req{};
        vkGetImageMemoryRequirements(device, i.handle, &req);
        VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        alloc.allocationSize = req.size;
        alloc.memoryTypeIndex = memoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        check(vkAllocateMemory(device, &alloc, nullptr, &i.mem), "allocate image");
        check(vkBindImageMemory(device, i.handle, i.mem, 0), "bind image");
        VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        view.image = i.handle;
        view.viewType = VK_IMAGE_VIEW_TYPE_2D;
        view.format = format;
        view.subresourceRange = {aspect, 0, levels, 0, 1};
        check(vkCreateImageView(device, &view, nullptr, &i.view), "create image view");
        return i;
    }
    void wait() {
        if (pending) {
            finishPresent();
            check(vkWaitForFences(device, 1, &frameFence, VK_TRUE, UINT64_MAX), "frame fence");
            pending = false;
        }
        for (auto& mesh : retiredRanges)
            freeGeometry(mesh);
        retiredRanges.clear();
    }
    void begin() {
        wait();
        check(vkResetCommandBuffer(cmd, 0), "reset command buffer");
        VkCommandBufferBeginInfo b{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        b.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        check(vkBeginCommandBuffer(cmd, &b), "begin commands");
    }
    void submit() {
        finishPresent();
        check(vkEndCommandBuffer(cmd), "end commands");
        VkSubmitInfo s{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        s.commandBufferCount = 1;
        s.pCommandBuffers = &cmd;
        check(vkQueueSubmit(queue, 1, &s, VK_NULL_HANDLE), "submit");
        check(vkQueueWaitIdle(queue), "wait for GPU");
    }
    void upload(Buffer& b, const void* data, size_t size, size_t offset = 0) {
        if (!b.mapped)
            check(vkMapMemory(device, b.mem, 0, b.size, 0, &b.mapped), "map buffer");
        memcpy(static_cast<unsigned char*>(b.mapped) + offset, data, size);
    }
    void uploadChanged(Buffer& b, const void* data, size_t size) {
        const auto* bytes = static_cast<const unsigned char*>(data);
        if (b.snapshot.size() != size) {
            upload(b, data, size);
            b.snapshot.assign(bytes, bytes + size);
            return;
        }
        for (size_t offset = 0; offset < size; offset += 4096) {
            const size_t count = std::min<size_t>(4096, size - offset);
            if (memcmp(b.snapshot.data() + offset, bytes + offset, count)) {
                upload(b, bytes + offset, count, offset);
                memcpy(b.snapshot.data() + offset, bytes + offset, count);
            }
        }
    }
    ~Impl() {
        finishPresent(true);
        presenter.reset();
        if (presentDone)
            CloseHandle(presentDone);
        if (device) {
            vkDeviceWaitIdle(device);
            exchangeFrames();
            if (cullPool)
                vkDestroyDescriptorPool(device, cullPool, nullptr);
            destroy(sceneRecords);
            if (bindlessPool)
                vkDestroyDescriptorPool(device, bindlessPool, nullptr);
            if (frameFence)
                vkDestroyFence(device, frameFence, nullptr);
            if (timestamps)
                vkDestroyQueryPool(device, timestamps, nullptr);
            if (acquired)
                vkDestroySemaphore(device, acquired, nullptr);
            if (finished)
                vkDestroySemaphore(device, finished, nullptr);
            if (cameraPool)
                vkDestroyDescriptorPool(device, cameraPool, nullptr);
            destroy(inputs);
            destroy(packets);
            destroy(cameras);
            destroy(models);
            destroy(draws);
            destroy(modelVertices);
            destroy(lights);
            destroy(indirect);
            destroy(vertices);
            destroy(streamIndices);
            destroy(pixels);
            destroy(geometryUpload);
            destroyTargets();
            for (auto& chunk : commandChunks)
                if (chunk.pool)
                    vkDestroyCommandPool(device, chunk.pool, nullptr);
            if (pool)
                vkDestroyCommandPool(device, pool, nullptr);
            exchangeFrames();
            if (postPipeline)
                vkDestroyPipeline(device, postPipeline, nullptr);
            if (postPipelineLayout)
                vkDestroyPipelineLayout(device, postPipelineLayout, nullptr);
            if (postLayout)
                vkDestroyDescriptorSetLayout(device, postLayout, nullptr);
            if (postPool)
                vkDestroyDescriptorPool(device, postPool, nullptr);
            if (postSampler)
                vkDestroySampler(device, postSampler, nullptr);
            if (cullPool)
                vkDestroyDescriptorPool(device, cullPool, nullptr);
            destroy(sceneRecords);
            if (cullPipeline)
                vkDestroyPipeline(device, cullPipeline, nullptr);
            if (bindlessPool)
                vkDestroyDescriptorPool(device, bindlessPool, nullptr);
            if (bindlessLayout)
                vkDestroyDescriptorSetLayout(device, bindlessLayout, nullptr);
            if (cullPipelineLayout)
                vkDestroyPipelineLayout(device, cullPipelineLayout, nullptr);
            if (cullLayout)
                vkDestroyDescriptorSetLayout(device, cullLayout, nullptr);
            for (auto semaphore : presentSemaphores)
                vkDestroySemaphore(device, semaphore, nullptr);
            if (frameFence)
                vkDestroyFence(device, frameFence, nullptr);
            if (timestamps)
                vkDestroyQueryPool(device, timestamps, nullptr);
            if (swapchain)
                vkDestroySwapchainKHR(device, swapchain, nullptr);
            if (acquired)
                vkDestroySemaphore(device, acquired, nullptr);
            if (finished)
                vkDestroySemaphore(device, finished, nullptr);
            for (auto pipeline : pipelines)
                if (pipeline)
                    vkDestroyPipeline(device, pipeline, nullptr);
            if (pipelineLayout)
                vkDestroyPipelineLayout(device, pipelineLayout, nullptr);
            for (auto descriptorPool : descriptorPools)
                vkDestroyDescriptorPool(device, descriptorPool, nullptr);
            if (setLayout)
                vkDestroyDescriptorSetLayout(device, setLayout, nullptr);
            if (cameraPool)
                vkDestroyDescriptorPool(device, cameraPool, nullptr);
            if (cameraLayout)
                vkDestroyDescriptorSetLayout(device, cameraLayout, nullptr);
            destroy(inputs);
            destroy(packets);
            destroy(cameras);
            destroy(models);
            destroy(draws);
            destroy(modelVertices);
            destroy(lights);
            destroy(indirect);
            for (auto s : sampler)
                if (s)
                    vkDestroySampler(device, s, nullptr);
            for (auto& t : textures) {
                for (auto& staging : t.staging)
                    destroy(staging);
                destroy(t.image);
            }
            destroy(vertices);
            destroy(streamIndices);
            destroy(pixels);
            destroy(geometryUpload);
            for (auto& page : geometryPages)
                destroy(page.buffer);
            destroyTargets();
            if (pass)
                vkDestroyRenderPass(device, pass, nullptr);
            for (auto& chunk : commandChunks)
                if (chunk.pool)
                    vkDestroyCommandPool(device, chunk.pool, nullptr);
            if (pool)
                vkDestroyCommandPool(device, pool, nullptr);
            vkDestroyDevice(device, nullptr);
        }
        if (surface)
            vkDestroySurfaceKHR(instance, surface, nullptr);
        if (instance && vkDestroyInstance)
            vkDestroyInstance(instance, nullptr);
        if (loader)
            FreeLibrary(loader);
    }
};
VulkanRenderer::VulkanRenderer() : p(new Impl) {}
VulkanRenderer::~VulkanRenderer() = default;
const char* VulkanRenderer::deviceName() const {
    if (gl) return gl->deviceName();
    return p->properties.deviceName;
}
uint32_t VulkanRenderer::width() const {
    if (gl) return gl->width();
    return p->width;
}
uint32_t VulkanRenderer::height() const {
    if (gl) return gl->height();
    return p->height;
}
void VulkanRenderer::setVsync(bool enabled) {
    if (gl) return gl->setVsync(enabled);
    if (p->vsync != enabled) {
        p->vsync = enabled;
        p->presentModeDirty = true;
    }
}
void VulkanRenderer::setLogicalSize(float width, float height) {
    if (gl) return gl->setLogicalSize(width, height);
    p->logicalWidth = width;
    p->logicalHeight = height;
}
void VulkanRenderer::resize(uint32_t width, uint32_t height) {
    if (gl) return gl->resize(width, height);
    auto& v = *p;
    if (!width || !height || (width == v.width && height == v.height))
        return;
    v.finishPresent();
    check(v.vkDeviceWaitIdle(v.device), "resize render target");
    v.exchangeFrames();
    v.destroyTargets();
    v.destroy(v.pixels);
    v.exchangeFrames();
    v.destroyTargets();
    v.destroy(v.pixels);
    v.width = width;
    v.height = height;
    v.createTargets();
}
void VulkanRenderer::setAntialiasing(uint32_t samples, bool fxaa) {
    if (gl) return;
    auto& v = *p;
    uint32_t supported = 1;
    for (uint32_t n = 2; n <= v.maxSamples; n *= 2)
        if (n <= samples)
            supported = n;
    v.requestedSamples = supported;
    v.requestedFxaa = supported == 1 && fxaa && v.fxaaAvailable;
}
void VulkanRenderer::setTextureFiltering(bool trilinear, float anisotropy) {
    if (gl) return gl->setTextureFiltering(trilinear, anisotropy);
    auto& v = *p;
    v.requestedTrilinear = trilinear || anisotropy > 1;
    v.requestedAnisotropy = std::clamp(anisotropy, 1.f, v.anisotropyLimit);
}
uint32_t VulkanRenderer::maxMultisampling() const {
    if (gl) return 1;
    return p->maxSamples;
}
float VulkanRenderer::maxAnisotropy() const {
    if (gl) return gl->maxAnisotropy();
    return p->anisotropyLimit;
}
bool VulkanRenderer::fxaaSupported() const {
    if (gl) return false;
    return p->fxaaAvailable;
}
void VulkanRenderer::initializeVulkan(uint32_t width, uint32_t height, void* nativeWindow) {
    auto& v = *p;
    if (v.instance)
        throw std::runtime_error("Renderer already initialized");
    if (!width || !height)
        throw std::runtime_error("Invalid render dimensions");
    v.width = width;
    v.height = height;
    v.window = static_cast<HWND>(nativeWindow);
    v.loader = LoadLibraryExW(L"vulkan-1.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!v.loader)
        throw std::runtime_error("Vulkan runtime missing");
    v.getProc =
        reinterpret_cast<PFN_vkGetInstanceProcAddr>(GetProcAddress(v.loader, "vkGetInstanceProcAddr"));
    if (!v.getProc)
        throw std::runtime_error("Invalid Vulkan loader");
    auto create = reinterpret_cast<PFN_vkCreateInstance>(v.getProc(nullptr, "vkCreateInstance"));
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.pApplicationName = "Free-Volt";
    app.pEngineName = "FreeVolt";
    app.apiVersion = VK_API_VERSION_1_0;
    auto enumerateVersion =
        reinterpret_cast<PFN_vkEnumerateInstanceVersion>(v.getProc(nullptr, "vkEnumerateInstanceVersion"));
    uint32_t instanceVersion = VK_API_VERSION_1_0;
    if (enumerateVersion)
        check(enumerateVersion(&instanceVersion), "Vulkan version");
    app.apiVersion = std::min(instanceVersion, uint32_t(VK_API_VERSION_1_2));
    VkInstanceCreateInfo info{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    info.pApplicationInfo = &app;
    const char* instanceExtensions[] = {VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_WIN32_SURFACE_EXTENSION_NAME};
    if (v.window) {
        info.enabledExtensionCount = 2;
        info.ppEnabledExtensionNames = instanceExtensions;
    }
    check(create(&info, nullptr, &v.instance), "create Vulkan instance");
#define LOAD(name)                                                                                           \
    v.name = reinterpret_cast<PFN_##name>(v.getProc(v.instance, #name));                                     \
    if (!v.name)                                                                                             \
        throw std::runtime_error("Missing " #name);
    VK_FUNCTIONS(LOAD)
#undef LOAD
    if (v.window) {
#define LOAD_WSI(name)                                                                                       \
    v.name = reinterpret_cast<PFN_##name>(v.getProc(v.instance, #name));                                     \
    if (!v.name)                                                                                             \
        throw std::runtime_error("Missing " #name);
        WSI_FUNCTIONS(LOAD_WSI)
        v.vkGetPhysicalDeviceSurfacePresentModesKHR =
            reinterpret_cast<PFN_vkGetPhysicalDeviceSurfacePresentModesKHR>(
                v.getProc(v.instance, "vkGetPhysicalDeviceSurfacePresentModesKHR"));
#undef LOAD_WSI
        VkWin32SurfaceCreateInfoKHR surfaceInfo{VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR};
        surfaceInfo.hinstance = GetModuleHandleW(nullptr);
        surfaceInfo.hwnd = v.window;
        check(v.vkCreateWin32SurfaceKHR(v.instance, &surfaceInfo, nullptr, &v.surface),
              "create Win32 Vulkan surface");
    }
    uint32_t count = 0;
    check(v.vkEnumeratePhysicalDevices(v.instance, &count, nullptr), "enumerate GPUs");
    std::vector<VkPhysicalDevice> gpus(count);
    check(v.vkEnumeratePhysicalDevices(v.instance, &count, gpus.data()), "enumerate GPUs");
    // Enumeration order does not imply performance on hybrid GPU machines.
    auto rank = [&](VkPhysicalDevice gpu) {
        VkPhysicalDeviceProperties properties{};
        v.vkGetPhysicalDeviceProperties(gpu, &properties);
        switch (properties.deviceType) {
            case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU:
                return 3;
            case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU:
                return 2;
            case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU:
                return 1;
            default:
                return 0;
        }
    };
    std::stable_sort(gpus.begin(), gpus.end(), [&](auto a, auto b) { return rank(a) > rank(b); });
    for (auto gpu : gpus) {
        uint32_t n = 0;
        v.vkGetPhysicalDeviceQueueFamilyProperties(gpu, &n, nullptr);
        std::vector<VkQueueFamilyProperties> families(n);
        v.vkGetPhysicalDeviceQueueFamilyProperties(gpu, &n, families.data());
        for (uint32_t i = 0; i < n; ++i)
            if (families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) {
                VkBool32 supported = VK_TRUE;
                if (v.surface)
                    check(v.vkGetPhysicalDeviceSurfaceSupportKHR(gpu, i, v.surface, &supported),
                          "surface queue support");
                if (supported) {
                    v.gpu = gpu;
                    v.family = i;
                    v.timestampBits = families[i].timestampValidBits;
                    v.computeQueue = (families[i].queueFlags & VK_QUEUE_COMPUTE_BIT) != 0;
                    break;
                }
            }
        if (v.gpu)
            break;
    }
    if (!v.gpu)
        throw std::runtime_error("No Vulkan graphics queue");
    v.vkGetPhysicalDeviceProperties(v.gpu, &v.properties);
    v.vkGetPhysicalDeviceMemoryProperties(v.gpu, &v.memory);
    float priority = 1;
    VkDeviceQueueCreateInfo qi{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    qi.queueFamilyIndex = v.family;
    qi.queueCount = 1;
    qi.pQueuePriorities = &priority;
    VkDeviceCreateInfo di{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    di.queueCreateInfoCount = 1;
    di.pQueueCreateInfos = &qi;
    VkPhysicalDeviceFeatures supported{}, enabled{};
    v.vkGetPhysicalDeviceFeatures(v.gpu, &supported);
    VkPhysicalDeviceDescriptorIndexingFeatures indexing{
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DESCRIPTOR_INDEXING_FEATURES};
    auto features2 = reinterpret_cast<PFN_vkGetPhysicalDeviceFeatures2>(
        v.getProc(v.instance, "vkGetPhysicalDeviceFeatures2"));
    if (app.apiVersion >= VK_API_VERSION_1_2 && v.properties.apiVersion >= VK_API_VERSION_1_2 && features2 &&
        !std::getenv("FREEVOLT_BOUND_TEXTURES")) {
        VkPhysicalDeviceFeatures2 features{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
        features.pNext = &indexing;
        features2(v.gpu, &features);
        v.bindless = indexing.shaderSampledImageArrayNonUniformIndexing && indexing.runtimeDescriptorArray &&
                     indexing.descriptorBindingPartiallyBound;
    }
    indexing = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DESCRIPTOR_INDEXING_FEATURES};
    if (v.bindless) {
        indexing.shaderSampledImageArrayNonUniformIndexing = VK_TRUE;
        indexing.runtimeDescriptorArray = VK_TRUE;
        indexing.descriptorBindingPartiallyBound = VK_TRUE;
        di.pNext = &indexing;
        v.textureCapacity = std::min({4096u, v.properties.limits.maxPerStageDescriptorSampledImages,
                                      v.properties.limits.maxPerStageDescriptorSamplers,
                                      v.properties.limits.maxDescriptorSetSampledImages,
                                      v.properties.limits.maxDescriptorSetSamplers});
        if (v.textureCapacity < 512) {
            v.bindless = false;
            di.pNext = nullptr;
        }
    }
    v.multiDraw = supported.multiDrawIndirect && supported.drawIndirectFirstInstance &&
                  !std::getenv("FREEVOLT_DIRECT_DRAWS");
    // Without bindless textures the compute pass cannot expand material
    // packets into a single draw. On integrated GPUs its dispatch/barrier and
    // shared-memory traffic compete with rendering and the low-power CPU.
    // Keep indexed multi-draw, but prepare its compact arguments directly.
    const bool compactDraws =
        v.properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU && !v.bindless;
    v.gpuDraws = v.multiDraw && v.computeQueue && (!compactDraws || std::getenv("FREEVOLT_GPU_DRAWS")) &&
                 !std::getenv("FREEVOLT_CPU_DRAWS");
    // Hardware face rejection avoids extra fragment work during camera motion.
    // Keep shader culling opt-in for profiling CPU-heavy command-state changes.
    v.shaderCulling = v.gpuDraws && v.bindless && std::getenv("FREEVOLT_SHADER_CULLING") &&
                      !std::getenv("FREEVOLT_FIXED_CULLING");
    v.hybridCulling = v.shaderCulling && !std::getenv("FREEVOLT_ALL_SHADER_CULLING");
    enabled.multiDrawIndirect = v.multiDraw;
    enabled.drawIndirectFirstInstance = v.multiDraw;
    enabled.samplerAnisotropy = supported.samplerAnisotropy;
    v.anisotropyLimit = supported.samplerAnisotropy ? std::max(1.f, v.properties.limits.maxSamplerAnisotropy) : 1.f;
    const VkSampleCountFlags sampleCounts =
        v.properties.limits.framebufferColorSampleCounts & v.properties.limits.framebufferDepthSampleCounts;
    for (uint32_t n = 2; n <= 8; n *= 2)
        if (sampleCounts & n)
            v.maxSamples = n;
    di.pEnabledFeatures = &enabled;
    const char* deviceExtensions[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
    if (v.surface) {
        di.enabledExtensionCount = 1;
        di.ppEnabledExtensionNames = deviceExtensions;
    }
    check(v.vkCreateDevice(v.gpu, &di, nullptr, &v.device), "create device");
    v.vkGetDeviceQueue(v.device, v.family, 0, &v.queue);
    VkCommandPoolCreateInfo pi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    pi.queueFamilyIndex = v.family;
    pi.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    check(v.vkCreateCommandPool(v.device, &pi, nullptr, &v.pool), "create command pool");
    VkCommandBufferAllocateInfo ca{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    ca.commandPool = v.pool;
    ca.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    ca.commandBufferCount = 1;
    check(v.vkAllocateCommandBuffers(v.device, &ca, &v.cmd), "allocate commands");
    VkFenceCreateInfo fenceInfo{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    check(v.vkCreateFence(v.device, &fenceInfo, nullptr, &v.frameFence), "frame fence");
    if (std::getenv("FREEVOLT_PROFILE") && v.timestampBits) {
        VkQueryPoolCreateInfo query{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
        query.queryType = VK_QUERY_TYPE_TIMESTAMP;
        query.queryCount = 2;
        check(v.vkCreateQueryPool(v.device, &query, nullptr, &v.timestamps), "GPU timing queries");
    }
    v.createRenderPass();
    v.createFxaa();
    v.createTargets();
    VkDescriptorSetLayoutBinding binding{0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1,
                                         VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    li.bindingCount = 1;
    li.pBindings = &binding;
    check(v.vkCreateDescriptorSetLayout(v.device, &li, nullptr, &v.setLayout), "create descriptor layout");
    if (v.bindless) {
        VkDescriptorSetLayoutBinding table{0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, v.textureCapacity,
                                           VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
        VkDescriptorBindingFlags flags = VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT;
        VkDescriptorSetLayoutBindingFlagsCreateInfo flagInfo{
            VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO};
        flagInfo.bindingCount = 1;
        flagInfo.pBindingFlags = &flags;
        VkDescriptorSetLayoutCreateInfo layout{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        layout.pNext = &flagInfo;
        layout.bindingCount = 1;
        layout.pBindings = &table;
        check(v.vkCreateDescriptorSetLayout(v.device, &layout, nullptr, &v.bindlessLayout),
              "bindless texture layout");
    }
    v.growDescriptorPool();
    v.createSamplers();
    VkDescriptorSetLayoutBinding cameraBindings[] = {
        {0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr},
        {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr},
        {2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr},
        {3, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr},
        {4, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr},
        {5, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr}};
    li.bindingCount = 6;
    li.pBindings = cameraBindings;
    check(v.vkCreateDescriptorSetLayout(v.device, &li, nullptr, &v.cameraLayout), "create camera layout");
    VkDescriptorPoolSize cameraSize[] = {{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 5},
                                         {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1}};
    VkDescriptorPoolCreateInfo cameraPool{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    cameraPool.maxSets = 1;
    cameraPool.poolSizeCount = 2;
    cameraPool.pPoolSizes = cameraSize;
    check(v.vkCreateDescriptorPool(v.device, &cameraPool, nullptr, &v.cameraPool), "create camera pool");
    VkDescriptorSetAllocateInfo cameraAlloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    cameraAlloc.descriptorPool = v.cameraPool;
    cameraAlloc.descriptorSetCount = 1;
    cameraAlloc.pSetLayouts = &v.cameraLayout;
    check(v.vkAllocateDescriptorSets(v.device, &cameraAlloc, &v.cameraSet), "allocate camera set");
    VkDescriptorSetLayout layouts[] = {v.bindless ? v.bindlessLayout : v.setLayout, v.cameraLayout};
    VkPushConstantRange ranges[] = {{VK_SHADER_STAGE_VERTEX_BIT, 0, 20},
                                    {VK_SHADER_STAGE_FRAGMENT_BIT, 32, 24}};
    VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pl.setLayoutCount = 2;
    pl.pSetLayouts = layouts;
    pl.pushConstantRangeCount = 2;
    pl.pPushConstantRanges = ranges;
    check(v.vkCreatePipelineLayout(v.device, &pl, nullptr, &v.pipelineLayout), "create pipeline layout");
    const uint8_t white[] = {255, 255, 255, 255};
    createTexture(1, 1, white);
}
uint32_t VulkanRenderer::createTexture(uint32_t width, uint32_t height, const uint8_t* rgba, bool dynamic,
                                       bool smoothAlpha) {
    if (gl) return gl->createTexture(width, height, rgba, dynamic, smoothAlpha);
    auto& v = *p;
    if (!v.device || !width || !height || !rgba)
        throw std::runtime_error("Invalid texture");
    const size_t bytes = size_t(width) * height * 4;
    uint64_t hash = 1469598103934665603ULL;
    for (size_t i = 0; i < bytes; ++i) {
        hash ^= rgba[i];
        hash *= 1099511628211ULL;
    }
    if (!dynamic)
        for (size_t i = 0; i < v.textures.size(); ++i) {
            const auto& t = v.textures[i];
            if (!t.dynamic && t.smoothAlpha == smoothAlpha && t.width == width && t.height == height &&
                t.hash == hash && std::memcmp(t.pixels.data(), rgba, bytes) == 0)
                return uint32_t(i);
        }
    // Minification needs filtered levels, not just bilinear sampling of level zero.
    // Cutouts keep their original coverage. Fonts opt into alpha-aware filtering.
    bool opaque = !dynamic;
    for (size_t i = 3; i < bytes && opaque; i += 4)
        opaque = rgba[i] == 255;
    std::vector<uint8_t> upload(rgba, rgba + bytes);
    std::vector<VkBufferImageCopy> copies;
    uint32_t mw = width, mh = height;
    size_t offset = 0;
    for (uint32_t level = 0;; ++level) {
        VkBufferImageCopy copy{};
        copy.bufferOffset = offset;
        copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, level, 0, 1};
        copy.imageExtent = {mw, mh, 1};
        copies.push_back(copy);
        // Three reductions cover the 6x HD font at small UI sizes without
        // merging neighbouring glyph cells in the atlas at coarse levels.
        if ((!opaque && (!smoothAlpha || dynamic || level >= 3)) || (mw == 1 && mh == 1))
            break;
        uint32_t nw = std::max(1u, mw / 2), nh = std::max(1u, mh / 2);
        size_t next = upload.size();
        upload.resize(next + size_t(nw) * nh * 4);
        for (uint32_t y = 0; y < nh; ++y)
            for (uint32_t x = 0; x < nw; ++x) {
                uint64_t sum[4]{}, weight = 0, count = 0;
                for (uint32_t sy = y * mh / nh; sy < (y + 1) * mh / nh; ++sy)
                    for (uint32_t sx = x * mw / nw; sx < (x + 1) * mw / nw; ++sx) {
                        const auto* pixel = &upload[offset + (size_t(sy) * mw + sx) * 4];
                        const unsigned alphaWeight = smoothAlpha ? pixel[3] : 1;
                        for (unsigned c = 0; c < 3; ++c)
                            sum[c] += pixel[c] * alphaWeight;
                        sum[3] += pixel[3];
                        weight += alphaWeight;
                        ++count;
                    }
                auto* pixel = &upload[next + (size_t(y) * nw + x) * 4];
                for (unsigned c = 0; c < 3; ++c)
                    pixel[c] = weight ? uint8_t((sum[c] + weight / 2) / weight) : 0;
                pixel[3] = uint8_t((sum[3] + count / 2) / count);
            }
        offset = next;
        mw = nw;
        mh = nh;
    }
    v.finishPresent();
    auto stage = v.buffer(upload.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    v.upload(stage, upload.data(), upload.size());
    Impl::Texture tex{};
    tex.width = width;
    tex.height = height;
    tex.hash = hash;
    tex.pixels.assign(rgba, rgba + bytes);
    tex.image = v.image(width, height, VK_FORMAT_R8G8B8A8_UNORM,
                        VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                        VK_IMAGE_ASPECT_COLOR_BIT, uint32_t(copies.size()));
    v.begin();
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.image = tex.image.handle;
    b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, uint32_t(copies.size()), 0, 1};
    b.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    v.vkCmdPipelineBarrier(v.cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0,
                           nullptr, 0, nullptr, 1, &b);
    v.vkCmdCopyBufferToImage(v.cmd, stage.handle, tex.image.handle, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                             uint32_t(copies.size()), copies.data());
    b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    b.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    v.vkCmdPipelineBarrier(v.cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0,
                           nullptr, 0, nullptr, 1, &b);
    v.submit();
    v.destroy(stage);
    if (v.descriptorSetsAvailable < 2)
        v.growDescriptorPool();
    VkDescriptorSetLayout layouts[] = {v.setLayout, v.setLayout};
    VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    alloc.descriptorPool = v.descriptors;
    alloc.descriptorSetCount = 2;
    alloc.pSetLayouts = layouts;
    check(v.vkAllocateDescriptorSets(v.device, &alloc, tex.set), "allocate texture descriptors");
    v.descriptorSetsAvailable -= 2;
    for (unsigned addressing = 0; addressing < 2; ++addressing) {
        VkDescriptorImageInfo image{v.sampler[addressing], tex.image.view,
                                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstSet = tex.set[addressing];
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        write.pImageInfo = &image;
        v.vkUpdateDescriptorSets(v.device, 1, &write, 0, nullptr);
    }
    tex.dynamic = dynamic;
    tex.smoothAlpha = smoothAlpha;
    v.textures.push_back(std::move(tex));
    return uint32_t(v.textures.size() - 1);
}
void VulkanRenderer::updateTexture(uint32_t id, const uint8_t* rgba) {
    if (gl) return gl->updateTexture(id, rgba);
    auto& v = *p;
    if (id >= v.textures.size() || !rgba || !v.textures[id].dynamic)
        throw std::runtime_error("Invalid dynamic texture");
    auto& t = v.textures[id];
    t.pixels.assign(rgba, rgba + size_t(t.width) * t.height * 4);
    t.dirty = true;
}
void VulkanRenderer::setBackgroundColor(uint32_t rgb) {
    if (gl) return gl->setBackgroundColor(rgb);
    p->backgroundColor = rgb;
}
uint32_t VulkanRenderer::createGeometry(const std::vector<VulkanVertex>& vertices) {
    if (gl) return gl->createGeometry(vertices);
    if (vertices.empty())
        return 0;
    auto& v = *p;
    size_t id = 1;
    for (; id < v.geometry.size() && v.geometry[id].count; ++id) {
    }
    // Reserve allocation headroom for textures and transient upload storage.
    // Schoolstunt exhausts 1024 slots during its opening camera alone. Allow
    // larger scenes on capable drivers, retaining the hardware allocation guard.
    // Large tracks can continue through the streaming path after this limit.
    static const size_t testLimit = [] {
        const char* value = std::getenv("FREEVOLT_TEST_GEOMETRY_LIMIT");
        return value ? std::max<size_t>(1, std::strtoul(value, nullptr, 10)) : size_t(8193);
    }();
    if (id >= std::min({size_t(8193), size_t(v.properties.limits.maxMemoryAllocationCount / 4), testLimit}))
        return 0;
    if (id == v.geometry.size())
        v.geometry.emplace_back();
    updateGeometry(uint32_t(id), vertices);
    return uint32_t(id);
}
void VulkanRenderer::updateGeometry(uint32_t id, const std::vector<VulkanVertex>& vertices) {
    if (gl) return gl->updateGeometry(id, vertices);
    auto& v = *p;
    if (!id || id >= v.geometry.size() || vertices.empty())
        throw std::runtime_error("Invalid geometry update");
    // CPU scene preparation must not wait for the previous GPU frame when a
    // light changes. Coalesce updates and touch GPU resources at render's fence.
    auto& mesh = v.geometry[id];
    if (!mesh.queued) {
        v.pendingGeometry.push_back(id);
        mesh.queued = true;
    }
    mesh.count = vertices.size();
    mesh.pendingVertices.clear();
    mesh.pendingIndices.clear();
    float low[3] = {vertices[0].x, vertices[0].y, vertices[0].z}, high[3] = {low[0], low[1], low[2]};
    bool world = true;
    for (const auto& vertex : vertices) {
        const float xyz[] = {vertex.x, vertex.y, vertex.z};
        world = world && vertex.rhw == 0;
        for (int axis = 0; axis < 3; ++axis) {
            low[axis] = std::min(low[axis], xyz[axis]);
            high[axis] = std::max(high[axis], xyz[axis]);
        }
    }
    for (int axis = 0; axis < 3; ++axis) {
        mesh.centre[axis] = (low[axis] + high[axis]) * .5f;
        mesh.extent[axis] = (high[axis] - low[axis]) * .5f + .01f;
    }
    mesh.centre[3] = world ? 1.f : 0.f;
    // Flat open addressing avoids one heap allocation per vertex when a newly
    // visible model is promoted. Equality remains bit-exact, including seams.
    size_t slots = 16;
    while (slots < vertices.size() * 2)
        slots *= 2;
    v.uniqueVertexTable.assign(slots, UINT32_MAX);
    mesh.pendingVertices.reserve(vertices.size());
    mesh.pendingIndices.resize(vertices.size());
    for (size_t i = 0; i < vertices.size(); ++i) {
        const auto& vertex = vertices[i];
        uint32_t hash = 2166136261u;
        for (size_t word = 0; word < sizeof(vertex) / 4; ++word) {
            uint32_t bits;
            memcpy(&bits, reinterpret_cast<const unsigned char*>(&vertex) + word * 4, 4);
            hash = (hash ^ bits) * 16777619u;
        }
        hash ^= hash >> 16;
        hash *= 0x7feb352du;
        hash ^= hash >> 15;
        hash *= 0x846ca68bu;
        hash ^= hash >> 16;
        size_t slot = hash & (slots - 1);
        while (v.uniqueVertexTable[slot] != UINT32_MAX &&
               memcmp(&mesh.pendingVertices[v.uniqueVertexTable[slot]], &vertex, sizeof(vertex)))
            slot = (slot + 1) & (slots - 1);
        auto& index = v.uniqueVertexTable[slot];
        if (index == UINT32_MAX) {
            index = uint32_t(mesh.pendingVertices.size());
            mesh.pendingVertices.push_back(vertex);
        }
        mesh.pendingIndices[i] = index;
    }
}
void VulkanRenderer::prepareBatch(VulkanBatch& batch) {
    if (gl) { batch.record = batch.packet = 0; return; }
    auto& v = *p;
    batch.record = 0;
    if (!batch.geometry || !batch.count)
        return;
    if (batch.geometry >= v.geometry.size())
        throw std::runtime_error("Invalid retained batch geometry");
    auto& mesh = v.geometry[batch.geometry];
    if (batch.first > mesh.count || batch.count > mesh.count - batch.first)
        throw std::runtime_error("Invalid retained batch range");
    for (auto id : mesh.records)
        if (v.records[id].range[0] == batch.count && v.records[id].range[3] == batch.first) {
            batch.record = id;
            return;
        }
    const auto id = v.freeRecords.empty() ? uint32_t(v.records.size()) : v.freeRecords.back();
    if (v.freeRecords.empty()) {
        v.records.emplace_back();
        v.recordGeometry.push_back(0);
    } else
        v.freeRecords.pop_back();
    v.recordGeometry[id] = batch.geometry;
    auto& record = v.records[id];
    record.range = {batch.count, uint32_t(mesh.indexOffset / 4) + batch.first,
                    uint32_t(mesh.allocation.offset / mesh.stride), batch.first};
    record.centre = mesh.centre;
    record.extent = mesh.extent;
    mesh.records.push_back(id);
    batch.record = id;
    ++v.recordRevision;
}
void VulkanRenderer::prepareBatches(std::vector<VulkanBatch>& batches) {
    if (gl) return;
    auto& v = *p;
    static const bool disabled = std::getenv("FREEVOLT_CPU_PACKETS") != nullptr;
    if (!v.gpuDraws || !v.bindless || disabled)
        return;
    size_t out = 0;
    for (size_t first = 0; first < batches.size();) {
        auto batch = batches[first];
        size_t end = first + 1;
        if (batch.geometry && !batch.packet)
            for (; end < batches.size() &&
                   end - first < std::min(512u, v.properties.limits.maxDrawIndirectCount);
                 ++end) {
                const auto& b = batches[end];
                if (b.packet || b.geometry != batch.geometry || b.blend != batch.blend ||
                    b.depthTest != batch.depthTest || b.depthWrite != batch.depthWrite ||
                    (!v.shaderCulling && b.cull != batch.cull) || b.alphaRef != batch.alphaRef ||
                    b.alphaModulate != batch.alphaModulate || b.camera != batch.camera ||
                    b.model != batch.model)
                    break;
            }
        if (end - first >= 2) {
            for (size_t i = first; i < end; ++i)
                prepareBatch(batches[i]);
            for (auto range : v.geometry[batch.geometry].packets) {
                if (v.packetRecords[range.first][0] != end - first)
                    continue;
                bool same = true;
                for (size_t i = first; i < end; ++i) {
                    const auto& source = batches[i];
                    const std::array<uint32_t, 2> key = {source.record,
                                                         source.texture * 2 + uint32_t(source.wrap) |
                                                             (v.shaderCulling ? source.cull << 24 : 0)};
                    if (v.packetRecords[range.first + 1 + i - first] != key) {
                        same = false;
                        break;
                    }
                }
                if (same) {
                    batch.packet = range.first;
                    break;
                }
            }
            if (!batch.packet) {
                const uint32_t size = uint32_t(end - first + 1);
                uint32_t at = uint32_t(v.packetRecords.size()), capacity = size;
                auto free = std::find_if(v.freePackets.begin(), v.freePackets.end(),
                                         [&](auto range) { return range.second >= size; });
                if (free != v.freePackets.end()) {
                    at = free->first;
                    capacity = free->second;
                    v.freePackets.erase(free);
                } else {
                    v.packetRecords.resize(at + size);
                    v.packetSources.resize(at + size);
                }
                v.packetRecords[at] = {size - 1, batch.geometry};
                for (size_t i = first; i < end; ++i) {
                    auto source = batches[i];
                    v.packetRecords[at + 1 + i - first] = {source.record,
                                                           source.texture * 2 + uint32_t(source.wrap) |
                                                               (v.shaderCulling ? source.cull << 24 : 0)};
                    v.packetSources[at + 1 + i - first] = source;
                }
                v.geometry[batch.geometry].packets.push_back({at, capacity});
                ++v.packetRevision;
                batch.packet = at;
            }
            // A uniform packet can still use hardware face rejection. Only
            // mixed windings need per-draw shader rejection inside one command.
            if (v.hybridCulling)
                for (size_t i = first + 1; i < end; ++i)
                    if (batches[i].cull != batch.cull) batch.cull = 0;
        }
        batches[out++] = batch;
        first = end;
    }
    batches.resize(out);
}
void VulkanRenderer::destroyGeometry(uint32_t id) {
    if (gl) return gl->destroyGeometry(id);
    auto& v = *p;
    if (!id || id >= v.geometry.size())
        return;
    if (v.recording) {
        v.submit();
        v.recording = false;
    }
    v.wait();
    auto& mesh = v.geometry[id];
    ++mesh.revision;
    v.retireRange(mesh);
    std::vector<VulkanVertex>().swap(mesh.pendingVertices);
    std::vector<uint32_t>().swap(mesh.pendingIndices);
    mesh.count = 0;
    mesh.dirty = false;
    for (auto record : mesh.records) {
        v.records[record] = {};
        v.recordGeometry[record] = 0;
        v.freeRecords.push_back(record);
    }
    mesh.records.clear();
    ++v.recordRevision;
    for (auto range : mesh.packets) {
        v.packetRecords[range.first] = {};
        v.freePackets.push_back(range);
    }
    mesh.packets.clear();
    ++v.packetRevision;
}
void VulkanRenderer::retireGeometry(uint32_t id) {
    if (gl) return gl->retireGeometry(id);
    if (id)
        p->retiredGeometry.push_back(id);
}
void VulkanRenderer::releaseRetiredGeometry() {
    if (gl) return gl->releaseRetiredGeometry();
    for (auto id : p->retiredGeometry)
        destroyGeometry(id);
    p->retiredGeometry.clear();
}
void VulkanRenderer::render(const std::vector<VulkanVertex>& inputVertices,
                            const std::vector<VulkanBatch>& submitted) {
    if (gl) return gl->render(inputVertices, submitted);
    static CpuProfile<7> timing("render",
                                {"validation", "fences", "metadata", "upload", "transfer", "commands", "presentJoin"});
    timing.begin();
    auto& v = *p;
    if (!v.device)
        throw std::runtime_error("Renderer not initialized");
    // Descriptor-capacity fallback must also expand any packets retained while
    // bindless was available. Source records preserve exact material order.
    const bool expand =
        (!v.gpuDraws || !v.bindless || v.textures.size() * 2 > v.textureCapacity) &&
        std::any_of(submitted.begin(), submitted.end(), [](const VulkanBatch& b) { return b.packet != 0; });
    v.expandedBatches.clear();
    if (expand)
        for (const auto& b : submitted) {
            if (b.packet) {
                if (b.packet >= v.packetRecords.size() || v.packetRecords[b.packet][1] != b.geometry)
                    throw std::runtime_error("Invalid draw packet");
                for (uint32_t n = 0; n < v.packetRecords[b.packet][0]; ++n) {
                    auto source = v.packetSources[b.packet + 1 + n];
                    source.camera = b.camera;
                    source.model = b.model;
                    source.alphaRef = b.alphaRef;
                    source.alphaModulate = b.alphaModulate;
                    std::copy(b.scissor, b.scissor + 4, source.scissor);
                    std::copy(b.clipCorner, b.clipCorner + 2, source.clipCorner);
                    source.clear = n ? 0 : b.clear;
                    v.expandedBatches.push_back(source);
                }
            } else
                v.expandedBatches.push_back(b);
        }
    const auto& inputBatches = expand ? v.expandedBatches : submitted;
    // Reject invalid draws before consuming pending uploads into the arena.
    for (const auto& b : inputBatches) {
        if (b.packet && (b.packet >= v.packetRecords.size() || v.packetRecords[b.packet][1] != b.geometry))
            throw std::runtime_error("Invalid draw packet");
        if (b.geometry >= v.geometry.size())
            throw std::runtime_error("Invalid retained geometry");
        const size_t count = b.geometry ? v.geometry[b.geometry].count : inputVertices.size();
        if (b.first > count || b.count > count - b.first || b.count % 3 || b.texture >= v.textures.size())
            throw std::runtime_error("Invalid Vulkan draw batch: geometry=" + std::to_string(b.geometry) +
                                     " first=" + std::to_string(b.first) + " count=" + std::to_string(b.count) +
                                     " available=" + std::to_string(count) + " texture=" +
                                     std::to_string(b.texture) + " textures=" + std::to_string(v.textures.size()));
    }
    static const bool originalStreams = std::getenv("FREEVOLT_UNPACKED_STREAMS") != nullptr;
    const bool packed = !originalStreams && compactStreamDraws(inputBatches,
                                                               v.streamIndexScratch, v.compactedBatches);
    const auto& vertices = inputVertices;
    const auto& batches = packed ? v.compactedBatches : inputBatches;
    const size_t chunkSize = v.gpuDraws ? 512 : 128;
    v.chunkRanges.clear();
    v.batchChunks.resize(batches.size());
    for (size_t first = 0; first < batches.size();) {
        const size_t last = std::min(batches.size(), first + chunkSize);
        for (size_t i = first; i < last; ++i)
            v.batchChunks[i] = v.chunkRanges.size();
        v.chunkRanges.emplace_back(first, last);
        first = last;
    }
    timing.mark(0);
    // A Win32 present can send synchronous messages while holding driver locks.
    // Keep CPU scene preparation parallel, but service those messages before
    // entering the driver again, including before the first fence status query.
    v.finishPresent();
    timing.mark(6);
    v.applyGraphicsSettings();
    if (v.advanceFrame) {
        if (v.vkGetFenceStatus(v.device, v.frameFence) == VK_SUCCESS)
            v.pending = false;
        else
            v.exchangeFrames();
        v.advanceFrame = false;
    }
    v.prepareFrame();
    v.wait();
    if (v.other.pending && v.vkGetFenceStatus(v.device, v.other.fence) == VK_SUCCESS) {
        v.other.pending = false;
        for (auto& mesh : v.other.retired)
            v.freeGeometry(mesh);
        v.other.retired.clear();
    }
    if (v.bindless && v.textures.size() * 2 > v.textureCapacity) {
        v.finishPresent();
        check(v.vkDeviceWaitIdle(v.device), "texture table fallback wait");
        v.bindless = false;
        for (auto& pipeline : v.pipelines) {
            if (pipeline)
                v.vkDestroyPipeline(v.device, pipeline, nullptr);
            pipeline = VK_NULL_HANDLE;
        }
        v.vkDestroyPipelineLayout(v.device, v.pipelineLayout, nullptr);
        v.pipelineLayout = VK_NULL_HANDLE;
        VkDescriptorSetLayout layouts[] = {v.setLayout, v.cameraLayout};
        VkPushConstantRange ranges[] = {{VK_SHADER_STAGE_VERTEX_BIT, 0, 20},
                                        {VK_SHADER_STAGE_FRAGMENT_BIT, 32, 24}};
        VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pl.setLayoutCount = 2;
        pl.pSetLayouts = layouts;
        pl.pushConstantRangeCount = 2;
        pl.pPushConstantRanges = ranges;
        check(v.vkCreatePipelineLayout(v.device, &pl, nullptr, &v.pipelineLayout),
              "texture table fallback layout");
        ++v.bufferRevision;
        ++v.other.revision;
    }
    if (v.bindless && v.boundTextures != v.textures.size()) {
        if (!v.bindlessPool) {
            VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, v.textureCapacity};
            VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
            pi.maxSets = 1;
            pi.poolSizeCount = 1;
            pi.pPoolSizes = &size;
            check(v.vkCreateDescriptorPool(v.device, &pi, nullptr, &v.bindlessPool), "bindless pool");
            VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
            ai.descriptorPool = v.bindlessPool;
            ai.descriptorSetCount = 1;
            ai.pSetLayouts = &v.bindlessLayout;
            check(v.vkAllocateDescriptorSets(v.device, &ai, &v.bindlessSet), "bindless set");
        }
        std::vector<VkDescriptorImageInfo> images;
        images.reserve(v.textures.size() * 2);
        for (const auto& texture : v.textures)
            for (auto sampler : v.sampler)
                images.push_back({sampler, texture.image.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL});
        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstSet = v.bindlessSet;
        write.dstBinding = 0;
        write.descriptorCount = uint32_t(images.size());
        write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        write.pImageInfo = images.data();
        v.vkUpdateDescriptorSets(v.device, 1, &write, 0, nullptr);
        v.boundTextures = v.textures.size();
        ++v.bufferRevision;
    }
    timing.mark(1);
    // Camera values change without invalidating retained draw commands. Only
    // their compact, per-frame slot assignments participate in command reuse.
    auto& cameraValues = v.cameraScratch;
    cameraValues.clear();
    auto& modelValues = v.modelScratch;
    modelValues.resize(1);
    modelValues[0] = {};
    auto& vertexValues = v.attributeScratch;
    vertexValues.resize(1);
    vertexValues[0] = {};
    auto& lightValues = v.lightScratch;
    lightValues.resize(1);
    lightValues[0] = {};
    auto& vertexOffsets = v.vertexOffsetScratch;
    vertexOffsets.clear();
    auto& modelIndices = v.modelIndexScratch;
    modelIndices.clear();
    auto& lightOffsets = v.lightOffsetScratch;
    lightOffsets.clear();
    auto& drawValues = v.drawScratch;
    drawValues.resize(batches.size());
    std::fill(drawValues.begin(), drawValues.end(), std::array<uint32_t, 8>{});
    auto& cameraIndices = v.cameraIndexScratch;
    cameraIndices.clear();
    cameraIndices.reserve(batches.size());
    cameraValues.reserve(8);
    auto& cameraKeys = v.cameraKeyScratch;
    cameraKeys.clear();
    auto& cameraUses = v.cameraUseScratch;
    cameraUses.clear();
    v.drawStarts.resize(batches.size());
    v.drawCounts.resize(batches.size());
    uint32_t outputDraws = 0;
    for (size_t index = 0; index < batches.size(); ++index) {
        v.drawStarts[index] = outputDraws;
        v.drawCounts[index] = batches[index].packet ? v.packetRecords[batches[index].packet][0] : 1;
        outputDraws += v.drawCounts[index];
        drawValues[index][6] = v.drawStarts[index];
        drawValues[index][7] = batches[index].packet;
        const auto* camera = batches[index].camera;
        auto found = std::find(cameraKeys.begin(), cameraKeys.end(), camera);
        const size_t cameraIndex = found - cameraKeys.begin();
        if (found == cameraKeys.end()) {
            cameraKeys.push_back(camera);
            cameraUses.push_back(0);
            cameraValues.emplace_back();
            if (camera)
                memcpy(cameraValues.back().data(), camera->values, sizeof(camera->values));
        }
        ++cameraUses[cameraIndex];
        drawValues[index][0] = uint32_t(cameraIndex);
        cameraIndices.push_back(uint32_t(cameraIndex));
        drawValues[index][2] = batches[index].texture * 2 + unsigned(batches[index].wrap) |
                               (v.shaderCulling ? batches[index].cull << 24 : 0);
        // A metadata bit selects the native canvas shader path without a model
        // SSBO read for every vertex of ordinary world/model geometry.
        if (batches[index].model && batches[index].model->values[27] == 5.f)
            drawValues[index][2] |= 1u << 26;
        memcpy(&drawValues[index][4], &batches[index].alphaRef, 4);
        const float modulate = float(batches[index].alphaModulate);
        memcpy(&drawValues[index][5], &modulate, 4);
        const auto record = batches[index].record;
        drawValues[index][3] = record < v.records.size() &&
                                       v.recordGeometry[record] == batches[index].geometry &&
                                       v.records[record].range[0] == batches[index].count &&
                                       v.records[record].range[3] == batches[index].first
                                   ? record
                                   : 0;
        if (batches[index].model) {
            const auto* model = batches[index].model;
            auto inserted = modelIndices.intern(model, uint32_t(modelValues.size()));
            if (inserted.second) {
                modelValues.emplace_back();
                std::copy(model->values, model->values + 48, modelValues.back().data());
                if (model->vertices) {
                    auto retained = v.retainedAttributeOffsets.find(model->vertices.get());
                    if (retained == v.retainedAttributeOffsets.end() && model->retainVertices &&
                        v.retainedAttributeValues.size() + model->vertices->size() <= v.attributeReserve) {
                        const uint32_t at = uint32_t(v.retainedAttributeValues.size());
                        v.retainedAttributeValues.insert(v.retainedAttributeValues.end(),
                                                         model->vertices->begin(), model->vertices->end());
                        retained =
                            v.retainedAttributeOffsets
                                .emplace(model->vertices.get(), Impl::AttributeEntry{model->vertices, at})
                                .first;
                    }
                    if (retained != v.retainedAttributeOffsets.end())
                        modelValues.back()[35] = float(retained->second.offset);
                    else {
                        auto offset =
                            vertexOffsets.intern(model->vertices.get(), uint32_t(vertexValues.size()));
                        if (offset.second)
                            vertexValues.insert(vertexValues.end(), model->vertices->begin(),
                                                model->vertices->end());
                        modelValues.back()[35] = float(v.attributeReserve + offset.first);
                    }
                }
                if (model->lights && !model->lights->empty()) {
                    auto offset = lightOffsets.intern(model->lights.get(), uint32_t(lightValues.size()));
                    modelValues.back()[32] = float(offset.first);
                    modelValues.back()[47] = float(model->lights->size());
                    if (offset.second)
                        lightValues.insert(lightValues.end(), model->lights->begin(), model->lights->end());
                } else
                    modelValues.back()[47] = 0;
            }
            drawValues[index][1] = inserted.first;
        }
    }
    // Fixed-capacity slabs keep later indirect command offsets stable when an
    // earlier particle or model changes its draw count. Only growing slabs move.
    if (v.gpuDraws) {
        const size_t chunks = v.chunkRanges.size();
        if (v.drawSlabs.size() < chunks)
            v.drawSlabs.resize(chunks);
        outputDraws = 0;
        for (size_t chunk = 0; chunk < chunks; ++chunk) {
            const auto [first, last] = v.chunkRanges[chunk];
            uint32_t count = 0;
            for (size_t i = first; i < last; ++i)
                count += v.drawCounts[i];
            auto& slab = v.drawSlabs[chunk];
            if (slab.second < count) {
                uint32_t capacity = 512;
                while (capacity < count)
                    capacity *= 2;
                slab = {v.drawSlabExtent, capacity};
                v.drawSlabExtent += capacity;
                ++v.bufferRevision;
                ++v.other.revision;
            }
            uint32_t at = slab.first;
            for (size_t i = first; i < last; ++i) {
                v.drawStarts[i] = at;
                drawValues[i][6] = at;
                at += v.drawCounts[i];
            }
            outputDraws = std::max(outputDraws, at);
        }
    }
    // The dominant world camera gets the uniform-buffer fast path; the sky or
    // UI being submitted first must not force every world vertex through SSBOs.
    if (!cameraUses.empty()) {
        const uint32_t primary =
            uint32_t(std::max_element(cameraUses.begin(), cameraUses.end()) - cameraUses.begin());
        if (primary) {
            std::swap(cameraValues[0], cameraValues[primary]);
            for (size_t i = 0; i < cameraIndices.size(); ++i) {
                auto& index = cameraIndices[i];
                if (index == primary)
                    index = 0;
                else if (index == 0)
                    index = primary;
                drawValues[i][0] = index;
            }
        }
    }
    timing.mark(2);
    const size_t cameraBytes = std::max<size_t>(80, cameraValues.size() * 80);
    if (v.cameras.size < cameraBytes) {
        const auto capacity = std::max<VkDeviceSize>(cameraBytes, v.cameras.size * 2 + 4096);
        v.destroy(v.cameras);
        v.cameras =
            v.buffer(capacity, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
        VkDescriptorBufferInfo info{v.cameras.handle, 0, capacity};
        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstSet = v.cameraSet;
        write.dstBinding = 0;
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        write.pBufferInfo = &info;
        v.vkUpdateDescriptorSets(v.device, 1, &write, 0, nullptr);
        info.range = 80;
        write.dstBinding = 3;
        write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        v.vkUpdateDescriptorSets(v.device, 1, &write, 0, nullptr);
        // Updating a non-update-after-bind descriptor invalidates recorded uses.
        ++v.bufferRevision;
    }
    const size_t modelBytes = modelValues.size() * sizeof(modelValues[0]);
    if (v.models.size < modelBytes) {
        const auto capacity = std::max<VkDeviceSize>(modelBytes, v.models.size * 2 + 4096);
        v.destroy(v.models);
        v.models = v.buffer(capacity, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        VkDescriptorBufferInfo info{v.models.handle, 0, capacity};
        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstSet = v.cameraSet;
        write.dstBinding = 1;
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        write.pBufferInfo = &info;
        v.vkUpdateDescriptorSets(v.device, 1, &write, 0, nullptr);
        ++v.bufferRevision;
    }
    v.uploadChanged(v.models, modelValues.data(), modelBytes);
    const size_t lightBytes = lightValues.size() * sizeof(lightValues[0]);
    if (v.lights.size < lightBytes) {
        const auto capacity = std::max<VkDeviceSize>(lightBytes, v.lights.size * 2 + 4096);
        v.destroy(v.lights);
        v.lights = v.buffer(capacity, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        VkDescriptorBufferInfo info{v.lights.handle, 0, capacity};
        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstSet = v.cameraSet;
        write.dstBinding = 5;
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        write.pBufferInfo = &info;
        v.vkUpdateDescriptorSets(v.device, 1, &write, 0, nullptr);
        ++v.bufferRevision;
    }
    v.uploadChanged(v.lights, lightValues.data(), lightBytes);
    const size_t attributeBytes = (v.attributeReserve + vertexValues.size()) * sizeof(vertexValues[0]);
    if (v.modelVertices.size < attributeBytes) {
        const auto capacity = std::max<VkDeviceSize>(attributeBytes, v.modelVertices.size * 2 + 65536);
        v.destroy(v.modelVertices);
        v.modelVertices = v.buffer(capacity, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        v.cachedAttributeCount = 0;
        VkDescriptorBufferInfo info{v.modelVertices.handle, 0, capacity};
        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstSet = v.cameraSet;
        write.dstBinding = 4;
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        write.pBufferInfo = &info;
        v.vkUpdateDescriptorSets(v.device, 1, &write, 0, nullptr);
        ++v.bufferRevision;
    }
    if (v.cachedAttributeCount < v.retainedAttributeValues.size()) {
        v.upload(v.modelVertices, v.retainedAttributeValues.data() + v.cachedAttributeCount,
                 (v.retainedAttributeValues.size() - v.cachedAttributeCount) * 32,
                 v.cachedAttributeCount * 32);
        v.cachedAttributeCount = v.retainedAttributeValues.size();
    }
    v.upload(v.modelVertices, vertexValues.data(), vertexValues.size() * 32, v.attributeReserve * 32);
    const size_t drawBytes = std::max<size_t>(32, size_t(outputDraws) * 32);
    if (v.draws.size < drawBytes) {
        const auto capacity = std::max<VkDeviceSize>(drawBytes, v.draws.size * 2 + 4096);
        v.destroy(v.draws);
        v.draws = v.buffer(capacity, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, v.gpuDraws);
        VkDescriptorBufferInfo info{v.draws.handle, 0, capacity};
        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstSet = v.cameraSet;
        write.dstBinding = 2;
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        write.pBufferInfo = &info;
        v.vkUpdateDescriptorSets(v.device, 1, &write, 0, nullptr);
        ++v.bufferRevision;
    }
    if (v.gpuDraws) {
        const size_t inputBytes = std::max<size_t>(32, drawValues.size() * 32);
        if (v.inputs.size < inputBytes) {
            const auto capacity = std::max<VkDeviceSize>(inputBytes, v.inputs.size * 2 + 4096);
            v.destroy(v.inputs);
            v.inputs = v.buffer(capacity, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
            v.cullBuffers = {};
        }
        if (!drawValues.empty())
            v.uploadChanged(v.inputs, drawValues.data(), drawValues.size() * 32);
    } else if (!drawValues.empty())
        v.uploadChanged(v.draws, drawValues.data(), drawValues.size() * 32);
    if (!cameraValues.empty())
        v.upload(v.cameras, cameraValues.data(), cameraValues.size() * 80);
    if (v.timestampRecorded) {
        uint64_t ticks[2]{};
        const VkResult timing = v.vkGetQueryPoolResults(v.device, v.timestamps, 0, 2, sizeof(ticks), ticks,
                                                       sizeof(uint64_t), VK_QUERY_RESULT_64_BIT);
        // Profiling must never stall or fail a frame when a timestamp is not ready.
        if (timing != VK_NOT_READY)
            check(timing, "GPU timing results");
        if (timing == VK_SUCCESS) {
            const uint64_t mask = v.timestampBits == 64 ? UINT64_MAX : (uint64_t(1) << v.timestampBits) - 1;
            v.gpuMilliseconds +=
                double((ticks[1] - ticks[0]) & mask) * v.properties.limits.timestampPeriod / 1000000.0;
            if (++v.gpuSamples == 600) {
                printf("GPU render=%.3f ms/frame\n", v.gpuMilliseconds / v.gpuSamples);
                v.gpuSamples = 0;
                v.gpuMilliseconds = 0;
            }
        }
        v.timestampRecorded = false;
    }
    // One persistently mapped transfer arena serves every mesh. The frame fence
    // protects its previous contents; individual meshes never allocate/free
    // staging memory as they enter view or their lighting changes.
    VkDeviceSize uploadBytes = 0;
    for (auto id : v.pendingGeometry) {
        const auto& mesh = v.geometry[id];
        uploadBytes +=
            mesh.pendingVertices.size() * mesh.stride + mesh.pendingIndices.size() * sizeof(uint32_t);
    }
    if (uploadBytes > v.geometryUpload.size) {
        const auto capacity = std::max<VkDeviceSize>(uploadBytes, v.geometryUpload.size * 2 + 1048576);
        v.destroy(v.geometryUpload);
        v.geometryUpload = v.buffer(capacity, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    }
    VkDeviceSize uploadOffset = 0;
    for (auto id : v.pendingGeometry) {
        auto& mesh = v.geometry[id];
        if (mesh.pendingVertices.empty())
            continue;
        const bool firstUpload = mesh.page == UINT32_MAX;
        const size_t bytes = mesh.pendingVertices.size() * mesh.stride;
        const size_t indexBytes = mesh.pendingIndices.size() * sizeof(uint32_t);
        if (v.other.pending)
            v.retireRange(mesh);
        v.allocateGeometry(mesh, bytes + indexBytes);
        if (mesh.vertexBytes != bytes)
            ++mesh.revision;
        mesh.vertexBytes = bytes;
        mesh.indexOffset = mesh.allocation.offset + bytes;
        for (auto id : mesh.records) {
            auto& record = v.records[id];
            record.range[1] = uint32_t(mesh.indexOffset / 4) + record.range[3];
            record.range[2] = uint32_t(mesh.allocation.offset / mesh.stride);
            record.centre = mesh.centre;
            record.extent = mesh.extent;
        }
        if (!mesh.records.empty())
            ++v.recordRevision;
        mesh.uploadOffset = uploadOffset;
        if (mesh.stride == sizeof(VulkanVertex))
            v.upload(v.geometryUpload, mesh.pendingVertices.data(), bytes, size_t(uploadOffset));
        else {
            if (!v.geometryUpload.mapped)
                check(v.vkMapMemory(v.device, v.geometryUpload.mem, 0, v.geometryUpload.size, 0,
                                    &v.geometryUpload.mapped),
                      "map geometry upload");
            auto* target = static_cast<unsigned char*>(v.geometryUpload.mapped) + uploadOffset;
            for (const auto& vertex : mesh.pendingVertices) {
                memcpy(target, &vertex, 48);
                target += 48;
            }
        }
        uploadOffset += bytes;
        v.upload(v.geometryUpload, mesh.pendingIndices.data(), indexBytes, size_t(uploadOffset));
        uploadOffset += indexBytes;
        mesh.pendingVertices.clear();
        mesh.pendingIndices.clear();
        mesh.dirty = true;
        if (firstUpload) {
            std::vector<VulkanVertex>().swap(mesh.pendingVertices);
            std::vector<uint32_t>().swap(mesh.pendingIndices);
        }
    }
    timing.mark(3);
    if (!v.pipelines[0]) {
        VkShaderModule shaders[2]{};
        VkShaderModuleCreateInfo sm{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        sm.codeSize = sizeof(legacy_vert);
        sm.pCode = legacy_vert;
        check(v.vkCreateShaderModule(v.device, &sm, nullptr, &shaders[0]), "vertex shader");
        sm.codeSize = v.bindless ? sizeof(bindless_frag) : sizeof(legacy_frag);
        sm.pCode = v.bindless ? bindless_frag : legacy_frag;
        check(v.vkCreateShaderModule(v.device, &sm, nullptr, &shaders[1]), "fragment shader");
        VkPipelineShaderStageCreateInfo stages[2]{};
        for (int i = 0; i < 2; ++i) {
            stages[i].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            stages[i].stage = i ? VK_SHADER_STAGE_FRAGMENT_BIT : VK_SHADER_STAGE_VERTEX_BIT;
            stages[i].module = shaders[i];
            stages[i].pName = "main";
        }
        VkVertexInputBindingDescription bind{0, sizeof(VulkanVertex), VK_VERTEX_INPUT_RATE_VERTEX};
        VkVertexInputAttributeDescription attrs[] = {{0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 0},
                                                     {1, 0, VK_FORMAT_R8G8B8A8_UNORM, 16},
                                                     {2, 0, VK_FORMAT_R32G32_SFLOAT, 20},
                                                     {3, 0, VK_FORMAT_R8G8B8A8_UNORM, 28},
                                                     {4, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 32}};
        VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        vi.vertexBindingDescriptionCount = 1;
        vi.pVertexBindingDescriptions = &bind;
        vi.vertexAttributeDescriptionCount = 5;
        vi.pVertexAttributeDescriptions = attrs;
        VkPipelineInputAssemblyStateCreateInfo ia{
            VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkViewport viewport{0, 0, float(v.width), float(v.height), 0, 1};
        VkRect2D scissor{{0, 0}, {v.width, v.height}};
        VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        vp.viewportCount = 1;
        vp.pViewports = &viewport;
        vp.scissorCount = 1;
        vp.pScissors = &scissor;
        VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        rs.polygonMode = VK_POLYGON_MODE_FILL;
        rs.cullMode = VK_CULL_MODE_NONE;
        rs.frontFace = VK_FRONT_FACE_CLOCKWISE;
        rs.lineWidth = 1;
        VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        ms.rasterizationSamples = VkSampleCountFlagBits(v.msaaSamples);
        VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
        ds.depthCompareOp = VK_COMPARE_OP_GREATER_OR_EQUAL;
        VkPipelineColorBlendAttachmentState blend{};
        blend.colorWriteMask = 15;
        blend.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
        blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        blend.colorBlendOp = VK_BLEND_OP_ADD;
        blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        blend.alphaBlendOp = VK_BLEND_OP_ADD;
        VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        cb.attachmentCount = 1;
        cb.pAttachments = &blend;
        VkGraphicsPipelineCreateInfo gp{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        gp.stageCount = 2;
        gp.pStages = stages;
        gp.pVertexInputState = &vi;
        gp.pInputAssemblyState = &ia;
        gp.pViewportState = &vp;
        gp.pRasterizationState = &rs;
        gp.pMultisampleState = &ms;
        gp.pDepthStencilState = &ds;
        gp.pColorBlendState = &cb;
        gp.layout = v.pipelineLayout;
        gp.renderPass = v.pass;
        VkDynamicState dynamicStates[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        dynamic.dynamicStateCount = 2;
        dynamic.pDynamicStates = dynamicStates;
        gp.pDynamicState = &dynamic;
        VkSpecializationMapEntry entry{0, 0, sizeof(uint32_t)};
        uint32_t worldOnly = 0;
        VkSpecializationInfo specialization{1, &entry, sizeof(worldOnly), &worldOnly};
        stages[0].pSpecializationInfo = &specialization;

        for (unsigned i = 0; i < 96; ++i) {
            worldOnly = i / 48;
            rs.cullMode = (i % 48) / 16 == 0   ? VK_CULL_MODE_NONE
                          : (i % 48) / 16 == 1 ? VK_CULL_MODE_BACK_BIT
                                               : VK_CULL_MODE_FRONT_BIT;
            unsigned mode = i & 3;
            blend.blendEnable = mode != 0;
            blend.srcColorBlendFactor = mode == 3   ? VK_BLEND_FACTOR_ZERO
                                        : mode == 2 ? VK_BLEND_FACTOR_ONE
                                                    : VK_BLEND_FACTOR_SRC_ALPHA;
            blend.dstColorBlendFactor = mode == 3   ? VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR
                                        : mode == 2 ? VK_BLEND_FACTOR_ONE
                                                    : VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
            ds.depthTestEnable = !!(i & 4);
            ds.depthWriteEnable = !!(i & 8);
            check(v.vkCreateGraphicsPipelines(v.device, VK_NULL_HANDLE, 1, &gp, nullptr, &v.pipelines[i]),
                  "create graphics pipeline");
        }
        for (auto s : shaders)
            v.vkDestroyShaderModule(v.device, s, nullptr);
    }
    VkDeviceSize bytes = vertices.size() * sizeof(VulkanVertex);
    if (bytes > v.vertices.size) {
        auto capacity = std::max<VkDeviceSize>(bytes, v.vertices.size * 2 + 1048576);
        ++v.bufferRevision;
        v.destroy(v.vertices);
        v.vertices = v.buffer(capacity, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    }
    if (bytes)
        v.upload(v.vertices, vertices.data(), size_t(bytes));
    if (packed) {
        const VkDeviceSize indexBytes = v.streamIndexScratch.size() * sizeof(uint32_t);
        if (indexBytes > v.streamIndices.size) {
            const auto capacity = std::max<VkDeviceSize>(indexBytes, v.streamIndices.size * 2 + 65536);
            v.destroy(v.streamIndices);
            v.streamIndices = v.buffer(capacity, VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
            ++v.bufferRevision;
        }
        v.upload(v.streamIndices, v.streamIndexScratch.data(), size_t(indexBytes));
    }
    v.begin();
    if (v.timestamps) {
        v.vkCmdResetQueryPool(v.cmd, v.timestamps, 0, 2);
        v.vkCmdWriteTimestamp(v.cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, v.timestamps, 0);
    }
    bool geometryUploaded = false;
    for (auto id : v.pendingGeometry)
        if (auto& mesh = v.geometry[id]; mesh.dirty) {
            VkBufferCopy copy{mesh.uploadOffset, mesh.allocation.offset,
                              mesh.vertexBytes + mesh.count * sizeof(uint32_t)};
            v.vkCmdCopyBuffer(v.cmd, v.geometryUpload.handle, v.geometryPages[mesh.page].buffer.handle, 1,
                              &copy);
            mesh.dirty = false;
            geometryUploaded = true;
        }
    for (auto id : v.pendingGeometry)
        v.geometry[id].queued = false;
    v.pendingGeometry.clear();
    if (geometryUploaded) {
        VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_INDEX_READ_BIT;
        v.vkCmdPipelineBarrier(v.cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT, 0,
                               1, &barrier, 0, nullptr, 0, nullptr);
    }
    // Coalesce repeated updates of a ripple atlas. The previous frame fence has
    // completed, so its persistent staging storage is safe to overwrite here.
    for (auto& t : v.textures)
        if (t.dirty) {
            auto& staging = t.staging[v.frameIndex];
            if (!staging.handle)
                staging = v.buffer(t.pixels.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
            v.upload(staging, t.pixels.data(), t.pixels.size());
            VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
            b.image = t.image.handle;
            b.oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            b.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
            b.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            v.vkCmdPipelineBarrier(v.cmd, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                                   VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
            VkBufferImageCopy copy{};
            copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            copy.imageExtent = {t.width, t.height, 1};
            v.vkCmdCopyBufferToImage(v.cmd, staging.handle, t.image.handle,
                                     VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
            b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            b.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
            v.vkCmdPipelineBarrier(v.cmd, VK_PIPELINE_STAGE_TRANSFER_BIT,
                                   VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
            t.dirty = false;
        }
    timing.mark(4);

    static CpuProfile<3> commandTiming("commandWork", {"indirect", "keys", "record"});
    commandTiming.begin();
    auto compatible = [&](const VulkanBatch& a, const VulkanBatch& b) {
        return (a.model == nullptr) == (b.model == nullptr) && (v.bindless || a.texture == b.texture) &&
               a.blend == b.blend && a.depthTest == b.depthTest && a.depthWrite == b.depthWrite &&
               (v.shaderCulling || a.cull == b.cull) && (v.bindless || a.wrap == b.wrap) && !b.clear &&
               std::equal(a.viewport, a.viewport + 4, b.viewport) &&
               std::equal(a.scissor, a.scissor + 4, b.scissor) &&
               std::equal(a.clipCorner, a.clipCorner + 2, b.clipCorner);
    };
    // Logical-space scissor rectangles map to framebuffer pixels; empty means the whole target.
    auto scissorRect = [&](const VulkanBatch& batch) {
        VkRect2D rect{{0, 0}, {v.width, v.height}};
        const float* s = batch.scissor;
        if (s[2] <= s[0] || s[3] <= s[1])
            return rect;
        const float sx = float(v.width) / (v.logicalWidth ? v.logicalWidth : float(v.width));
        const float sy = float(v.height) / (v.logicalHeight ? v.logicalHeight : float(v.height));
        const auto clampX = [&](float x) { return int32_t(std::clamp(std::lround(x * sx), 0L, long(v.width))); };
        const auto clampY = [&](float y) { return int32_t(std::clamp(std::lround(y * sy), 0L, long(v.height))); };
        const int32_t x0 = clampX(s[0]), y0 = clampY(s[1]), x1 = clampX(s[2]), y1 = clampY(s[3]);
        rect.offset = {x0, y0};
        rect.extent = {uint32_t(std::max(0, x1 - x0)), uint32_t(std::max(0, y1 - y0))};
        return rect;
    };
    auto& drawArguments = v.argumentScratch;
    const size_t argumentBytes = size_t(outputDraws) * sizeof(VkDrawIndexedIndirectCommand);
    if (v.multiDraw && argumentBytes && v.indirect.size < argumentBytes) {
        const auto capacity = std::max<VkDeviceSize>(argumentBytes, v.indirect.size * 2 + 65536);
        v.destroy(v.indirect);
        v.indirect =
            v.buffer(capacity, VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        ++v.bufferRevision;
    }
    if (v.gpuDraws) {
        // Compute overwrites retained records; only record-less fallback ranges
        // need host commands. Streamed draws never read the indirect buffer.
        for (size_t i = 0; i < batches.size(); ++i)
            if (batches[i].geometry && !batches[i].packet && !drawValues[i][3]) {
                const auto& mesh = v.geometry[batches[i].geometry];
                const VkDrawIndexedIndirectCommand command{
                    batches[i].count, 1, uint32_t(mesh.indexOffset / 4) + batches[i].first,
                    int32_t(mesh.allocation.offset / mesh.stride), v.drawStarts[i]};
                v.upload(v.indirect, &command, sizeof(command), v.drawStarts[i] * sizeof(command));
            }
    } else {
        drawArguments.resize(batches.size());
        std::fill(drawArguments.begin(), drawArguments.end(), VkDrawIndexedIndirectCommand{});
        for (size_t i = 0; i < batches.size(); ++i)
            if (batches[i].geometry) {
                const auto& mesh = v.geometry[batches[i].geometry];
                drawArguments[i] = {batches[i].count, 1, uint32_t(mesh.indexOffset / 4) + batches[i].first,
                                    int32_t(mesh.allocation.offset / mesh.stride), uint32_t(i)};
            }
        // Consecutive identical mesh ranges can be instanced without reordering any
        // transparent primitive. Each instance reads its own camera/data record.
        for (size_t i = 0; !v.gpuDraws && i < batches.size(); ++i)
            if (batches[i].geometry) {
                size_t j = i + 1;
                for (; j < batches.size() && j / 128 == i / 128; ++j) {
                    if (batches[j].geometry != batches[i].geometry || batches[j].first != batches[i].first ||
                        batches[j].count != batches[i].count || cameraIndices[j] != cameraIndices[i] ||
                        !compatible(batches[i], batches[j]))
                        break;
                    ++drawArguments[i].instanceCount;
                    drawArguments[j].instanceCount = 0;
                }
                i = j - 1;
            }
        if (v.multiDraw && argumentBytes)
            v.upload(v.indirect, drawArguments.data(), argumentBytes);
    }
    if (v.gpuDraws && argumentBytes) {
        if (!v.cullPipeline) {
            VkDescriptorSetLayoutBinding bindings[6]{};
            for (unsigned i = 0; i < 6; ++i)
                bindings[i] = {i, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
            VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
            li.bindingCount = 6;
            li.pBindings = bindings;
            check(v.vkCreateDescriptorSetLayout(v.device, &li, nullptr, &v.cullLayout), "cull layout");
            VkPushConstantRange range{VK_SHADER_STAGE_COMPUTE_BIT, 0, 12};
            VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
            pl.setLayoutCount = 1;
            pl.pSetLayouts = &v.cullLayout;
            pl.pushConstantRangeCount = 1;
            pl.pPushConstantRanges = &range;
            check(v.vkCreatePipelineLayout(v.device, &pl, nullptr, &v.cullPipelineLayout),
                  "cull pipeline layout");
            VkShaderModule module;
            VkShaderModuleCreateInfo sm{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
            sm.codeSize = sizeof(cull_comp);
            sm.pCode = cull_comp;
            check(v.vkCreateShaderModule(v.device, &sm, nullptr, &module), "cull shader");
            VkComputePipelineCreateInfo pi{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
            pi.layout = v.cullPipelineLayout;
            pi.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
            pi.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
            pi.stage.module = module;
            pi.stage.pName = "main";
            const auto result =
                v.vkCreateComputePipelines(v.device, VK_NULL_HANDLE, 1, &pi, nullptr, &v.cullPipeline);
            v.vkDestroyShaderModule(v.device, module, nullptr);
            check(result, "cull pipeline");
        }
        if (!v.cullPool) {
            VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 6};
            VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
            pi.maxSets = 1;
            pi.poolSizeCount = 1;
            pi.pPoolSizes = &size;
            check(v.vkCreateDescriptorPool(v.device, &pi, nullptr, &v.cullPool), "cull descriptor pool");
            VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
            ai.descriptorPool = v.cullPool;
            ai.descriptorSetCount = 1;
            ai.pSetLayouts = &v.cullLayout;
            check(v.vkAllocateDescriptorSets(v.device, &ai, &v.cullSet), "cull descriptor set");
        }
        const size_t recordBytes = v.records.size() * sizeof(Impl::DrawRecord);
        if (v.sceneRecords.size < recordBytes) {
            const auto capacity = std::max<VkDeviceSize>(recordBytes, v.sceneRecords.size * 2 + 65536);
            v.destroy(v.sceneRecords);
            v.sceneRecords = v.buffer(capacity, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
            v.uploadedRecords = 0;
            v.cullBuffers = {};
        }
        if (v.uploadedRecords != v.recordRevision) {
            v.uploadChanged(v.sceneRecords, v.records.data(), recordBytes);
            v.uploadedRecords = v.recordRevision;
        }
        const size_t packetBytes = v.packetRecords.size() * sizeof(v.packetRecords[0]);
        if (v.packets.size < packetBytes) {
            const auto capacity = std::max<VkDeviceSize>(packetBytes, v.packets.size * 2 + 65536);
            v.destroy(v.packets);
            v.packets = v.buffer(capacity, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
            v.uploadedPackets = 0;
            v.cullBuffers = {};
        }
        if (v.uploadedPackets != v.packetRevision) {
            v.uploadChanged(v.packets, v.packetRecords.data(), packetBytes);
            v.uploadedPackets = v.packetRevision;
        }
        const std::array<VkBuffer, 6> handles = {v.sceneRecords.handle, v.draws.handle,   v.indirect.handle,
                                                 v.cameras.handle,      v.packets.handle, v.inputs.handle};
        if (v.cullBuffers != handles || v.cullBufferRevision != v.bufferRevision) {
            VkDescriptorBufferInfo infos[6]{};
            VkWriteDescriptorSet writes[6]{};
            for (unsigned i = 0; i < 6; ++i) {
                infos[i] = {handles[i], 0, VK_WHOLE_SIZE};
                writes[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
                writes[i].dstSet = v.cullSet;
                writes[i].dstBinding = i;
                writes[i].descriptorCount = 1;
                writes[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
                writes[i].pBufferInfo = &infos[i];
            }
            v.vkUpdateDescriptorSets(v.device, 6, writes, 0, nullptr);
            v.cullBuffers = handles;
            v.cullBufferRevision = v.bufferRevision;
        }
        struct {
            float width, height;
            uint32_t count;
        } params{v.logicalWidth ? v.logicalWidth : float(v.width),
                 v.logicalHeight ? v.logicalHeight : float(v.height), uint32_t(batches.size())};
        v.vkCmdBindPipeline(v.cmd, VK_PIPELINE_BIND_POINT_COMPUTE, v.cullPipeline);
        v.vkCmdBindDescriptorSets(v.cmd, VK_PIPELINE_BIND_POINT_COMPUTE, v.cullPipelineLayout, 0, 1,
                                  &v.cullSet, 0, nullptr);
        v.vkCmdPushConstants(v.cmd, v.cullPipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(params),
                             &params);
        v.vkCmdDispatch(v.cmd, (params.count + 63) / 64, 1, 1);
        VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_INDIRECT_COMMAND_READ_BIT | VK_ACCESS_SHADER_READ_BIT;
        v.vkCmdPipelineBarrier(v.cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                               VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT, 0,
                               1, &barrier, 0, nullptr, 0, nullptr);
    }
    VkClearValue clear[3]{};
    clear[0].color = {{((v.backgroundColor >> 16) & 255) / 255.f, ((v.backgroundColor >> 8) & 255) / 255.f,
                       (v.backgroundColor & 255) / 255.f, 1}};
    clear[1].depthStencil = {0, 0};
    VkRenderPassBeginInfo begin{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
    begin.renderPass = v.pass;
    begin.framebuffer = v.frame;
    begin.renderArea.extent = {v.width, v.height};
    begin.clearValueCount = v.msaaSamples > 1 ? 3 : 2;
    begin.pClearValues = clear;
    auto recordDraws = [&](VkCommandBuffer commands, size_t first, size_t last) {
        VkViewport viewport{0, 0, float(v.width), float(v.height), 0, 1};
        VkRect2D scissor{{0, 0}, {v.width, v.height}};
        v.vkCmdSetViewport(commands, 0, 1, &viewport);
        v.vkCmdSetScissor(commands, 0, 1, &scissor);
        if (bytes) {
            VkDeviceSize offset = 0;
            v.vkCmdBindVertexBuffers(commands, 0, 1, &v.vertices.handle, &offset);
        }
        float screen[] = {v.logicalWidth ? v.logicalWidth : float(v.width),
                          v.logicalHeight ? v.logicalHeight : float(v.height)};
        v.vkCmdPushConstants(commands, v.pipelineLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, 8, screen);
        v.vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, v.pipelineLayout, 1, 1,
                                  &v.cameraSet, 0, nullptr);
        if (v.bindless)
            v.vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, v.pipelineLayout, 0, 1,
                                      &v.bindlessSet, 0, nullptr);
        unsigned lastState = UINT32_MAX, lastTexture = UINT32_MAX, lastGeometry = UINT32_MAX;
        VkRect2D lastScissor = scissor;
        VkViewport lastViewport = viewport;
        float lastClip[6]{};
        bool haveClip = false;
        static const bool cacheDrawRegions = std::getenv("FREEVOLT_RECALCULATE_DRAW_REGIONS") == nullptr;
        // Most emitted draws share their view and inset. Reuse the pixel-space
        // values instead of rounding/scaling identical logical rectangles again.
        // Keep this local to a recording task: each secondary buffer starts with
        // independent dynamic state, and clear-only batches must update it too.
        const VulkanBatch* lastRegionBatch = nullptr;
        VkRect2D region = scissor;
        float clip[6]{};

        for (size_t index = first; index < last; ++index) {
            const auto& batch = batches[index];
            if (!cacheDrawRegions || !lastRegionBatch ||
                memcmp(batch.viewport, lastRegionBatch->viewport, sizeof(batch.viewport))) {
                const auto* vp = batch.viewport;
                VkViewport target = vp[2] > 0 ? VkViewport{vp[0] * v.width, vp[1] * v.height,
                    vp[2] * v.width, vp[3] * v.height, 0, 1} : VkViewport{0, 0, float(v.width), float(v.height), 0, 1};
                if (memcmp(&target, &lastViewport, sizeof(target))) {
                    v.vkCmdSetViewport(commands, 0, 1, &target);
                    lastViewport = target;
                }
            }
            if (!cacheDrawRegions || !lastRegionBatch ||
                memcmp(batch.scissor, lastRegionBatch->scissor, sizeof(batch.scissor)) ||
                memcmp(batch.clipCorner, lastRegionBatch->clipCorner, sizeof(batch.clipCorner))) {
                region = scissorRect(batch);
                const float pixelX = float(v.width) / (v.logicalWidth ? v.logicalWidth : float(v.width));
                const float pixelY = float(v.height) / (v.logicalHeight ? v.logicalHeight : float(v.height));
                const float scaledClip[] = {batch.scissor[0] * pixelX, batch.scissor[1] * pixelY,
                                      batch.scissor[2] * pixelX, batch.scissor[3] * pixelY,
                                      batch.clipCorner[0] * pixelX, batch.clipCorner[1] * pixelY};
                memcpy(clip, scaledClip, sizeof(clip));
                if (!haveClip || memcmp(lastClip, clip, sizeof(clip))) {
                    v.vkCmdPushConstants(commands, v.pipelineLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 32, sizeof(clip), clip);
                    memcpy(lastClip, clip, sizeof(clip));
                    haveClip = true;
                }
                if (memcmp(&region, &lastScissor, sizeof(region))) {
                    v.vkCmdSetScissor(commands, 0, 1, &region);
                    lastScissor = region;
                }
            }
            lastRegionBatch = &batch;
            if ((batch.clear & VulkanClearRegion) && region.extent.width && region.extent.height) {
                VkClearAttachment targets[2]{};
                targets[0].aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
                targets[0].colorAttachment = 0;
                targets[0].clearValue.color = {{((batch.clear >> 16) & 255) / 255.f,
                                                ((batch.clear >> 8) & 255) / 255.f, (batch.clear & 255) / 255.f, 1}};
                targets[1].aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
                targets[1].clearValue.depthStencil = {0, 0}; // Reversed depth: zero is far.
                VkClearRect rect{region, 0, 1};
                const bool depthOnly = (batch.clear & VulkanClearDepthOnly) != 0;
                if (clip[4] > 0 && clip[5] > 0) {
                    // Preserve the main scene outside the inset's diagonal corners.
                    std::vector<VkClearRect> rows;
                    rows.reserve(region.extent.height);
                    for (uint32_t row = 0; row < region.extent.height; ++row) {
                        const int y = region.offset.y + int(row);
                        const float edge = std::min(y + .5f - clip[1], clip[3] - y - .5f);
                        const float cut = std::max(0.f, 1.f - edge / clip[5]) * clip[4];
                        const int x0 = std::max(region.offset.x, int(std::ceil(clip[0] + cut - .5f)));
                        const int x1 = std::min(region.offset.x + int(region.extent.width),
                                                int(std::floor(clip[2] - cut - .5f)) + 1);
                        if (x1 > x0) rows.push_back({{{x0, y}, {uint32_t(x1 - x0), 1}}, 0, 1});
                    }
                    if (!rows.empty())
                        v.vkCmdClearAttachments(commands, depthOnly ? 1 : 2, targets + (depthOnly ? 1 : 0),
                                                 uint32_t(rows.size()), rows.data());
                } else {
                    v.vkCmdClearAttachments(commands, depthOnly ? 1 : 2, targets + (depthOnly ? 1 : 0), 1, &rect);
                }
            }
            const uint32_t page = batch.geometry ? v.geometry[batch.geometry].page : UINT32_MAX - 1;
            if (lastGeometry != page) {
                const auto& buffer = batch.geometry ? v.geometryPages[page].buffer : v.vertices;
                VkDeviceSize offset = 0;
                v.vkCmdBindVertexBuffers(commands, 0, 1, &buffer.handle, &offset);
                if (batch.geometry)
                    v.vkCmdBindIndexBuffer(commands, buffer.handle, 0, VK_INDEX_TYPE_UINT32);
                else if (packed)
                    v.vkCmdBindIndexBuffer(commands, v.streamIndices.handle, 0, VK_INDEX_TYPE_UINT32);
                lastGeometry = page;
            }

            size_t end = index + 1;
            unsigned cull = v.shaderCulling && !v.hybridCulling ? 0 : batch.cull;
            if (batch.geometry && v.multiDraw) {
                while (end < last && (!v.gpuDraws || v.batchChunks[end] == v.batchChunks[index]) &&
                       v.drawStarts[end] + v.drawCounts[end] - v.drawStarts[index] <=
                           v.properties.limits.maxDrawIndirectCount &&
                       batches[end].geometry && v.geometry[batches[end].geometry].page == page &&
                       compatible(batch, batches[end])) {
                    if (v.hybridCulling && batches[end].cull != cull) cull = 0;
                    ++end;
                }
            }
            unsigned state = (batch.blend | (batch.depthTest ? 4 : 0) | (batch.depthWrite ? 8 : 0)) +
                             16 * cull + (batch.model ? 0 : 48);
            if (state != lastState) {
                v.vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, v.pipelines[state]);
                lastState = state;
            }
            const unsigned textureKey = batch.texture * 2 + unsigned(batch.wrap);
            if (!v.bindless && textureKey != lastTexture) {
                v.vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, v.pipelineLayout, 0, 1,
                                          &v.textures[batch.texture].set[batch.wrap ? 1 : 0], 0, nullptr);
                lastTexture = textureKey;
            }
            if (batch.geometry) {
                if (v.multiDraw) {
                    if (v.gpuDraws || end - index >= 4) {
                        v.vkCmdDrawIndexedIndirect(commands, v.indirect.handle,
                                                   v.drawStarts[index] * sizeof(VkDrawIndexedIndirectCommand),
                                                   v.drawStarts[end - 1] + v.drawCounts[end - 1] -
                                                       v.drawStarts[index],
                                                   sizeof(VkDrawIndexedIndirectCommand));
                        index = end - 1;
                    } else {
                        const auto& args = drawArguments[index];
                        if (args.instanceCount)
                            v.vkCmdDrawIndexed(commands, args.indexCount, args.instanceCount, args.firstIndex,
                                               args.vertexOffset, args.firstInstance);
                    }
                } else {
                    const auto& args = drawArguments[index];
                    if (args.instanceCount)
                        v.vkCmdDrawIndexed(commands, args.indexCount, args.instanceCount, args.firstIndex,
                                           args.vertexOffset, args.firstInstance);
                }
            } else if (packed)
                v.vkCmdDrawIndexed(commands, batch.count, 1, batch.first, 0, v.drawStarts[index]);
            else
                v.vkCmdDraw(commands, batch.count, 1, batch.first, v.drawStarts[index]);
        }
    };
    static const bool inlineCommands = std::getenv("FREEVOLT_INLINE_COMMANDS") != nullptr;
    commandTiming.mark(0);
    if (inlineCommands) {
        commandTiming.mark(1);
        v.vkCmdBeginRenderPass(v.cmd, &begin, VK_SUBPASS_CONTENTS_INLINE);
        recordDraws(v.cmd, 0, batches.size());
    } else {
        const size_t chunkCount = v.chunkRanges.size();
        if (v.commandChunks.size() < chunkCount)
            v.commandChunks.resize(chunkCount);
        auto& commands = v.commandScratch;
        commands.resize(chunkCount);
        v.commandKeys.clear();
        v.commandKeys.reserve(batches.size());
        v.commandKeyRanges.resize(chunkCount);
        for (size_t chunkIndex = 0; chunkIndex < chunkCount; ++chunkIndex) {
            const auto [chunkFirst, chunkLast] = v.chunkRanges[chunkIndex];
            const size_t keyFirst = v.commandKeys.size();
            for (size_t j = chunkFirst; j < chunkLast;) {
                const auto& b = batches[j];
                const bool indirect = v.gpuDraws && b.geometry;
                size_t end = j + 1;
                unsigned cull = v.shaderCulling && !v.hybridCulling ? 0 : b.cull;
                if (indirect) {
                    const auto page = v.geometry[b.geometry].page;
                    while (end < chunkLast &&
                           v.drawStarts[end] + v.drawCounts[end] - v.drawStarts[j] <=
                               v.properties.limits.maxDrawIndirectCount &&
                           batches[end].geometry && v.geometry[batches[end].geometry].page == page &&
                           compatible(b, batches[end])) {
                        if (v.hybridCulling && batches[end].cull != cull) cull = 0;
                        ++end;
                    }
                }
                const auto revision = indirect ? uint64_t(0) : v.geometry[b.geometry].revision;
                // Indirect commands contain no mesh range or material identity.
                // Store one key for the emitted multi-draw, not its GPU-expanded
                // members. Their camera/material/range changes live in GPU buffers.
                Impl::CommandKey key = {indirect ? v.drawStarts[j] : b.first,
                                    indirect ? v.drawStarts[end - 1] + v.drawCounts[end - 1] - v.drawStarts[j] : b.count,
                                    v.bindless ? 0 : b.texture,
                                    indirect ? v.geometry[b.geometry].page + 1 : b.geometry,
                                    b.blend | (uint32_t(b.depthTest) << 2) | (uint32_t(b.depthWrite) << 3) |
                                        (cull << 4) |
                                        (uint32_t(!v.bindless && b.wrap) << 8) |
                                        (uint32_t(b.model == nullptr) << 9) |
                                        (uint32_t(packed && !b.geometry) << 10),
                                    0,
                                    0,
                                    indirect ? 0 : v.drawStarts[j],
                                    uint32_t(revision),
                                    uint32_t(revision >> 32),
                                    0,
                                    0,
                                    0,
                                    0,
                                    b.clear};
                memcpy(&key[10], b.scissor, sizeof(b.scissor));
                memcpy(&key[15], b.clipCorner, sizeof(b.clipCorner));
                memcpy(&key[17], b.viewport, sizeof(b.viewport));
                v.commandKeys.push_back(key);
                j = end;
            }
            v.commandKeyRanges[chunkIndex] = {keyFirst, v.commandKeys.size()};
        }
        const float screen[] = {v.logicalWidth ? v.logicalWidth : float(v.width),
                                v.logicalHeight ? v.logicalHeight : float(v.height)};
        auto reusable = [&](size_t i) {
            auto& chunk = v.commandChunks[i];
            const auto [first, last] = v.commandKeyRanges[i];
            return chunk.revision == v.bufferRevision && chunk.width == v.width && chunk.height == v.height &&
                   memcmp(screen, chunk.screen, sizeof(screen)) == 0 && chunk.keys.size() == last - first &&
                   memcmp(chunk.keys.data(), v.commandKeys.data() + first,
                          (last - first) * sizeof(Impl::CommandKey)) == 0;
        };
        auto recordChunk = [&](size_t i) {
            auto& chunk = v.commandChunks[i];
            const auto [first, last] = v.chunkRanges[i];
            {
                if (!chunk.cmd) {
                    VkCommandPoolCreateInfo pool{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
                    pool.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
                    pool.queueFamilyIndex = v.family;
                    check(v.vkCreateCommandPool(v.device, &pool, nullptr, &chunk.pool),
                          "create draw command pool");
                    VkCommandBufferAllocateInfo alloc{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
                    alloc.commandPool = chunk.pool;
                    alloc.level = VK_COMMAND_BUFFER_LEVEL_SECONDARY;
                    alloc.commandBufferCount = 1;
                    check(v.vkAllocateCommandBuffers(v.device, &alloc, &chunk.cmd), "allocate draw commands");
                } else
                    check(v.vkResetCommandBuffer(chunk.cmd, 0), "reset draw commands");
                VkCommandBufferInheritanceInfo inheritance{VK_STRUCTURE_TYPE_COMMAND_BUFFER_INHERITANCE_INFO};
                inheritance.renderPass = v.pass;
                VkCommandBufferBeginInfo info{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
                info.flags = VK_COMMAND_BUFFER_USAGE_RENDER_PASS_CONTINUE_BIT;
                info.pInheritanceInfo = &inheritance;
                check(v.vkBeginCommandBuffer(chunk.cmd, &info), "begin draw commands");
                recordDraws(chunk.cmd, first, last);
                check(v.vkEndCommandBuffer(chunk.cmd), "end draw commands");
                const auto [keyFirst, keyLast] = v.commandKeyRanges[i];
                chunk.keys.assign(v.commandKeys.begin() + keyFirst, v.commandKeys.begin() + keyLast);
                chunk.revision = v.bufferRevision;
                chunk.width = v.width;
                chunk.height = v.height;
                memcpy(chunk.screen, screen, sizeof(screen));
            }
            commands[i] = chunk.cmd;
        };
        // Each task owns its pool: Vulkan forbids concurrent access to a shared pool.
        static const bool serialCommands = std::getenv("FREEVOLT_SERIAL_COMMANDS") != nullptr;
        auto& dirty = v.dirtyScratch;
        dirty.clear();
        for (size_t i = 0; i < chunkCount; ++i) {
            if (reusable(i))
                commands[i] = v.commandChunks[i].cmd;
            else
                dirty.push_back(i);
        }
        commandTiming.mark(1);
        static const bool profileCommandCache = std::getenv("FREEVOLT_PROFILE_DETAIL") != nullptr;
        if (profileCommandCache) {
            static size_t frames = 0, totalChunks = 0, dirtyChunks = 0, totalKeys = 0;
            totalChunks += chunkCount; dirtyChunks += dirty.size(); totalKeys += v.commandKeys.size();
            if (++frames == 600) {
                printf("COMMAND_CACHE frames=%zu chunks=%zu dirty=%zu keys=%zu\n",
                       frames, totalChunks, dirtyChunks, totalKeys);
                frames = totalChunks = dirtyChunks = totalKeys = 0;
            }
        }
        if (v.timestamps) {
            static unsigned frames = 0;
            if (++frames == 600) {
                printf("GPU_SCENE draws=%zu chunks=%zu dirty=%zu models=%zu lights=%zu records=%zu "
                       "bindless=%d compute=%d cameras=%zu inputDraws=%zu streamIndices=%zu commandKeys=%zu\n",
                       batches.size(), chunkCount, dirty.size(), modelValues.size(), lightValues.size(),
                       v.records.size(), int(v.bindless), int(v.gpuDraws), cameraValues.size(),
                       inputBatches.size(), packed ? v.streamIndexScratch.size() : 0, v.commandKeys.size());
                frames = 0;
            }
        }
        static const bool fixedCommands = std::getenv("FREEVOLT_FIXED_COMMANDS") != nullptr;
        // When every chunk changed, recording secondary buffers has no reuse
        // benefit. Keep the cache for stable views and large parallel workloads.
        // Periodically seed the cache even during churn. Otherwise a view
        // becoming stationary would stay inline forever with no reusable keys.
        const bool probe = (++v.commandProbeFrame % 16) == 0;
        const bool direct = !fixedCommands && !probe && v.bindless && chunkCount > 1 && chunkCount < 16 &&
                            dirty.size() == chunkCount;
        v.vkCmdBeginRenderPass(v.cmd, &begin, direct ? VK_SUBPASS_CONTENTS_INLINE :
                                                   VK_SUBPASS_CONTENTS_SECONDARY_COMMAND_BUFFERS);
        if (direct)
            recordDraws(v.cmd, 0, batches.size());
        else {
            if (dirty.size() >= (v.bindless ? 64 : 16) && !serialCommands)
                concurrency::parallel_for(size_t(0), dirty.size(), [&](size_t i) { recordChunk(dirty[i]); });
            else if (dirty.size() >= 8 && !serialCommands) {
                // Two split views often dirty 20-30 chunks: below the large-job
                // threshold, but expensive enough to share with a persistent worker.
                static std::function<void()> recordJob;
                static FrameWorker recordWorker([] { recordJob(); });
                const size_t split = dirty.size() / 2;
                recordJob = [&] { for (size_t i = 0; i < split; ++i) recordChunk(dirty[i]); };
                recordWorker.start();
                try {
                    for (size_t i = split; i < dirty.size(); ++i) recordChunk(dirty[i]);
                } catch (...) {
                    recordWorker.finish();
                    throw;
                }
                recordWorker.finish();
                recordJob = {};
            }
            else
                for (auto i : dirty)
                    recordChunk(i);
            if (!commands.empty())
                v.vkCmdExecuteCommands(v.cmd, uint32_t(commands.size()), commands.data());
        }
    }
    v.vkCmdEndRenderPass(v.cmd);
    commandTiming.mark(2);
    commandTiming.end();
    if (v.fxaa)
        v.recordFxaa();
    if (v.timestamps) {
        v.vkCmdWriteTimestamp(v.cmd, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, v.timestamps, 1);
        v.timestampRecorded = true;
    }
    if (v.surface)
        v.recording = true;
    else
        v.submit();
    timing.mark(5);
    timing.end();
}
std::vector<uint8_t> VulkanRenderer::readback() {
    if (gl) return gl->readback();
    auto& v = *p;
    v.finishPresent();
    if (v.recording) {
        v.submit();
        v.recording = false;
    }
    size_t size = size_t(v.width) * v.height * 4;
    if (!v.pixels.handle)
        v.pixels = v.buffer(size, VK_BUFFER_USAGE_TRANSFER_DST_BIT);
    v.begin();
    VkBufferImageCopy copy{};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {v.width, v.height, 1};
    v.vkCmdCopyImageToBuffer(v.cmd, v.output().handle, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, v.pixels.handle, 1,
                             &copy);
    VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
    v.vkCmdPipelineBarrier(v.cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &barrier,
                           0, nullptr, 0, nullptr);
    v.submit();
    std::vector<uint8_t> result(size);
    void* mapped = nullptr;
    check(v.vkMapMemory(v.device, v.pixels.mem, 0, size, 0, &mapped), "read pixels");
    memcpy(result.data(), mapped, size);
    v.vkUnmapMemory(v.device, v.pixels.mem);
    return result;
}
} // namespace fr
namespace fr {
bool VulkanRenderer::present(bool allowOverlap) {
    if (gl) return gl->present();
    static CpuProfile<6> timing("presentation",
                                {"surface", "acquire", "commands", "submit", "dispatch", "join"});
    timing.begin();
    auto& v = *p;
    v.finishPresent();
    timing.mark(5);
    if (!v.surface)
        throw std::runtime_error("No presentation window");
    auto skipPresentation = [&]() {
        v.surfaceCapsValid = false;
        if (v.recording) {
            // Preserve uploads recorded with this frame without waiting for queue idle.
            check(v.vkEndCommandBuffer(v.cmd), "end offscreen frame");
            VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
            submit.commandBufferCount = 1;
            submit.pCommandBuffers = &v.cmd;
            check(v.vkResetFences(v.device, 1, &v.frameFence), "reset offscreen fence");
            check(v.vkQueueSubmit(v.queue, 1, &submit, v.frameFence), "submit offscreen frame");
            v.pending = v.advanceFrame = true;
            v.recording = false;
        }
        return false;
    };
    RECT client{};
    GetClientRect(v.window, &client);
    if (client.right <= 0 || client.bottom <= 0 || IsIconic(v.window))
        return skipPresentation();
    const VkExtent2D clientSize{uint32_t(client.right), uint32_t(client.bottom)};
    if (!v.surfaceCapsValid || clientSize.width != v.clientExtent.width ||
        clientSize.height != v.clientExtent.height || v.presentModeDirty) {
        check(v.vkGetPhysicalDeviceSurfaceCapabilitiesKHR(v.gpu, v.surface, &v.surfaceCaps),
              "surface capabilities");
        v.clientExtent = clientSize;
        v.surfaceCapsValid = true;
    }
    auto& caps = v.surfaceCaps;
    VkExtent2D extent = caps.currentExtent;
    if (extent.width == UINT32_MAX) {
        extent.width =
            std::clamp(uint32_t(client.right), caps.minImageExtent.width, caps.maxImageExtent.width);
        extent.height =
            std::clamp(uint32_t(client.bottom), caps.minImageExtent.height, caps.maxImageExtent.height);
    }
    if (!extent.width || !extent.height)
        return skipPresentation();
    auto recreate = [&]() {
        check(v.vkDeviceWaitIdle(v.device), "resize wait");
        check(v.vkGetPhysicalDeviceSurfaceCapabilitiesKHR(v.gpu, v.surface, &caps),
              "refresh surface capabilities");
        extent = caps.currentExtent;
        if (extent.width == UINT32_MAX) {
            extent.width = std::clamp(clientSize.width, caps.minImageExtent.width, caps.maxImageExtent.width);
            extent.height =
                std::clamp(clientSize.height, caps.minImageExtent.height, caps.maxImageExtent.height);
        }
        uint32_t count = 0;
        check(v.vkGetPhysicalDeviceSurfaceFormatsKHR(v.gpu, v.surface, &count, nullptr), "surface formats");
        std::vector<VkSurfaceFormatKHR> formats(count);
        check(v.vkGetPhysicalDeviceSurfaceFormatsKHR(v.gpu, v.surface, &count, formats.data()),
              "surface formats");
        if (formats.empty())
            throw std::runtime_error("No surface format");
        auto format = formats.front();
        for (auto f : formats)
            if (f.format == VK_FORMAT_B8G8R8A8_UNORM) {
                format = f;
                break;
            }
        if (!(caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_DST_BIT))
            throw std::runtime_error("Surface does not support transfer presentation");
        VkSwapchainCreateInfoKHR sc{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
        sc.surface = v.surface;
        sc.minImageCount = caps.minImageCount + 1;
        if (caps.maxImageCount && sc.minImageCount > caps.maxImageCount)
            sc.minImageCount = caps.maxImageCount;
        sc.imageFormat = format.format;
        sc.imageColorSpace = format.colorSpace;
        sc.imageExtent = extent;
        sc.imageArrayLayers = 1;
        sc.imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        sc.preTransform = caps.currentTransform;
        sc.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
        sc.presentMode = VK_PRESENT_MODE_FIFO_KHR;
        sc.clipped = VK_TRUE;
        sc.oldSwapchain = v.swapchain;
        if (!v.vsync) {
            uint32_t n = 0;
            check(v.vkGetPhysicalDeviceSurfacePresentModesKHR(v.gpu, v.surface, &n, nullptr),
                  "present modes");
            std::vector<VkPresentModeKHR> modes(n);
            check(v.vkGetPhysicalDeviceSurfacePresentModesKHR(v.gpu, v.surface, &n, modes.data()),
                  "present modes");
            for (auto mode : modes)
                if (mode == VK_PRESENT_MODE_IMMEDIATE_KHR)
                    sc.presentMode = mode;
            for (auto mode : modes)
                if (mode == VK_PRESENT_MODE_MAILBOX_KHR)
                    sc.presentMode = mode;
        }
        if (std::getenv("FREEVOLT_PROFILE_DETAIL"))
            printf("VULKAN_PRESENT mode=%u images=%u\n", unsigned(sc.presentMode), sc.minImageCount);
        VkSwapchainKHR next = VK_NULL_HANDLE;
        check(v.vkCreateSwapchainKHR(v.device, &sc, nullptr, &next), "create swapchain");
        if (v.swapchain)
            v.vkDestroySwapchainKHR(v.device, v.swapchain, nullptr);
        v.swapchain = next;
        v.swapExtent = extent;
        check(v.vkGetSwapchainImagesKHR(v.device, v.swapchain, &count, nullptr), "swapchain images");
        v.swapImages.resize(count);
        check(v.vkGetSwapchainImagesKHR(v.device, v.swapchain, &count, v.swapImages.data()),
              "swapchain images");
        for (auto semaphore : v.presentSemaphores)
            v.vkDestroySemaphore(v.device, semaphore, nullptr);
        v.presentSemaphores.resize(count);
        VkSemaphoreCreateInfo semaphoreInfo{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        for (auto& semaphore : v.presentSemaphores)
            check(v.vkCreateSemaphore(v.device, &semaphoreInfo, nullptr, &semaphore),
                  "image presentation semaphore");
        if (!v.acquired) {
            VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
            check(v.vkCreateSemaphore(v.device, &si, nullptr, &v.acquired), "acquire semaphore");
            check(v.vkCreateSemaphore(v.device, &si, nullptr, &v.finished), "present semaphore");
        }
    };
    if (!v.swapchain || extent.width != v.swapExtent.width || extent.height != v.swapExtent.height ||
        v.presentModeDirty) {
        recreate();
        v.presentModeDirty = false;
    }
    if (!v.acquired) {
        VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        check(v.vkCreateSemaphore(v.device, &si, nullptr, &v.acquired), "acquire semaphore");
        check(v.vkCreateSemaphore(v.device, &si, nullptr, &v.finished), "present semaphore");
    }
    uint32_t index = 0;
    timing.mark(0);
    // Let SDL pump activation and restore messages even if the compositor
    // temporarily stops returning images. No semaphore is signaled on timeout.
    constexpr uint64_t acquireTimeoutNs = 50'000'000;
    VkResult result =
        v.vkAcquireNextImageKHR(v.device, v.swapchain, acquireTimeoutNs, v.acquired, VK_NULL_HANDLE, &index);
    timing.mark(1);
    if (result == VK_TIMEOUT || result == VK_NOT_READY || result == VK_ERROR_OUT_OF_DATE_KHR) {
        if (result == VK_ERROR_OUT_OF_DATE_KHR)
            v.presentModeDirty = true;
        return skipPresentation();
    }
    if (result != VK_SUBOPTIMAL_KHR)
        check(result, "acquire swapchain image");
    if (!v.recording)
        v.begin();
    v.recording = false;
    VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    barrier.image = v.swapImages[index];
    barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    v.vkCmdPipelineBarrier(v.cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0,
                           nullptr, 0, nullptr, 1, &barrier);
    VkImageBlit blit{};
    blit.srcSubresource = blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    blit.srcOffsets[1] = {int32_t(v.width), int32_t(v.height), 1};
    blit.dstOffsets[1] = {int32_t(extent.width), int32_t(extent.height), 1};
    v.vkCmdBlitImage(v.cmd, v.output().handle, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, v.swapImages[index],
                     VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_LINEAR);
    barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask = 0;
    v.vkCmdPipelineBarrier(v.cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0,
                           nullptr, 0, nullptr, 1, &barrier);
    check(v.vkEndCommandBuffer(v.cmd), "end presentation commands");
    timing.mark(2);
    VkPipelineStageFlags wait = VK_PIPELINE_STAGE_TRANSFER_BIT;
    VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    submit.waitSemaphoreCount = 1;
    submit.pWaitSemaphores = &v.acquired;
    submit.pWaitDstStageMask = &wait;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &v.cmd;
    submit.signalSemaphoreCount = 1;
    submit.pSignalSemaphores = &v.presentSemaphores[index];
    check(v.vkResetFences(v.device, 1, &v.frameFence), "reset frame fence");
    check(v.vkQueueSubmit(v.queue, 1, &submit, v.frameFence), "submit presentation");
    v.pending = true;
    v.advanceFrame = true;
    timing.mark(3);
    result = (allowOverlap && v.startPresent(index)) ? VK_SUCCESS : v.presentImage(index);
    timing.mark(4);
    if (result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_SUBOPTIMAL_KHR) {
        recreate();
        return false;
    }
    check(result, "present");
    timing.end();
    return true;
}
} // namespace fr

namespace fr {
RendererBackend VulkanRenderer::backend() const { return gl ? RendererBackend::OpenGL : RendererBackend::Vulkan; }
void VulkanRenderer::initialize(uint32_t width, uint32_t height, void* window, RendererBackend backend) {
    if (backend != RendererBackend::OpenGL) {
        try {
            const char* failure = std::getenv("FREEVOLT_TEST_VULKAN_FAIL");
            if (failure && strcmp(failure, "late") != 0)
                throw std::runtime_error("Simulated unavailable Vulkan runtime");
            initializeVulkan(width, height, window);
            // Pipeline/target creation is lazy. Exercise it before committing to
            // Vulkan, so startup shader/format failures can also use OpenGL.
            render({}, {});
            if (failure) throw std::runtime_error("Simulated Vulkan pipeline initialization failure");
            return;
        } catch (const std::exception& error) {
            if (backend == RendererBackend::Vulkan) throw;
            fprintf(stdout, "Vulkan unavailable: %s; trying OpenGL 2.0.\n", error.what());
            p.reset(); // Release even a partially initialized Vulkan device before WGL.
            p.reset(new Impl);
        }
    }
    gl = std::make_unique<OpenGLRenderer>();
    gl->initialize(width, height, window);
}
}
