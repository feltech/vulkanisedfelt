// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file vulkan/queue_family_properties.hpp
 *
 * Deferred Vulkan queue family property queries.
 */
#pragma once

#include <concepts>
#include <cstdint>
#include <functional>
#include <utility>

#include <vulkan/vulkan_core.h>

#include <fnfelt/monad/reader_io.hpp>

#include "../backend/detail/api.hpp"
#include "detail/queue_family_properties.hpp"

namespace vulkandemo::vulkan
{
/** Deferred Vulkan queue family property queries. */
namespace vk_get_physical_device_queue_family_properties
{
/** Commands needed to inspect queue families. */
template <class TEnvironment>
concept environment = backend::detail::api_environment<TEnvironment> &&
    requires(TEnvironment const & execution_environment,
             VkPhysicalDevice device,
             std::uint32_t * count,
             VkQueueFamilyProperties * properties)
{
    {execution_environment.api.get().vk_get_physical_device_queue_family_properties(
         device, count, properties)}
        ->std::same_as<void>;
};

/**
 * Plans one count/fill queue family query.
 *
 * The parent instance and borrowed API must outlive execution.
 *
 * @tparam TEnvironment Execution environment type.
 * @param physical_device Borrowed physical device.
 * @return Reusable ReaderIO producing an immutable written snapshot.
 */
template <environment TEnvironment>
[[nodiscard]] constexpr auto create_reader_io(VkPhysicalDevice physical_device)
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // Action producing queue-family IO from an execution environment.
    auto get_physical_device_queue_family_properties =
        std::bind_front(detail::reader_io_action<TEnvironment>, physical_device);

    // ReaderIO producing an immutable queue family property snapshot.
    return reader_io::create<"vk_get_physical_device_queue_family_properties"_ss, TEnvironment>(
        std::move(get_physical_device_queue_family_properties));
}
}  // namespace vk_get_physical_device_queue_family_properties
}  // namespace vulkandemo::vulkan
