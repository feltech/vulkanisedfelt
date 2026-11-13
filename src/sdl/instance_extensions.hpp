// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file sdl/instance_extensions.hpp
 *
 * Deferred discovery of SDL's required Vulkan instance extensions.
 */
#pragma once

#include <concepts>
#include <functional>
#include <utility>

#include <SDL.h>
#include <fnfelt/monad/reader_io.hpp>

#include "./managed_handles_types.hpp"
#include "detail/instance_extensions.hpp"
#include "detail/main_thread.hpp"

namespace vulkandemo::sdl
{
/** Deferred discovery of SDL's required Vulkan instance extensions. */
namespace sdl_vulkan_get_instance_extensions
{
/** Commands needed to discover a window's required Vulkan instance extensions. */
template <class TEnvironment>
concept environment = sdl::detail::main_thread_environment<TEnvironment> &&
    requires(TEnvironment const & execution_environment,
             SDL_Window * window,
             unsigned int * count,
             char const ** names)
{
    {execution_environment.api.get().sdl_vulkan_get_instance_extensions(window, count, names)}
        ->std::same_as<SDL_bool>;
};

/**
 * Plans an owned snapshot of the window's required Vulkan instance extensions.
 *
 * The window must have SDL_WINDOW_VULKAN and remain alive through execution.
 * The environment borrows api through a reference wrapper and supplies main_context.
 * Keep both alive through execution. Returned names contain no trailing NUL.
 *
 * @tparam TEnvironment Execution capabilities.
 * @param window Borrowed Vulkan-capable window.
 * @return ReaderIO producing immutable extension names or owned SDL failure.
 */
template <environment TEnvironment>
[[nodiscard]] constexpr auto create_reader_io(SDL_Window * window)
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // Action providing main-thread extension-query IO for the borrowed window.
    auto get_instance_extensions = std::bind_front(detail::reader_io_action<TEnvironment>, window);

    // ReaderIO providing owned extension names independent of SDL's string storage.
    return reader_io::create<"sdl_vulkan_get_instance_extensions"_ss, TEnvironment>(
        std::move(get_instance_extensions));
}

/**
 * Plans an owned snapshot of the window's required Vulkan instance extensions while retaining the
 * window owner.
 *
 * The window must be nonempty and have SDL_WINDOW_VULKAN. The environment borrows api through a
 * reference wrapper and supplies main_context. Keep both alive through execution. Returned names
 * contain no trailing NUL.
 *
 * @tparam TEnvironment Execution capabilities.
 * @param window Vulkan-capable window owner retained through execution.
 * @return ReaderIO producing immutable extension names or owned SDL failure.
 */
template <environment TEnvironment>
[[nodiscard]] constexpr auto create_reader_io_from_owner(window_ptr window)
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // Action providing main-thread extension-query IO while keeping window ownership alive.
    auto get_instance_extensions =
        std::bind_front(detail::reader_io_action_from_owner<TEnvironment>, std::move(window));

    // ReaderIO providing owned extension names while retaining the queried window owner.
    return reader_io::create<"sdl_vulkan_get_instance_extensions_from_owner"_ss, TEnvironment>(
        std::move(get_instance_extensions));
}
}  // namespace sdl_vulkan_get_instance_extensions
}  // namespace vulkandemo::sdl
