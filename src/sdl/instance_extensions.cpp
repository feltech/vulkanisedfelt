// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell

#include "./instance_extensions.hpp"

#ifndef DOCTEST_CONFIG_DISABLE
#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <string_view>
#include <thread>
#include <utility>

#include <SDL.h>
#include <doctest/doctest.h>
#include <doctest/trompeloeil.hpp>
#include <fnfelt/result.hpp>
#include <immer/array.hpp>
#include <immer/box.hpp>
#include <libfork/core/ext/context.hpp>

#include "../backend/api.hpp"
#include "../backend/mock_api.hpp"
#include "../vulkan/extension_types.hpp"
#include "../vulkan/instance.hpp"
#include "../vulkan/renderer_errors.hpp"
#include "./managed_handles.hpp"
#include "./managed_handles_types.hpp"
#include "./video.hpp"
#include "./window.hpp"
#include "./window_types.hpp"
#include "detail/test_runtime.hpp"

namespace vulkandemo::sdl
{
namespace
{
using backend::MockApi;
using mock_environment = detail::TestState<MockApi>;

}  // namespace

TEST_CASE("[impure] SDL required extension discovery is deferred")
{
    MockApi api;
    detail::TestRuntime runtime{api};
    char window_storage{};
    SDL_Window * window = reinterpret_cast<SDL_Window *>(&window_storage);

    auto plan = sdl_vulkan_get_instance_extensions::create_reader_io<mock_environment>(window);
    [[maybe_unused]] auto discarded = plan.build(runtime.environment());

    // No expectations: preparing or discarding the query performs no API effects.
}

TEST_CASE("[impure] SDL owned extension discovery retains window ownership through execution")
{
    MockApi api;
    std::thread::id const main_thread = std::this_thread::get_id();
    char window_storage{};
    SDL_Window * window_handle = reinterpret_cast<SDL_Window *>(&window_storage);
    std::array first{'V', 'K', '_', 'o', 'w', 'n', 'e', 'd', '\0'};
    bool is_window_destroyed = false;
    REQUIRE_CALL(api, sdl_vulkan_get_instance_extensions(window_handle, trompeloeil::_, nullptr))
        .WITH(std::this_thread::get_id() == main_thread)
        .LR_SIDE_EFFECT(CHECK_FALSE(is_window_destroyed))
        .SIDE_EFFECT(*_2 = 1)
        .RETURN(SDL_TRUE);
    REQUIRE_CALL(
        api, sdl_vulkan_get_instance_extensions(window_handle, trompeloeil::_, trompeloeil::_))
        .WITH(_3 != nullptr && *_2 == 1 && std::this_thread::get_id() == main_thread)
        .LR_SIDE_EFFECT(CHECK_FALSE(is_window_destroyed))
        .LR_SIDE_EFFECT(_3[0] = first.data())
        .RETURN(SDL_TRUE);
    REQUIRE_CALL(api, sdl_destroy_window(window_handle))
        .WITH(std::this_thread::get_id() == main_thread)
        .LR_SIDE_EFFECT(is_window_destroyed = true);

    detail::TestRuntime runtime{api};
    window_ptr window = make_window_ptr(window_handle, api, {}, runtime.environment().main_context);
    std::weak_ptr<SDL_Window> window_observer = window;

    std::optional<sdl_result<immer::array<vulkan::extension_name>>> result;
    {
        auto plan =
            sdl_vulkan_get_instance_extensions::create_reader_io_from_owner<mock_environment>(
                std::move(window));
        CHECK_FALSE(window_observer.expired());
        result.emplace(runtime.run(plan));
        CHECK_FALSE(is_window_destroyed);
    }

    CHECK(is_window_destroyed);
    CHECK(window_observer.expired());
    REQUIRE(result.has_value());
    REQUIRE(fnfelt::result::is_success(*result));
    REQUIRE(fnfelt::result::get_success(*result).size() == 1);
    CHECK(fnfelt::result::get_success(*result)[0] == vulkan::extension_name{"VK_owned"});
}

TEST_CASE("[impure] SDL required extensions can be empty without a fill call")
{
    MockApi api;
    std::thread::id const main_thread = std::this_thread::get_id();
    char window_storage{};
    SDL_Window * window = reinterpret_cast<SDL_Window *>(&window_storage);
    REQUIRE_CALL(api, sdl_vulkan_get_instance_extensions(window, trompeloeil::_, nullptr))
        .WITH(std::this_thread::get_id() == main_thread)
        .SIDE_EFFECT(*_2 = 0)
        .RETURN(SDL_TRUE);
    detail::TestRuntime runtime{api};

    sdl_result<immer::array<vulkan::extension_name>> result =
        runtime.run(sdl_vulkan_get_instance_extensions::create_reader_io<mock_environment>(window));

    REQUIRE(fnfelt::result::is_success(result));
    CHECK(fnfelt::result::get_success(result).empty());
}

TEST_CASE("[impure] SDL required extensions own exact or shortened snapshots across replay")
{
    MockApi api;
    std::thread::id const main_thread = std::this_thread::get_id();
    char window_storage{};
    SDL_Window * window = reinterpret_cast<SDL_Window *>(&window_storage);
    std::array first{'V', 'K', '_', 'f', 'i', 'r', 's', 't', '\0'};
    std::array second{'V', 'K', '_', 's', 'e', 'c', 'o', 'n', 'd', '\0'};
    unsigned int written = 0;
    SUBCASE("empty fill")
    {
        written = 0;
    }
    SUBCASE("short fill")
    {
        written = 1;
    }
    SUBCASE("exact fill")
    {
        written = 2;
    }
    REQUIRE_CALL(api, sdl_vulkan_get_instance_extensions(window, trompeloeil::_, nullptr))
        .WITH(std::this_thread::get_id() == main_thread)
        .SIDE_EFFECT(*_2 = 2)
        .RETURN(SDL_TRUE)
        .TIMES(2);
    REQUIRE_CALL(api, sdl_vulkan_get_instance_extensions(window, trompeloeil::_, trompeloeil::_))
        .WITH(_3 != nullptr && *_2 == 2 && std::this_thread::get_id() == main_thread)
        .LR_SIDE_EFFECT(_3[0] = first.data())
        .LR_SIDE_EFFECT(_3[1] = second.data())
        .LR_SIDE_EFFECT(*_2 = written)
        .RETURN(SDL_TRUE)
        .TIMES(2);
    detail::TestRuntime runtime{api};
    auto plan = sdl_vulkan_get_instance_extensions::create_reader_io<mock_environment>(window);

    sdl_result<immer::array<vulkan::extension_name>> result = runtime.run(plan);
    sdl_result<immer::array<vulkan::extension_name>> replay = runtime.run(plan);
    first[0] = 'X';
    second[0] = 'X';

    REQUIRE(fnfelt::result::is_success(result));
    REQUIRE(fnfelt::result::is_success(replay));
    immer::array<vulkan::extension_name> const & names = fnfelt::result::get_success(result);
    REQUIRE(names.size() == written);
    CHECK(fnfelt::result::get_success(replay) == names);
    if (written > 0)
        CHECK(names[0] == vulkan::extension_name{"VK_first"});
    if (written > 1)
        CHECK(names[1] == vulkan::extension_name{"VK_second"});
}

TEST_CASE("[impure] SDL required extension count and fill failures own their immediate error")
{
    MockApi api;
    std::thread::id const main_thread = std::this_thread::get_id();
    char window_storage{};
    SDL_Window * window = reinterpret_cast<SDL_Window *>(&window_storage);
    std::array message{'q', 'u', 'e', 'r', 'y', ' ', 'f', 'a', 'i', 'l', '\0'};
    bool is_fill_error = false;
    SUBCASE("count error")
    {
        is_fill_error = false;
    }
    SUBCASE("fill error")
    {
        is_fill_error = true;
    }
    trompeloeil::sequence calls;
    REQUIRE_CALL(api, sdl_vulkan_get_instance_extensions(window, trompeloeil::_, nullptr))
        .WITH(std::this_thread::get_id() == main_thread)
        .SIDE_EFFECT(*_2 = 1)
        .LR_RETURN(is_fill_error ? SDL_TRUE : SDL_FALSE)
        .IN_SEQUENCE(calls);
    std::unique_ptr<trompeloeil::expectation> fill;
    if (is_fill_error)
    {
        fill = NAMED_REQUIRE_CALL(
                   api, sdl_vulkan_get_instance_extensions(window, trompeloeil::_, trompeloeil::_))
                   .WITH(_3 != nullptr && *_2 == 1 && std::this_thread::get_id() == main_thread)
                   .RETURN(SDL_FALSE)
                   .IN_SEQUENCE(calls);
    }
    REQUIRE_CALL(api, sdl_get_error())
        .WITH(std::this_thread::get_id() == main_thread)
        .RETURN(message.data())
        .IN_SEQUENCE(calls);
    detail::TestRuntime runtime{api};

    sdl_result<immer::array<vulkan::extension_name>> result =
        runtime.run(sdl_vulkan_get_instance_extensions::create_reader_io<mock_environment>(window));
    message[0] = 'X';

    REQUIRE(fnfelt::result::is_error(result));
    SdlFailure const & failure = fnfelt::result::get_error(result);
    CHECK(failure.operation == FallibleSdlOperation::enumerate_instance_extensions);
    CHECK_EQ(std::string_view{failure.message.data(), failure.message.size()}, "query fail");
}

TEST_CASE("[integration][windowed] SDL required extension names outlive the window")
{
    backend::Api api;
    using environment_type = detail::TestState<backend::Api>;
    using state_type = immer::box<environment_type>;
    immer::array<vulkan::extension_name> names;

    {
        // Main-owned anchors retain video and the Vulkan-capable window during discovery.
        detail::TestRuntime runtime{api};
        sdl_result<void> video = runtime.run(sdl_initialize_video::create_state_io<state_type>());
        REQUIRE(fnfelt::result::is_success(video));
        WindowOptions options{
            .width = window_width{64},
            .height = window_height{48},
            .flags = static_cast<SDL_WindowFlags>(SDL_WINDOW_VULKAN | SDL_WINDOW_HIDDEN)};
        sdl_result<SDL_Window *> window =
            runtime.run(sdl_create_window::create_state_io<state_type>(options));
        REQUIRE(fnfelt::result::is_success(window));

        sdl_result<immer::array<vulkan::extension_name>> result = runtime.run(
            sdl_vulkan_get_instance_extensions::create_reader_io<environment_type>(
                fnfelt::result::get_success(window)));

        REQUIRE(fnfelt::result::is_success(result));
        names = fnfelt::result::get_success(result);
    }

    // Both SDL resources are gone; the extension bytes remain independently owned.
    REQUIRE_FALSE(names.empty());
    for (vulkan::extension_name const & name : names)
    {
        CHECK_FALSE(value_of(name).empty());
    }
}

TEST_CASE("[integration][windowed] SDL required extensions configure a Vulkan instance")
{
    backend::Api api;
    using environment_type = detail::TestState<backend::Api>;
    using state_type = immer::box<environment_type>;
    detail::TestRuntime runtime{api};
    sdl_result<void> video = runtime.run(sdl_initialize_video::create_state_io<state_type>());
    REQUIRE(fnfelt::result::is_success(video));
    WindowOptions options{
        .width = window_width{64},
        .height = window_height{48},
        .flags = static_cast<SDL_WindowFlags>(SDL_WINDOW_VULKAN | SDL_WINDOW_HIDDEN)};
    sdl_result<SDL_Window *> window =
        runtime.run(sdl_create_window::create_state_io<state_type>(options));
    REQUIRE(fnfelt::result::is_success(window));

    // The SDL snapshot owns the names supplied to Vulkan, with no surface created yet.
    sdl_result<immer::array<vulkan::extension_name>> extensions = runtime.run(
        sdl_vulkan_get_instance_extensions::create_reader_io<environment_type>(
            fnfelt::result::get_success(window)));
    REQUIRE(fnfelt::result::is_success(extensions));
    vulkan::renderer_result<vulkan::instance_ptr> instance = runtime.run(
        vulkan::vk_create_instance::create_reader_io<environment_type>(
            fnfelt::result::get_success(extensions)));

    REQUIRE(fnfelt::result::is_success(instance));
    CHECK(fnfelt::result::get_success(instance).get() != VK_NULL_HANDLE);
    // The instance owner leaves scope before the main-owned window and video anchors.
}
}  // namespace vulkandemo::sdl

namespace vulkandemo::backend
{
namespace
{
template <class TApi>
struct ApiEnvironment
{
    std::reference_wrapper<TApi> api;
};

struct SdlExtensionApi
{
    SDL_bool sdl_vulkan_get_instance_extensions(SDL_Window *, unsigned int *, char const **);
    char const * sdl_get_error();
};

template <class TApi>
struct SdlQueryEnvironment
{
    std::reference_wrapper<TApi> api;
    lf::worker_context * main_context;
};

static_assert(
    sdl::sdl_vulkan_get_instance_extensions::environment<SdlQueryEnvironment<SdlExtensionApi>>);
static_assert(
    !sdl::sdl_initialize_video::state<immer::box<sdl::detail::TestState<SdlExtensionApi>>>);
static_assert(
    !sdl::sdl_vulkan_get_instance_extensions::environment<ApiEnvironment<SdlExtensionApi>>);
}  // namespace
}  // namespace vulkandemo::backend
#endif  // DOCTEST_CONFIG_DISABLE
