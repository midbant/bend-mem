#define _POSIX_C_SOURCE 199309L

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <vulkan/vulkan.h>

#include "gpu_limits.h"
#include "particle_codec.h"

/*
 * Headless check of the 1M uvec2 particle compute passes.
 * Usage: test_gpu_compute_1m <init.spv> <step.spv> [steps]
 * Runs on any Vulkan device with compute queues (lavapipe included) and compares the
 * GPU result word-by-word against the CPU reference in native/particle_codec.c.
 */

#define CHECK_VK(call, what)                                                  \
    do {                                                                      \
        VkResult r_ = (call);                                                 \
        if (r_ != VK_SUCCESS) {                                               \
            fprintf(stderr, "%s failed (VkResult %d)\n", what, (int)r_);      \
            return 1;                                                         \
        }                                                                     \
    } while (0)

static uint32_t *read_spirv(const char *path, size_t *bytes)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    long size = ftell(f);
    if (size <= 0 || (size % 4) != 0 || fseek(f, 0, SEEK_SET) != 0) { fclose(f); return NULL; }
    uint32_t *code = malloc((size_t)size);
    if (code && fread(code, 1, (size_t)size, f) != (size_t)size) { free(code); code = NULL; }
    fclose(f);
    *bytes = (size_t)size;
    return code;
}

static uint32_t find_memory(const VkPhysicalDeviceMemoryProperties *mem, uint32_t bits, VkMemoryPropertyFlags want)
{
    for (uint32_t i = 0; i < mem->memoryTypeCount; ++i) {
        if ((bits & (1u << i)) && (mem->memoryTypes[i].propertyFlags & want) == want) return i;
    }
    return UINT32_MAX;
}

static double max_abs(double a, double b) { return a > b ? a : b; }

int main(int argc, char **argv)
{
    if (argc < 3) {
        fprintf(stderr, "usage: %s <init.spv> <step.spv> [steps]\n", argv[0]);
        return 2;
    }
    uint32_t steps = argc > 3 ? (uint32_t)strtoul(argv[3], NULL, 10) : 4u;
    const uint32_t count = PARTICLE_COUNT_1M;
    const VkDeviceSize bytes = (VkDeviceSize)count * PARTICLE_BYTES;

    size_t init_size = 0, step_size = 0;
    uint32_t *init_code = read_spirv(argv[1], &init_size);
    uint32_t *step_code = read_spirv(argv[2], &step_size);
    if (!init_code || !step_code) {
        fprintf(stderr, "cannot read SPIR-V inputs\n");
        return 1;
    }

    VkApplicationInfo app = { .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_0 };
    VkInstanceCreateInfo ici = { .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &app };
    VkInstance instance;
    CHECK_VK(vkCreateInstance(&ici, NULL, &instance), "vkCreateInstance");

    uint32_t device_count = 0;
    CHECK_VK(vkEnumeratePhysicalDevices(instance, &device_count, NULL), "vkEnumeratePhysicalDevices");
    VkPhysicalDevice *devices = calloc(device_count ? device_count : 1u, sizeof(*devices));
    if (!devices) return 1;
    CHECK_VK(vkEnumeratePhysicalDevices(instance, &device_count, devices), "vkEnumeratePhysicalDevices");

    VkPhysicalDevice physical = VK_NULL_HANDLE;
    uint32_t family = 0;
    for (uint32_t d = 0; d < device_count && physical == VK_NULL_HANDLE; ++d) {
        uint32_t fc = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(devices[d], &fc, NULL);
        VkQueueFamilyProperties *qf = calloc(fc ? fc : 1u, sizeof(*qf));
        if (!qf) return 1;
        vkGetPhysicalDeviceQueueFamilyProperties(devices[d], &fc, qf);
        for (uint32_t q = 0; q < fc; ++q) {
            if ((qf[q].queueFlags & VK_QUEUE_COMPUTE_BIT) && qf[q].queueCount) {
                physical = devices[d];
                family = q;
                break;
            }
        }
        free(qf);
    }
    free(devices);
    if (physical == VK_NULL_HANDLE) {
        fprintf(stderr, "no Vulkan compute device found\n");
        return 1;
    }

    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(physical, &props);
    GpuLimits limits;
    gpu_limits_query(physical, &limits);
    printf("device=\"%s\" vram_heap=%llu MiB vram_budget(%u%%)=%llu MiB max_storage_range=%llu MiB wg_x=%u\n",
        props.deviceName,
        (unsigned long long)(limits.vram_heap_bytes >> 20),
        GPU_VRAM_BUDGET_PERCENT,
        (unsigned long long)(limits.vram_budget >> 20),
        (unsigned long long)(limits.max_storage_range >> 20),
        limits.max_workgroup_size_x);
    if (gpu_limits_check_workgroup(&limits, PARTICLE_WORKGROUP_SIZE) != 0) {
        fprintf(stderr, "device cannot run a 256-wide workgroup\n");
        return 1;
    }
    if (gpu_limits_check_binding(&limits, 0, bytes) != 0) {
        fprintf(stderr, "8 MiB particle buffer does not fit the device budget\n");
        return 1;
    }
    uint32_t groups = (count + PARTICLE_WORKGROUP_SIZE - 1u) / PARTICLE_WORKGROUP_SIZE;
    if (gpu_limits_check_dispatch(&limits, groups, 1, 1) != 0) return 1;

    float queue_priority = 1.0f;
    VkDeviceQueueCreateInfo qci = {
        .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
        .queueFamilyIndex = family,
        .queueCount = 1,
        .pQueuePriorities = &queue_priority
    };
    VkDeviceCreateInfo dci = { .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qci };
    VkDevice device;
    CHECK_VK(vkCreateDevice(physical, &dci, NULL, &device), "vkCreateDevice");
    VkQueue queue;
    vkGetDeviceQueue(device, family, 0, &queue);

    VkPhysicalDeviceMemoryProperties mem;
    vkGetPhysicalDeviceMemoryProperties(physical, &mem);

    VkBufferCreateInfo bci = {
        .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
        .size = bytes,
        .usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
        .sharingMode = VK_SHARING_MODE_EXCLUSIVE
    };
    VkBuffer buffer;
    CHECK_VK(vkCreateBuffer(device, &bci, NULL, &buffer), "vkCreateBuffer");
    VkMemoryRequirements req;
    vkGetBufferMemoryRequirements(device, buffer, &req);
    uint32_t mtype = find_memory(&mem, req.memoryTypeBits,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (mtype == UINT32_MAX) {
        fprintf(stderr, "no host-visible coherent memory type\n");
        return 1;
    }
    VkMemoryAllocateInfo mai = { .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = req.size, .memoryTypeIndex = mtype };
    VkDeviceMemory memory;
    CHECK_VK(vkAllocateMemory(device, &mai, NULL, &memory), "vkAllocateMemory");
    CHECK_VK(vkBindBufferMemory(device, buffer, memory, 0), "vkBindBufferMemory");

    VkDescriptorSetLayoutBinding binding = {
        .binding = 0,
        .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
        .descriptorCount = 1,
        .stageFlags = VK_SHADER_STAGE_COMPUTE_BIT
    };
    VkDescriptorSetLayoutCreateInfo dsli = { .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, .bindingCount = 1, .pBindings = &binding };
    VkDescriptorSetLayout set_layout;
    CHECK_VK(vkCreateDescriptorSetLayout(device, &dsli, NULL, &set_layout), "vkCreateDescriptorSetLayout");
    VkPipelineLayoutCreateInfo pli = { .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .setLayoutCount = 1, .pSetLayouts = &set_layout };
    VkPipelineLayout pipe_layout;
    CHECK_VK(vkCreatePipelineLayout(device, &pli, NULL, &pipe_layout), "vkCreatePipelineLayout");

    VkShaderModuleCreateInfo smi_init = { .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = init_size, .pCode = init_code };
    VkShaderModuleCreateInfo smi_step = { .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = step_size, .pCode = step_code };
    VkShaderModule mod_init, mod_step;
    CHECK_VK(vkCreateShaderModule(device, &smi_init, NULL, &mod_init), "vkCreateShaderModule(init)");
    CHECK_VK(vkCreateShaderModule(device, &smi_step, NULL, &mod_step), "vkCreateShaderModule(step)");

    VkPipeline pipe_init, pipe_step;
    VkComputePipelineCreateInfo cpi[2];
    memset(cpi, 0, sizeof(cpi));
    VkShaderModule mods[2] = { mod_init, mod_step };
    for (int i = 0; i < 2; ++i) {
        cpi[i].sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
        cpi[i].stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        cpi[i].stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        cpi[i].stage.module = mods[i];
        cpi[i].stage.pName = "main";
        cpi[i].layout = pipe_layout;
    }
    VkPipeline pipes[2];
    CHECK_VK(vkCreateComputePipelines(device, VK_NULL_HANDLE, 2, cpi, NULL, pipes), "vkCreateComputePipelines");
    pipe_init = pipes[0];
    pipe_step = pipes[1];

    VkDescriptorPoolSize pool_size = { .type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .descriptorCount = 1 };
    VkDescriptorPoolCreateInfo dpi = { .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, .maxSets = 1, .poolSizeCount = 1, .pPoolSizes = &pool_size };
    VkDescriptorPool pool;
    CHECK_VK(vkCreateDescriptorPool(device, &dpi, NULL, &pool), "vkCreateDescriptorPool");
    VkDescriptorSetAllocateInfo dsai = { .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, .descriptorPool = pool, .descriptorSetCount = 1, .pSetLayouts = &set_layout };
    VkDescriptorSet set;
    CHECK_VK(vkAllocateDescriptorSets(device, &dsai, &set), "vkAllocateDescriptorSets");
    VkDescriptorBufferInfo dbi = { .buffer = buffer, .offset = 0, .range = bytes };
    VkWriteDescriptorSet write = {
        .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
        .dstSet = set,
        .dstBinding = 0,
        .descriptorCount = 1,
        .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
        .pBufferInfo = &dbi
    };
    vkUpdateDescriptorSets(device, 1, &write, 0, NULL);

    VkCommandPoolCreateInfo cpci = { .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, .queueFamilyIndex = family };
    VkCommandPool cmd_pool;
    CHECK_VK(vkCreateCommandPool(device, &cpci, NULL, &cmd_pool), "vkCreateCommandPool");
    VkCommandBufferAllocateInfo cbai = { .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cmd_pool, .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, .commandBufferCount = 1 };
    VkCommandBuffer cmd;
    CHECK_VK(vkAllocateCommandBuffers(device, &cbai, &cmd), "vkAllocateCommandBuffers");

    VkCommandBufferBeginInfo cbbi = { .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT };
    CHECK_VK(vkBeginCommandBuffer(cmd, &cbbi), "vkBeginCommandBuffer");
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipe_layout, 0, 1, &set, 0, NULL);

    VkMemoryBarrier shader_barrier = {
        .sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER,
        .srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT,
        .dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT
    };
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipe_init);
    vkCmdDispatch(cmd, groups, 1, 1);
    for (uint32_t s = 0; s < steps; ++s) {
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &shader_barrier, 0, NULL, 0, NULL);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipe_step);
        vkCmdDispatch(cmd, groups, 1, 1);
    }
    VkMemoryBarrier host_barrier = {
        .sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER,
        .srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT,
        .dstAccessMask = VK_ACCESS_HOST_READ_BIT
    };
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &host_barrier, 0, NULL, 0, NULL);
    CHECK_VK(vkEndCommandBuffer(cmd), "vkEndCommandBuffer");

    VkFenceCreateInfo fci = { .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
    VkFence fence;
    CHECK_VK(vkCreateFence(device, &fci, NULL, &fence), "vkCreateFence");
    VkSubmitInfo submit = { .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &cmd };
    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    CHECK_VK(vkQueueSubmit(queue, 1, &submit, fence), "vkQueueSubmit");
    CHECK_VK(vkWaitForFences(device, 1, &fence, VK_TRUE, UINT64_MAX), "vkWaitForFences");
    clock_gettime(CLOCK_MONOTONIC, &t1);

    void *mapped = NULL;
    CHECK_VK(vkMapMemory(device, memory, 0, bytes, 0, &mapped), "vkMapMemory");
    const ParticleWord *gpu = mapped;

    ParticleWord *cpu = malloc((size_t)count * sizeof(*cpu));
    if (!cpu) return 1;
    particle_init_words(cpu, count);
    particle_step_words(cpu, count, steps, 1.0f);

    /* Each step can move a value by at most one quantization bin, so the tolerance grows with steps. */
    const double bins = (double)steps + 1.0;
    const double tol_xy = bins * 2.0 / 65535.0 + 1e-6;
    const double tol_z = bins * 2.0 / 255.0 + 1e-6;
    const double tol_v = bins * (double)PARTICLE_VEL_MAX / 31.0 + 1e-6;
    double worst_xy = 0.0, worst_z = 0.0, worst_v = 0.0;
    uint32_t exact = 0u, phase_mismatch = 0u, over = 0u;
    for (uint32_t i = 0; i < count; ++i) {
        ParticleState g, c;
        particle_unpack(gpu[i], &g);
        particle_unpack(cpu[i], &c);
        if (gpu[i].x == cpu[i].x && gpu[i].y == cpu[i].y) exact++;
        if (g.phase != c.phase) phase_mismatch++;
        worst_xy = max_abs(worst_xy, max_abs(fabs(g.px - c.px), fabs(g.py - c.py)));
        worst_z = max_abs(worst_z, fabs(g.pz - c.pz));
        worst_v = max_abs(worst_v, max_abs(fabs(g.vx - c.vx), max_abs(fabs(g.vy - c.vy), fabs(g.vz - c.vz))));
        if (fabs(g.px - c.px) > tol_xy || fabs(g.py - c.py) > tol_xy ||
            fabs(g.pz - c.pz) > tol_z || fabs(g.vx - c.vx) > tol_v ||
            fabs(g.vy - c.vy) > tol_v || fabs(g.vz - c.vz) > tol_v)
            over++;
    }
    double ms = (double)(t1.tv_sec - t0.tv_sec) * 1e3 + (double)(t1.tv_nsec - t0.tv_nsec) / 1e6;
    printf("particles=%u steps=%u groups=%u gpu_ms=%.1f exact_words=%u\n", count, steps, groups, ms, exact);
    printf("max_err pos_xy=%.6f pos_z=%.6f vel=%.6f phase_mismatch=%u outside_tolerance=%u\n",
        worst_xy, worst_z, worst_v, phase_mismatch, over);

    int ok = (over == 0u) && (phase_mismatch == 0u);
    printf("%s\n", ok ? "gpu 1M uvec2 parity: PASS" : "gpu 1M uvec2 parity: FAIL");

    free(cpu);
    vkUnmapMemory(device, memory);
    vkDestroyFence(device, fence, NULL);
    vkDestroyCommandPool(device, cmd_pool, NULL);
    vkDestroyDescriptorPool(device, pool, NULL);
    vkDestroyPipeline(device, pipe_init, NULL);
    vkDestroyPipeline(device, pipe_step, NULL);
    vkDestroyShaderModule(device, mod_init, NULL);
    vkDestroyShaderModule(device, mod_step, NULL);
    vkDestroyPipelineLayout(device, pipe_layout, NULL);
    vkDestroyDescriptorSetLayout(device, set_layout, NULL);
    vkDestroyBuffer(device, buffer, NULL);
    vkFreeMemory(device, memory, NULL);
    vkDestroyDevice(device, NULL);
    vkDestroyInstance(instance, NULL);
    free(init_code);
    free(step_code);
    return ok ? 0 : 1;
}
