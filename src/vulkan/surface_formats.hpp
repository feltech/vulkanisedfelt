// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file vulkan/surface_formats.hpp
 *
 * Deferred presentation surface format queries.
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
#include "detail/surface_formats.hpp"

namespace vulkandemo::vulkan
{
/** Deferred presentation surface format queries. */
namespace vk_get_physical_device_surface_formats_khr
{
/** Commands needed to inspect surface formats. */
template <class TEnvironment>
concept environment = backend::detail::api_environment<TEnvironment> &&
    requires(TEnvironment const & execution_environment,
             VkPhysicalDevice device,
             VkSurfaceKHR surface,
             std::uint32_t * count,
             VkSurfaceFormatKHR * formats)
{
    {execution_environment.api.get().vk_get_physical_device_surface_formats_khr(
         device, surface, count, formats)}
        ->std::same_as<VkResult>;
};

/**
 * Plans a surface format query while retaining its surface.
 *
 * The physical device must support presentation to this surface and belong to its parent
 * instance. The borrowed API must outlive execution and surface cleanup.
 *
 * @tparam TEnvironment Execution environment type.
 * @param physical_device Borrowed physical device.
 * @param surface Nonempty owning presentation surface.
 * @return Reusable ReaderIO providing an owned snapshot or the original Vulkan failure.
 */
template <environment TEnvironment>
[[nodiscard]] constexpr auto create_reader_io(VkPhysicalDevice physical_device, surface_ptr surface)
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // Action providing a snapshot query with the surface and its parents retained.
    auto get_surface_formats = std::bind_front(
        detail::reader_io_action<TEnvironment>, physical_device, std::move(surface));

    // ReaderIO providing a complete snapshot or the original query failure.
    return reader_io::create<"vk_get_physical_device_surface_formats_khr"_ss, TEnvironment>(
        std::move(get_surface_formats));
}
}  // namespace vk_get_physical_device_surface_formats_khr
}  // namespace vulkandemo::vulkan
