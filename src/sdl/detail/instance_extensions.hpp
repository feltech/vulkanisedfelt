// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file sdl/detail/instance_extensions.hpp
 *
 * Main-thread retrieval of SDL's required Vulkan instance extensions.
 */
#pragma once

#include <functional>
#include <ranges>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>

#include <SDL.h>
#include <fnfelt/monad/io.hpp>
#include <fnfelt/result.hpp>
#include <immer/array.hpp>
#include <immer/array_transient.hpp>

#include "../../execution/main_thread.hpp"
#include "../../vulkan/extension_types.hpp"
#include "../errors.hpp"
#include "../managed_handles_types.hpp"
#include "./errors.hpp"

namespace vulkandemo::sdl::sdl_vulkan_get_instance_extensions
{
/** Internal main-thread actions for required Vulkan instance extension discovery. */
namespace detail
{
/**
 * Queries an owned snapshot of SDL's required Vulkan instance extensions on the main thread.
 *
 * @tparam TApi Command implementation type.
 * @param api Borrowed command implementation.
 * @param window Borrowed Vulkan-capable window.
 * @return Owned extension names, or the immediate SDL failure.
 */
template <class TApi>
auto query_instance_extensions(std::reference_wrapper<TApi> api, SDL_Window * window)
    -> sdl_result<immer::array<vulkan::extension_name>> pre(execution::is_main_thread())
{
    namespace result = fnfelt::result;
    using extension_names = immer::array<vulkan::extension_name>;
    using result_type = sdl_result<extension_names>;

    unsigned int count = 0;
    if (api.get().sdl_vulkan_get_instance_extensions(window, &count, nullptr) == SDL_FALSE)
    {
        return result::error<result_type>(
            sdl::detail::last_failure(api, FallibleSdlOperation::enumerate_instance_extensions));
    }
    if (count == 0)
    {
        return result::success<result_type>(extension_names{});
    }

    // Local pointer storage receives SDL's borrowed strings for this snapshot.
    unsigned int const capacity = count;
    std::vector<char const *> names(capacity);
    if (api.get().sdl_vulkan_get_instance_extensions(window, &count, names.data()) == SDL_FALSE)
    {
        return result::error<result_type>(
            sdl::detail::last_failure(api, FallibleSdlOperation::enumerate_instance_extensions));
    }
    contract_assert(count <= capacity);

    // Owned name bytes remain valid after SDL changes or releases its storage.
    immer::array_transient<vulkan::extension_name> extensions = extension_names(count).transient();
    std::span output{extensions.data_mut(), count};
    for (auto [name, extension] : std::views::zip(std::span{names}.first(count), output))
    {
        extension = vulkan::extension_name{name};
    }
    return result::success<result_type>(std::move(extensions).persistent());
}

/**
 * Retrieves an owned snapshot of the window's required Vulkan extensions.
 *
 * @tparam TApi Command implementation type.
 * @param api Borrowed command implementation.
 * @param window Borrowed Vulkan-capable window.
 * @return Owned extension names, or the immediate SDL failure.
 */
template <class TApi>
auto io_action(std::reference_wrapper<TApi> api, SDL_Window * window)
    -> sdl_result<immer::array<vulkan::extension_name>> pre(execution::is_main_thread())
{
    return query_instance_extensions(api, window);
}

/**
 * Retrieves an owned snapshot of the window's required Vulkan extensions while retaining ownership.
 *
 * @tparam TApi Command implementation type.
 * @param api Borrowed command implementation.
 * @param window Owned Vulkan-capable window kept alive through query completion.
 * @return Owned extension names, or the immediate SDL failure.
 */
template <class TApi>
auto io_action_from_owner(std::reference_wrapper<TApi> api, window_ptr window)
    -> sdl_result<immer::array<vulkan::extension_name>> pre(execution::is_main_thread())
        pre(window != nullptr)
{
    // Ownership persists across the synchronous query before releasing this local handle reference.
    return query_instance_extensions(api, window.get());
}

/**
 * Produces a main-thread extension query from an execution environment.
 *
 * @tparam TEnvironment Execution capabilities.
 * @param window Borrowed Vulkan-capable window.
 * @param execution_environment Borrowed command implementation and main-thread context.
 * @return IO producing owned required extension names or an SDL failure.
 */
template <class TEnvironment>
constexpr auto reader_io_action(SDL_Window * window, TEnvironment const & execution_environment)
{
    using fnfelt::literals::operator""_ss;
    namespace io = fnfelt::monad::io;
    using api_type = typename std::remove_cvref_t<decltype(execution_environment.api)>::type;

    // Callable providing an owned snapshot while SDL's borrowed strings are alive.
    auto get_extensions = std::bind_front(io_action<api_type>, execution_environment.api, window);

    // IO providing the snapshot and error capture on the main thread.
    return io::on<"sdl_instance_extensions_on_main"_ss>(
        execution_environment.main_context,
        io::create<"sdl_vulkan_get_instance_extensions"_ss>(std::move(get_extensions)));
}

/**
 * Produces a main-thread extension query retaining window ownership from an execution environment.
 *
 * @tparam TEnvironment Execution capabilities.
 * @param window Vulkan-capable window owner kept alive through execution.
 * @param execution_environment Borrowed command implementation and main-thread context.
 * @return IO producing owned required extension names or an SDL failure.
 */
template <class TEnvironment>
constexpr auto reader_io_action_from_owner(
    window_ptr window, TEnvironment const & execution_environment)
{
    using fnfelt::literals::operator""_ss;
    namespace io = fnfelt::monad::io;
    using api_type = typename std::remove_cvref_t<decltype(execution_environment.api)>::type;

    // Callable retaining window ownership while querying SDL's borrowed extension strings.
    auto get_extensions = std::bind_front(
        io_action_from_owner<api_type>, execution_environment.api, std::move(window));

    // IO providing the snapshot and error capture while retaining window ownership on main.
    return io::on<"sdl_instance_extensions_on_main"_ss>(
        execution_environment.main_context,
        io::create<"sdl_vulkan_get_instance_extensions"_ss>(std::move(get_extensions)));
}
}  // namespace detail
}  // namespace vulkandemo::sdl::sdl_vulkan_get_instance_extensions
