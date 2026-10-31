// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file vulkan/physical_device_properties.hpp
 *
 * Deferred Vulkan physical device property queries.
 */
#pragma once

#include <concepts>
#include <functional>
#include <utility>

#include <vulkan/vulkan_core.h>

#include <fnfelt/monad/reader_io.hpp>

#include "../backend/detail/api.hpp"
#include "detail/physical_device_properties.hpp"

namespace vulkandemo::vulkan
{
/** Deferred Vulkan physical device property queries. */
namespace vk_get_physical_device_properties
{
/** Commands needed to inspect physical-device properties. */
template <class TEnvironment>
concept environment = backend::detail::api_environment<TEnvironment> &&
    requires(TEnvironment const & execution_environment,
             VkPhysicalDevice device,
             VkPhysicalDeviceProperties * properties)
{
    {execution_environment.api.get().vk_get_physical_device_properties(device, properties)}
        ->std::same_as<void>;
};

/**
 * Plans a physical device property query.
 *
 * The parent instance and borrowed API must outlive execution.
 *
 * @tparam TEnvironment Execution environment type.
 * @param physical_device Borrowed physical device.
 * @return Reusable ReaderIO producing an owned property snapshot.
 */
template <environment TEnvironment>
[[nodiscard]] constexpr auto create_reader_io(VkPhysicalDevice physical_device)
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // Action producing a property-query IO from an execution environment.
    auto get_physical_device_properties =
        std::bind_front(detail::reader_io_action<TEnvironment>, physical_device);

    // ReaderIO producing an owned snapshot of the device's properties.
    return reader_io::create<"vk_get_physical_device_properties"_ss, TEnvironment>(
        std::move(get_physical_device_properties));
}
}  // namespace vk_get_physical_device_properties
}  // namespace vulkandemo::vulkan
