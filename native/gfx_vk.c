#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#include <time.h>
#include "gfx_font8x8.h"
#include "gfx.h"
#include "io_glfw_bridge.h"
#include "buffer_bridge.h"
#include "gpu_limits.h"
#include "camera3d.h"
#include <vulkan/vulkan.h>
#include <GLFW/glfw3.h>
GLFWAPI VkResult glfwCreateWindowSurface(VkInstance instance, GLFWwindow *window,
                                         const VkAllocationCallbacks *allocator,
                                         VkSurfaceKHR *surface);
#include <errno.h>
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#ifndef io_res
typedef uintptr_t Term;
typedef void *Env;
typedef struct IoWork { int code; const char *text; } IoWork;
extern char *io_cstr(Env, Term, uint64_t *);
#endif

#define VK_GFX_CAPACITY 16u

typedef struct VkOverlayVertex {
    float x;
    float y;
    float r;
    float g;
    float b;
    float a;
} VkOverlayVertex;

typedef struct VkGfxEntry {
    GLFWwindow *window;
    VkInstance instance;
    VkSurfaceKHR surface;
    VkPhysicalDevice physical_device;
    VkDevice device;
    VkQueue queue;
    uint32_t queue_family;
    VkSwapchainKHR swapchain;
    VkFormat swap_format;
    VkExtent2D extent;
    VkImage *images;
    VkImageView *views;
    VkFramebuffer *framebuffers;
    uint32_t image_count;
    VkRenderPass render_pass;
    VkPipelineLayout pipeline_layout;
    VkPipeline pipeline;
    VkPipelineLayout overlay_pipeline_layout;
    VkPipeline overlay_pipeline;
    VkBuffer overlay_vertex_buffer;
    VkDeviceMemory overlay_vertex_memory;
    void *overlay_vertex_map;
    VkDeviceSize overlay_vertex_capacity;
    VkShaderModule vertex_module;
    VkShaderModule fragment_module;
    VkCommandPool command_pool;
    VkCommandBuffer command_buffer;
    VkSemaphore image_available;
    VkSemaphore render_finished;
    VkFence frame_fence;
    uint32_t current_image;
    VkBuffer instance_buffer;
    VkDeviceMemory instance_memory;
    void *instance_map;
    size_t instance_size;
    uint32_t instance_stride;
    uint32_t source_buffer;
    uint32_t generation;
    struct timespec frame_start;
    int frame_active;
    uint64_t fps_frames;
    double fps_total_ms;
    int resize_pending;
    GpuLimits compute_limits;
    VkImage depth_image;
    VkDeviceMemory depth_memory;
    VkImageView depth_view;
    VkShaderModule points_vertex_module;
    VkShaderModule points_fragment_module;
    VkDescriptorSetLayout points_desc_layout;
    VkDescriptorPool points_desc_pool;
    VkDescriptorSet points_desc_set;
    VkPipelineLayout points_pipeline_layout;
    VkPipeline points_pipeline;
    int instance_upload;
    int camera_free;
    float cam_yaw;
    float cam_pitch;
    float cam_distance;
    float cam_fov_y;
    float cam_position[3];
    int active;
} VkGfxEntry;

/* Vertex-pulling push constants: column-major view-projection plus point size in pixels. */
typedef struct PointsPush {
    float view_proj[16];
    float point_size;
    float pad[3];
} PointsPush;

#define GFX_POINT_SIZE_PX 2.0f
#define GFX_DEPTH_FORMAT VK_FORMAT_D32_SFLOAT

static const VkPipelineDepthStencilStateCreateInfo gfx_depth_disabled = {
    .sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,
    .depthTestEnable = VK_FALSE,
    .depthWriteEnable = VK_FALSE,
    .depthCompareOp = VK_COMPARE_OP_LESS
};

static VkGfxEntry entries[VK_GFX_CAPACITY];

static uint32_t make_handle(uint32_t generation, uint32_t index)
{
    return (generation << 8) | (index + 1u);
}

static int decode_handle(uint32_t handle, uint32_t *index, uint32_t *generation)
{
    uint32_t slot = handle & 255u;
    *generation = handle >> 8;
    if (!handle || !slot || slot > VK_GFX_CAPACITY || !*generation)
        return EINVAL;
    *index = slot - 1u;
    return 0;
}

static VkGfxEntry *lookup(uint32_t handle)
{
    uint32_t index = 0, generation = 0;
    if (decode_handle(handle, &index, &generation))
        return NULL;
    VkGfxEntry *entry = &entries[index];
    return entry->active && entry->generation == generation ? entry : NULL;
}

static int vk_error(VkResult result)
{
    if (result == VK_SUCCESS)
        return 0;
    if (result == VK_ERROR_OUT_OF_HOST_MEMORY || result == VK_ERROR_OUT_OF_DEVICE_MEMORY)
        return ENOMEM;
    if (result == VK_ERROR_DEVICE_LOST)
        return EIO;
    if (result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_SUBOPTIMAL_KHR)
        return EAGAIN;
    return EIO;
}

static uint32_t memory_type(VkGfxEntry *entry, uint32_t bits, VkMemoryPropertyFlags flags)
{
    VkPhysicalDeviceMemoryProperties properties;
    vkGetPhysicalDeviceMemoryProperties(entry->physical_device, &properties);
    for (uint32_t i = 0; i < properties.memoryTypeCount; ++i)
        if ((bits & (1u << i)) &&
            (properties.memoryTypes[i].propertyFlags & flags) == flags)
            return i;
    return UINT32_MAX;
}


static int create_overlay_buffer(VkGfxEntry *entry)
{
    VkDeviceSize size = (VkDeviceSize)GFX_OVERLAY_MAX_RECTS *
                        6u * sizeof(VkOverlayVertex);
    VkBufferCreateInfo buffer_info = {
        .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
        .size = size,
        .usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
        .sharingMode = VK_SHARING_MODE_EXCLUSIVE
    };
    VkResult result = vkCreateBuffer(entry->device, &buffer_info, NULL,
                                     &entry->overlay_vertex_buffer);
    if (result != VK_SUCCESS)
        return vk_error(result);
    VkMemoryRequirements requirements;
    vkGetBufferMemoryRequirements(entry->device, entry->overlay_vertex_buffer,
                                   &requirements);
    uint32_t type = memory_type(entry, requirements.memoryTypeBits,
                                VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (type == UINT32_MAX)
        return ENOTSUP;
    VkMemoryAllocateInfo allocation = {
        .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
        .allocationSize = requirements.size,
        .memoryTypeIndex = type
    };
    result = vkAllocateMemory(entry->device, &allocation, NULL,
                              &entry->overlay_vertex_memory);
    if (result != VK_SUCCESS)
        return vk_error(result);
    result = vkBindBufferMemory(entry->device, entry->overlay_vertex_buffer,
                                entry->overlay_vertex_memory, 0);
    if (result != VK_SUCCESS)
        return vk_error(result);
    result = vkMapMemory(entry->device, entry->overlay_vertex_memory, 0,
                         requirements.size, 0, &entry->overlay_vertex_map);
    if (result != VK_SUCCESS)
        return vk_error(result);
    entry->overlay_vertex_capacity = size;
    return 0;
}

static void destroy_overlay_buffer(VkGfxEntry *entry)
{
    if (entry->device == VK_NULL_HANDLE)
        return;
    if (entry->overlay_vertex_map) {
        vkUnmapMemory(entry->device, entry->overlay_vertex_memory);
        entry->overlay_vertex_map = NULL;
    }
    if (entry->overlay_vertex_buffer) {
        vkDestroyBuffer(entry->device, entry->overlay_vertex_buffer, NULL);
        entry->overlay_vertex_buffer = VK_NULL_HANDLE;
    }
    if (entry->overlay_vertex_memory) {
        vkFreeMemory(entry->device, entry->overlay_vertex_memory, NULL);
        entry->overlay_vertex_memory = VK_NULL_HANDLE;
    }
    entry->overlay_vertex_capacity = 0;
}

static int read_spirv(const char *path, uint32_t **words, size_t *size)
{
    FILE *file = fopen(path, "rb");
    if (!file)
        return errno ? errno : EIO;
    if (fseek(file, 0, SEEK_END)) {
        fclose(file);
        return EIO;
    }
    long length = ftell(file);
    if (length < 20 || (length & 3) != 0 || fseek(file, 0, SEEK_SET)) {
        fclose(file);
        return EINVAL;
    }
    uint32_t *data = malloc((size_t)length);
    if (!data) {
        fclose(file);
        return ENOMEM;
    }
    if (fread(data, 1, (size_t)length, file) != (size_t)length) {
        free(data);
        fclose(file);
        return EIO;
    }
    fclose(file);
    if (data[0] != 0x07230203u) {
        free(data);
        return EINVAL;
    }
    *words = data;
    *size = (size_t)length;
    return 0;
}

static void destroy_depth_target(VkGfxEntry *entry)
{
    if (entry->depth_view)
        vkDestroyImageView(entry->device, entry->depth_view, NULL);
    if (entry->depth_image)
        vkDestroyImage(entry->device, entry->depth_image, NULL);
    if (entry->depth_memory)
        vkFreeMemory(entry->device, entry->depth_memory, NULL);
    entry->depth_view = VK_NULL_HANDLE;
    entry->depth_image = VK_NULL_HANDLE;
    entry->depth_memory = VK_NULL_HANDLE;
}

static int create_depth_target(VkGfxEntry *entry)
{
    VkImageCreateInfo info = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
        .imageType = VK_IMAGE_TYPE_2D,
        .format = GFX_DEPTH_FORMAT,
        .extent = { entry->extent.width, entry->extent.height, 1 },
        .mipLevels = 1,
        .arrayLayers = 1,
        .samples = VK_SAMPLE_COUNT_1_BIT,
        .tiling = VK_IMAGE_TILING_OPTIMAL,
        .usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
        .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
        .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED
    };
    if (vkCreateImage(entry->device, &info, NULL, &entry->depth_image) != VK_SUCCESS)
        return EIO;
    VkMemoryRequirements requirements;
    vkGetImageMemoryRequirements(entry->device, entry->depth_image, &requirements);
    uint32_t type = memory_type(entry, requirements.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (type == UINT32_MAX)
        type = memory_type(entry, requirements.memoryTypeBits, 0);
    if (type == UINT32_MAX)
        return ENOTSUP;
    VkMemoryAllocateInfo allocation = {
        .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
        .allocationSize = requirements.size,
        .memoryTypeIndex = type
    };
    if (vkAllocateMemory(entry->device, &allocation, NULL, &entry->depth_memory) != VK_SUCCESS)
        return ENOMEM;
    if (vkBindImageMemory(entry->device, entry->depth_image, entry->depth_memory, 0) != VK_SUCCESS)
        return EIO;
    VkImageViewCreateInfo view_info = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
        .image = entry->depth_image,
        .viewType = VK_IMAGE_VIEW_TYPE_2D,
        .format = GFX_DEPTH_FORMAT,
        .subresourceRange = {
            .aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT,
            .baseMipLevel = 0,
            .levelCount = 1,
            .baseArrayLayer = 0,
            .layerCount = 1
        }
    };
    if (vkCreateImageView(entry->device, &view_info, NULL, &entry->depth_view) != VK_SUCCESS)
        return EIO;
    return 0;
}

static void destroy_swapchain(VkGfxEntry *entry)
{
    if (entry->device == VK_NULL_HANDLE)
        return;
    if (entry->points_pipeline)
        vkDestroyPipeline(entry->device, entry->points_pipeline, NULL);
    entry->points_pipeline = VK_NULL_HANDLE;
    destroy_depth_target(entry);
    for (uint32_t i = 0; i < entry->image_count; ++i) {
        if (entry->framebuffers && entry->framebuffers[i])
            vkDestroyFramebuffer(entry->device, entry->framebuffers[i], NULL);
        if (entry->views && entry->views[i])
            vkDestroyImageView(entry->device, entry->views[i], NULL);
    }
    free(entry->framebuffers);
    free(entry->views);
    free(entry->images);
    entry->framebuffers = NULL;
    entry->views = NULL;
    entry->images = NULL;
    entry->image_count = 0;
    if (entry->overlay_pipeline)
        vkDestroyPipeline(entry->device, entry->overlay_pipeline, NULL);
    if (entry->overlay_pipeline_layout)
        vkDestroyPipelineLayout(entry->device, entry->overlay_pipeline_layout, NULL);
    if (entry->pipeline)
        vkDestroyPipeline(entry->device, entry->pipeline, NULL);
    if (entry->pipeline_layout)
        vkDestroyPipelineLayout(entry->device, entry->pipeline_layout, NULL);
    if (entry->render_pass)
        vkDestroyRenderPass(entry->device, entry->render_pass, NULL);
    entry->pipeline = VK_NULL_HANDLE;
    entry->pipeline_layout = VK_NULL_HANDLE;
    entry->overlay_pipeline = VK_NULL_HANDLE;
    entry->overlay_pipeline_layout = VK_NULL_HANDLE;
    entry->render_pass = VK_NULL_HANDLE;
    if (entry->swapchain)
        vkDestroySwapchainKHR(entry->device, entry->swapchain, NULL);
    entry->swapchain = VK_NULL_HANDLE;
}

static int create_pipeline(VkGfxEntry *entry)
{
    if (!entry->vertex_module || !entry->fragment_module)
        return 0;
    VkPipelineShaderStageCreateInfo stages[2] = {
        {
            .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
            .stage = VK_SHADER_STAGE_VERTEX_BIT,
            .module = entry->vertex_module,
            .pName = "main"
        },
        {
            .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
            .stage = VK_SHADER_STAGE_FRAGMENT_BIT,
            .module = entry->fragment_module,
            .pName = "main"
        }
    };
    VkVertexInputBindingDescription binding = {
        .binding = 0,
        .stride = entry->instance_stride ? entry->instance_stride : 64u,
        .inputRate = VK_VERTEX_INPUT_RATE_INSTANCE
    };
    VkVertexInputAttributeDescription attribute = {
        .location = 0,
        .binding = 0,
        .format = VK_FORMAT_R32G32B32A32_SFLOAT,
        .offset = 0
    };
    VkPipelineVertexInputStateCreateInfo vertex_input = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
        .vertexBindingDescriptionCount = 1,
        .pVertexBindingDescriptions = &binding,
        .vertexAttributeDescriptionCount = 1,
        .pVertexAttributeDescriptions = &attribute
    };
    VkPipelineInputAssemblyStateCreateInfo assembly = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
        .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST
    };
    VkPipelineViewportStateCreateInfo viewport = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
        .viewportCount = 1,
        .scissorCount = 1
    };
    VkPipelineRasterizationStateCreateInfo raster = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
        .polygonMode = VK_POLYGON_MODE_FILL,
        .cullMode = VK_CULL_MODE_NONE,
        .frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE,
        .lineWidth = 1.0f
    };
    VkPipelineMultisampleStateCreateInfo multisample = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
        .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT
    };
    VkPipelineColorBlendAttachmentState blend_attachment = {
        .colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                          VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT
    };
    VkPipelineColorBlendStateCreateInfo blend = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
        .attachmentCount = 1,
        .pAttachments = &blend_attachment
    };
    VkDynamicState dynamic_states[] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
    VkPipelineDynamicStateCreateInfo dynamic = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
        .dynamicStateCount = 2,
        .pDynamicStates = dynamic_states
    };
    VkPipelineLayoutCreateInfo layout_info = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO
    };
    VkResult result = vkCreatePipelineLayout(entry->device, &layout_info, NULL,
                                             &entry->pipeline_layout);
    if (result != VK_SUCCESS)
        return vk_error(result);
    VkGraphicsPipelineCreateInfo info = {
        .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
        .stageCount = 2,
        .pStages = stages,
        .pVertexInputState = &vertex_input,
        .pInputAssemblyState = &assembly,
        .pViewportState = &viewport,
        .pRasterizationState = &raster,
        .pMultisampleState = &multisample,
        .pColorBlendState = &blend,
        .pDepthStencilState = &gfx_depth_disabled,
        .pDynamicState = &dynamic,
        .layout = entry->pipeline_layout,
        .renderPass = entry->render_pass,
        .subpass = 0
    };
    result = vkCreateGraphicsPipelines(entry->device, VK_NULL_HANDLE, 1, &info, NULL,
                                       &entry->pipeline);
    return vk_error(result);
}

static const uint32_t overlay_vertex_spv[] = {
    0x07230203u, 0x00010000u, 0x00000000u, 0x0000001Bu, 0x00000000u,
    0x00020011u, 0x00000001u, 0x0003000Eu, 0x00000000u, 0x00000001u,
    0x0009000Fu, 0x00000000u, 0x00000011u, 0x6E69616Du, 0x00000000u,
    0x0000000Bu, 0x0000000Cu, 0x0000000Du, 0x0000000Eu,
    0x00040047u, 0x0000000Bu, 0x0000001Eu, 0x00000000u,
    0x00040047u, 0x0000000Cu, 0x0000001Eu, 0x00000001u,
    0x00040047u, 0x0000000Du, 0x0000001Eu, 0x00000000u,
    0x00030047u, 0x00000005u, 0x00000002u,
    0x00050048u, 0x00000005u, 0x00000000u, 0x0000000Bu, 0x00000000u,
    0x00020013u, 0x00000001u, 0x00030016u, 0x00000002u, 0x00000020u,
    0x00040017u, 0x00000003u, 0x00000002u, 0x00000002u,
    0x00040017u, 0x00000004u, 0x00000002u, 0x00000004u,
    0x0003001Eu, 0x00000005u, 0x00000004u,
    0x00040020u, 0x00000006u, 0x00000001u, 0x00000003u,
    0x00040020u, 0x00000007u, 0x00000001u, 0x00000004u,
    0x00040020u, 0x00000008u, 0x00000003u, 0x00000004u,
    0x00040020u, 0x00000009u, 0x00000003u, 0x00000005u,
    0x00030021u, 0x0000000Au, 0x00000001u,
    0x00040015u, 0x00000019u, 0x00000020u, 0x00000000u,
    0x0004002Bu, 0x00000002u, 0x0000000Fu, 0x00000000u,
    0x0004002Bu, 0x00000002u, 0x00000010u, 0x3F800000u,
    0x0004002Bu, 0x00000019u, 0x0000001Au, 0x00000000u,
    0x0004003Bu, 0x00000006u, 0x0000000Bu, 0x00000001u,
    0x0004003Bu, 0x00000007u, 0x0000000Cu, 0x00000001u,
    0x0004003Bu, 0x00000008u, 0x0000000Du, 0x00000003u,
    0x0004003Bu, 0x00000009u, 0x0000000Eu, 0x00000003u,
    0x00050036u, 0x00000001u, 0x00000011u, 0x00000000u, 0x0000000Au,
    0x000200F8u, 0x00000012u,
    0x0004003Du, 0x00000003u, 0x00000013u, 0x0000000Bu,
    0x0004003Du, 0x00000004u, 0x00000014u, 0x0000000Cu,
    0x00050051u, 0x00000002u, 0x00000015u, 0x00000013u, 0x00000000u,
    0x00050051u, 0x00000002u, 0x00000016u, 0x00000013u, 0x00000001u,
    0x00070050u, 0x00000004u, 0x00000017u, 0x00000015u, 0x00000016u,
    0x0000000Fu, 0x00000010u,
    0x00050041u, 0x00000008u, 0x00000018u, 0x0000000Eu, 0x0000001Au,
    0x0003003Eu, 0x00000018u, 0x00000017u,
    0x0003003Eu, 0x0000000Du, 0x00000014u,
    0x000100FDu, 0x00010038u
};
static const uint32_t overlay_fragment_spv[] = {
    0x07230203u, 0x00010000u, 0x00000000u, 0x0000000Cu, 0x00000000u,
    0x00020011u, 0x00000001u, 0x0003000Eu, 0x00000000u, 0x00000001u,
    0x0007000Fu, 0x00000004u, 0x00000009u, 0x6E69616Du, 0x00000000u,
    0x00000007u, 0x00000008u,
    0x00030010u, 0x00000009u, 0x00000007u,
    0x00040047u, 0x00000007u, 0x0000001Eu, 0x00000000u,
    0x00040047u, 0x00000008u, 0x0000001Eu, 0x00000000u,
    0x00020013u, 0x00000001u, 0x00030016u, 0x00000002u, 0x00000020u,
    0x00040017u, 0x00000003u, 0x00000002u, 0x00000004u,
    0x00040020u, 0x00000004u, 0x00000001u, 0x00000003u,
    0x00040020u, 0x00000005u, 0x00000003u, 0x00000003u,
    0x00030021u, 0x00000006u, 0x00000001u,
    0x0004003Bu, 0x00000004u, 0x00000007u, 0x00000001u,
    0x0004003Bu, 0x00000005u, 0x00000008u, 0x00000003u,
    0x00050036u, 0x00000001u, 0x00000009u, 0x00000000u, 0x00000006u,
    0x000200F8u, 0x0000000Au,
    0x0004003Du, 0x00000003u, 0x0000000Bu, 0x00000007u,
    0x0003003Eu, 0x00000008u, 0x0000000Bu,
    0x000100FDu, 0x00010038u
};

static int create_overlay_pipeline(VkGfxEntry *entry)
{
    VkShaderModuleCreateInfo module_info = {
        .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
        .codeSize = sizeof(overlay_vertex_spv),
        .pCode = overlay_vertex_spv
    };
    VkShaderModule vertex = VK_NULL_HANDLE;
    VkShaderModule fragment = VK_NULL_HANDLE;
    VkResult result = vkCreateShaderModule(entry->device, &module_info, NULL, &vertex);
    if (result != VK_SUCCESS)
        return vk_error(result);
    module_info.codeSize = sizeof(overlay_fragment_spv);
    module_info.pCode = overlay_fragment_spv;
    result = vkCreateShaderModule(entry->device, &module_info, NULL, &fragment);
    if (result != VK_SUCCESS) {
        vkDestroyShaderModule(entry->device, vertex, NULL);
        return vk_error(result);
    }
    VkPipelineShaderStageCreateInfo stages[2] = {
        {
            .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
            .stage = VK_SHADER_STAGE_VERTEX_BIT,
            .module = vertex,
            .pName = "main"
        },
        {
            .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
            .stage = VK_SHADER_STAGE_FRAGMENT_BIT,
            .module = fragment,
            .pName = "main"
        }
    };
    VkVertexInputBindingDescription binding = {
        .binding = 0,
        .stride = sizeof(VkOverlayVertex),
        .inputRate = VK_VERTEX_INPUT_RATE_VERTEX
    };
    VkVertexInputAttributeDescription attributes[2] = {
        {
            .location = 0,
            .binding = 0,
            .format = VK_FORMAT_R32G32_SFLOAT,
            .offset = offsetof(VkOverlayVertex, x)
        },
        {
            .location = 1,
            .binding = 0,
            .format = VK_FORMAT_R32G32B32A32_SFLOAT,
            .offset = offsetof(VkOverlayVertex, r)
        }
    };
    VkPipelineVertexInputStateCreateInfo vertex_input = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
        .vertexBindingDescriptionCount = 1,
        .pVertexBindingDescriptions = &binding,
        .vertexAttributeDescriptionCount = 2,
        .pVertexAttributeDescriptions = attributes
    };
    VkPipelineInputAssemblyStateCreateInfo assembly = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
        .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST
    };
    VkPipelineViewportStateCreateInfo viewport = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
        .viewportCount = 1,
        .scissorCount = 1
    };
    VkPipelineRasterizationStateCreateInfo raster = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
        .polygonMode = VK_POLYGON_MODE_FILL,
        .cullMode = VK_CULL_MODE_NONE,
        .frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE,
        .lineWidth = 1.0f
    };
    VkPipelineMultisampleStateCreateInfo multisample = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
        .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT
    };
    VkPipelineColorBlendAttachmentState attachment = {
        .blendEnable = VK_TRUE,
        .srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA,
        .dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
        .colorBlendOp = VK_BLEND_OP_ADD,
        .srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE,
        .dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
        .alphaBlendOp = VK_BLEND_OP_ADD,
        .colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                          VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT
    };
    VkPipelineColorBlendStateCreateInfo blend = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
        .attachmentCount = 1,
        .pAttachments = &attachment
    };
    VkDynamicState dynamic_states[] = {
        VK_DYNAMIC_STATE_VIEWPORT,
        VK_DYNAMIC_STATE_SCISSOR
    };
    VkPipelineDynamicStateCreateInfo dynamic = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
        .dynamicStateCount = 2,
        .pDynamicStates = dynamic_states
    };
    VkPipelineLayoutCreateInfo layout_info = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO
    };
    result = vkCreatePipelineLayout(entry->device, &layout_info, NULL,
                                    &entry->overlay_pipeline_layout);
    if (result == VK_SUCCESS) {
        VkGraphicsPipelineCreateInfo pipeline_info = {
            .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
            .stageCount = 2,
            .pStages = stages,
            .pVertexInputState = &vertex_input,
            .pInputAssemblyState = &assembly,
            .pViewportState = &viewport,
            .pRasterizationState = &raster,
            .pMultisampleState = &multisample,
            .pColorBlendState = &blend,
            .pDepthStencilState = &gfx_depth_disabled,
            .pDynamicState = &dynamic,
            .layout = entry->overlay_pipeline_layout,
            .renderPass = entry->render_pass,
            .subpass = 0
        };
        result = vkCreateGraphicsPipelines(entry->device, VK_NULL_HANDLE, 1,
                                           &pipeline_info, NULL,
                                           &entry->overlay_pipeline);
    }
    vkDestroyShaderModule(entry->device, vertex, NULL);
    vkDestroyShaderModule(entry->device, fragment, NULL);
    if (result != VK_SUCCESS) {
        if (entry->overlay_pipeline_layout) {
            vkDestroyPipelineLayout(entry->device, entry->overlay_pipeline_layout, NULL);
            entry->overlay_pipeline_layout = VK_NULL_HANDLE;
        }
        return vk_error(result);
    }
    return 0;
}

static void destroy_points_resources(VkGfxEntry *entry)
{
    if (entry->device == VK_NULL_HANDLE)
        return;
    if (entry->points_pipeline)
        vkDestroyPipeline(entry->device, entry->points_pipeline, NULL);
    if (entry->points_pipeline_layout)
        vkDestroyPipelineLayout(entry->device, entry->points_pipeline_layout, NULL);
    if (entry->points_desc_pool)
        vkDestroyDescriptorPool(entry->device, entry->points_desc_pool, NULL);
    if (entry->points_desc_layout)
        vkDestroyDescriptorSetLayout(entry->device, entry->points_desc_layout, NULL);
    if (entry->points_vertex_module)
        vkDestroyShaderModule(entry->device, entry->points_vertex_module, NULL);
    if (entry->points_fragment_module)
        vkDestroyShaderModule(entry->device, entry->points_fragment_module, NULL);
    entry->points_pipeline = VK_NULL_HANDLE;
    entry->points_pipeline_layout = VK_NULL_HANDLE;
    entry->points_desc_pool = VK_NULL_HANDLE;
    entry->points_desc_set = VK_NULL_HANDLE;
    entry->points_desc_layout = VK_NULL_HANDLE;
    entry->points_vertex_module = VK_NULL_HANDLE;
    entry->points_fragment_module = VK_NULL_HANDLE;
}

static int create_points_graphics_pipeline(VkGfxEntry *entry)
{
    if (!entry->points_vertex_module || !entry->points_fragment_module || !entry->points_pipeline_layout)
        return EINVAL;
    VkPipelineShaderStageCreateInfo stages[2] = {
        {
            .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
            .stage = VK_SHADER_STAGE_VERTEX_BIT,
            .module = entry->points_vertex_module,
            .pName = "main"
        },
        {
            .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
            .stage = VK_SHADER_STAGE_FRAGMENT_BIT,
            .module = entry->points_fragment_module,
            .pName = "main"
        }
    };
    VkPipelineVertexInputStateCreateInfo vertex_input = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO
    };
    VkPipelineInputAssemblyStateCreateInfo assembly = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
        .topology = VK_PRIMITIVE_TOPOLOGY_POINT_LIST
    };
    VkPipelineViewportStateCreateInfo viewport = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
        .viewportCount = 1,
        .scissorCount = 1
    };
    VkPipelineRasterizationStateCreateInfo raster = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
        .polygonMode = VK_POLYGON_MODE_FILL,
        .cullMode = VK_CULL_MODE_NONE,
        .frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE,
        .lineWidth = 1.0f
    };
    VkPipelineMultisampleStateCreateInfo multisample = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
        .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT
    };
    VkPipelineDepthStencilStateCreateInfo depth = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,
        .depthTestEnable = VK_TRUE,
        .depthWriteEnable = VK_TRUE,
        .depthCompareOp = VK_COMPARE_OP_LESS,
        .maxDepthBounds = 1.0f
    };
    VkPipelineColorBlendAttachmentState blend_attachment = {
        .colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                          VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT
    };
    VkPipelineColorBlendStateCreateInfo blend = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
        .attachmentCount = 1,
        .pAttachments = &blend_attachment
    };
    VkDynamicState dynamic_states[] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
    VkPipelineDynamicStateCreateInfo dynamic = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
        .dynamicStateCount = 2,
        .pDynamicStates = dynamic_states
    };
    VkGraphicsPipelineCreateInfo info = {
        .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
        .stageCount = 2,
        .pStages = stages,
        .pVertexInputState = &vertex_input,
        .pInputAssemblyState = &assembly,
        .pViewportState = &viewport,
        .pRasterizationState = &raster,
        .pMultisampleState = &multisample,
        .pDepthStencilState = &depth,
        .pColorBlendState = &blend,
        .pDynamicState = &dynamic,
        .layout = entry->points_pipeline_layout,
        .renderPass = entry->render_pass,
        .subpass = 0
    };
    VkResult result = vkCreateGraphicsPipelines(entry->device, VK_NULL_HANDLE, 1, &info, NULL,
                                                &entry->points_pipeline);
    return vk_error(result);
}

static int create_swapchain(VkGfxEntry *entry)
{
    int width = 0, height = 0;
    glfwGetFramebufferSize(entry->window, &width, &height);
    while ((width == 0 || height == 0) && !glfwWindowShouldClose(entry->window)) {
        glfwWaitEvents();
        glfwGetFramebufferSize(entry->window, &width, &height);
    }
    if (width <= 0 || height <= 0)
        return EIO;

    VkSurfaceCapabilitiesKHR caps;
    VkResult result = vkGetPhysicalDeviceSurfaceCapabilitiesKHR(entry->physical_device,
                                                                 entry->surface, &caps);
    if (result != VK_SUCCESS)
        return vk_error(result);
    uint32_t format_count = 0;
    result = vkGetPhysicalDeviceSurfaceFormatsKHR(entry->physical_device, entry->surface,
                                                   &format_count, NULL);
    if (result != VK_SUCCESS || !format_count)
        return EIO;
    VkSurfaceFormatKHR *formats = calloc(format_count, sizeof(*formats));
    if (!formats)
        return ENOMEM;
    result = vkGetPhysicalDeviceSurfaceFormatsKHR(entry->physical_device, entry->surface,
                                                   &format_count, formats);
    if (result != VK_SUCCESS) {
        free(formats);
        return EIO;
    }
    VkSurfaceFormatKHR chosen = formats[0];
    for (uint32_t i = 0; i < format_count; ++i)
        if (formats[i].format == VK_FORMAT_B8G8R8A8_UNORM &&
            formats[i].colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
            chosen = formats[i];
            break;
        }
    free(formats);

    VkExtent2D extent = caps.currentExtent;
    if (extent.width == UINT32_MAX) {
        extent.width = (uint32_t)width;
        extent.height = (uint32_t)height;
        if (extent.width < caps.minImageExtent.width) extent.width = caps.minImageExtent.width;
        if (extent.width > caps.maxImageExtent.width) extent.width = caps.maxImageExtent.width;
        if (extent.height < caps.minImageExtent.height) extent.height = caps.minImageExtent.height;
        if (extent.height > caps.maxImageExtent.height) extent.height = caps.maxImageExtent.height;
    }
    uint32_t image_count = caps.minImageCount + 1u;
    if (caps.maxImageCount && image_count > caps.maxImageCount)
        image_count = caps.maxImageCount;
    VkCompositeAlphaFlagBitsKHR composite_alpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    if (!(caps.supportedCompositeAlpha & composite_alpha)) {
        const VkCompositeAlphaFlagBitsKHR choices[] = {
            VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR,
            VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR,
            VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR
        };
        for (uint32_t i = 0; i < 3; ++i)
            if (caps.supportedCompositeAlpha & choices[i]) {
                composite_alpha = choices[i];
                break;
            }
    }
    VkSwapchainCreateInfoKHR swap_info = {
        .sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR,
        .surface = entry->surface,
        .minImageCount = image_count,
        .imageFormat = chosen.format,
        .imageColorSpace = chosen.colorSpace,
        .imageExtent = extent,
        .imageArrayLayers = 1,
        .imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
        .imageSharingMode = VK_SHARING_MODE_EXCLUSIVE,
        .preTransform = caps.currentTransform,
        .compositeAlpha = composite_alpha,
        .presentMode = VK_PRESENT_MODE_FIFO_KHR,
        .clipped = VK_TRUE,
        .oldSwapchain = entry->swapchain
    };
    VkSwapchainKHR new_swapchain = VK_NULL_HANDLE;
    result = vkCreateSwapchainKHR(entry->device, &swap_info, NULL, &new_swapchain);
    if (result != VK_SUCCESS)
        return vk_error(result);
    VkSwapchainKHR old_swapchain = entry->swapchain;
    entry->swapchain = new_swapchain;
    if (old_swapchain) {
        for (uint32_t i = 0; i < entry->image_count; ++i) {
            if (entry->framebuffers && entry->framebuffers[i])
                vkDestroyFramebuffer(entry->device, entry->framebuffers[i], NULL);
            if (entry->views && entry->views[i])
                vkDestroyImageView(entry->device, entry->views[i], NULL);
        }
        free(entry->framebuffers);
        free(entry->views);
        free(entry->images);
        entry->framebuffers = NULL;
        entry->views = NULL;
        entry->images = NULL;
        entry->image_count = 0;
        if (entry->points_pipeline) vkDestroyPipeline(entry->device, entry->points_pipeline, NULL);
        entry->points_pipeline = VK_NULL_HANDLE;
        destroy_depth_target(entry);
        if (entry->overlay_pipeline) vkDestroyPipeline(entry->device, entry->overlay_pipeline, NULL);
        if (entry->overlay_pipeline_layout) vkDestroyPipelineLayout(entry->device, entry->overlay_pipeline_layout, NULL);
        if (entry->pipeline) vkDestroyPipeline(entry->device, entry->pipeline, NULL);
        if (entry->pipeline_layout) vkDestroyPipelineLayout(entry->device, entry->pipeline_layout, NULL);
        if (entry->render_pass) vkDestroyRenderPass(entry->device, entry->render_pass, NULL);
        entry->pipeline = VK_NULL_HANDLE;
        entry->pipeline_layout = VK_NULL_HANDLE;
        entry->overlay_pipeline = VK_NULL_HANDLE;
        entry->overlay_pipeline_layout = VK_NULL_HANDLE;
        entry->render_pass = VK_NULL_HANDLE;
        vkDestroySwapchainKHR(entry->device, old_swapchain, NULL);
    }

    result = vkGetSwapchainImagesKHR(entry->device, entry->swapchain, &entry->image_count, NULL);
    if (result != VK_SUCCESS || !entry->image_count)
        return EIO;
    entry->images = calloc(entry->image_count, sizeof(*entry->images));
    entry->views = calloc(entry->image_count, sizeof(*entry->views));
    entry->framebuffers = calloc(entry->image_count, sizeof(*entry->framebuffers));
    if (!entry->images || !entry->views || !entry->framebuffers)
        return ENOMEM;
    result = vkGetSwapchainImagesKHR(entry->device, entry->swapchain,
                                     &entry->image_count, entry->images);
    if (result != VK_SUCCESS)
        return EIO;
    entry->swap_format = chosen.format;
    entry->extent = extent;

    for (uint32_t i = 0; i < entry->image_count; ++i) {
        VkImageViewCreateInfo view_info = {
            .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
            .image = entry->images[i],
            .viewType = VK_IMAGE_VIEW_TYPE_2D,
            .format = entry->swap_format,
            .components = {
                VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY,
                VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY
            },
            .subresourceRange = {
                .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
                .baseMipLevel = 0,
                .levelCount = 1,
                .baseArrayLayer = 0,
                .layerCount = 1
            }
        };
        result = vkCreateImageView(entry->device, &view_info, NULL, &entry->views[i]);
        if (result != VK_SUCCESS)
            return EIO;
    }
    int depth_code = create_depth_target(entry);
    if (depth_code)
        return depth_code;
    VkAttachmentDescription attachment = {
        .format = entry->swap_format,
        .samples = VK_SAMPLE_COUNT_1_BIT,
        .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
        .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
        .stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
        .stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
        .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
        .finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR
    };
    VkAttachmentReference reference = {
        .attachment = 0,
        .layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL
    };
    VkAttachmentDescription depth_attachment = {
        .format = GFX_DEPTH_FORMAT,
        .samples = VK_SAMPLE_COUNT_1_BIT,
        .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
        .storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
        .stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
        .stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
        .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
        .finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL
    };
    VkAttachmentDescription attachments[2] = { attachment, depth_attachment };
    VkAttachmentReference depth_reference = {
        .attachment = 1,
        .layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL
    };
    VkSubpassDescription subpass = {
        .pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS,
        .colorAttachmentCount = 1,
        .pColorAttachments = &reference,
        .pDepthStencilAttachment = &depth_reference
    };
    VkSubpassDependency dependency = {
        .srcSubpass = VK_SUBPASS_EXTERNAL,
        .dstSubpass = 0,
        .srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT,
        .dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT,
        .dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT
    };
    VkRenderPassCreateInfo pass_info = {
        .sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,
        .attachmentCount = 2,
        .pAttachments = attachments,
        .subpassCount = 1,
        .pSubpasses = &subpass,
        .dependencyCount = 1,
        .pDependencies = &dependency
    };
    result = vkCreateRenderPass(entry->device, &pass_info, NULL, &entry->render_pass);
    if (result != VK_SUCCESS)
        return EIO;
    for (uint32_t i = 0; i < entry->image_count; ++i) {
        VkImageView fb_views[2] = { entry->views[i], entry->depth_view };
        VkFramebufferCreateInfo fb_info = {
            .sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,
            .renderPass = entry->render_pass,
            .attachmentCount = 2,
            .pAttachments = fb_views,
            .width = entry->extent.width,
            .height = entry->extent.height,
            .layers = 1
        };
        result = vkCreateFramebuffer(entry->device, &fb_info, NULL, &entry->framebuffers[i]);
        if (result != VK_SUCCESS)
            return EIO;
    }
    int pipeline_code = create_pipeline(entry);
    if (pipeline_code)
        return pipeline_code;
    int overlay_code = create_overlay_pipeline(entry);
    if (overlay_code)
        return overlay_code;
    if (entry->points_pipeline_layout)
        return create_points_graphics_pipeline(entry);
    return 0;
}

static void gfx_vk_destroy_compute_for_device(VkDevice dev);

static int create_device(VkGfxEntry *entry)
{
    uint32_t extension_count = 0;
    const char **extensions = glfwGetRequiredInstanceExtensions(&extension_count);
    if (!extensions || !extension_count)
        return EIO;
    VkApplicationInfo app = {
        .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
        .pApplicationName = "bend-SDK",
        .applicationVersion = VK_MAKE_VERSION(1, 3, 2),
        .pEngineName = "bend-SDK",
        .engineVersion = VK_MAKE_VERSION(1, 3, 2),
        .apiVersion = VK_API_VERSION_1_0
    };
    VkInstanceCreateInfo instance_info = {
        .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
        .pApplicationInfo = &app,
        .enabledExtensionCount = extension_count,
        .ppEnabledExtensionNames = extensions
    };
    VkResult result = vkCreateInstance(&instance_info, NULL, &entry->instance);
    if (result != VK_SUCCESS)
        return vk_error(result);
    if (glfwCreateWindowSurface(entry->instance, entry->window, NULL, &entry->surface) != VK_SUCCESS)
        return EIO;

    uint32_t count = 0;
    result = vkEnumeratePhysicalDevices(entry->instance, &count, NULL);
    if (result != VK_SUCCESS || !count)
        return ENODEV;
    VkPhysicalDevice *devices = calloc(count, sizeof(*devices));
    if (!devices)
        return ENOMEM;
    result = vkEnumeratePhysicalDevices(entry->instance, &count, devices);
    if (result != VK_SUCCESS) {
        free(devices);
        return EIO;
    }
    const char *device_extensions[] = { VK_KHR_SWAPCHAIN_EXTENSION_NAME };
    for (uint32_t d = 0; d < count && entry->physical_device == VK_NULL_HANDLE; ++d) {
        uint32_t family_count = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(devices[d], &family_count, NULL);
        VkQueueFamilyProperties *families = calloc(family_count, sizeof(*families));
        if (!families)
            continue;
        vkGetPhysicalDeviceQueueFamilyProperties(devices[d], &family_count, families);
        for (uint32_t q = 0; q < family_count; ++q) {
            VkBool32 present = VK_FALSE;
            vkGetPhysicalDeviceSurfaceSupportKHR(devices[d], q, entry->surface, &present);
            if ((families[q].queueFlags & VK_QUEUE_GRAPHICS_BIT) && families[q].queueCount && present) {
                uint32_t ext_count = 0;
                vkEnumerateDeviceExtensionProperties(devices[d], NULL, &ext_count, NULL);
                VkExtensionProperties *available = calloc(ext_count, sizeof(*available));
                int has_swapchain = 0;
                if (available) {
                    vkEnumerateDeviceExtensionProperties(devices[d], NULL, &ext_count, available);
                    for (uint32_t k = 0; k < ext_count; ++k)
                        if (strcmp(available[k].extensionName, VK_KHR_SWAPCHAIN_EXTENSION_NAME) == 0)
                            has_swapchain = 1;
                    free(available);
                }
                if (has_swapchain) {
                    entry->physical_device = devices[d];
                    entry->queue_family = q;
                    break;
                }
            }
        }
        free(families);
    }
    free(devices);
    if (entry->physical_device == VK_NULL_HANDLE)
        return ENODEV;
    gpu_limits_query(entry->physical_device, &entry->compute_limits);
    float priority = 1.0f;
    VkDeviceQueueCreateInfo queue_info = {
        .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
        .queueFamilyIndex = entry->queue_family,
        .queueCount = 1,
        .pQueuePriorities = &priority
    };
    VkDeviceCreateInfo device_info = {
        .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
        .queueCreateInfoCount = 1,
        .pQueueCreateInfos = &queue_info,
        .enabledExtensionCount = 1,
        .ppEnabledExtensionNames = device_extensions
    };
    result = vkCreateDevice(entry->physical_device, &device_info, NULL, &entry->device);
    if (result != VK_SUCCESS)
        return vk_error(result);
    vkGetDeviceQueue(entry->device, entry->queue_family, 0, &entry->queue);

    VkCommandPoolCreateInfo pool_info = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
        .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
        .queueFamilyIndex = entry->queue_family
    };
    result = vkCreateCommandPool(entry->device, &pool_info, NULL, &entry->command_pool);
    if (result != VK_SUCCESS)
        return EIO;
    VkCommandBufferAllocateInfo command_info = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
        .commandPool = entry->command_pool,
        .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
        .commandBufferCount = 1
    };
    result = vkAllocateCommandBuffers(entry->device, &command_info, &entry->command_buffer);
    if (result != VK_SUCCESS)
        return EIO;
    VkSemaphoreCreateInfo semaphore_info = { .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };
    if (vkCreateSemaphore(entry->device, &semaphore_info, NULL, &entry->image_available) != VK_SUCCESS ||
        vkCreateSemaphore(entry->device, &semaphore_info, NULL, &entry->render_finished) != VK_SUCCESS)
        return EIO;
    VkFenceCreateInfo fence_info = {
        .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO,
        .flags = VK_FENCE_CREATE_SIGNALED_BIT
    };
    if (vkCreateFence(entry->device, &fence_info, NULL, &entry->frame_fence) != VK_SUCCESS)
        return EIO;
    int swapchain_code = create_swapchain(entry);
    if (swapchain_code)
        return swapchain_code;
    return create_overlay_buffer(entry);
}

int gfx_init(uint32_t window, uint32_t *out)
{
    if (!out)
        return EINVAL;
    *out = 0;
    GLFWwindow *native_window = NULL;
    if (io_glfw_get_window(window, &native_window) || !native_window)
        return EINVAL;
    for (uint32_t i = 0; i < VK_GFX_CAPACITY; ++i) {
        VkGfxEntry *entry = &entries[i];
        if (entry->active)
            continue;
        uint32_t generation = entry->generation ? entry->generation : 1u;
        memset(entry, 0, sizeof(*entry));
        entry->generation = generation;
        entry->window = native_window;
        entry->cam_pitch = 0.35f;
        entry->cam_distance = 3.5f;
        entry->cam_fov_y = 0.8726646f; /* 50 degrees */
        int code = create_device(entry);
        if (code) {
            if (entry->device) vkDeviceWaitIdle(entry->device);
            destroy_swapchain(entry);
            destroy_overlay_buffer(entry);
            if (entry->frame_fence) vkDestroyFence(entry->device, entry->frame_fence, NULL);
            if (entry->image_available) vkDestroySemaphore(entry->device, entry->image_available, NULL);
            if (entry->render_finished) vkDestroySemaphore(entry->device, entry->render_finished, NULL);
            if (entry->command_pool) vkDestroyCommandPool(entry->device, entry->command_pool, NULL);
            if (entry->device) {
                gfx_vk_destroy_compute_for_device(entry->device);
                vkDestroyDevice(entry->device, NULL);
            }
            if (entry->surface) vkDestroySurfaceKHR(entry->instance, entry->surface, NULL);
            if (entry->instance) vkDestroyInstance(entry->instance, NULL);
            entry->device = VK_NULL_HANDLE;
            entry->instance = VK_NULL_HANDLE;
            return code;
        }
        entry->active = 1;
        *out = make_handle(entry->generation, i);
        return 0;
    }
    return ENOSPC;
}

int gfx_create_shader(uint32_t handle, const char *vertex_path, const char *fragment_path,
                      uint32_t *out)
{
    VkGfxEntry *entry = lookup(handle);
    if (!entry || !vertex_path || !fragment_path || !out)
        return EINVAL;
    *out = 0;
    uint32_t *vertex = NULL, *fragment = NULL;
    size_t vertex_size = 0, fragment_size = 0;
    int code = read_spirv(vertex_path, &vertex, &vertex_size);
    if (!code)
        code = read_spirv(fragment_path, &fragment, &fragment_size);
    if (code) {
        free(vertex);
        free(fragment);
        return code;
    }
    vkDeviceWaitIdle(entry->device);
    if (entry->pipeline) {
        vkDestroyPipeline(entry->device, entry->pipeline, NULL);
        entry->pipeline = VK_NULL_HANDLE;
    }
    if (entry->pipeline_layout) {
        vkDestroyPipelineLayout(entry->device, entry->pipeline_layout, NULL);
        entry->pipeline_layout = VK_NULL_HANDLE;
    }
    if (entry->vertex_module) vkDestroyShaderModule(entry->device, entry->vertex_module, NULL);
    if (entry->fragment_module) vkDestroyShaderModule(entry->device, entry->fragment_module, NULL);
    VkShaderModuleCreateInfo info = {
        .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
        .codeSize = vertex_size,
        .pCode = vertex
    };
    VkResult result = vkCreateShaderModule(entry->device, &info, NULL, &entry->vertex_module);
    if (result == VK_SUCCESS) {
        info.codeSize = fragment_size;
        info.pCode = fragment;
        result = vkCreateShaderModule(entry->device, &info, NULL, &entry->fragment_module);
    }
    free(vertex);
    free(fragment);
    if (result != VK_SUCCESS)
        return EINVAL;
    code = create_pipeline(entry);
    if (code)
        return code;
    *out = handle;
    return 0;
}

int gfx_bind_instance_buffer(uint32_t handle, uint32_t buffer, uint32_t stride, uint32_t *out)
{
    VkGfxEntry *entry = lookup(handle);
    if (!entry || !out || buffer == 0 || (stride != 64u && stride != 8u))
        return EINVAL;
    *out = 0;
    void *source = NULL;
    size_t size = 0;
    uint32_t actual_stride = 0;
    if (bend_buffer_view(buffer, &source, &size, &actual_stride) || !source ||
        actual_stride != stride || !size || size % stride)
        return EINVAL;
    vkDeviceWaitIdle(entry->device);
    if (entry->instance_map) {
        vkUnmapMemory(entry->device, entry->instance_memory);
        entry->instance_map = NULL;
    }
    if (entry->instance_buffer) vkDestroyBuffer(entry->device, entry->instance_buffer, NULL);
    if (entry->instance_memory) vkFreeMemory(entry->device, entry->instance_memory, NULL);
    entry->instance_buffer = VK_NULL_HANDLE;
    entry->instance_memory = VK_NULL_HANDLE;
    VkBufferCreateInfo buffer_info = {
        .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
        .size = size,
        .usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
        .sharingMode = VK_SHARING_MODE_EXCLUSIVE
    };
    VkResult result = vkCreateBuffer(entry->device, &buffer_info, NULL, &entry->instance_buffer);
    if (result != VK_SUCCESS)
        return ENOMEM;
    VkMemoryRequirements requirements;
    vkGetBufferMemoryRequirements(entry->device, entry->instance_buffer, &requirements);
    uint32_t type = memory_type(entry, requirements.memoryTypeBits,
                                VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (type == UINT32_MAX)
        return ENOTSUP;
    VkMemoryAllocateInfo allocation = {
        .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
        .allocationSize = requirements.size,
        .memoryTypeIndex = type
    };
    result = vkAllocateMemory(entry->device, &allocation, NULL, &entry->instance_memory);
    if (result != VK_SUCCESS)
        return ENOMEM;
    result = vkBindBufferMemory(entry->device, entry->instance_buffer, entry->instance_memory, 0);
    if (result != VK_SUCCESS)
        return EIO;
    result = vkMapMemory(entry->device, entry->instance_memory, 0, requirements.size, 0,
                         &entry->instance_map);
    if (result != VK_SUCCESS)
        return EIO;
    memcpy(entry->instance_map, source, size);
    entry->instance_size = size;
    entry->instance_stride = stride;
    /* 64-byte instances are re-uploaded from the Bend buffer every frame; 8-byte particle words
       stay device-resident so compute results are not overwritten by stale host data. */
    entry->instance_upload = stride == 64u;
    entry->source_buffer = buffer;
    *out = buffer;
    return 0;
}

static GfxOverlayRect gfx_overlay_rects[GFX_OVERLAY_MAX_RECTS];
static uint32_t gfx_overlay_rect_count = 0u;

static int draw_overlay(VkGfxEntry *entry)
{
    if (!gfx_overlay_rect_count)
        return 0;
    if (!entry->overlay_pipeline || !entry->overlay_vertex_map ||
        !entry->extent.width || !entry->extent.height ||
        gfx_overlay_rect_count > GFX_OVERLAY_MAX_RECTS)
        return EINVAL;
    VkOverlayVertex *vertices = entry->overlay_vertex_map;
    uint32_t vertex_count = 0;
    for (uint32_t i = 0; i < gfx_overlay_rect_count; ++i) {
        const GfxOverlayRect *rect = &gfx_overlay_rects[i];
        float left = rect->x * (2.0f / (float)entry->extent.width) - 1.0f;
        float right = (rect->x + rect->w) * (2.0f / (float)entry->extent.width) - 1.0f;
        float top = rect->y * (2.0f / (float)entry->extent.height) - 1.0f;
        float bottom = (rect->y + rect->h) * (2.0f / (float)entry->extent.height) - 1.0f;
        float red = (float)((rect->rgba >> 24) & 0xFFu) / 255.0f;
        float green = (float)((rect->rgba >> 16) & 0xFFu) / 255.0f;
        float blue = (float)((rect->rgba >> 8) & 0xFFu) / 255.0f;
        float alpha = (float)(rect->rgba & 0xFFu) / 255.0f;
        VkOverlayVertex quad[6] = {
            { left, top, red, green, blue, alpha },
            { right, top, red, green, blue, alpha },
            { right, bottom, red, green, blue, alpha },
            { left, top, red, green, blue, alpha },
            { right, bottom, red, green, blue, alpha },
            { left, bottom, red, green, blue, alpha }
        };
        memcpy(&vertices[vertex_count], quad, sizeof(quad));
        vertex_count += 6u;
    }
    VkViewport viewport = {
        .x = 0.0f,
        .y = 0.0f,
        .width = (float)entry->extent.width,
        .height = (float)entry->extent.height,
        .minDepth = 0.0f,
        .maxDepth = 1.0f
    };
    VkRect2D scissor = {
        .offset = { 0, 0 },
        .extent = entry->extent
    };
    VkDeviceSize offset = 0;
    vkCmdBindPipeline(entry->command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
                      entry->overlay_pipeline);
    vkCmdSetViewport(entry->command_buffer, 0, 1, &viewport);
    vkCmdSetScissor(entry->command_buffer, 0, 1, &scissor);
    vkCmdBindVertexBuffers(entry->command_buffer, 0, 1,
                           &entry->overlay_vertex_buffer, &offset);
    vkCmdDraw(entry->command_buffer, vertex_count, 1, 0, 0);
    return 0;
}

int gfx_begin_frame(uint32_t handle, float r, float g, float b, float a)
{
    VkGfxEntry *entry = lookup(handle);
    if (!entry)
        return EINVAL;
    if (entry->frame_active)
        return EBUSY;
    gfx_overlay_rect_count = 0u;
    if (clock_gettime(CLOCK_MONOTONIC, &entry->frame_start))
        return errno ? errno : EIO;
    VkResult result = vkWaitForFences(entry->device, 1, &entry->frame_fence, VK_TRUE, UINT64_MAX);
    if (result != VK_SUCCESS)
        return EIO;
    uint32_t image_index = 0;
    result = vkAcquireNextImageKHR(entry->device, entry->swapchain, UINT64_MAX,
                                   entry->image_available, VK_NULL_HANDLE, &image_index);
    if (result == VK_ERROR_OUT_OF_DATE_KHR) {
        vkDeviceWaitIdle(entry->device);
        int code = create_swapchain(entry);
        if (code)
            return code;
        result = vkAcquireNextImageKHR(entry->device, entry->swapchain, UINT64_MAX,
                                       entry->image_available, VK_NULL_HANDLE, &image_index);
    }
    if (result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR)
        return EIO;
    entry->current_image = image_index;
    entry->resize_pending = result == VK_SUBOPTIMAL_KHR;
    if (entry->instance_upload && entry->instance_map && entry->instance_size && entry->source_buffer) {
        void *source = NULL;
        size_t source_size = 0;
        uint32_t source_stride = 0;
        if (bend_buffer_view(entry->source_buffer, &source, &source_size, &source_stride) != 0 ||
            source_size != entry->instance_size || source_stride != entry->instance_stride)
            return EINVAL;
        memcpy(entry->instance_map, source, source_size);
    }
    vkResetFences(entry->device, 1, &entry->frame_fence);
    vkResetCommandBuffer(entry->command_buffer, 0);
    VkCommandBufferBeginInfo begin = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT
    };
    if (vkBeginCommandBuffer(entry->command_buffer, &begin) != VK_SUCCESS)
        return EIO;
    VkClearValue clears[2];
    clears[0].color.float32[0] = r;
    clears[0].color.float32[1] = g;
    clears[0].color.float32[2] = b;
    clears[0].color.float32[3] = a;
    clears[1].depthStencil.depth = 1.0f;
    clears[1].depthStencil.stencil = 0;
    VkRenderPassBeginInfo pass = {
        .sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
        .renderPass = entry->render_pass,
        .framebuffer = entry->framebuffers[image_index],
        .renderArea = { .offset = { 0, 0 }, .extent = entry->extent },
        .clearValueCount = 2,
        .pClearValues = clears
    };
    vkCmdBeginRenderPass(entry->command_buffer, &pass, VK_SUBPASS_CONTENTS_INLINE);
    entry->frame_active = 1;
    return 0;
}

int gfx_draw_instanced(uint32_t handle, uint32_t shader, uint32_t buffer, uint32_t count)
{
    VkGfxEntry *entry = lookup(handle);
    if (!entry || !entry->frame_active || shader != handle || buffer != entry->source_buffer ||
        !entry->pipeline || !entry->instance_buffer || count > UINT32_MAX / 64u ||
        (size_t)count * 64u > entry->instance_size)
        return EINVAL;
    VkViewport viewport = {
        .x = 0.0f, .y = 0.0f,
        .width = (float)entry->extent.width,
        .height = (float)entry->extent.height,
        .minDepth = 0.0f, .maxDepth = 1.0f
    };
    VkRect2D scissor = { .offset = { 0, 0 }, .extent = entry->extent };
    vkCmdBindPipeline(entry->command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, entry->pipeline);
    vkCmdSetViewport(entry->command_buffer, 0, 1, &viewport);
    vkCmdSetScissor(entry->command_buffer, 0, 1, &scissor);
    VkDeviceSize offset = 0;
    vkCmdBindVertexBuffers(entry->command_buffer, 0, 1, &entry->instance_buffer, &offset);
    vkCmdDraw(entry->command_buffer, 3, count, 0, 0);
    return 0;
}

int gfx_create_points_pipeline(uint32_t handle, const char *vertex_path, const char *fragment_path, uint32_t *out)
{
    if (!out)
        return EINVAL;
    *out = 0;
    VkGfxEntry *entry = lookup(handle);
    if (!entry || !vertex_path || !fragment_path || entry->device == VK_NULL_HANDLE)
        return EINVAL;
    if (entry->points_pipeline_layout)
        return EBUSY;

    uint32_t *vs_code = NULL, *fs_code = NULL;
    size_t vs_size = 0, fs_size = 0;
    int rc = read_spirv(vertex_path, &vs_code, &vs_size);
    if (rc)
        return rc;
    rc = read_spirv(fragment_path, &fs_code, &fs_size);
    if (rc) {
        free(vs_code);
        return rc;
    }
    VkShaderModuleCreateInfo module_info = { .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO };
    module_info.codeSize = vs_size;
    module_info.pCode = vs_code;
    VkResult result = vkCreateShaderModule(entry->device, &module_info, NULL, &entry->points_vertex_module);
    free(vs_code);
    if (result != VK_SUCCESS) {
        free(fs_code);
        return EIO;
    }
    module_info.codeSize = fs_size;
    module_info.pCode = fs_code;
    result = vkCreateShaderModule(entry->device, &module_info, NULL, &entry->points_fragment_module);
    free(fs_code);
    if (result != VK_SUCCESS) {
        destroy_points_resources(entry);
        return EIO;
    }

    VkDescriptorSetLayoutBinding binding = {
        .binding = 0,
        .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
        .descriptorCount = 1,
        .stageFlags = VK_SHADER_STAGE_VERTEX_BIT
    };
    VkDescriptorSetLayoutCreateInfo set_layout_info = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
        .bindingCount = 1,
        .pBindings = &binding
    };
    if (vkCreateDescriptorSetLayout(entry->device, &set_layout_info, NULL, &entry->points_desc_layout) != VK_SUCCESS) {
        destroy_points_resources(entry);
        return EIO;
    }
    VkPushConstantRange push_range = {
        .stageFlags = VK_SHADER_STAGE_VERTEX_BIT,
        .offset = 0,
        .size = sizeof(PointsPush)
    };
    VkPipelineLayoutCreateInfo layout_info = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
        .setLayoutCount = 1,
        .pSetLayouts = &entry->points_desc_layout,
        .pushConstantRangeCount = 1,
        .pPushConstantRanges = &push_range
    };
    if (vkCreatePipelineLayout(entry->device, &layout_info, NULL, &entry->points_pipeline_layout) != VK_SUCCESS) {
        destroy_points_resources(entry);
        return EIO;
    }
    VkDescriptorPoolSize pool_size = {
        .type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
        .descriptorCount = 1
    };
    VkDescriptorPoolCreateInfo pool_info = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
        .maxSets = 1,
        .poolSizeCount = 1,
        .pPoolSizes = &pool_size
    };
    if (vkCreateDescriptorPool(entry->device, &pool_info, NULL, &entry->points_desc_pool) != VK_SUCCESS) {
        destroy_points_resources(entry);
        return EIO;
    }
    VkDescriptorSetAllocateInfo alloc_info = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
        .descriptorPool = entry->points_desc_pool,
        .descriptorSetCount = 1,
        .pSetLayouts = &entry->points_desc_layout
    };
    if (vkAllocateDescriptorSets(entry->device, &alloc_info, &entry->points_desc_set) != VK_SUCCESS) {
        destroy_points_resources(entry);
        return EIO;
    }

    rc = create_points_graphics_pipeline(entry);
    if (rc) {
        destroy_points_resources(entry);
        return rc;
    }
    *out = handle;
    return 0;
}

static int gfx_is_finite(float v)
{
    return v - v == 0.0f;
}

int gfx_set_orbit_camera(uint32_t handle, float yaw, float pitch, float distance)
{
    VkGfxEntry *entry = lookup(handle);
    if (!entry || !gfx_is_finite(yaw) || !gfx_is_finite(pitch) || !gfx_is_finite(distance) || distance <= 0.0f)
        return EINVAL;
    entry->camera_free = 0;
    entry->cam_yaw = yaw;
    entry->cam_pitch = pitch;
    entry->cam_distance = distance;
    return 0;
}

int gfx_set_free_camera(uint32_t handle, float x, float y, float z, float yaw, float pitch)
{
    VkGfxEntry *entry = lookup(handle);
    if (!entry || !gfx_is_finite(x) || !gfx_is_finite(y) || !gfx_is_finite(z) ||
        !gfx_is_finite(yaw) || !gfx_is_finite(pitch))
        return EINVAL;
    entry->camera_free = 1;
    entry->cam_position[0] = x;
    entry->cam_position[1] = y;
    entry->cam_position[2] = z;
    entry->cam_yaw = yaw;
    entry->cam_pitch = pitch;
    return 0;
}

int gfx_draw_points(uint32_t handle, uint32_t pipeline, uint32_t buffer, uint32_t count)
{
    VkGfxEntry *entry = lookup(handle);
    if (!entry || !entry->frame_active || pipeline != handle || buffer != entry->source_buffer ||
        !entry->points_pipeline || !entry->points_desc_set || !entry->instance_buffer ||
        entry->instance_stride != 8u || count == 0u || (size_t)count * 8u > entry->instance_size)
        return EINVAL;

    /* The previous frame has finished (begin_frame waits on the fence), so the set is not in use. */
    VkDescriptorBufferInfo buffer_info = {
        .buffer = entry->instance_buffer,
        .offset = 0,
        .range = entry->instance_size
    };
    VkWriteDescriptorSet write = {
        .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
        .dstSet = entry->points_desc_set,
        .dstBinding = 0,
        .descriptorCount = 1,
        .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
        .pBufferInfo = &buffer_info
    };
    vkUpdateDescriptorSets(entry->device, 1, &write, 0, NULL);

    PointsPush push;
    float aspect = entry->extent.height ? (float)entry->extent.width / (float)entry->extent.height : 1.0f;
    if (entry->camera_free)
        camera3d_free_view_proj(entry->cam_position, entry->cam_yaw, entry->cam_pitch,
                                aspect, entry->cam_fov_y, push.view_proj);
    else
        camera3d_orbit_view_proj(entry->cam_yaw, entry->cam_pitch, entry->cam_distance,
                                 aspect, entry->cam_fov_y, push.view_proj);
    push.point_size = GFX_POINT_SIZE_PX;
    memset(push.pad, 0, sizeof(push.pad));

    VkViewport viewport = {
        .x = 0.0f, .y = 0.0f,
        .width = (float)entry->extent.width,
        .height = (float)entry->extent.height,
        .minDepth = 0.0f, .maxDepth = 1.0f
    };
    VkRect2D scissor = { .offset = { 0, 0 }, .extent = entry->extent };
    vkCmdBindPipeline(entry->command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, entry->points_pipeline);
    vkCmdBindDescriptorSets(entry->command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
                            entry->points_pipeline_layout, 0, 1, &entry->points_desc_set, 0, NULL);
    vkCmdPushConstants(entry->command_buffer, entry->points_pipeline_layout,
                       VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(push), &push);
    vkCmdSetViewport(entry->command_buffer, 0, 1, &viewport);
    vkCmdSetScissor(entry->command_buffer, 0, 1, &scissor);
    vkCmdDraw(entry->command_buffer, count, 1, 0, 0);
    return 0;
}

int gfx_end_frame(uint32_t handle)
{
    VkGfxEntry *entry = lookup(handle);
    if (!entry || !entry->frame_active)
        return EINVAL;
    int overlay_code = draw_overlay(entry);
    vkCmdEndRenderPass(entry->command_buffer);
    if (vkEndCommandBuffer(entry->command_buffer) != VK_SUCCESS) {
        entry->frame_active = 0;
    gfx_overlay_rect_count = 0u;
        return EIO;
    }
    VkPipelineStageFlags wait_stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSubmitInfo submit = {
        .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
        .waitSemaphoreCount = 1,
        .pWaitSemaphores = &entry->image_available,
        .pWaitDstStageMask = &wait_stage,
        .commandBufferCount = 1,
        .pCommandBuffers = &entry->command_buffer,
        .signalSemaphoreCount = 1,
        .pSignalSemaphores = &entry->render_finished
    };
    VkResult result = vkQueueSubmit(entry->queue, 1, &submit, entry->frame_fence);
    if (result != VK_SUCCESS) {
        entry->frame_active = 0;
    gfx_overlay_rect_count = 0u;
        return EIO;
    }
    VkPresentInfoKHR present = {
        .sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,
        .waitSemaphoreCount = 1,
        .pWaitSemaphores = &entry->render_finished,
        .swapchainCount = 1,
        .pSwapchains = &entry->swapchain,
        .pImageIndices = &entry->current_image
    };
    result = vkQueuePresentKHR(entry->queue, &present);
    entry->frame_active = 0;
    gfx_overlay_rect_count = 0u;
    struct timespec end;
    if (clock_gettime(CLOCK_MONOTONIC, &end))
        return errno ? errno : EIO;
    double elapsed = (double)(end.tv_sec - entry->frame_start.tv_sec) * 1000.0 +
                     (double)(end.tv_nsec - entry->frame_start.tv_nsec) / 1000000.0;
    
    ++entry->fps_frames;
    entry->fps_total_ms += elapsed;
    if (entry->fps_frames == 120u) {
        double average = entry->fps_total_ms / 120.0;
        fprintf(stderr, "gfx_vk frame: %.3f ms, %.1f FPS (120-frame average)\n",
                average, average > 0.0 ? 1000.0 / average : 0.0);
        entry->fps_frames = 0;
        entry->fps_total_ms = 0.0;
    }
    if (entry->resize_pending || result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_SUBOPTIMAL_KHR) {
        entry->resize_pending = 0;
        vkDeviceWaitIdle(entry->device);
        return create_swapchain(entry);
    }
    if (overlay_code)
        return overlay_code;
    return result == VK_SUCCESS ? 0 : EIO;
}

int gfx_shutdown(uint32_t handle)
{
    VkGfxEntry *entry = lookup(handle);
    if (!entry)
        return EINVAL;
    vkDeviceWaitIdle(entry->device);
    destroy_swapchain(entry);
    destroy_points_resources(entry);
    destroy_overlay_buffer(entry);
    if (entry->instance_buffer) vkDestroyBuffer(entry->device, entry->instance_buffer, NULL);
    if (entry->instance_memory) vkFreeMemory(entry->device, entry->instance_memory, NULL);
    if (entry->vertex_module) vkDestroyShaderModule(entry->device, entry->vertex_module, NULL);
    if (entry->fragment_module) vkDestroyShaderModule(entry->device, entry->fragment_module, NULL);
    if (entry->frame_fence) vkDestroyFence(entry->device, entry->frame_fence, NULL);
    if (entry->image_available) vkDestroySemaphore(entry->device, entry->image_available, NULL);
    if (entry->render_finished) vkDestroySemaphore(entry->device, entry->render_finished, NULL);
    if (entry->command_pool) vkDestroyCommandPool(entry->device, entry->command_pool, NULL);
    if (entry->device) {
        gfx_vk_destroy_compute_for_device(entry->device);
        vkDestroyDevice(entry->device, NULL);
    }
    if (entry->surface) vkDestroySurfaceKHR(entry->instance, entry->surface, NULL);
    if (entry->instance) vkDestroyInstance(entry->instance, NULL);
    entry->active = 0;
    entry->frame_active = 0;
    gfx_overlay_rect_count = 0u;
    entry->window = NULL;
    if (entry->generation < UINT32_MAX)
        ++entry->generation;
    return 0;
}

#ifndef io_res
extern Term io_res(Env, IoWork *, Term);
extern void io_eff(uint32_t, Term (*)(Env, Term *, IoWork *));
#endif
#ifndef CID
#define C_ID(x) 0
#define CID C_ID
#endif

static Term vk_result(Env env, IoWork *work, Term value, int code)
{
    work->code = code;
    work->text = NULL;
    return io_res(env, work, value);
}
Term gfx_init_run(Env env, Term *args, IoWork *work)
{
    uint32_t handle = 0;
    int code = gfx_init((uint32_t)args[0], &handle);
    return vk_result(env, work, handle, code);
}
#ifndef CID____src_gfx_vk_init
#define CID____src_gfx_vk_init UINT32_MAX
#endif
#ifndef CID____src_gfx_vk_begin_frame
#define CID____src_gfx_vk_begin_frame UINT32_MAX
#endif
#ifndef CID____src_gfx_vk_create_shader
#define CID____src_gfx_vk_create_shader UINT32_MAX
#endif
#ifndef CID____src_gfx_vk_bind_instance_buffer
#define CID____src_gfx_vk_bind_instance_buffer UINT32_MAX
#endif
#ifndef CID____src_gfx_vk_draw_instanced
#define CID____src_gfx_vk_draw_instanced UINT32_MAX
#endif
#ifndef CID____src_gfx_vk_end_frame
#define CID____src_gfx_vk_end_frame UINT32_MAX
#endif
#ifndef CID____src_gfx_vk_shutdown
#define CID____src_gfx_vk_shutdown UINT32_MAX
#endif
#if CID(init)
static void __attribute__((constructor)) gfx_init_use(void) { uint32_t id = CID(init); if (id != UINT32_MAX) io_eff(id, gfx_init_run); }
#endif
Term gfx_begin_frame_run(Env env, Term *args, IoWork *work)
{
    float values[4];
    for (int i = 0; i < 4; ++i) {
        uint32_t bits = (uint32_t)args[i + 1];
        memcpy(&values[i], &bits, sizeof(values[i]));
    }
    int code = gfx_begin_frame((uint32_t)args[0], values[0], values[1], values[2], values[3]);
    return vk_result(env, work, 0, code);
}
#if CID(begin_frame)
static void __attribute__((constructor)) gfx_begin_frame_use(void) { uint32_t id = CID(begin_frame); if (id != UINT32_MAX) io_eff(id, gfx_begin_frame_run); }
#endif
Term gfx_create_shader_run(Env env, Term *args, IoWork *work)
{
    uint64_t vs_length = 0, fs_length = 0;
    char *vs = io_cstr(env, args[1], &vs_length);
    char *fs = io_cstr(env, args[2], &fs_length);
    if (!vs || !fs) {
        free(vs);
        free(fs);
        return vk_result(env, work, 0, ENOMEM);
    }
    uint32_t shader = 0;
    int code = gfx_create_shader((uint32_t)args[0], vs, fs, &shader);
    free(vs);
    free(fs);
    return vk_result(env, work, shader, code);
}
#if CID(create_shader)
static void __attribute__((constructor)) gfx_create_shader_use(void) { uint32_t id = CID(create_shader); if (id != UINT32_MAX) io_eff(id, gfx_create_shader_run); }
#endif
Term gfx_bind_instance_buffer_run(Env env, Term *args, IoWork *work)
{
    uint32_t binding = 0;
    int code = gfx_bind_instance_buffer((uint32_t)args[0], (uint32_t)args[1],
                                        (uint32_t)args[2], &binding);
    return vk_result(env, work, binding, code);
}
#if CID(bind_instance_buffer)
static void __attribute__((constructor)) gfx_bind_instance_buffer_use(void) { uint32_t id = CID(bind_instance_buffer); if (id != UINT32_MAX) io_eff(id, gfx_bind_instance_buffer_run); }
#endif
Term gfx_draw_instanced_run(Env env, Term *args, IoWork *work)
{
    int code = gfx_draw_instanced((uint32_t)args[0], (uint32_t)args[1],
                                  (uint32_t)args[2], (uint32_t)args[3]);
    return vk_result(env, work, 0, code);
}
#if CID(draw_instanced)
static void __attribute__((constructor)) gfx_draw_instanced_use(void) { uint32_t id = CID(draw_instanced); if (id != UINT32_MAX) io_eff(id, gfx_draw_instanced_run); }
#endif

Term gfx_create_points_pipeline_run(Env env, Term *args, IoWork *work)
{
    uint64_t vs_length = 0, fs_length = 0;
    char *vs = io_cstr(env, args[1], &vs_length);
    char *fs = io_cstr(env, args[2], &fs_length);
    if (!vs || !fs) {
        free(vs);
        free(fs);
        return vk_result(env, work, 0, ENOMEM);
    }
    uint32_t pipeline = 0;
    int code = gfx_create_points_pipeline((uint32_t)args[0], vs, fs, &pipeline);
    free(vs);
    free(fs);
    return vk_result(env, work, pipeline, code);
}
#if CID(create_points_pipeline)
static void __attribute__((constructor)) gfx_create_points_pipeline_use(void) { uint32_t id = CID(create_points_pipeline); if (id != UINT32_MAX) io_eff(id, gfx_create_points_pipeline_run); }
#endif
Term gfx_set_orbit_camera_run(Env env, Term *args, IoWork *work)
{
    float values[3];
    for (int i = 0; i < 3; ++i) {
        uint32_t bits = (uint32_t)args[i + 1];
        memcpy(&values[i], &bits, sizeof(values[i]));
    }
    int code = gfx_set_orbit_camera((uint32_t)args[0], values[0], values[1], values[2]);
    return vk_result(env, work, 0, code);
}
#if CID(set_orbit_camera)
static void __attribute__((constructor)) gfx_set_orbit_camera_use(void) { uint32_t id = CID(set_orbit_camera); if (id != UINT32_MAX) io_eff(id, gfx_set_orbit_camera_run); }
#endif
Term gfx_draw_points_run(Env env, Term *args, IoWork *work)
{
    int code = gfx_draw_points((uint32_t)args[0], (uint32_t)args[1], (uint32_t)args[2], (uint32_t)args[3]);
    return vk_result(env, work, 0, code);
}
#if CID(draw_points)
static void __attribute__((constructor)) gfx_draw_points_use(void) { uint32_t id = CID(draw_points); if (id != UINT32_MAX) io_eff(id, gfx_draw_points_run); }
#endif
Term gfx_end_frame_run(Env env, Term *args, IoWork *work)
{
    int code = gfx_end_frame((uint32_t)args[0]);
    return vk_result(env, work, 0, code);
}
#if CID(end_frame)
static void __attribute__((constructor)) gfx_end_frame_use(void) { uint32_t id = CID(end_frame); if (id != UINT32_MAX) io_eff(id, gfx_end_frame_run); }
#endif
Term gfx_shutdown_run(Env env, Term *args, IoWork *work)
{
    int code = gfx_shutdown((uint32_t)args[0]);
    return vk_result(env, work, 0, code);
}
#if CID(shutdown)
static void __attribute__((constructor)) gfx_shutdown_use(void) { uint32_t id = CID(shutdown); if (id != UINT32_MAX) io_eff(id, gfx_shutdown_run); }
#endif

#ifndef CID____src_gfx_vk_create_compute_pipeline
#define CID____src_gfx_vk_create_compute_pipeline UINT32_MAX
#endif
#ifndef CID____src_gfx_vk_bind_compute_buffer
#define CID____src_gfx_vk_bind_compute_buffer UINT32_MAX
#endif
#ifndef CID____src_gfx_vk_dispatch_compute
#define CID____src_gfx_vk_dispatch_compute UINT32_MAX
#endif

#ifndef CID____src_gfx_vk_draw_rect
#define CID____src_gfx_vk_draw_rect UINT32_MAX
#endif
#ifndef CID____src_gfx_vk_draw_text
#define CID____src_gfx_vk_draw_text UINT32_MAX
#endif
#ifndef CID____src_gfx_vk_draw_graph
#define CID____src_gfx_vk_draw_graph UINT32_MAX
#endif

static float gfx_bits_to_f32(uint32_t bits)
{
    float value = 0.0f;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

Term gfx_draw_rect_run(Env env, Term *args, IoWork *work)
{
    int code = gfx_draw_rect((uint32_t)args[0],
                             gfx_bits_to_f32((uint32_t)args[1]),
                             gfx_bits_to_f32((uint32_t)args[2]),
                             gfx_bits_to_f32((uint32_t)args[3]),
                             gfx_bits_to_f32((uint32_t)args[4]),
                             (uint32_t)args[5]);
    return vk_result(env, work, 0, code);
}
#if CID(draw_rect)
static void __attribute__((constructor)) gfx_draw_rect_use(void)
{
    uint32_t id = CID(draw_rect);
    if (id != UINT32_MAX)
        io_eff(id, gfx_draw_rect_run);
}
#endif

Term gfx_draw_text_run(Env env, Term *args, IoWork *work)
{
    uint64_t length = 0;
    char *text = io_cstr(env, args[3], &length);
    if (!text)
        return vk_result(env, work, 0, ENOMEM);
    int code = gfx_draw_text((uint32_t)args[0],
                             gfx_bits_to_f32((uint32_t)args[1]),
                             gfx_bits_to_f32((uint32_t)args[2]),
                             text, (uint32_t)args[4]);
    free(text);
    return vk_result(env, work, 0, code);
}
#if CID(draw_text)
static void __attribute__((constructor)) gfx_draw_text_use(void)
{
    uint32_t id = CID(draw_text);
    if (id != UINT32_MAX)
        io_eff(id, gfx_draw_text_run);
}
#endif

Term gfx_draw_graph_run(Env env, Term *args, IoWork *work)
{
    void *samples = NULL;
    size_t size = 0;
    uint32_t stride = 0;
    uint32_t count = (uint32_t)args[6];
    int code = bend_buffer_view((uint32_t)args[5], &samples, &size, &stride);
    if (code || !samples || stride != sizeof(float) ||
        (uint64_t)count * sizeof(float) > size)
        return vk_result(env, work, 0, code ? code : EINVAL);
    code = gfx_draw_graph((uint32_t)args[0],
                          gfx_bits_to_f32((uint32_t)args[1]),
                          gfx_bits_to_f32((uint32_t)args[2]),
                          gfx_bits_to_f32((uint32_t)args[3]),
                          gfx_bits_to_f32((uint32_t)args[4]),
                          (const float *)samples, count);
    return vk_result(env, work, 0, code);
}
#if CID(draw_graph)
static void __attribute__((constructor)) gfx_draw_graph_use(void)
{
    uint32_t id = CID(draw_graph);
    if (id != UINT32_MAX)
        io_eff(id, gfx_draw_graph_run);
}
#endif

static void vk_cmd_barrier_compute_to_draw(VkCommandBuffer cmd)
{
    VkMemoryBarrier barrier = {
        .sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER,
        .srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT,
        .dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT
    };
    vkCmdPipelineBarrier(
        cmd,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        VK_PIPELINE_STAGE_VERTEX_INPUT_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT,
        0,
        1, &barrier,
        0, NULL,
        0, NULL
    );
}

#define GFX_VK_MAX_COMPUTE_PIPELINES 16u
#define GFX_VK_MAX_COMPUTE_BINDINGS 4u

typedef struct GfxVkComputeSlot {
    int in_use;
    VkDevice device;
    VkDescriptorSetLayout desc_layout;
    VkPipelineLayout pipe_layout;
    VkPipeline pipeline;
    VkDescriptorPool desc_pool;
    VkDescriptorSet desc_set;
    VkBuffer buffers[GFX_VK_MAX_COMPUTE_BINDINGS];
    VkDeviceMemory owned_mem[GFX_VK_MAX_COMPUTE_BINDINGS];
    uint8_t owned[GFX_VK_MAX_COMPUTE_BINDINGS];
    VkDeviceSize sizes[GFX_VK_MAX_COMPUTE_BINDINGS];
    uint8_t bound[GFX_VK_MAX_COMPUTE_BINDINGS];
} GfxVkComputeSlot;

static GfxVkComputeSlot g_vk_compute[GFX_VK_MAX_COMPUTE_PIPELINES];

static void gfx_vk_destroy_compute_for_device(VkDevice dev)
{
    if (dev == VK_NULL_HANDLE) return;
    for (uint32_t i = 0; i < GFX_VK_MAX_COMPUTE_PIPELINES; ++i) {
        GfxVkComputeSlot *slot = &g_vk_compute[i];
        if (!slot->in_use || slot->device != dev) continue;
        for (uint32_t b = 0; b < GFX_VK_MAX_COMPUTE_BINDINGS; ++b) {
            if (slot->owned[b] && slot->buffers[b] != VK_NULL_HANDLE) {
                vkDestroyBuffer(dev, slot->buffers[b], NULL);
            }
            if (slot->owned[b] && slot->owned_mem[b] != VK_NULL_HANDLE) {
                vkFreeMemory(dev, slot->owned_mem[b], NULL);
            }
            slot->buffers[b] = VK_NULL_HANDLE;
            slot->owned_mem[b] = VK_NULL_HANDLE;
            slot->owned[b] = 0u;
            slot->sizes[b] = 0;
            slot->bound[b] = 0u;
        }
        if (slot->desc_pool != VK_NULL_HANDLE) {
            vkDestroyDescriptorPool(dev, slot->desc_pool, NULL);
        }
        if (slot->pipeline != VK_NULL_HANDLE) {
            vkDestroyPipeline(dev, slot->pipeline, NULL);
        }
        if (slot->pipe_layout != VK_NULL_HANDLE) {
            vkDestroyPipelineLayout(dev, slot->pipe_layout, NULL);
        }
        if (slot->desc_layout != VK_NULL_HANDLE) {
            vkDestroyDescriptorSetLayout(dev, slot->desc_layout, NULL);
        }
        memset(slot, 0, sizeof(*slot));
    }
}

static int gfx_vk_alloc_ssbo(VkGfxEntry *entry, VkDeviceSize size, VkBuffer *out_buf, VkDeviceMemory *out_mem)
{
    VkBufferCreateInfo binfo = {
        .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
        .size = size,
        .usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
        .sharingMode = VK_SHARING_MODE_EXCLUSIVE
    };
    VkBuffer buf = VK_NULL_HANDLE;
    if (vkCreateBuffer(entry->device, &binfo, NULL, &buf) != VK_SUCCESS) return EIO;

    VkMemoryRequirements req;
    vkGetBufferMemoryRequirements(entry->device, buf, &req);
    uint32_t type_idx = memory_type(entry, req.memoryTypeBits,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (type_idx == UINT32_MAX) {
        vkDestroyBuffer(entry->device, buf, NULL);
        return ENOMEM;
    }

    VkMemoryAllocateInfo ainfo = {
        .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
        .allocationSize = req.size,
        .memoryTypeIndex = type_idx
    };
    VkDeviceMemory mem = VK_NULL_HANDLE;
    if (vkAllocateMemory(entry->device, &ainfo, NULL, &mem) != VK_SUCCESS) {
        vkDestroyBuffer(entry->device, buf, NULL);
        return ENOMEM;
    }
    if (vkBindBufferMemory(entry->device, buf, mem, 0) != VK_SUCCESS) {
        vkFreeMemory(entry->device, mem, NULL);
        vkDestroyBuffer(entry->device, buf, NULL);
        return EIO;
    }
    *out_buf = buf;
    *out_mem = mem;
    return 0;
}

static VkDeviceSize gfx_vk_compute_bytes(VkDevice dev, uint32_t skip_slot, uint32_t skip_binding)
{
    VkDeviceSize total = 0;
    for (uint32_t i = 0; i < GFX_VK_MAX_COMPUTE_PIPELINES; ++i) {
        const GfxVkComputeSlot *slot = &g_vk_compute[i];
        if (!slot->in_use || slot->device != dev) continue;
        for (uint32_t b = 0; b < GFX_VK_MAX_COMPUTE_BINDINGS; ++b) {
            if (i == skip_slot && b == skip_binding) continue;
            if (slot->owned[b]) total += slot->sizes[b];
        }
    }
    return total;
}

int gfx_create_compute_pipeline(uint32_t gfx, const char *spirv_path, uint32_t *out) {
    if (out) *out = 0u;
    if (!gfx || !spirv_path || !out) return EINVAL;
    VkGfxEntry *entry = lookup(gfx);
    if (!entry || entry->device == VK_NULL_HANDLE) return EINVAL;
    if (gpu_limits_check_workgroup(&entry->compute_limits, GPU_COMPUTE_WORKGROUP_X) != 0) return ENOTSUP;

    uint32_t slot_idx = 0u;
    int found = 0;
    for (uint32_t i = 0; i < GFX_VK_MAX_COMPUTE_PIPELINES; ++i) {
        if (!g_vk_compute[i].in_use) { slot_idx = i; found = 1; break; }
    }
    if (!found) return ENOMEM;

    uint32_t *code = NULL;
    size_t code_size = 0;
    int rc = read_spirv(spirv_path, &code, &code_size);
    if (rc != 0) return rc;

    VkShaderModuleCreateInfo mod_info = {
        .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
        .codeSize = code_size,
        .pCode = code
    };
    VkShaderModule shader = VK_NULL_HANDLE;
    VkResult vr = vkCreateShaderModule(entry->device, &mod_info, NULL, &shader);
    free(code);
    if (vr != VK_SUCCESS) return EIO;

    VkDescriptorSetLayoutBinding bindings[GFX_VK_MAX_COMPUTE_BINDINGS];
    for (uint32_t i = 0; i < GFX_VK_MAX_COMPUTE_BINDINGS; ++i) {
        bindings[i].binding = i;
        bindings[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        bindings[i].descriptorCount = 1;
        bindings[i].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        bindings[i].pImmutableSamplers = NULL;
    }
    VkDescriptorSetLayoutCreateInfo dsl_info = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
        .bindingCount = GFX_VK_MAX_COMPUTE_BINDINGS,
        .pBindings = bindings
    };
    GfxVkComputeSlot *slot = &g_vk_compute[slot_idx];
    memset(slot, 0, sizeof(*slot));
    slot->device = entry->device;

    if (vkCreateDescriptorSetLayout(entry->device, &dsl_info, NULL, &slot->desc_layout) != VK_SUCCESS) {
        vkDestroyShaderModule(entry->device, shader, NULL);
        return EIO;
    }
    VkPipelineLayoutCreateInfo pl_info = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
        .setLayoutCount = 1,
        .pSetLayouts = &slot->desc_layout
    };
    if (vkCreatePipelineLayout(entry->device, &pl_info, NULL, &slot->pipe_layout) != VK_SUCCESS) {
        vkDestroyDescriptorSetLayout(entry->device, slot->desc_layout, NULL);
        vkDestroyShaderModule(entry->device, shader, NULL);
        return EIO;
    }
    VkComputePipelineCreateInfo cp_info = {
        .sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,
        .stage = {
            .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
            .stage = VK_SHADER_STAGE_COMPUTE_BIT,
            .module = shader,
            .pName = "main"
        },
        .layout = slot->pipe_layout
    };
    vr = vkCreateComputePipelines(entry->device, VK_NULL_HANDLE, 1, &cp_info, NULL, &slot->pipeline);
    vkDestroyShaderModule(entry->device, shader, NULL);
    if (vr != VK_SUCCESS) {
        vkDestroyPipelineLayout(entry->device, slot->pipe_layout, NULL);
        vkDestroyDescriptorSetLayout(entry->device, slot->desc_layout, NULL);
        return EIO;
    }

    VkDescriptorPoolSize pool_size = {
        .type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
        .descriptorCount = GFX_VK_MAX_COMPUTE_BINDINGS
    };
    VkDescriptorPoolCreateInfo pool_info = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
        .maxSets = 1,
        .poolSizeCount = 1,
        .pPoolSizes = &pool_size
    };
    if (vkCreateDescriptorPool(entry->device, &pool_info, NULL, &slot->desc_pool) != VK_SUCCESS) {
        vkDestroyPipeline(entry->device, slot->pipeline, NULL);
        vkDestroyPipelineLayout(entry->device, slot->pipe_layout, NULL);
        vkDestroyDescriptorSetLayout(entry->device, slot->desc_layout, NULL);
        return EIO;
    }
    VkDescriptorSetAllocateInfo alloc_info = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
        .descriptorPool = slot->desc_pool,
        .descriptorSetCount = 1,
        .pSetLayouts = &slot->desc_layout
    };
    if (vkAllocateDescriptorSets(entry->device, &alloc_info, &slot->desc_set) != VK_SUCCESS) {
        vkDestroyDescriptorPool(entry->device, slot->desc_pool, NULL);
        vkDestroyPipeline(entry->device, slot->pipeline, NULL);
        vkDestroyPipelineLayout(entry->device, slot->pipe_layout, NULL);
        vkDestroyDescriptorSetLayout(entry->device, slot->desc_layout, NULL);
        return EIO;
    }

    slot->in_use = 1;
    *out = slot_idx + 1u;
    return 0;
}

int gfx_bind_compute_buffer(uint32_t gfx, uint32_t pipeline, uint32_t binding, uint32_t buffer) {
    if (!gfx || !pipeline || pipeline > GFX_VK_MAX_COMPUTE_PIPELINES || !buffer) return EINVAL;
    if (binding >= GFX_VK_MAX_COMPUTE_BINDINGS) return EINVAL;
    VkGfxEntry *entry = lookup(gfx);
    GfxVkComputeSlot *slot = &g_vk_compute[pipeline - 1u];
    if (!entry || !slot->in_use || slot->device != entry->device) return EINVAL;

    void *host_ptr = NULL;
    size_t host_size = 0;
    uint32_t host_stride = 0;
    if (bend_buffer_view(buffer, &host_ptr, &host_size, &host_stride) != 0 || host_size == 0) {
        return EINVAL;
    }
    VkDeviceSize size = (VkDeviceSize)host_size;
    VkBuffer vk_buf = VK_NULL_HANDLE;

    int shares_instance = entry->source_buffer == buffer && entry->instance_buffer != VK_NULL_HANDLE &&
                          entry->instance_size >= size;
    if (!shares_instance) {
        VkDeviceSize instance_bytes = entry->instance_buffer ? (VkDeviceSize)entry->instance_size : 0;
        VkDeviceSize in_use = gfx_vk_compute_bytes(entry->device, pipeline - 1u, binding) + instance_bytes;
        int limit_rc = gpu_limits_check_binding(&entry->compute_limits, in_use, size);
        if (limit_rc != 0) return limit_rc;
    } else if (size > entry->compute_limits.max_storage_range) {
        return ENOSPC;
    }

    if (entry->source_buffer == buffer && entry->instance_buffer != VK_NULL_HANDLE && entry->instance_size >= size) {
        if (slot->owned[binding] && slot->buffers[binding] != VK_NULL_HANDLE) {
            vkDestroyBuffer(entry->device, slot->buffers[binding], NULL);
            vkFreeMemory(entry->device, slot->owned_mem[binding], NULL);
            slot->owned[binding] = 0u;
            slot->owned_mem[binding] = VK_NULL_HANDLE;
        }
        vk_buf = entry->instance_buffer;
    } else {
        if (!slot->owned[binding] || slot->sizes[binding] < size) {
            if (slot->owned[binding] && slot->buffers[binding] != VK_NULL_HANDLE) {
                vkDestroyBuffer(entry->device, slot->buffers[binding], NULL);
                vkFreeMemory(entry->device, slot->owned_mem[binding], NULL);
            }
            VkBuffer new_buf = VK_NULL_HANDLE;
            VkDeviceMemory new_mem = VK_NULL_HANDLE;
            int rc = gfx_vk_alloc_ssbo(entry, size, &new_buf, &new_mem);
            if (rc != 0) return rc;
            slot->buffers[binding] = new_buf;
            slot->owned_mem[binding] = new_mem;
            slot->owned[binding] = 1u;
        }
        vk_buf = slot->buffers[binding];
        if (host_ptr) {
            void *mapped = NULL;
            if (vkMapMemory(entry->device, slot->owned_mem[binding], 0, size, 0, &mapped) == VK_SUCCESS) {
                memcpy(mapped, host_ptr, host_size);
                vkUnmapMemory(entry->device, slot->owned_mem[binding]);
            }
        }
    }

    slot->buffers[binding] = vk_buf;
    slot->sizes[binding] = size;
    slot->bound[binding] = 1u;

    VkDescriptorBufferInfo buf_info = {
        .buffer = vk_buf,
        .offset = 0,
        .range = size
    };
    VkWriteDescriptorSet write = {
        .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
        .dstSet = slot->desc_set,
        .dstBinding = binding,
        .descriptorCount = 1,
        .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
        .pBufferInfo = &buf_info
    };
    vkUpdateDescriptorSets(entry->device, 1, &write, 0, NULL);
    return 0;
}

int gfx_dispatch_compute(uint32_t gfx, uint32_t pipeline, uint32_t gx, uint32_t gy, uint32_t gz) {
    if (!gfx || !pipeline || pipeline > GFX_VK_MAX_COMPUTE_PIPELINES) return EINVAL;
    VkGfxEntry *entry = lookup(gfx);
    GfxVkComputeSlot *slot = &g_vk_compute[pipeline - 1u];
    if (!entry || !slot->in_use || slot->device != entry->device) return EINVAL;
    int limit_rc = gpu_limits_check_dispatch(&entry->compute_limits, gx, gy, gz);
    if (limit_rc != 0) return limit_rc;
    if (entry->frame_active) return EBUSY;
    if (entry->command_pool == VK_NULL_HANDLE || entry->queue == VK_NULL_HANDLE) return EINVAL;

    VkCommandBufferAllocateInfo cb_info = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
        .commandPool = entry->command_pool,
        .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
        .commandBufferCount = 1
    };
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    if (vkAllocateCommandBuffers(entry->device, &cb_info, &cmd) != VK_SUCCESS) return EIO;

    VkCommandBufferBeginInfo begin_info = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT
    };
    if (vkBeginCommandBuffer(cmd, &begin_info) != VK_SUCCESS) {
        vkFreeCommandBuffers(entry->device, entry->command_pool, 1, &cmd);
        return EIO;
    }

    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, slot->pipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, slot->pipe_layout, 0, 1, &slot->desc_set, 0, NULL);
    vkCmdDispatch(cmd, gx, gy, gz);
    vk_cmd_barrier_compute_to_draw(cmd);

    if (vkEndCommandBuffer(cmd) != VK_SUCCESS) {
        vkFreeCommandBuffers(entry->device, entry->command_pool, 1, &cmd);
        return EIO;
    }

    VkSubmitInfo submit = {
        .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
        .commandBufferCount = 1,
        .pCommandBuffers = &cmd
    };
    VkResult vr = vkQueueSubmit(entry->queue, 1, &submit, VK_NULL_HANDLE);
    if (vr == VK_SUCCESS) {
        vkQueueWaitIdle(entry->queue);
    }
    vkFreeCommandBuffers(entry->device, entry->command_pool, 1, &cmd);
    return (vr == VK_SUCCESS) ? 0 : EIO;
}

int gfx_sync_compute_buffer(uint32_t gfx, uint32_t buffer, uint32_t to_host)
{
    if (!gfx || !buffer || to_host > 1u) return EINVAL;
    VkGfxEntry *entry = lookup(gfx);
    if (!entry || entry->device == VK_NULL_HANDLE || entry->source_buffer != buffer ||
        entry->instance_buffer == VK_NULL_HANDLE || entry->instance_map == NULL)
        return EINVAL;
    if (vkDeviceWaitIdle(entry->device) != VK_SUCCESS) return EIO;
    void *host_ptr = NULL;
    size_t host_size = 0;
    uint32_t host_stride = 0;
    if (bend_buffer_view(buffer, &host_ptr, &host_size, &host_stride) != 0 ||
        !host_ptr || host_size == 0 || host_size > entry->instance_size)
        return EINVAL;
    if (to_host != 0u)
        memcpy(host_ptr, entry->instance_map, host_size);
    else
        memcpy(entry->instance_map, host_ptr, host_size);
    return 0;
}

int gfx_draw_rect(uint32_t gfx, float x, float y, float w, float h, uint32_t rgba) {
    if (!gfx || w <= 0.0f || h <= 0.0f) return EINVAL;
    VkGfxEntry *entry = lookup(gfx);
    if (!entry || !entry->frame_active) return EINVAL;
    (void)gfx_overlay_push_rect(gfx_overlay_rects, &gfx_overlay_rect_count, GFX_OVERLAY_MAX_RECTS, x, y, w, h, rgba);
    return 0;
}
int gfx_draw_text(uint32_t gfx, float x, float y, const char *text, uint32_t rgba) {
    if (!gfx || !text) return EINVAL;
    VkGfxEntry *entry = lookup(gfx);
    if (!entry || !entry->frame_active) return EINVAL;
    gfx_overlay_append_text(gfx_overlay_rects, &gfx_overlay_rect_count, GFX_OVERLAY_MAX_RECTS, x, y, 2.0f, text, rgba);
    return 0;
}
int gfx_draw_graph(uint32_t gfx, float x, float y, float w, float h, const float *samples, uint32_t count) {
    if (!gfx || !samples || count == 0u || w <= 0.0f || h <= 0.0f) return EINVAL;
    VkGfxEntry *entry = lookup(gfx);
    if (!entry || !entry->frame_active) return EINVAL;
    gfx_overlay_append_graph(gfx_overlay_rects, &gfx_overlay_rect_count, GFX_OVERLAY_MAX_RECTS, x, y, w, h, samples, count, 0x40E080FFu);
    return 0;
}

Term gfx_create_compute_pipeline_run(Env env, Term *args, IoWork *work)
{
    uint64_t path_length = 0;
    char *path = io_cstr(env, args[1], &path_length);
    if (!path)
        return vk_result(env, work, 0, ENOMEM);
    uint32_t pipeline = 0;
    int code = gfx_create_compute_pipeline((uint32_t)args[0], path, &pipeline);
    free(path);
    return vk_result(env, work, pipeline, code);
}
#if CID(create_compute_pipeline)
static void __attribute__((constructor)) gfx_create_compute_pipeline_use(void)
{
    uint32_t id = CID(create_compute_pipeline);
    if (id != UINT32_MAX)
        io_eff(id, gfx_create_compute_pipeline_run);
}
#endif

Term gfx_bind_compute_buffer_run(Env env, Term *args, IoWork *work)
{
    int code = gfx_bind_compute_buffer((uint32_t)args[0], (uint32_t)args[1],
                                       (uint32_t)args[2], (uint32_t)args[3]);
    return vk_result(env, work, 0, code);
}
#if CID(bind_compute_buffer)
static void __attribute__((constructor)) gfx_bind_compute_buffer_use(void)
{
    uint32_t id = CID(bind_compute_buffer);
    if (id != UINT32_MAX)
        io_eff(id, gfx_bind_compute_buffer_run);
}
#endif

Term gfx_dispatch_compute_run(Env env, Term *args, IoWork *work)
{
    int code = gfx_dispatch_compute((uint32_t)args[0], (uint32_t)args[1],
                                    (uint32_t)args[2], (uint32_t)args[3],
                                    (uint32_t)args[4]);
    return vk_result(env, work, 0, code);
}
#if CID(dispatch_compute)
static void __attribute__((constructor)) gfx_dispatch_compute_use(void)
{
    uint32_t id = CID(dispatch_compute);
    if (id != UINT32_MAX)
        io_eff(id, gfx_dispatch_compute_run);
}
#endif

