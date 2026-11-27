// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell

#include "./presentation_swapchain.hpp"

#ifndef DOCTEST_CONFIG_DISABLE
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <thread>
#include <utility>
#include <variant>

#include <vulkan/vulkan_core.h>

#include <doctest/doctest.h>
#include <doctest/trompeloeil.hpp>
#include <fnfelt/result.hpp>
#include <immer/array.hpp>
#include <immer/box.hpp>

#include "../backend/api.hpp"
#include "../backend/mock_api.hpp"
#include "../sdl/detail/test_runtime.hpp"
#include "../sdl/video.hpp"
#include "../sdl/vulkan_surface.hpp"
#include "../sdl/window.hpp"
#include "./extension_types.hpp"
#include "./presentation_device.hpp"
#include "./presentation_instance.hpp"
#include "./presentation_instance_types.hpp"
#include "./renderer_errors.hpp"

namespace vulkandemo::vulkan
{
namespace
{
auto drawable_support() -> SwapchainSupport
{
    VkSurfaceCapabilitiesKHR capabilities{};
    capabilities.minImageCount = 1;
    capabilities.maxImageCount = 4;
    capabilities.currentExtent = {
        std::numeric_limits<std::uint32_t>::max(), std::numeric_limits<std::uint32_t>::max()};
    capabilities.minImageExtent = {1, 1};
    capabilities.maxImageExtent = {4096, 4096};
    capabilities.maxImageArrayLayers = 1;
    capabilities.currentTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
    capabilities.supportedCompositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    capabilities.supportedUsageFlags = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    return SwapchainSupport{
        capabilities,
        {{VK_FORMAT_B8G8R8A8_UNORM, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR}},
        {VK_PRESENT_MODE_FIFO_KHR}};
}

auto image_limits() -> VkImageFormatProperties
{
    return VkImageFormatProperties{{4096, 4096, 1}, 1, 1, VK_SAMPLE_COUNT_1_BIT, 1048576};
}
}  // namespace

TEST_CASE("[impure] presentation swapchain plans retain inputs without touching APIs")
{
    backend::MockApi api;
    sdl::detail::TestRuntime runtime{api};
    using environment_type = sdl::detail::TestState<backend::MockApi>;
    char device_storage{}, physical_storage{}, surface_storage{}, window_storage{};
    device_ptr device{reinterpret_cast<VkDevice>(&device_storage), [](auto) {}};
    surface_ptr surface{reinterpret_cast<VkSurfaceKHR>(&surface_storage), [](auto) {}};
    sdl::window_ptr window{reinterpret_cast<SDL_Window *>(&window_storage), [](auto) {}};
    std::weak_ptr device_observer{device};
    std::weak_ptr surface_observer{surface};
    std::weak_ptr window_observer{window};

    {
        auto plan = create_presentation_swapchain::create_reader_io<environment_type>(
            PresentationDevice{
                std::move(surface),
                std::move(device),
                reinterpret_cast<VkPhysicalDevice>(&physical_storage),
                {},
                {},
                {}},
            std::move(window));
        [[maybe_unused]] auto discarded = plan.build(runtime.environment());

        CHECK_FALSE(device_observer.expired());
        CHECK_FALSE(surface_observer.expired());
        CHECK_FALSE(window_observer.expired());
    }

    CHECK(device_observer.expired());
    CHECK(surface_observer.expired());
    CHECK(window_observer.expired());
}

TEST_CASE(
    "[impure] presentation swapchain setup validates live pixels and bypasses later effects on "
    "failure")
{
    backend::MockApi api;
    sdl::detail::TestRuntime runtime{api};
    using environment_type = sdl::detail::TestState<backend::MockApi>;
    std::thread::id main_thread = std::this_thread::get_id();
    char device_storage{}, physical_storage{}, surface_storage{}, window_storage{},
        swapchain_storage{};
    VkDevice device_handle = reinterpret_cast<VkDevice>(&device_storage);
    VkPhysicalDevice physical = reinterpret_cast<VkPhysicalDevice>(&physical_storage);
    VkSurfaceKHR surface_handle = reinterpret_cast<VkSurfaceKHR>(&surface_storage);
    SDL_Window * window_handle = reinterpret_cast<SDL_Window *>(&window_storage);
    VkSwapchainKHR swapchain_handle = reinterpret_cast<VkSwapchainKHR>(&swapchain_storage);
    PresentationDevice presentation_device{
        surface_ptr{surface_handle, [](auto) {}},
        device_ptr{device_handle, [](auto) {}},
        physical,
        {queue_family_index{1}, queue_family_index{1}},
        {},
        {}};
    sdl::window_ptr window{window_handle, [](auto) {}};
    SwapchainSupport support = drawable_support();
    VkImageFormatProperties limits = image_limits();
    VkResult support_status = VK_SUCCESS;
    VkResult image_status = VK_SUCCESS;
    VkResult create_status = VK_SUCCESS;
    int width = 800;
    bool should_query_image = true;
    bool should_create = true;
    bool is_domain_failure = false;
    constexpr int runs = 2;
    SwapchainConfigurationFailure reason =
        SwapchainConfigurationFailure::no_acceptable_surface_format;
    SUBCASE("success and replay after final release") {}
    SUBCASE("support failure")
    {
        support_status = VK_ERROR_SURFACE_LOST_KHR;
        should_query_image = false;
        should_create = false;
    }
    SUBCASE("zero drawable")
    {
        width = 0;
        should_query_image = false;
        should_create = false;
        is_domain_failure = true;
        reason = SwapchainConfigurationFailure::unavailable_extent;
    }
    SUBCASE("missing acceptable format")
    {
        support.formats = {};
        should_query_image = false;
        should_create = false;
        is_domain_failure = true;
    }
    SUBCASE("missing preferred mode")
    {
        support.present_modes = {};
        should_query_image = false;
        should_create = false;
        is_domain_failure = true;
        reason = SwapchainConfigurationFailure::no_preferred_present_mode;
    }
    SUBCASE("unsupported image format")
    {
        image_status = VK_ERROR_FORMAT_NOT_SUPPORTED;
        should_create = false;
        is_domain_failure = true;
        reason = SwapchainConfigurationFailure::unsupported_image_parameters;
    }
    SUBCASE("image query allocation failure")
    {
        image_status = VK_ERROR_OUT_OF_HOST_MEMORY;
        should_create = false;
    }
    SUBCASE("image size exceeds physical limit")
    {
        limits.maxExtent.width = 799;
        should_create = false;
        is_domain_failure = true;
        reason = SwapchainConfigurationFailure::unsupported_image_parameters;
    }
    SUBCASE("surface changes before create")
    {
        create_status = VK_ERROR_OUT_OF_DATE_KHR;
    }
    REQUIRE_CALL(api, sdl_vulkan_get_drawable_size(window_handle, trompeloeil::_, trompeloeil::_))
        .WITH(std::this_thread::get_id() == main_thread)
        .LR_SIDE_EFFECT(*_2 = width)
        .SIDE_EFFECT(*_3 = 600)
        .TIMES(runs);
    REQUIRE_CALL(
        api,
        vk_get_physical_device_surface_capabilities_khr(physical, surface_handle, trompeloeil::_))
        .LR_SIDE_EFFECT(*_3 = support.capabilities)
        .LR_RETURN(support_status)
        .TIMES(runs);
    REQUIRE_CALL(
        api,
        vk_get_physical_device_surface_formats_khr(
            physical, surface_handle, trompeloeil::_, nullptr))
        .LR_SIDE_EFFECT(*_3 = static_cast<std::uint32_t>(support.formats.size()))
        .RETURN(VK_SUCCESS)
        .TIMES(runs);
    std::unique_ptr<trompeloeil::expectation> format_fill;
    if (!support.formats.empty())
    {
        format_fill = NAMED_REQUIRE_CALL(
                          api,
                          vk_get_physical_device_surface_formats_khr(
                              physical, surface_handle, trompeloeil::_, trompeloeil::_))
                          .WITH(_4 != nullptr)
                          .LR_SIDE_EFFECT(*_4 = support.formats[0])
                          .RETURN(VK_SUCCESS)
                          .TIMES(runs);
    }
    REQUIRE_CALL(
        api,
        vk_get_physical_device_surface_present_modes_khr(
            physical, surface_handle, trompeloeil::_, nullptr))
        .LR_SIDE_EFFECT(*_3 = static_cast<std::uint32_t>(support.present_modes.size()))
        .RETURN(VK_SUCCESS)
        .TIMES(runs);
    std::unique_ptr<trompeloeil::expectation> mode_fill;
    if (!support.present_modes.empty())
    {
        mode_fill = NAMED_REQUIRE_CALL(
                        api,
                        vk_get_physical_device_surface_present_modes_khr(
                            physical, surface_handle, trompeloeil::_, trompeloeil::_))
                        .WITH(_4 != nullptr)
                        .LR_SIDE_EFFECT(*_4 = support.present_modes[0])
                        .RETURN(VK_SUCCESS)
                        .TIMES(runs);
    }
    std::unique_ptr<trompeloeil::expectation> image_query;
    if (should_query_image)
    {
        image_query = NAMED_REQUIRE_CALL(
                          api,
                          vk_get_physical_device_image_format_properties(
                              physical,
                              VK_FORMAT_B8G8R8A8_UNORM,
                              VK_IMAGE_TYPE_2D,
                              VK_IMAGE_TILING_OPTIMAL,
                              VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
                              0,
                              trompeloeil::_))
                          .LR_SIDE_EFFECT(*_7 = limits)
                          .LR_RETURN(image_status)
                          .TIMES(runs);
    }
    std::unique_ptr<trompeloeil::expectation> create;
    std::unique_ptr<trompeloeil::expectation> destroy;
    if (should_create)
    {
        create =
            NAMED_REQUIRE_CALL(
                api,
                vk_create_swapchain_khr(device_handle, trompeloeil::_, nullptr, trompeloeil::_))
                .LR_SIDE_EFFECT(CHECK_EQ(_2->imageExtent.width, 800U))
                .LR_SIDE_EFFECT(CHECK_EQ(_2->imageExtent.height, 600U))
                .SIDE_EFFECT(*_4 = swapchain_handle)
                .LR_RETURN(create_status)
                .TIMES(runs);
        if (create_status == VK_SUCCESS)
        {
            destroy = NAMED_REQUIRE_CALL(
                          api, vk_destroy_swapchain_khr(device_handle, swapchain_handle, nullptr))
                          .TIMES(runs);
        }
    }

    std::weak_ptr device_observer{presentation_device.device};
    std::weak_ptr surface_observer{presentation_device.surface};

    presentation_swapchain_result outcome = [&]
    {
        auto plan = create_presentation_swapchain::create_reader_io<environment_type>(
            presentation_device, window);
        if (runs == 2)
        {
            // The first successful owner is released before this initial-only plan is replayed.
            presentation_swapchain_result first = runtime.run(plan);
            CHECK_EQ(
                fnfelt::result::is_success(first), should_create && create_status == VK_SUCCESS);
        }
        return runtime.run(plan);
    }();
    presentation_device.device.reset();
    presentation_device.surface.reset();

    if (is_domain_failure)
    {
        REQUIRE(fnfelt::result::is_error(outcome));
        CHECK(
            std::get<NoSuitableSwapchainConfiguration>(fnfelt::result::get_error(outcome)).reason ==
            reason);
    }
    else if (
        support_status != VK_SUCCESS || image_status != VK_SUCCESS || create_status != VK_SUCCESS)
    {
        REQUIRE(fnfelt::result::is_error(outcome));
        VulkanFailure failure =
            std::get<VulkanOperationFailure>(fnfelt::result::get_error(outcome)).cause;
        CHECK_EQ(
            failure.result,
            support_status != VK_SUCCESS     ? support_status
                : image_status != VK_SUCCESS ? image_status
                                             : create_status);
    }
    else
    {
        REQUIRE(fnfelt::result::is_success(outcome));
        PresentationSwapchain const & created = fnfelt::result::get_success(outcome);
        CHECK_EQ(created.swapchain.get(), swapchain_handle);
        CHECK_EQ(created.presentation_device.device.get(), device_handle);
        CHECK_EQ(created.presentation_device.surface.get(), surface_handle);
        CHECK_EQ(created.configuration.extent.width, 800U);
        CHECK(created.configuration.image_count == swapchain_image_count{2});
        CHECK_FALSE(device_observer.expired());
        CHECK_FALSE(surface_observer.expired());
    }
    CHECK_FALSE(runtime.resources().window_owner);
}

TEST_CASE(
    "[integration][windowed] an SDL presentation device creates and releases its initial swapchain")
{
    backend::Api api;
    using environment_type = sdl::detail::TestState<backend::Api>;
    using state_type = immer::box<environment_type>;
    sdl::detail::TestRuntime runtime{api};
    REQUIRE(
        fnfelt::result::is_success(
            runtime.run(sdl::sdl_initialize_video::create_state_io<state_type>())));
    sdl::WindowOptions options{
        .width = sdl::window_width{64},
        .height = sdl::window_height{48},
        .flags = static_cast<SDL_WindowFlags>(SDL_WINDOW_VULKAN | SDL_WINDOW_HIDDEN)};
    sdl::sdl_result<SDL_Window *> window =
        runtime.run(sdl::sdl_create_window::create_state_io<state_type>(options));
    REQUIRE(fnfelt::result::is_success(window));
    renderer_result<PresentationInstance> instance = runtime.run(
        create_presentation_instance::create_reader_io<environment_type>(
            runtime.resources().window_owner));
    if (fnfelt::result::is_error(instance))
    {
        CHECK(
            std::holds_alternative<PresentationInstanceFailure>(
                fnfelt::result::get_error(instance)));
        return;
    }
    REQUIRE(fnfelt::result::is_success(instance));
    sdl::sdl_result<surface_ptr> surface = runtime.run(
        sdl::sdl_vulkan_create_surface::create_reader_io<environment_type>(
            runtime.resources().window_owner, fnfelt::result::get_success(instance).instance));
    REQUIRE(fnfelt::result::is_success(surface));
    presentation_device_result device = runtime.run(
        create_presentation_device::create_reader_io<environment_type>(
            fnfelt::result::get_success(instance), fnfelt::result::get_success(surface)));
    if (fnfelt::result::is_error(device))
    {
        CHECK(std::holds_alternative<NoSuitablePhysicalDevice>(fnfelt::result::get_error(device)));
        return;
    }
    REQUIRE(fnfelt::result::is_success(device));

    // No images are acquired and no GPU work is submitted; final release can destroy immediately.
    presentation_swapchain_result outcome = runtime.run(
        create_presentation_swapchain::create_reader_io<environment_type>(
            fnfelt::result::get_success(device), runtime.resources().window_owner));

    REQUIRE(fnfelt::result::is_success(outcome));
    CHECK(fnfelt::result::get_success(outcome).swapchain != nullptr);
    CHECK_GT(fnfelt::result::get_success(outcome).configuration.extent.width, 0U);
    CHECK_GT(fnfelt::result::get_success(outcome).configuration.extent.height, 0U);
}

TEST_CASE(
    "[impure] presentation swapchain replacement forwards old swapchain only when creation runs")
{
    backend::MockApi api;
    sdl::detail::TestRuntime runtime{api};
    using environment_type = sdl::detail::TestState<backend::MockApi>;
    char device_storage{}, physical_storage{}, surface_storage{}, window_storage{}, old_storage{},
        new_storage{};
    VkDevice device_handle = reinterpret_cast<VkDevice>(&device_storage);
    VkPhysicalDevice physical = reinterpret_cast<VkPhysicalDevice>(&physical_storage);
    VkSurfaceKHR surface_handle = reinterpret_cast<VkSurfaceKHR>(&surface_storage);
    SDL_Window * window_handle = reinterpret_cast<SDL_Window *>(&window_storage);
    VkSwapchainKHR old_handle = reinterpret_cast<VkSwapchainKHR>(&old_storage);
    VkSwapchainKHR new_handle = reinterpret_cast<VkSwapchainKHR>(&new_storage);
    PresentationDevice presentation_device{
        surface_ptr{surface_handle, [](auto) {}},
        device_ptr{device_handle, [](auto) {}},
        physical,
        {queue_family_index{0}, queue_family_index{0}},
        {},
        {}};
    sdl::window_ptr window{window_handle, [](auto) {}};
    SwapchainSupport support = drawable_support();
    bool is_old_destroyed = false;
    swapchain_ptr old_swapchain{old_handle, [&](auto) { is_old_destroyed = true; }};
    std::weak_ptr old_observer{old_swapchain};
    int width = 800;
    bool should_create = true;
    SUBCASE("replacement forwards old swapchain and retires it after create") {}
    SUBCASE("minimized zero drawable bypasses create without retiring old swapchain")
    {
        width = 0;
        should_create = false;
    }

    REQUIRE_CALL(api, sdl_vulkan_get_drawable_size(window_handle, trompeloeil::_, trompeloeil::_))
        .LR_SIDE_EFFECT(*_2 = width)
        .SIDE_EFFECT(*_3 = 600);
    REQUIRE_CALL(
        api,
        vk_get_physical_device_surface_capabilities_khr(physical, surface_handle, trompeloeil::_))
        .LR_SIDE_EFFECT(*_3 = support.capabilities)
        .RETURN(VK_SUCCESS);
    REQUIRE_CALL(
        api,
        vk_get_physical_device_surface_formats_khr(
            physical, surface_handle, trompeloeil::_, nullptr))
        .SIDE_EFFECT(*_3 = 1)
        .RETURN(VK_SUCCESS);
    REQUIRE_CALL(
        api,
        vk_get_physical_device_surface_formats_khr(
            physical, surface_handle, trompeloeil::_, trompeloeil::_))
        .WITH(_4 != nullptr)
        .LR_SIDE_EFFECT(*_4 = support.formats[0])
        .RETURN(VK_SUCCESS);
    REQUIRE_CALL(
        api,
        vk_get_physical_device_surface_present_modes_khr(
            physical, surface_handle, trompeloeil::_, nullptr))
        .SIDE_EFFECT(*_3 = 1)
        .RETURN(VK_SUCCESS);
    REQUIRE_CALL(
        api,
        vk_get_physical_device_surface_present_modes_khr(
            physical, surface_handle, trompeloeil::_, trompeloeil::_))
        .WITH(_4 != nullptr)
        .LR_SIDE_EFFECT(*_4 = support.present_modes[0])
        .RETURN(VK_SUCCESS);
    std::unique_ptr<trompeloeil::expectation> image_query, create, destroy;
    if (should_create)
    {
        image_query = NAMED_REQUIRE_CALL(
                          api,
                          vk_get_physical_device_image_format_properties(
                              physical,
                              VK_FORMAT_B8G8R8A8_UNORM,
                              VK_IMAGE_TYPE_2D,
                              VK_IMAGE_TILING_OPTIMAL,
                              VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
                              0,
                              trompeloeil::_))
                          .SIDE_EFFECT(*_7 = image_limits())
                          .RETURN(VK_SUCCESS);
        create =
            NAMED_REQUIRE_CALL(
                api,
                vk_create_swapchain_khr(device_handle, trompeloeil::_, nullptr, trompeloeil::_))
                .LR_WITH(_2->oldSwapchain == old_handle && !is_old_destroyed)
                .LR_SIDE_EFFECT(*_4 = new_handle)
                .RETURN(VK_SUCCESS);
        destroy =
            NAMED_REQUIRE_CALL(api, vk_destroy_swapchain_khr(device_handle, new_handle, nullptr));
    }

    presentation_swapchain_result outcome = runtime.run(
        create_presentation_swapchain::create_reader_io<environment_type>(
            std::move(presentation_device), std::move(window), std::move(old_swapchain)));

    CHECK(is_old_destroyed);
    CHECK(old_observer.expired());
    if (should_create)
    {
        REQUIRE(fnfelt::result::is_success(outcome));
        CHECK_EQ(fnfelt::result::get_success(outcome).swapchain.get(), new_handle);
    }
    else
    {
        REQUIRE(fnfelt::result::is_error(outcome));
        CHECK(
            std::get<NoSuitableSwapchainConfiguration>(fnfelt::result::get_error(outcome)).reason ==
            SwapchainConfigurationFailure::unavailable_extent);
    }
}

TEST_CASE(
    "[integration][windowed] an SDL presentation device replaces and releases an initial swapchain")
{
    backend::Api api;
    using environment_type = sdl::detail::TestState<backend::Api>;
    using state_type = immer::box<environment_type>;
    sdl::detail::TestRuntime runtime{api};
    REQUIRE(
        fnfelt::result::is_success(
            runtime.run(sdl::sdl_initialize_video::create_state_io<state_type>())));
    sdl::WindowOptions options{
        .width = sdl::window_width{64},
        .height = sdl::window_height{48},
        .flags = static_cast<SDL_WindowFlags>(SDL_WINDOW_VULKAN | SDL_WINDOW_HIDDEN)};
    sdl::sdl_result<SDL_Window *> window =
        runtime.run(sdl::sdl_create_window::create_state_io<state_type>(options));
    REQUIRE(fnfelt::result::is_success(window));
    renderer_result<PresentationInstance> instance = runtime.run(
        create_presentation_instance::create_reader_io<environment_type>(
            runtime.resources().window_owner));
    if (fnfelt::result::is_error(instance))
    {
        CHECK(
            std::holds_alternative<PresentationInstanceFailure>(
                fnfelt::result::get_error(instance)));
        return;
    }
    REQUIRE(fnfelt::result::is_success(instance));
    sdl::sdl_result<surface_ptr> surface = runtime.run(
        sdl::sdl_vulkan_create_surface::create_reader_io<environment_type>(
            runtime.resources().window_owner, fnfelt::result::get_success(instance).instance));
    REQUIRE(fnfelt::result::is_success(surface));
    presentation_device_result device = runtime.run(
        create_presentation_device::create_reader_io<environment_type>(
            fnfelt::result::get_success(instance), fnfelt::result::get_success(surface)));
    if (fnfelt::result::is_error(device))
    {
        CHECK(std::holds_alternative<NoSuitablePhysicalDevice>(fnfelt::result::get_error(device)));
        return;
    }
    REQUIRE(fnfelt::result::is_success(device));

    presentation_swapchain_result initial = runtime.run(
        create_presentation_swapchain::create_reader_io<environment_type>(
            fnfelt::result::get_success(device), runtime.resources().window_owner));
    REQUIRE(fnfelt::result::is_success(initial));
    PresentationSwapchain first = fnfelt::result::get_success(std::move(initial));
    VkSwapchainKHR first_handle = first.swapchain.get();
    std::weak_ptr first_observer{first.swapchain};

    // Pass ownership of the unacquired initial swapchain into replacement creation.
    presentation_swapchain_result replacement = runtime.run(
        create_presentation_swapchain::create_reader_io<environment_type>(
            std::move(first.presentation_device),
            runtime.resources().window_owner,
            std::move(first.swapchain)));

    REQUIRE(fnfelt::result::is_success(replacement));
    CHECK(first_observer.expired());
    PresentationSwapchain const & second = fnfelt::result::get_success(replacement);
    CHECK(second.swapchain != nullptr);
    CHECK_NE(second.swapchain.get(), first_handle);
    CHECK_GT(second.configuration.extent.width, 0U);
    CHECK_GT(second.configuration.extent.height, 0U);
}
}  // namespace vulkandemo::vulkan
#endif  // DOCTEST_CONFIG_DISABLE
