// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file sdl/detail/drawable_size.hpp
 *
 * Main-thread drawable-size snapshots.
 */
#pragma once

#include <functional>
#include <type_traits>
#include <utility>

#include <fnfelt/monad/io.hpp>

#include "../../execution/main_thread.hpp"
#include "../drawable_size_types.hpp"
#include "../managed_handles_types.hpp"

namespace vulkandemo::sdl::sdl_vulkan_get_drawable_size
{
/** Internal main-thread actions for drawable-size queries. */
namespace detail
{
/**
 * Retrieves the current drawable dimensions on main.
 *
 * @tparam TApi Command implementation type.
 * @param api Borrowed command implementation.
 * @param window Retained Vulkan-capable window.
 * @return Nonnegative pixel dimensions.
 */
template <class TApi>
auto io_action(std::reference_wrapper<TApi> api, window_ptr window) -> DrawableSize
    pre(execution::is_main_thread()) pre(window != nullptr)
        post(size : value_of(size.width) >= 0 && value_of(size.height) >= 0)
{
    int width = 0;
    int height = 0;
    api.get().sdl_vulkan_get_drawable_size(window.get(), &width, &height);
    return DrawableSize{drawable_width{width}, drawable_height{height}};
}

/**
 * Provides a main-thread drawable-size query.
 *
 * @tparam TEnvironment Execution environment type.
 * @param window Retained Vulkan-capable window.
 * @param execution_environment Borrowed commands and serviced main context.
 * @return IO providing live pixel dimensions.
 */
template <class TEnvironment>
constexpr auto reader_io_action(window_ptr window, TEnvironment const & execution_environment)
{
    using fnfelt::literals::operator""_ss;
    using api_type = typename std::remove_cvref_t<decltype(execution_environment.api)>::type;
    namespace io = fnfelt::monad::io;

    // Callable providing current pixels while retaining the window and its video parent.
    auto query_size =
        std::bind_front(io_action<api_type>, execution_environment.api, std::move(window));

    // IO providing the snapshot from SDL's main thread.
    return io::on<"sdl_drawable_size_on_main"_ss>(
        execution_environment.main_context,
        io::create<"sdl_vulkan_get_drawable_size"_ss>(std::move(query_size)));
}
}  // namespace detail
}  // namespace vulkandemo::sdl::sdl_vulkan_get_drawable_size
