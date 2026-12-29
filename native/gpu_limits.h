#ifndef BEND_GPU_LIMITS_H
#define BEND_GPU_LIMITS_H

#include <errno.h>
#include <vulkan/vulkan.h>

#define GPU_VRAM_BUDGET_PERCENT 80u
#define GPU_COMPUTE_WORKGROUP_X 256u

typedef struct GpuLimits {
    VkDeviceSize min_storage_offset_alignment;
    VkDeviceSize max_storage_range;
    uint32_t max_workgroup_size_x;
    uint32_t max_workgroup_invocations;
    uint32_t max_workgroup_count[3];
    VkDeviceSize vram_heap_bytes;
    VkDeviceSize vram_budget;
} GpuLimits;

/* Budget is GPU_VRAM_BUDGET_PERCENT of the largest device-local heap (or the largest heap if none is marked). */
static inline void gpu_limits_query(VkPhysicalDevice physical, GpuLimits *out)
{
    VkPhysicalDeviceProperties props;
    VkPhysicalDeviceMemoryProperties mem;
    vkGetPhysicalDeviceProperties(physical, &props);
    vkGetPhysicalDeviceMemoryProperties(physical, &mem);

    out->min_storage_offset_alignment = props.limits.minStorageBufferOffsetAlignment;
    out->max_storage_range = props.limits.maxStorageBufferRange;
    out->max_workgroup_size_x = props.limits.maxComputeWorkGroupSize[0];
    out->max_workgroup_invocations = props.limits.maxComputeWorkGroupInvocations;
    for (uint32_t a = 0; a < 3u; ++a)
        out->max_workgroup_count[a] = props.limits.maxComputeWorkGroupCount[a];

    VkDeviceSize largest_local = 0;
    VkDeviceSize largest_any = 0;
    for (uint32_t i = 0; i < mem.memoryHeapCount; ++i) {
        VkDeviceSize size = mem.memoryHeaps[i].size;
        if (size > largest_any) largest_any = size;
        if ((mem.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) && size > largest_local)
            largest_local = size;
    }
    out->vram_heap_bytes = largest_local ? largest_local : largest_any;
    out->vram_budget = out->vram_heap_bytes / 100u * GPU_VRAM_BUDGET_PERCENT;
}

/* Returns 0 when the binding fits, otherwise an errno value (ENOSPC: range, ENOMEM: budget). */
static inline int gpu_limits_check_binding(const GpuLimits *limits, VkDeviceSize bytes_in_use, VkDeviceSize size)
{
    if (size == 0) return EINVAL;
    if (size > limits->max_storage_range) return ENOSPC;
    if (bytes_in_use > limits->vram_budget || size > limits->vram_budget - bytes_in_use) return ENOMEM;
    return 0;
}

static inline int gpu_limits_check_offset(const GpuLimits *limits, VkDeviceSize offset)
{
    if (limits->min_storage_offset_alignment == 0) return 0;
    return (offset % limits->min_storage_offset_alignment) == 0 ? 0 : EINVAL;
}

static inline int gpu_limits_check_workgroup(const GpuLimits *limits, uint32_t local_x)
{
    if (local_x == 0 || local_x > limits->max_workgroup_size_x || local_x > limits->max_workgroup_invocations)
        return ENOTSUP;
    return 0;
}

static inline int gpu_limits_check_dispatch(const GpuLimits *limits, uint32_t gx, uint32_t gy, uint32_t gz)
{
    const uint32_t groups[3] = { gx, gy, gz };
    for (uint32_t a = 0; a < 3u; ++a) {
        if (groups[a] == 0 || groups[a] > limits->max_workgroup_count[a]) return EINVAL;
    }
    return 0;
}


#endif
