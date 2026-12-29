#pragma once
#include <SDL3/SDL.h>
#include <vulkan/vulkan.h>
const char *const *SDL_Vulkan_GetInstanceExtensions(uint32_t *count);
bool SDL_Vulkan_CreateSurface(SDL_Window *window, VkInstance instance,
                              const VkAllocationCallbacks *allocator, VkSurfaceKHR *surface);
