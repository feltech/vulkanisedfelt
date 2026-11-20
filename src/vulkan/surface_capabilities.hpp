// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file vulkan/surface_capabilities.hpp
 *
 * Deferred presentation surface capability queries.
 */
#pragma once

#include <concepts>
#include <functional>
#include <utility>

#include <vulkan/vulkan_core.h>

#include <fnfelt/monad/reader_io.hpp>

#include "../backend/detail/api.hpp"
#include "./managed_handles_types.hpp"
#include "detail/surface_capabilities.hpp"

namespace vulkandemo::vulkan
{
/** Deferred presentation surface capability queries. */
namespace vk_get_physical_device_surface_capabilities_khr
{
/** Commands needed to inspect surface capabilities. */
template <class TEnvironment>
concept environment = backend::detail::api_environment<TEnvironment> &&
    requires(TEnvironment const & execution_environment,
             VkPhysicalDevice device,
             VkSurfaceKHR surface,
             VkSurfaceCapabilitiesKHR * capabilities)
{
    {execution_environment.api.get().vk_get_physical_device_surface_capabilities_khr(
         device, surface, capabilities)}
        ->std::same_as<VkResult>;
};

/**
 * Plans a capability query while retaining its surface.
 *
 * The physical device must support presentation to this surface and belong to its parent
 * instance. The borrowed API must outlive execution and surface cleanup.
 *
 * @tparam TEnvironment Execution environment type.
 * @param physical_device Borrowed physical device.
 * @param surface Nonempty owning presentation surface.
 * @return Reusable ReaderIO providing capabilities or the original Vulkan failure.
 */
template <environment TEnvironment>
[[nodiscard]] constexpr auto create_reader_io(VkPhysicalDevice physical_device, surface_ptr surface)
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // Action providing a capability query with the surface and its parents retained.
    auto get_surface_capabilities = std::bind_front(
        detail::reader_io_action<TEnvironment>, physical_device, std::move(surface));

    // ReaderIO providing surface capabilities or the original query failure.
    return reader_io::create<"vk_get_physical_device_surface_capabilities_khr"_ss, TEnvironment>(
        std::move(get_surface_capabilities));
}
}  // namespace vk_get_physical_device_surface_capabilities_khr
}  // namespace vulkandemo::vulkan
