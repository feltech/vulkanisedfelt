// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file vulkan/detail/surface_formats.hpp
 *
 * Presentation surface format query implementation.
 */
#pragma once

#include <cstdint>
#include <functional>
#include <type_traits>
#include <utility>

#include <vulkan/vulkan_core.h>

#include <fnfelt/monad/io.hpp>
#include <fnfelt/result.hpp>
#include <immer/array.hpp>
#include <immer/array_transient.hpp>

#include "../errors.hpp"
#include "../managed_handles_types.hpp"

namespace vulkandemo::vulkan::vk_get_physical_device_surface_formats_khr
{
/** Internal presentation-surface format query actions. */
namespace detail
{
/**
 * Retrieves a complete surface format snapshot.
 *
 * @tparam TApi Command implementation type.
 * @param api Borrowed command implementation.
 * @param physical_device Physical device supporting the surface.
 * @param surface Retained presentation surface.
 * @return Owned surface formats or the original query failure.
 */
template <class TApi>
auto io_action(
    std::reference_wrapper<TApi> api, VkPhysicalDevice physical_device, surface_ptr surface)
    -> vulkan_result<immer::array<VkSurfaceFormatKHR>> pre(
        physical_device != VK_NULL_HANDLE && surface != nullptr)
{
    namespace result = fnfelt::result;
    using result_type = vulkan_result<immer::array<VkSurfaceFormatKHR>>;
    constexpr int max_attempts = 3;
    for (int attempt = 0; attempt < max_attempts; ++attempt)
    {
        std::uint32_t count = 0;
        VkResult status = api.get().vk_get_physical_device_surface_formats_khr(
            physical_device, surface.get(), &count, nullptr);
        if (status == VK_INCOMPLETE)
        {
            continue;
        }
        if (status != VK_SUCCESS)
        {
            return result::error<result_type>(VulkanFailure{
                FallibleVulkanOperation::get_physical_device_surface_formats, status});
        }
        if (count == 0)
        {
            return result::success<result_type>(immer::array<VkSurfaceFormatKHR>{});
        }

        // Writable storage for this attempt's complete snapshot.
        auto formats = immer::array<VkSurfaceFormatKHR>(count).transient();
        std::uint32_t const capacity = count;
        status = api.get().vk_get_physical_device_surface_formats_khr(
            physical_device, surface.get(), &count, formats.data_mut());
        if (status != VK_SUCCESS && status != VK_INCOMPLETE)
        {
            return result::error<result_type>(VulkanFailure{
                FallibleVulkanOperation::get_physical_device_surface_formats, status});
        }
        // Only complete snapshots within the allocated capacity are usable.
        if (status == VK_INCOMPLETE || count > capacity)
        {
            continue;
        }
        formats.take(count);
        return result::success<result_type>(std::move(formats).persistent());
    }
    return result::error<result_type>(
        VulkanFailure{FallibleVulkanOperation::get_physical_device_surface_formats, VK_INCOMPLETE});
}

/**
 * Provides deferred surface format retrieval from execution capabilities.
 *
 * @tparam TEnvironment Execution environment type.
 * @param physical_device Borrowed physical device.
 * @param surface Retained presentation surface.
 * @param environment Execution capabilities.
 * @return Deferred surface format query.
 */
template <class TEnvironment>
constexpr auto reader_io_action(
    VkPhysicalDevice physical_device, surface_ptr surface, TEnvironment const & environment)
{
    using fnfelt::literals::operator""_ss;
    using api_type = typename std::remove_cvref_t<decltype(environment.api)>::type;
    namespace io = fnfelt::monad::io;

    // Callable providing an owned snapshot while retaining the surface and its parents.
    auto query_surface_formats =
        std::bind_front(io_action<api_type>, environment.api, physical_device, std::move(surface));

    // IO providing a complete snapshot or the original Vulkan failure.
    return io::create<"vk_get_physical_device_surface_formats_khr"_ss>(
        std::move(query_surface_formats));
}
}  // namespace detail
}  // namespace vulkandemo::vulkan::vk_get_physical_device_surface_formats_khr
