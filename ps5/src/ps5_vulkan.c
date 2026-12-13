/*
 * Direct RADV Vulkan hardware presenter for PS5 (VK_KHR_display / VideoOut).
 * Uses triple-buffered frames-in-flight so CPU simulation overlaps GPU blit/flip.
 */
#include "claw_host.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>

VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL vk_icdGetInstanceProcAddr(VkInstance instance, const char* name);

#define VK_LOAD_INST(fn) p_##fn = (PFN_##fn)vk_icdGetInstanceProcAddr(g_vk.instance, #fn)
#define VK_LOAD_DEV(fn)  p_##fn = (PFN_##fn)p_vkGetDeviceProcAddr(g_vk.device, #fn)

#define MAX_SWAP_IMAGES 8
#define FRAMES_IN_FLIGHT 3

typedef struct {
    VkCommandBuffer cmd;
    VkFence fence;
    VkSemaphore sem_acq;
    VkSemaphore sem_pres;
    VkBuffer staging_buf;
    VkDeviceMemory staging_mem;
    void* staging_mapped;
    VkImage src_img;
    VkDeviceMemory src_mem;
    VkImageLayout src_layout;
} VkFrameRes;

static struct {
    bool initialized;
    VkInstance instance;
    VkPhysicalDevice phys;
    VkPhysicalDeviceMemoryProperties mem_props;
    VkDevice device;
    VkQueue queue;
    uint32_t q_family;
    VkSurfaceKHR surface;
    VkSwapchainKHR swapchain;
    VkExtent2D swap_extent;
    uint32_t img_count;
    VkImage swap_images[MAX_SWAP_IMAGES];
    bool cleared_4_3[MAX_SWAP_IMAGES];
    bool last_aspect_16_9;
    VkCommandPool cmd_pool;
    u32 src_w, src_h;
    uint32_t frame_idx;
    VkFrameRes frames[FRAMES_IN_FLIGHT];
} g_vk;

static PFN_vkCreateInstance p_vkCreateInstance;
static PFN_vkDestroyInstance p_vkDestroyInstance;
static PFN_vkEnumeratePhysicalDevices p_vkEnumeratePhysicalDevices;
static PFN_vkGetPhysicalDeviceProperties p_vkGetPhysicalDeviceProperties;
static PFN_vkGetPhysicalDeviceMemoryProperties p_vkGetPhysicalDeviceMemoryProperties;
static PFN_vkGetPhysicalDeviceQueueFamilyProperties p_vkGetPhysicalDeviceQueueFamilyProperties;
static PFN_vkGetPhysicalDeviceDisplayPropertiesKHR p_vkGetPhysicalDeviceDisplayPropertiesKHR;
static PFN_vkGetDisplayModePropertiesKHR p_vkGetDisplayModePropertiesKHR;
static PFN_vkCreateDisplayPlaneSurfaceKHR p_vkCreateDisplayPlaneSurfaceKHR;
static PFN_vkGetPhysicalDeviceSurfaceSupportKHR p_vkGetPhysicalDeviceSurfaceSupportKHR;
static PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR p_vkGetPhysicalDeviceSurfaceCapabilitiesKHR;
static PFN_vkDestroySurfaceKHR p_vkDestroySurfaceKHR;
static PFN_vkCreateDevice p_vkCreateDevice;
static PFN_vkGetDeviceProcAddr p_vkGetDeviceProcAddr;

static PFN_vkDestroyDevice p_vkDestroyDevice;
static PFN_vkDeviceWaitIdle p_vkDeviceWaitIdle;
static PFN_vkGetDeviceQueue p_vkGetDeviceQueue;
static PFN_vkCreateSwapchainKHR p_vkCreateSwapchainKHR;
static PFN_vkDestroySwapchainKHR p_vkDestroySwapchainKHR;
static PFN_vkGetSwapchainImagesKHR p_vkGetSwapchainImagesKHR;
static PFN_vkAcquireNextImageKHR p_vkAcquireNextImageKHR;
static PFN_vkQueuePresentKHR p_vkQueuePresentKHR;
static PFN_vkCreateCommandPool p_vkCreateCommandPool;
static PFN_vkDestroyCommandPool p_vkDestroyCommandPool;
static PFN_vkAllocateCommandBuffers p_vkAllocateCommandBuffers;
static PFN_vkResetCommandBuffer p_vkResetCommandBuffer;
static PFN_vkBeginCommandBuffer p_vkBeginCommandBuffer;
static PFN_vkEndCommandBuffer p_vkEndCommandBuffer;
static PFN_vkCreateFence p_vkCreateFence;
static PFN_vkDestroyFence p_vkDestroyFence;
static PFN_vkWaitForFences p_vkWaitForFences;
static PFN_vkResetFences p_vkResetFences;
static PFN_vkCreateSemaphore p_vkCreateSemaphore;
static PFN_vkDestroySemaphore p_vkDestroySemaphore;
static PFN_vkCreateBuffer p_vkCreateBuffer;
static PFN_vkDestroyBuffer p_vkDestroyBuffer;
static PFN_vkGetBufferMemoryRequirements p_vkGetBufferMemoryRequirements;
static PFN_vkCreateImage p_vkCreateImage;
static PFN_vkDestroyImage p_vkDestroyImage;
static PFN_vkGetImageMemoryRequirements p_vkGetImageMemoryRequirements;
static PFN_vkAllocateMemory p_vkAllocateMemory;
static PFN_vkFreeMemory p_vkFreeMemory;
static PFN_vkBindBufferMemory p_vkBindBufferMemory;
static PFN_vkBindImageMemory p_vkBindImageMemory;
static PFN_vkMapMemory p_vkMapMemory;
static PFN_vkUnmapMemory p_vkUnmapMemory;
static PFN_vkQueueSubmit p_vkQueueSubmit;
static PFN_vkCmdPipelineBarrier p_vkCmdPipelineBarrier;
static PFN_vkCmdCopyBufferToImage p_vkCmdCopyBufferToImage;
static PFN_vkCmdClearColorImage p_vkCmdClearColorImage;
static PFN_vkCmdBlitImage p_vkCmdBlitImage;

static uint32_t find_mem_type(uint32_t type_bits, VkMemoryPropertyFlags props) {
    for (uint32_t i = 0; i < g_vk.mem_props.memoryTypeCount; i++) {
        if ((type_bits & (1u << i)) && (g_vk.mem_props.memoryTypes[i].propertyFlags & props) == props) {
            return i;
        }
    }
    return UINT32_MAX;
}

static void destroy_src_resources(void) {
    if (!g_vk.device) return;
    for (uint32_t i = 0; i < FRAMES_IN_FLIGHT; i++) {
        VkFrameRes* f = &g_vk.frames[i];
        if (f->staging_mapped) {
            p_vkUnmapMemory(g_vk.device, f->staging_mem);
            f->staging_mapped = NULL;
        }
        if (f->staging_buf) { p_vkDestroyBuffer(g_vk.device, f->staging_buf, NULL); f->staging_buf = VK_NULL_HANDLE; }
        if (f->staging_mem) { p_vkFreeMemory(g_vk.device, f->staging_mem, NULL); f->staging_mem = VK_NULL_HANDLE; }
        if (f->src_img) { p_vkDestroyImage(g_vk.device, f->src_img, NULL); f->src_img = VK_NULL_HANDLE; }
        if (f->src_mem) { p_vkFreeMemory(g_vk.device, f->src_mem, NULL); f->src_mem = VK_NULL_HANDLE; }
        f->src_layout = VK_IMAGE_LAYOUT_UNDEFINED;
    }
    g_vk.src_w = g_vk.src_h = 0;
}

static bool ensure_src_resources(u32 w, u32 h) {
    if (g_vk.src_w == w && g_vk.src_h == h && g_vk.frames[0].staging_mapped && g_vk.frames[0].src_img) return true;
    p_vkDeviceWaitIdle(g_vk.device);
    destroy_src_resources();

    VkDeviceSize buf_sz = (VkDeviceSize)w * (VkDeviceSize)h * 4;
    for (uint32_t i = 0; i < FRAMES_IN_FLIGHT; i++) {
        VkFrameRes* f = &g_vk.frames[i];
        VkBufferCreateInfo bci = {
            .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
            .size = buf_sz,
            .usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
            .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
        };
        if (p_vkCreateBuffer(g_vk.device, &bci, NULL, &f->staging_buf) != VK_SUCCESS) return false;

        VkMemoryRequirements req;
        p_vkGetBufferMemoryRequirements(g_vk.device, f->staging_buf, &req);
        uint32_t mt = find_mem_type(req.memoryTypeBits,
            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT | VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        if (mt == UINT32_MAX) {
            mt = find_mem_type(req.memoryTypeBits,
                VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        }
        if (mt == UINT32_MAX) return false;

        VkMemoryAllocateInfo mai = {
            .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
            .allocationSize = req.size,
            .memoryTypeIndex = mt,
        };
        if (p_vkAllocateMemory(g_vk.device, &mai, NULL, &f->staging_mem) != VK_SUCCESS) return false;
        if (p_vkBindBufferMemory(g_vk.device, f->staging_buf, f->staging_mem, 0) != VK_SUCCESS) return false;
        if (p_vkMapMemory(g_vk.device, f->staging_mem, 0, buf_sz, 0, &f->staging_mapped) != VK_SUCCESS) return false;

        VkImageCreateInfo ici = {
            .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
            .imageType = VK_IMAGE_TYPE_2D,
            .format = VK_FORMAT_R8G8B8A8_UNORM,
            .extent = { w, h, 1 },
            .mipLevels = 1,
            .arrayLayers = 1,
            .samples = VK_SAMPLE_COUNT_1_BIT,
            .tiling = VK_IMAGE_TILING_OPTIMAL,
            .usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
            .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
            .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
        };
        if (p_vkCreateImage(g_vk.device, &ici, NULL, &f->src_img) != VK_SUCCESS) return false;

        p_vkGetImageMemoryRequirements(g_vk.device, f->src_img, &req);
        mt = find_mem_type(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (mt == UINT32_MAX) return false;
        mai.allocationSize = req.size;
        mai.memoryTypeIndex = mt;
        if (p_vkAllocateMemory(g_vk.device, &mai, NULL, &f->src_mem) != VK_SUCCESS) return false;
        if (p_vkBindImageMemory(g_vk.device, f->src_img, f->src_mem, 0) != VK_SUCCESS) return false;
        f->src_layout = VK_IMAGE_LAYOUT_UNDEFINED;
    }

    g_vk.src_w = w;
    g_vk.src_h = h;
    return true;
}

bool ps5_vk_init(void) {
    char cache_dir[576];
    snprintf(cache_dir, sizeof(cache_dir), "%s/radv-cache", g_save_root);
    setenv("MESA_SHADER_CACHE_DIR", cache_dir, 1);

    p_vkCreateInstance = (PFN_vkCreateInstance)vk_icdGetInstanceProcAddr(NULL, "vkCreateInstance");
    if (!p_vkCreateInstance) {
        fprintf(stderr, "[claw_vk] vkCreateInstance missing\n");
        return false;
    }

    const char* inst_exts[] = { "VK_KHR_surface", "VK_KHR_display" };
    VkApplicationInfo app = {
        .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
        .pApplicationName = "Claw 2",
        .applicationVersion = 1,
        .apiVersion = VK_API_VERSION_1_3,
    };
    VkInstanceCreateInfo ici = {
        .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
        .pApplicationInfo = &app,
        .enabledExtensionCount = 2,
        .ppEnabledExtensionNames = inst_exts,
    };
    if (p_vkCreateInstance(&ici, NULL, &g_vk.instance) != VK_SUCCESS) {
        fprintf(stderr, "[claw_vk] vkCreateInstance failed\n");
        return false;
    }

    VK_LOAD_INST(vkDestroyInstance);
    VK_LOAD_INST(vkEnumeratePhysicalDevices);
    VK_LOAD_INST(vkGetPhysicalDeviceProperties);
    VK_LOAD_INST(vkGetPhysicalDeviceMemoryProperties);
    VK_LOAD_INST(vkGetPhysicalDeviceQueueFamilyProperties);
    VK_LOAD_INST(vkGetPhysicalDeviceDisplayPropertiesKHR);
    VK_LOAD_INST(vkGetDisplayModePropertiesKHR);
    VK_LOAD_INST(vkCreateDisplayPlaneSurfaceKHR);
    VK_LOAD_INST(vkGetPhysicalDeviceSurfaceSupportKHR);
    VK_LOAD_INST(vkGetPhysicalDeviceSurfaceCapabilitiesKHR);
    VK_LOAD_INST(vkDestroySurfaceKHR);
    VK_LOAD_INST(vkCreateDevice);
    VK_LOAD_INST(vkGetDeviceProcAddr);

    uint32_t gpu_count = 1;
    if (p_vkEnumeratePhysicalDevices(g_vk.instance, &gpu_count, &g_vk.phys) != VK_SUCCESS || gpu_count == 0) {
        fprintf(stderr, "[claw_vk] No Vulkan physical device\n");
        ps5_vk_shutdown();
        return false;
    }
    VkPhysicalDeviceProperties props;
    p_vkGetPhysicalDeviceProperties(g_vk.phys, &props);
    p_vkGetPhysicalDeviceMemoryProperties(g_vk.phys, &g_vk.mem_props);

    uint32_t disp_count = 1;
    VkDisplayPropertiesKHR disp_props;
    if (p_vkGetPhysicalDeviceDisplayPropertiesKHR(g_vk.phys, &disp_count, &disp_props) != VK_SUCCESS || disp_count == 0) {
        fprintf(stderr, "[claw_vk] No VK_KHR_display found\n");
        ps5_vk_shutdown();
        return false;
    }

    uint32_t mode_count = 16;
    VkDisplayModePropertiesKHR mode_props[16];
    VkResult mres = p_vkGetDisplayModePropertiesKHR(g_vk.phys, disp_props.display, &mode_count, mode_props);
    if ((mres != VK_SUCCESS && mres != VK_INCOMPLETE) || mode_count == 0) {
        fprintf(stderr, "[claw_vk] No display modes (res=%d count=%u)\n", (int)mres, mode_count);
        ps5_vk_shutdown();
        return false;
    }
    uint32_t chosen_idx = 0;
    for (uint32_t i = 0; i < mode_count; i++) {
        if (mode_props[i].parameters.visibleRegion.width == 1920 &&
            mode_props[i].parameters.visibleRegion.height == 1080 &&
            mode_props[i].parameters.refreshRate <= 65000) {
            chosen_idx = i;
            break;
        }
        if (mode_props[i].parameters.refreshRate <= 65000 &&
            mode_props[chosen_idx].parameters.refreshRate > 65000) {
            chosen_idx = i;
        }
    }
    VkDisplayModeKHR chosen_mode = mode_props[chosen_idx].displayMode;
    VkExtent2D chosen_ext = mode_props[chosen_idx].parameters.visibleRegion;

    VkDisplaySurfaceCreateInfoKHR dsci = {
        .sType = VK_STRUCTURE_TYPE_DISPLAY_SURFACE_CREATE_INFO_KHR,
        .displayMode = chosen_mode,
        .planeIndex = 0,
        .planeStackIndex = 0,
        .transform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR,
        .globalAlpha = 1.0f,
        .alphaMode = VK_DISPLAY_PLANE_ALPHA_OPAQUE_BIT_KHR,
        .imageExtent = chosen_ext,
    };
    if (p_vkCreateDisplayPlaneSurfaceKHR(g_vk.instance, &dsci, NULL, &g_vk.surface) != VK_SUCCESS) {
        fprintf(stderr, "[claw_vk] vkCreateDisplayPlaneSurfaceKHR failed\n");
        ps5_vk_shutdown();
        return false;
    }

    uint32_t qf_count = 0;
    p_vkGetPhysicalDeviceQueueFamilyProperties(g_vk.phys, &qf_count, NULL);
    VkQueueFamilyProperties qfs[16];
    if (qf_count > 16) qf_count = 16;
    p_vkGetPhysicalDeviceQueueFamilyProperties(g_vk.phys, &qf_count, qfs);
    g_vk.q_family = UINT32_MAX;
    for (uint32_t i = 0; i < qf_count; i++) {
        VkBool32 sup = VK_FALSE;
        p_vkGetPhysicalDeviceSurfaceSupportKHR(g_vk.phys, i, g_vk.surface, &sup);
        if ((qfs[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && sup) {
            g_vk.q_family = i;
            break;
        }
    }
    if (g_vk.q_family == UINT32_MAX) {
        fprintf(stderr, "[claw_vk] No graphics+present queue family\n");
        ps5_vk_shutdown();
        return false;
    }

    float prio = 1.0f;
    VkDeviceQueueCreateInfo dqci = {
        .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
        .queueFamilyIndex = g_vk.q_family,
        .queueCount = 1,
        .pQueuePriorities = &prio,
    };
    const char* dev_exts[] = { "VK_KHR_swapchain", "VK_EXT_external_memory_host" };
    VkDeviceCreateInfo dci = {
        .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
        .queueCreateInfoCount = 1,
        .pQueueCreateInfos = &dqci,
        .enabledExtensionCount = 2,
        .ppEnabledExtensionNames = dev_exts,
    };
    VkResult dres = p_vkCreateDevice(g_vk.phys, &dci, NULL, &g_vk.device);
    if (dres != VK_SUCCESS) {
        fprintf(stderr, "[claw_vk] vkCreateDevice failed (res=%d)\n", (int)dres);
        ps5_vk_shutdown();
        return false;
    }

    VK_LOAD_DEV(vkDestroyDevice);
    VK_LOAD_DEV(vkDeviceWaitIdle);
    VK_LOAD_DEV(vkGetDeviceQueue);
    VK_LOAD_DEV(vkCreateSwapchainKHR);
    VK_LOAD_DEV(vkDestroySwapchainKHR);
    VK_LOAD_DEV(vkGetSwapchainImagesKHR);
    VK_LOAD_DEV(vkAcquireNextImageKHR);
    VK_LOAD_DEV(vkQueuePresentKHR);
    VK_LOAD_DEV(vkCreateCommandPool);
    VK_LOAD_DEV(vkDestroyCommandPool);
    VK_LOAD_DEV(vkAllocateCommandBuffers);
    VK_LOAD_DEV(vkResetCommandBuffer);
    VK_LOAD_DEV(vkBeginCommandBuffer);
    VK_LOAD_DEV(vkEndCommandBuffer);
    VK_LOAD_DEV(vkCreateFence);
    VK_LOAD_DEV(vkDestroyFence);
    VK_LOAD_DEV(vkWaitForFences);
    VK_LOAD_DEV(vkResetFences);
    VK_LOAD_DEV(vkCreateSemaphore);
    VK_LOAD_DEV(vkDestroySemaphore);
    VK_LOAD_DEV(vkCreateBuffer);
    VK_LOAD_DEV(vkDestroyBuffer);
    VK_LOAD_DEV(vkGetBufferMemoryRequirements);
    VK_LOAD_DEV(vkCreateImage);
    VK_LOAD_DEV(vkDestroyImage);
    VK_LOAD_DEV(vkGetImageMemoryRequirements);
    VK_LOAD_DEV(vkAllocateMemory);
    VK_LOAD_DEV(vkFreeMemory);
    VK_LOAD_DEV(vkBindBufferMemory);
    VK_LOAD_DEV(vkBindImageMemory);
    VK_LOAD_DEV(vkMapMemory);
    VK_LOAD_DEV(vkUnmapMemory);
    VK_LOAD_DEV(vkQueueSubmit);
    VK_LOAD_DEV(vkCmdPipelineBarrier);
    VK_LOAD_DEV(vkCmdCopyBufferToImage);
    VK_LOAD_DEV(vkCmdClearColorImage);
    VK_LOAD_DEV(vkCmdBlitImage);

    p_vkGetDeviceQueue(g_vk.device, g_vk.q_family, 0, &g_vk.queue);

    VkSurfaceCapabilitiesKHR caps;
    p_vkGetPhysicalDeviceSurfaceCapabilitiesKHR(g_vk.phys, g_vk.surface, &caps);
    uint32_t sw = chosen_ext.width, sh = chosen_ext.height;
    if (sw < caps.minImageExtent.width) sw = caps.minImageExtent.width;
    if (sw > caps.maxImageExtent.width) sw = caps.maxImageExtent.width;
    if (sh < caps.minImageExtent.height) sh = caps.minImageExtent.height;
    if (sh > caps.maxImageExtent.height) sh = caps.maxImageExtent.height;
    g_vk.swap_extent = (VkExtent2D){ sw, sh };

    uint32_t desired_imgs = caps.minImageCount < 3 ? 3 : caps.minImageCount;
    if (caps.maxImageCount > 0 && desired_imgs > caps.maxImageCount) desired_imgs = caps.maxImageCount;

    VkSwapchainCreateInfoKHR sci = {
        .sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR,
        .surface = g_vk.surface,
        .minImageCount = desired_imgs,
        .imageFormat = VK_FORMAT_B8G8R8A8_UNORM,
        .imageColorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR,
        .imageExtent = g_vk.swap_extent,
        .imageArrayLayers = 1,
        .imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT,
        .imageSharingMode = VK_SHARING_MODE_EXCLUSIVE,
        .preTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR,
        .compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR,
        .presentMode = VK_PRESENT_MODE_FIFO_KHR,
        .clipped = VK_TRUE,
    };
    VkResult sres = p_vkCreateSwapchainKHR(g_vk.device, &sci, NULL, &g_vk.swapchain);
    if (sres != VK_SUCCESS) {
        fprintf(stderr, "[claw_vk] vkCreateSwapchainKHR failed (res=%d, ext=%ux%u, imgs=%u, usage=0x%x)\n",
                (int)sres, g_vk.swap_extent.width, g_vk.swap_extent.height,
                desired_imgs, (unsigned)caps.supportedUsageFlags);
        ps5_vk_shutdown();
        return false;
    }

    g_vk.img_count = MAX_SWAP_IMAGES;
    p_vkGetSwapchainImagesKHR(g_vk.device, g_vk.swapchain, &g_vk.img_count, g_vk.swap_images);
    g_vk.last_aspect_16_9 = g_cfg.aspect_16_9;

    VkCommandPoolCreateInfo cpci = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
        .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
        .queueFamilyIndex = g_vk.q_family,
    };
    p_vkCreateCommandPool(g_vk.device, &cpci, NULL, &g_vk.cmd_pool);

    VkCommandBuffer cmds[FRAMES_IN_FLIGHT];
    VkCommandBufferAllocateInfo cbai = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
        .commandPool = g_vk.cmd_pool,
        .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
        .commandBufferCount = FRAMES_IN_FLIGHT,
    };
    p_vkAllocateCommandBuffers(g_vk.device, &cbai, cmds);

    VkFenceCreateInfo fci = { .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, .flags = VK_FENCE_CREATE_SIGNALED_BIT };
    VkSemaphoreCreateInfo smci = { .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };
    for (uint32_t i = 0; i < FRAMES_IN_FLIGHT; i++) {
        g_vk.frames[i].cmd = cmds[i];
        p_vkCreateFence(g_vk.device, &fci, NULL, &g_vk.frames[i].fence);
        p_vkCreateSemaphore(g_vk.device, &smci, NULL, &g_vk.frames[i].sem_acq);
        p_vkCreateSemaphore(g_vk.device, &smci, NULL, &g_vk.frames[i].sem_pres);
    }

    g_vk.initialized = true;
    fprintf(stderr, "[claw_vk] Initialized RADV Vulkan on %s (%ux%u, %u images, %d in-flight)\n",
            props.deviceName, g_vk.swap_extent.width, g_vk.swap_extent.height, g_vk.img_count, FRAMES_IN_FLIGHT);
    return true;
}

static void cmd_barrier(VkCommandBuffer cmd, VkImage img, VkImageLayout old_l, VkImageLayout new_l,
                        VkAccessFlags src_a, VkAccessFlags dst_a,
                        VkPipelineStageFlags src_s, VkPipelineStageFlags dst_s) {
    VkImageMemoryBarrier b = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
        .srcAccessMask = src_a,
        .dstAccessMask = dst_a,
        .oldLayout = old_l,
        .newLayout = new_l,
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .image = img,
        .subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 },
    };
    p_vkCmdPipelineBarrier(cmd, src_s, dst_s, 0, 0, NULL, 0, NULL, 1, &b);
}

void ps5_vk_present(u32 w, u32 h, const void* rgba_pixels) {
    if (!g_vk.initialized || !rgba_pixels || w == 0 || h == 0) return;
    if (!ensure_src_resources(w, h)) return;

    VkFrameRes* f = &g_vk.frames[g_vk.frame_idx];
    g_vk.frame_idx = (g_vk.frame_idx + 1) % FRAMES_IN_FLIGHT;

    p_vkWaitForFences(g_vk.device, 1, &f->fence, VK_TRUE, UINT64_MAX);
    p_vkResetFences(g_vk.device, 1, &f->fence);

    uint32_t img_idx = 0;
    VkResult acq = p_vkAcquireNextImageKHR(g_vk.device, g_vk.swapchain, UINT64_MAX, f->sem_acq, VK_NULL_HANDLE, &img_idx);
    if (acq != VK_SUCCESS && acq != VK_SUBOPTIMAL_KHR) return;

    memcpy(f->staging_mapped, rgba_pixels, (size_t)w * (size_t)h * 4);

    p_vkResetCommandBuffer(f->cmd, 0);
    VkCommandBufferBeginInfo bi = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
    };
    p_vkBeginCommandBuffer(f->cmd, &bi);

    cmd_barrier(f->cmd, f->src_img, f->src_layout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                0, VK_ACCESS_TRANSFER_WRITE_BIT,
                VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);

    VkBufferImageCopy region = {
        .imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 },
        .imageExtent = { w, h, 1 },
    };
    p_vkCmdCopyBufferToImage(f->cmd, f->staging_buf, f->src_img,
                             VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

    cmd_barrier(f->cmd, f->src_img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT,
                VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
    f->src_layout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;

    if (g_cfg.aspect_16_9 != g_vk.last_aspect_16_9) {
        memset(g_vk.cleared_4_3, 0, sizeof(g_vk.cleared_4_3));
        g_vk.last_aspect_16_9 = g_cfg.aspect_16_9;
    }

    VkImage dst_img = g_vk.swap_images[img_idx];
    cmd_barrier(f->cmd, dst_img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                0, VK_ACCESS_TRANSFER_WRITE_BIT,
                VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);

    int32_t sw = (int32_t)g_vk.swap_extent.width;
    int32_t sh = (int32_t)g_vk.swap_extent.height;
    int32_t dx0 = 0, dy0 = 0, dx1 = sw, dy1 = sh;
    if (!g_cfg.aspect_16_9) {
        if (!g_vk.cleared_4_3[img_idx]) {
            VkClearColorValue black = { .float32 = { 0.0f, 0.0f, 0.0f, 1.0f } };
            VkImageSubresourceRange rng = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
            p_vkCmdClearColorImage(f->cmd, dst_img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &rng);
            g_vk.cleared_4_3[img_idx] = true;
        }
        double sx = (double)sw / (double)w;
        double sy = (double)sh / (double)h;
        double sc = sx < sy ? sx : sy;
        int32_t dw = (int32_t)((double)w * sc);
        int32_t dh = (int32_t)((double)h * sc);
        dx0 = (sw - dw) / 2;
        dy0 = (sh - dh) / 2;
        dx1 = dx0 + dw;
        dy1 = dy0 + dh;
    }

    VkImageBlit blit = {
        .srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 },
        .srcOffsets = { { 0, 0, 0 }, { (int32_t)w, (int32_t)h, 1 } },
        .dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 },
        .dstOffsets = { { dx0, dy0, 0 }, { dx1, dy1, 1 } },
    };
    p_vkCmdBlitImage(f->cmd, f->src_img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                     dst_img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit,
                     g_cfg.filter_linear ? VK_FILTER_LINEAR : VK_FILTER_NEAREST);

    cmd_barrier(f->cmd, dst_img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                VK_ACCESS_TRANSFER_WRITE_BIT, 0,
                VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT);

    p_vkEndCommandBuffer(f->cmd);

    VkPipelineStageFlags wait_stage = VK_PIPELINE_STAGE_TRANSFER_BIT;
    VkSubmitInfo si = {
        .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
        .waitSemaphoreCount = 1,
        .pWaitSemaphores = &f->sem_acq,
        .pWaitDstStageMask = &wait_stage,
        .commandBufferCount = 1,
        .pCommandBuffers = &f->cmd,
        .signalSemaphoreCount = 1,
        .pSignalSemaphores = &f->sem_pres,
    };
    p_vkQueueSubmit(g_vk.queue, 1, &si, f->fence);

    VkPresentInfoKHR pi = {
        .sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,
        .waitSemaphoreCount = 1,
        .pWaitSemaphores = &f->sem_pres,
        .swapchainCount = 1,
        .pSwapchains = &g_vk.swapchain,
        .pImageIndices = &img_idx,
    };
    p_vkQueuePresentKHR(g_vk.queue, &pi);
}

void ps5_vk_shutdown(void) {
    if (g_vk.device) {
        p_vkDeviceWaitIdle(g_vk.device);
        destroy_src_resources();
        for (uint32_t i = 0; i < FRAMES_IN_FLIGHT; i++) {
            if (g_vk.frames[i].sem_acq) p_vkDestroySemaphore(g_vk.device, g_vk.frames[i].sem_acq, NULL);
            if (g_vk.frames[i].sem_pres) p_vkDestroySemaphore(g_vk.device, g_vk.frames[i].sem_pres, NULL);
            if (g_vk.frames[i].fence) p_vkDestroyFence(g_vk.device, g_vk.frames[i].fence, NULL);
        }
        if (g_vk.cmd_pool) p_vkDestroyCommandPool(g_vk.device, g_vk.cmd_pool, NULL);
        if (g_vk.swapchain) p_vkDestroySwapchainKHR(g_vk.device, g_vk.swapchain, NULL);
        p_vkDestroyDevice(g_vk.device, NULL);
        g_vk.device = VK_NULL_HANDLE;
    }
    if (g_vk.surface && g_vk.instance) p_vkDestroySurfaceKHR(g_vk.instance, g_vk.surface, NULL);
    if (g_vk.instance) p_vkDestroyInstance(g_vk.instance, NULL);
    memset(&g_vk, 0, sizeof(g_vk));
}
