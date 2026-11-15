// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file sdl/vulkan_surface.hpp
 *
 * Deferred creation of owning SDL Vulkan presentation surfaces.
 */
#pragma once

#include <concepts>
#include <functional>
#include <utility>

#include <SDL.h>
#include <vulkan/vulkan_core.h>

#include <fnfelt/monad/reader_io.hpp>

#include "../vulkan/managed_handles_types.hpp"
#include "./managed_handles_types.hpp"
#include "detail/main_thread.hpp"
#include "detail/vulkan_surface.hpp"

namespace vulkandemo::sdl
{
/** Deferred creation of owning SDL Vulkan presentation surfaces. */
namespace sdl_vulkan_create_surface
{
/** Commands and dispatch needed to acquire and release a presentation surface. */
template <class TEnvironment>
concept environment = sdl::detail::main_thread_environment<TEnvironment> &&
    requires(TEnvironment const & execution_environment,
             SDL_Window * window,
             VkInstance instance,
             VkSurfaceKHR * surface,
             VkAllocationCallbacks const * allocator)
{
    {execution_environment.api.get().sdl_vulkan_create_surface(window, instance, surface)}
        ->std::same_as<SDL_bool>;
    {execution_environment.api.get().vk_destroy_surface_khr(instance, *surface, allocator)}
        ->std::same_as<void>;
};

/**
 * Plans a presentation surface retaining its window and instance.
 *
 * The window must have SDL_WINDOW_VULKAN and the instance must enable SDL's
 * required extensions. Creation and final cleanup run on main. The borrowed API
 * and serviced main_context must remain alive through the final owner's release.
 * The environment remains unchanged; get() provides the native surface handle.
 *
 * @tparam TEnvironment Execution capabilities.
 * @param window Owned Vulkan-capable window.
 * @param instance Owned instance with the required extensions enabled.
 * @return ReaderIO producing shared surface ownership or an owned SDL failure.
 */
template <environment TEnvironment>
[[nodiscard]] constexpr auto create_reader_io(window_ptr window, vulkan::instance_ptr instance)
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // Action providing acquisition IO with both parent lifetimes retained.
    auto create_surface = std::bind_front(
        detail::reader_io_action<TEnvironment>, std::move(window), std::move(instance));

    // ReaderIO providing a surface whose shared ownership includes both parents.
    return reader_io::create<"sdl_vulkan_create_surface"_ss, TEnvironment>(
        std::move(create_surface));
}
}  // namespace sdl_vulkan_create_surface
}  // namespace vulkandemo::sdl
