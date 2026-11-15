// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file vulkan/surface_support.hpp
 *
 * Deferred queue-family presentation-support queries.
 */
#pragma once

#include <concepts>
#include <cstdint>
#include <functional>
#include <utility>

#include <vulkan/vulkan_core.h>

#include <fnfelt/monad/reader_io.hpp>

#include "../backend/detail/api.hpp"
#include "./managed_handles_types.hpp"
#include "./queue_types.hpp"
#include "detail/surface_support.hpp"

namespace vulkandemo::vulkan
{
/** Deferred queue-family presentation-support queries. */
namespace vk_get_physical_device_surface_support_khr
{
/** Commands needed to inspect presentation support. */
template <class TEnvironment>
concept environment = backend::detail::api_environment<TEnvironment> &&
    requires(TEnvironment const & execution_environment,
             VkPhysicalDevice device,
             VkSurfaceKHR surface,
             std::uint32_t index,
             VkBool32 * supported)
{
    {execution_environment.api.get().vk_get_physical_device_surface_support_khr(
         device, index, surface, supported)}
        ->std::same_as<VkResult>;
};

/**
 * Plans a presentation-support query while retaining its surface.
 *
 * The physical device must belong to the surface's parent instance and the index must identify
 * one of its queue families. The borrowed API must outlive execution and surface cleanup.
 *
 * @tparam TEnvironment Execution environment type.
 * @param physical_device Borrowed physical device.
 * @param family_index Queue family to inspect.
 * @param surface Nonempty owning presentation surface.
 * @return Reusable ReaderIO producing support or a query failure.
 */
template <environment TEnvironment>
[[nodiscard]] constexpr auto create_reader_io(
    VkPhysicalDevice physical_device, queue_family_index family_index, surface_ptr surface)
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // Action providing a presentation query with its surface lifetime retained.
    auto get_surface_support = std::bind_front(
        detail::reader_io_action<TEnvironment>, physical_device, family_index, std::move(surface));

    // ReaderIO providing a support flag or the original Vulkan failure.
    return reader_io::create<"vk_get_physical_device_surface_support_khr"_ss, TEnvironment>(
        std::move(get_surface_support));
}
}  // namespace vk_get_physical_device_surface_support_khr
}  // namespace vulkandemo::vulkan
