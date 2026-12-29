// The few SDL names that vulkan_presenter.cpp uses, on the console's own window.
// This is not SDL: it lets the upstream Vulkan code build without changes.
#pragma once
#include <cstdint>
struct SDL_Window { int width, height; };
using SDL_WindowFlags = uint64_t;
constexpr SDL_WindowFlags SDL_WINDOW_MINIMIZED = 1, SDL_WINDOW_HIDDEN = 2;
bool SDL_GetWindowSizeInPixels(SDL_Window *window, int *width, int *height);
inline SDL_WindowFlags SDL_GetWindowFlags(SDL_Window *) { return 0; }
const char *SDL_GetError();
