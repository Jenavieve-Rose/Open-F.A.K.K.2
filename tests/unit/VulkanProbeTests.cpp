// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - Vulkan probe through MoltenVK. (Suite T0, test T0.11)
//
// Proves that this Mac can create a Vulkan instance and device through the
// loader and MoltenVK with the portability subset, and records the features
// the phase 5 renderer depends on. The loader is opened at run time, so the
// test bundle has no link-time Vulkan dependency; the test is skipped when no
// loader is installed (brew install vulkan-loader molten-vk).

#include "TestSupport.h"

#define VK_NO_PROTOTYPES
#define VK_ENABLE_BETA_EXTENSIONS
#include <vulkan/vulkan.h>

#include <dlfcn.h>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <cstring>
#include <vector>

namespace {

void *OpenLoader()
{
    std::vector<const char *> candidates;
    if (const char *fromEnv = std::getenv("FAKK2_VULKAN_LIBRARY")) {
        candidates.push_back(fromEnv);
    }
    candidates.push_back("libvulkan.1.dylib");
    candidates.push_back("/opt/homebrew/lib/libvulkan.1.dylib");
    candidates.push_back("/usr/local/lib/libvulkan.1.dylib");
    for (const char *path : candidates) {
        if (void *handle = dlopen(path, RTLD_NOW | RTLD_LOCAL)) {
            return handle;
        }
    }
    return nullptr;
}

bool HasExtension(const std::vector<VkExtensionProperties> &list, const char *name)
{
    for (const VkExtensionProperties &ext : list) {
        if (std::strcmp(ext.extensionName, name) == 0) {
            return true;
        }
    }
    return false;
}

} // namespace


FAKK_TEST(VulkanProbeTests, testInstanceAndDeviceThroughMoltenVK)
{
    void *loader = OpenLoader();
    if (loader == nullptr) {
        XCTSkip("No Vulkan loader found. Install vulkan-loader and molten-vk, or set FAKK2_VULKAN_LIBRARY.");
    }

    auto getInstanceProc = reinterpret_cast<PFN_vkGetInstanceProcAddr>(dlsym(loader, "vkGetInstanceProcAddr"));
    XCTAssertTrue(getInstanceProc != nullptr);
    if (getInstanceProc == nullptr) {
        dlclose(loader);
        return;
    }

#define GLOBAL_PROC(name) auto name = reinterpret_cast<PFN_##name>(getInstanceProc(VK_NULL_HANDLE, #name))
    GLOBAL_PROC(vkEnumerateInstanceExtensionProperties);
    GLOBAL_PROC(vkCreateInstance);
#undef GLOBAL_PROC

    uint32_t extCount = 0;
    vkEnumerateInstanceExtensionProperties(nullptr, &extCount, nullptr);
    std::vector<VkExtensionProperties> instanceExts(extCount);
    vkEnumerateInstanceExtensionProperties(nullptr, &extCount, instanceExts.data());
    XCTAssertTrue(HasExtension(instanceExts, VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME));

    std::vector<const char *> enabledInstanceExts = {VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME};
    if (HasExtension(instanceExts, VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME)) {
        enabledInstanceExts.push_back(VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME);
    }

    VkApplicationInfo app  = {};
    app.sType              = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.pApplicationName   = "Open-F.A.K.K.2 Vulkan probe";
    app.applicationVersion = VK_MAKE_VERSION(0, 1, 0);
    app.apiVersion         = VK_API_VERSION_1_2;

    VkInstanceCreateInfo instanceInfo    = {};
    instanceInfo.sType                   = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    instanceInfo.flags                   = VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
    instanceInfo.pApplicationInfo        = &app;
    instanceInfo.enabledExtensionCount   = static_cast<uint32_t>(enabledInstanceExts.size());
    instanceInfo.ppEnabledExtensionNames = enabledInstanceExts.data();

    VkInstance     instance = VK_NULL_HANDLE;
    const VkResult created  = vkCreateInstance(&instanceInfo, nullptr, &instance);
    XCTAssertEqual(created, VK_SUCCESS, "vkCreateInstance failed");
    if (created != VK_SUCCESS) {
        dlclose(loader);
        return;
    }

#define INSTANCE_PROC(name) auto name = reinterpret_cast<PFN_##name>(getInstanceProc(instance, #name))
    INSTANCE_PROC(vkDestroyInstance);
    INSTANCE_PROC(vkEnumeratePhysicalDevices);
    INSTANCE_PROC(vkGetPhysicalDeviceProperties);
    INSTANCE_PROC(vkGetPhysicalDeviceFeatures2);
    INSTANCE_PROC(vkGetPhysicalDeviceQueueFamilyProperties);
    INSTANCE_PROC(vkEnumerateDeviceExtensionProperties);
    INSTANCE_PROC(vkCreateDevice);
    INSTANCE_PROC(vkGetDeviceProcAddr);
#undef INSTANCE_PROC

    uint32_t gpuCount = 0;
    vkEnumeratePhysicalDevices(instance, &gpuCount, nullptr);
    XCTAssertGreaterThan(gpuCount, 0u, "MoltenVK reported no physical device");
    if (gpuCount == 0) {
        vkDestroyInstance(instance, nullptr);
        dlclose(loader);
        return;
    }
    std::vector<VkPhysicalDevice> gpus(gpuCount);
    vkEnumeratePhysicalDevices(instance, &gpuCount, gpus.data());
    VkPhysicalDevice gpu = gpus[0];

    VkPhysicalDeviceProperties props = {};
    vkGetPhysicalDeviceProperties(gpu, &props);

    uint32_t devExtCount = 0;
    vkEnumerateDeviceExtensionProperties(gpu, nullptr, &devExtCount, nullptr);
    std::vector<VkExtensionProperties> deviceExts(devExtCount);
    vkEnumerateDeviceExtensionProperties(gpu, nullptr, &devExtCount, deviceExts.data());
    const bool portabilitySubset = HasExtension(deviceExts, VK_KHR_PORTABILITY_SUBSET_EXTENSION_NAME);
    XCTAssertTrue(portabilitySubset, "MoltenVK device must expose VK_KHR_portability_subset");

    VkPhysicalDevicePortabilitySubsetFeaturesKHR subset = {};
    subset.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PORTABILITY_SUBSET_FEATURES_KHR;
    VkPhysicalDeviceFeatures2 features = {};
    features.sType                     = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    features.pNext                     = &subset;
    vkGetPhysicalDeviceFeatures2(gpu, &features);

    XCTAssertEqual(subset.triangleFans, VK_TRUE, "triangle fans are required by the renderer");
    XCTAssertEqual(features.features.samplerAnisotropy, VK_TRUE, "anisotropic filtering is required");

    uint32_t familyCount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(gpu, &familyCount, nullptr);
    std::vector<VkQueueFamilyProperties> families(familyCount);
    vkGetPhysicalDeviceQueueFamilyProperties(gpu, &familyCount, families.data());
    uint32_t graphicsFamily = UINT32_MAX;
    for (uint32_t i = 0; i < familyCount; ++i) {
        if (families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) {
            graphicsFamily = i;
            break;
        }
    }
    XCTAssertNotEqual(graphicsFamily, UINT32_MAX, "no graphics queue family");

    // Enable exactly what the renderer will ask for.
    VkPhysicalDevicePortabilitySubsetFeaturesKHR wantSubset = {};
    wantSubset.sType        = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PORTABILITY_SUBSET_FEATURES_KHR;
    wantSubset.triangleFans = subset.triangleFans;
    VkPhysicalDeviceFeatures2 want = {};
    want.sType                     = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    want.pNext                     = &wantSubset;
    want.features.samplerAnisotropy = features.features.samplerAnisotropy;

    const float             priority  = 1.0f;
    VkDeviceQueueCreateInfo queueInfo = {};
    queueInfo.sType                   = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    queueInfo.queueFamilyIndex        = graphicsFamily == UINT32_MAX ? 0 : graphicsFamily;
    queueInfo.queueCount              = 1;
    queueInfo.pQueuePriorities        = &priority;

    const char        *deviceExtNames[] = {VK_KHR_PORTABILITY_SUBSET_EXTENSION_NAME};
    VkDeviceCreateInfo deviceInfo       = {};
    deviceInfo.sType                    = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    deviceInfo.pNext                    = &want;
    deviceInfo.queueCreateInfoCount     = 1;
    deviceInfo.pQueueCreateInfos        = &queueInfo;
    deviceInfo.enabledExtensionCount    = portabilitySubset ? 1u : 0u;
    deviceInfo.ppEnabledExtensionNames  = deviceExtNames;

    VkDevice       device        = VK_NULL_HANDLE;
    const VkResult deviceCreated = vkCreateDevice(gpu, &deviceInfo, nullptr, &device);
    XCTAssertEqual(deviceCreated, VK_SUCCESS, "vkCreateDevice failed");

    std::string report;
    char        line[256];
    std::snprintf(line, sizeof(line), "device            %s\n", props.deviceName);
    report += line;
    std::snprintf(line, sizeof(line), "api version       %u.%u.%u\n", VK_API_VERSION_MAJOR(props.apiVersion),
                         VK_API_VERSION_MINOR(props.apiVersion), VK_API_VERSION_PATCH(props.apiVersion));
    report += line;
    std::snprintf(line, sizeof(line), "driver version    0x%08x\n", props.driverVersion);
    report += line;
    std::snprintf(line, sizeof(line), "max image 2D      %u\n", props.limits.maxImageDimension2D);
    report += line;
    std::snprintf(line, sizeof(line), "max anisotropy    %.1f\n", static_cast<double>(props.limits.maxSamplerAnisotropy));
    report += line;
    std::snprintf(line, sizeof(line), "samplerAnisotropy %d\n", features.features.samplerAnisotropy);
    report += line;
    std::snprintf(line, sizeof(line), "fillModeNonSolid  %d\n", features.features.fillModeNonSolid);
    report += line;
    std::snprintf(line, sizeof(line), "depthClamp        %d\n", features.features.depthClamp);
    report += line;
    std::snprintf(line, sizeof(line), "textureCompressionBC %d\n", features.features.textureCompressionBC);
    report += line;
    std::snprintf(line, sizeof(line), "triangleFans      %d\n", subset.triangleFans);
    report += line;
    std::snprintf(line, sizeof(line), "pointPolygons     %d\n", subset.pointPolygons);
    report += line;
    std::snprintf(line, sizeof(line), "separateStencilMaskRef %d\n", subset.separateStencilMaskRef);
    report += line;
    std::snprintf(line, sizeof(line), "imageViewFormatSwizzle %d\n", subset.imageViewFormatSwizzle);
    report += line;
    std::snprintf(line, sizeof(line), "device extensions %u\n", devExtCount);
    report += line;
    std::printf("Vulkan probe:\n%s", report.c_str());


    if (device != VK_NULL_HANDLE) {
        auto vkDestroyDevice = reinterpret_cast<PFN_vkDestroyDevice>(vkGetDeviceProcAddr(device, "vkDestroyDevice"));
        vkDestroyDevice(device, nullptr);
    }
    vkDestroyInstance(instance, nullptr);
    dlclose(loader);
}

