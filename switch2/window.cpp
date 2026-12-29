// The console's window for the Vulkan presenter.
#include <switch.h>
#ifdef RALLY_MOCK
#include <vulkan/vulkan.h>
#else
#define VK_USE_PLATFORM_VI_NN 1
#include <vulkan/vulkan.h>
#endif
#include <SDL3/SDL_vulkan.h>
#include <cstdio>

static char error_text[96] = "";
const char *SDL_GetError() { return error_text; }

bool SDL_GetWindowSizeInPixels(SDL_Window *window, int *width, int *height)
{
    *width = window->width;
    *height = window->height;
    return true;
}

const char *const *SDL_Vulkan_GetInstanceExtensions(uint32_t *count)
{
    static const char *const names[] = {
        VK_KHR_SURFACE_EXTENSION_NAME,
#ifdef RALLY_MOCK
        VK_EXT_HEADLESS_SURFACE_EXTENSION_NAME,
#else
        VK_NN_VI_SURFACE_EXTENSION_NAME,
#endif
    };
    *count = 2;
    return names;
}

bool SDL_Vulkan_CreateSurface(SDL_Window *window, VkInstance instance,
                              const VkAllocationCallbacks *allocator, VkSurfaceKHR *surface)
{
#ifdef RALLY_MOCK
    (void)window;
    const VkHeadlessSurfaceCreateInfoEXT info{VK_STRUCTURE_TYPE_HEADLESS_SURFACE_CREATE_INFO_EXT, nullptr, 0};
    auto create = reinterpret_cast<PFN_vkCreateHeadlessSurfaceEXT>(
        vkGetInstanceProcAddr(instance, "vkCreateHeadlessSurfaceEXT"));
    const VkResult result = create(instance, &info, allocator, surface);
#else
    nwindowSetDimensions(nwindowGetDefault(), u32(window->width), u32(window->height));
    VkViSurfaceCreateInfoNN info{};
    info.sType = VK_STRUCTURE_TYPE_VI_SURFACE_CREATE_INFO_NN;
    info.window = nwindowGetDefault();
    const VkResult result = vkCreateViSurfaceNN(instance, &info, allocator, surface);
#endif
    if (result != VK_SUCCESS)
        snprintf(error_text, sizeof error_text, "window surface: Vulkan result %d", int(result));
    return result == VK_SUCCESS;
}
