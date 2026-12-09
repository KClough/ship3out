/* Standalone adapter exercise: no window, no injected timings. The only
 * waits are test-owned final fences, outside the production profiling path.
 * make check-r-profile
 * Optional second argument: the native Vulkan library to wrap (SDL picks it in
 * the game; this test has no SDL video, so it opens one itself).
 */
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include "r/r_profile_vk.h"
#include "r/r_profile.h"
#include <assert.h>
#include <dlfcn.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expression) do { VkResult status = (expression); if (status != VK_SUCCESS) { \
    fprintf(stderr, "%s: Vulkan result %d\n", #expression, status); exit(1); } } while (0)
#define INSTANCE(name) PFN_##name name = (PFN_##name)proc(instance, #name); assert(name)
#define DEVICE(name) PFN_##name name = (PFN_##name)device_proc(device, #name); assert(name)

int main(int argc, char **argv)
{
    assert(argc == 2 || argc == 3);
    RProfiler unsupported = {.value.enabled = true};
    r_profile_frame(&unsupported, "metal");
    r_profile_gpu_begin(&unsupported, 8);
    assert(unsupported.value.gpu_state == R_GPU_UNAVAILABLE);
    assert(!unsupported.gpu_recording && unsupported.value.gpu_total_ms == 0);
    assert(strstr(unsupported.value.gpu_reason, "metal"));
    r_profile_frame(&unsupported, "vulkan");
    assert(unsupported.value.gpu_state == R_GPU_UNAVAILABLE);
    puts("Runtime backend selection: Metal and missing adapter never report GPU time");
    void *library = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    if (!library) { fprintf(stderr, "%s\n", dlerror()); return 1; }
    PFN_vkGetInstanceProcAddr proc = (PFN_vkGetInstanceProcAddr)dlsym(library, "vkGetInstanceProcAddr");
    const RVkProfileAPI *(*get_api)(void) = (const RVkProfileAPI *(*)(void))dlsym(library, "r_vk_profile_api");
    assert(proc && get_api);
    const RVkProfileAPI *api = get_api();
    assert(api->abi == R_VK_ABI);
    assert(!api->load(NULL));
#ifdef __APPLE__
    const char *native_name = argc == 3 ? argv[2] : "libvulkan.1.dylib";
#else
    const char *native_name = argc == 3 ? argv[2] : "libvulkan.so.1";
#endif
    void *native = dlopen(native_name, RTLD_NOW | RTLD_LOCAL);
    if (!native) { fprintf(stderr, "%s\n", dlerror()); return 1; }
    void (*native_proc)(void) = (void (*)(void))dlsym(native, "vkGetInstanceProcAddr");
    assert(native_proc && api->load(native_proc));
    dlclose(native); /* The adapter must keep the wrapped library loaded. */
    PFN_vkCreateInstance create = (PFN_vkCreateInstance)proc(VK_NULL_HANDLE, "vkCreateInstance");
    PFN_vkEnumerateInstanceExtensionProperties instance_extensions =
        (PFN_vkEnumerateInstanceExtensionProperties)proc(VK_NULL_HANDLE, "vkEnumerateInstanceExtensionProperties");
    uint32_t extension_count = 0;
    CHECK(instance_extensions(NULL, &extension_count, NULL));
    VkExtensionProperties *extensions = calloc(extension_count, sizeof *extensions);
    assert(extensions);
    CHECK(instance_extensions(NULL, &extension_count, extensions));
    const char *portability = NULL;
    for (uint32_t i = 0; i < extension_count; ++i)
        if (!strcmp(extensions[i].extensionName, VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME))
            portability = VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME;
    free(extensions);
    VkInstance instance;
    CHECK(create(&(VkInstanceCreateInfo){ .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
        .flags = portability ? VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR : 0,
        .enabledExtensionCount = portability ? 1 : 0,
        .ppEnabledExtensionNames = portability ? &portability : NULL }, NULL, &instance));
    INSTANCE(vkEnumeratePhysicalDevices);
    INSTANCE(vkGetPhysicalDeviceQueueFamilyProperties);
    INSTANCE(vkGetPhysicalDeviceMemoryProperties);
    INSTANCE(vkCreateDevice);
    INSTANCE(vkEnumerateDeviceExtensionProperties);
    INSTANCE(vkDestroyInstance);
    PFN_vkGetDeviceProcAddr device_proc = (PFN_vkGetDeviceProcAddr)proc(instance, "vkGetDeviceProcAddr");
    uint32_t physical_count = 0;
    CHECK(vkEnumeratePhysicalDevices(instance, &physical_count, NULL));
    assert(physical_count);
    VkPhysicalDevice *physicals = calloc(physical_count, sizeof *physicals);
    assert(physicals);
    CHECK(vkEnumeratePhysicalDevices(instance, &physical_count, physicals));
    VkPhysicalDevice physical = VK_NULL_HANDLE;
    uint32_t family = 0;
    for (uint32_t p = 0; p < physical_count && !physical; p++) {
        uint32_t count = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(physicals[p], &count, NULL);
        VkQueueFamilyProperties *families = calloc(count, sizeof *families);
        assert(families);
        vkGetPhysicalDeviceQueueFamilyProperties(physicals[p], &count, families);
        for (uint32_t q = 0; q < count; q++)
            if ((families[q].queueFlags & VK_QUEUE_GRAPHICS_BIT) && families[q].timestampValidBits) {
                physical = physicals[p]; family = q; break;
            }
        free(families);
    }
    VkPhysicalDevice other = VK_NULL_HANDLE;
    for (uint32_t p = 0; p < physical_count && !other; p++)
        if (physicals[p] != physical) other = physicals[p];
    free(physicals);
    assert(physical);
    const float priority = 1;
    extension_count = 0;
    CHECK(vkEnumerateDeviceExtensionProperties(physical, NULL, &extension_count, NULL));
    extensions = calloc(extension_count, sizeof *extensions);
    assert(extensions);
    CHECK(vkEnumerateDeviceExtensionProperties(physical, NULL, &extension_count, extensions));
    const char *subset = NULL;
    for (uint32_t i = 0; i < extension_count; ++i)
        if (!strcmp(extensions[i].extensionName, "VK_KHR_portability_subset"))
            subset = "VK_KHR_portability_subset";
    free(extensions);
    VkDevice device;
    CHECK(vkCreateDevice(physical, &(VkDeviceCreateInfo){ .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
        .enabledExtensionCount = subset ? 1 : 0,
        .ppEnabledExtensionNames = subset ? &subset : NULL,
        .queueCreateInfoCount = 1, .pQueueCreateInfos = &(VkDeviceQueueCreateInfo){
            .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueFamilyIndex = family,
            .queueCount = 1, .pQueuePriorities = &priority } }, NULL, &device));
    DEVICE(vkGetDeviceQueue);
    DEVICE(vkCreateCommandPool);
    DEVICE(vkAllocateCommandBuffers);
    DEVICE(vkBeginCommandBuffer);
    DEVICE(vkEndCommandBuffer);
    DEVICE(vkResetCommandBuffer);
    DEVICE(vkCmdFillBuffer);
    DEVICE(vkCreateBuffer);
    DEVICE(vkGetBufferMemoryRequirements);
    DEVICE(vkAllocateMemory);
    DEVICE(vkBindBufferMemory);
    DEVICE(vkCreateFence);
    DEVICE(vkQueueSubmit);
    DEVICE(vkWaitForFences);
    DEVICE(vkResetFences);
    DEVICE(vkDestroyFence);
    DEVICE(vkDestroyCommandPool);
    DEVICE(vkDestroyBuffer);
    DEVICE(vkFreeMemory);
    DEVICE(vkDestroyDevice);
    /* A second GPU's lookups come later, as with SDL's low-power adapter. Its
     * driver's entry points must never serve the first device's handles. */
    VkDevice second = VK_NULL_HANDLE;
    if (other) {
        CHECK(vkCreateDevice(other, &(VkDeviceCreateInfo){ .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
            .queueCreateInfoCount = 1, .pQueueCreateInfos = &(VkDeviceQueueCreateInfo){
                .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueFamilyIndex = 0,
                .queueCount = 1, .pQueuePriorities = &priority } }, NULL, &second));
        const char *const names[] = { "vkGetDeviceProcAddr", "vkQueueSubmit", "vkResetFences",
                                      "vkDestroyFence", "vkBeginCommandBuffer" };
        for (unsigned i = 0; i < sizeof names / sizeof *names; i++) assert(device_proc(second, names[i]));
    }
    VkQueue queue;
    vkGetDeviceQueue(device, family, 0, &queue);
    VkCommandPool pool;
    CHECK(vkCreateCommandPool(device, &(VkCommandPoolCreateInfo){ .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
        .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, .queueFamilyIndex = family }, NULL, &pool));
    VkCommandBuffer commands[10];
    CHECK(vkAllocateCommandBuffers(device, &(VkCommandBufferAllocateInfo){
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = pool,
        .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, .commandBufferCount = 10 }, commands));
    VkBuffer buffer;
    CHECK(vkCreateBuffer(device, &(VkBufferCreateInfo){ .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
        .size = 1024 * 1024, .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT }, NULL, &buffer));
    VkMemoryRequirements requirements;
    vkGetBufferMemoryRequirements(device, buffer, &requirements);
    VkPhysicalDeviceMemoryProperties memory_properties;
    vkGetPhysicalDeviceMemoryProperties(physical, &memory_properties);
    unsigned type = 0;
    while (type < memory_properties.memoryTypeCount && !(requirements.memoryTypeBits & (1u << type))) type++;
    assert(type < memory_properties.memoryTypeCount);
    VkDeviceMemory memory;
    CHECK(vkAllocateMemory(device, &(VkMemoryAllocateInfo){ .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
        .allocationSize = requirements.size, .memoryTypeIndex = type }, NULL, &memory));
    CHECK(vkBindBufferMemory(device, buffer, memory, 0));
    const VkCommandBufferBeginInfo begin_info = { .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT };
    void *context = NULL, *recordings[8];
    RVkResult result;
    /* Occupy all slots WITHOUT submitting/ending them. This deterministically
     * exercises full-ring skipping without stalling a queue or mocking a GPU. */
    for (unsigned i = 0; i < 8; i++) {
        CHECK(vkBeginCommandBuffer(commands[i], &begin_info));
        recordings[i] = api->begin(i + 1, 16, &context, &result);
        assert(recordings[i] && result.supported && !result.ready);
        for (unsigned stage = 0; stage < R_VK_STAGES; stage++) {
            api->stage(recordings[i], stage);
            vkCmdFillBuffer(commands[i], buffer, (i * R_VK_STAGES + stage) * 4096, 4096, i + stage);
        }
    }
    CHECK(vkBeginCommandBuffer(commands[8], &begin_info));
    assert(!api->begin(9, 16, &context, &result));
    assert(result.dropped == 1 && strstr(result.reason, "ring full"));
    CHECK(vkEndCommandBuffer(commands[8]));
    for (unsigned i = 0; i < 8; i++) {
        api->end(recordings[i]);
        CHECK(vkEndCommandBuffer(commands[i]));
    }
    VkFence fence;
    CHECK(vkCreateFence(device, &(VkFenceCreateInfo){ .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO }, NULL, &fence));
    CHECK(vkQueueSubmit(queue, 1, &(VkSubmitInfo){ .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
        .commandBufferCount = 8, .pCommandBuffers = commands }, fence));
    CHECK(vkWaitForFences(device, 1, &fence, VK_TRUE, UINT64_MAX));
    api->poll(context, &result);
    assert(result.ready && result.supported && result.frame == 8 && result.dropped == 1);
    double sum = 0;
    for (unsigned stage = 0; stage < R_VK_STAGES; stage++) {
        assert(isfinite(result.ms[stage]) && result.ms[stage] >= 0);
        sum += result.ms[stage];
    }
    assert(result.total_ms > 0 && fabs(sum - result.total_ms) < 0.000001);
    printf("Vulkan GPU frame=%llu total=%.6f ms stages=", (unsigned long long)result.frame, result.total_ms);
    for (unsigned stage = 0; stage < R_VK_STAGES; stage++) printf("%s%.6f", stage ? "," : "", result.ms[stage]);
    puts(" ms; pending/ring-full/readback passed");
    /* Re-use the completed pool. Its OLD availability is still 1 until this
     * new command's GPU-side reset executes. Polling before submission must
     * never re-label those old timestamps as frame 10. */
    CHECK(vkBeginCommandBuffer(commands[9], &begin_info));
    void *reused = api->begin(10, 16, &context, &result);
    assert(reused);
    api->stage(reused, 0);
    vkCmdFillBuffer(commands[9], buffer, 0, 4096, 10);
    api->end(reused);
    CHECK(vkEndCommandBuffer(commands[9]));
    api->poll(context, &result);
    assert(result.frame == 8);
    CHECK(vkResetFences(device, 1, &fence));
    CHECK(vkQueueSubmit(queue, 1, &(VkSubmitInfo){ .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
        .commandBufferCount = 1, .pCommandBuffers = &commands[9] }, fence));
    CHECK(vkWaitForFences(device, 1, &fence, VK_TRUE, UINT64_MAX));
    /* SDL may recycle a completed fence BEFORE profiling polls. The reset
     * hook must preserve completion instead of losing this sample forever. */
    CHECK(vkResetFences(device, 1, &fence));
    api->poll(context, &result);
    assert(result.ready && result.frame == 10 && result.total_ms > 0);
    CHECK(vkResetCommandBuffer(commands[9], 0));
    puts("Vulkan GPU stale availability/fence recycling passed");
    /* Cancelled recording is not submitted and must release its ring slot.
     * A larger next sample also exercises deferred query-pool replacement. */
    CHECK(vkBeginCommandBuffer(commands[9], &begin_info));
    void *cancelled = api->begin(11, 32, &context, &result);
    assert(cancelled);
    api->cancel(cancelled);
    CHECK(vkEndCommandBuffer(commands[9]));
    CHECK(vkResetCommandBuffer(commands[9], 0));
    CHECK(vkBeginCommandBuffer(commands[9], &begin_info));
    cancelled = api->begin(12, 32, &context, &result);
    assert(cancelled);
    api->cancel(cancelled);
    CHECK(vkEndCommandBuffer(commands[9]));
    vkDestroyFence(device, fence, NULL);
    vkDestroyCommandPool(device, pool, NULL);
    vkDestroyBuffer(device, buffer, NULL);
    vkFreeMemory(device, memory, NULL);
    if (second) vkDestroyDevice(second, NULL);
    vkDestroyDevice(device, NULL);
    vkDestroyInstance(instance, NULL);
    dlclose(library);
    puts(second ? "Vulkan GPU cancellation/pool growth/device teardown passed with a second GPU's lookups"
                : "Vulkan GPU cancellation/pool growth/device teardown passed (single GPU)");
    return 0;
}
