// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file vulkan/swapchain_maintenance1_features.hpp
 *
 * Deferred discovery of the swapchain-maintenance1 feature.
 */
#pragma once

#include <concepts>
#include <functional>
#include <utility>

#include <vulkan/vulkan_core.h>

#include <fnfelt/monad/reader_io.hpp>

#include "../backend/detail/api.hpp"
#include "detail/swapchain_maintenance1_features.hpp"

namespace vulkandemo::vulkan
{
/** Deferred discovery of the swapchain-maintenance1 feature. */
namespace query_swapchain_maintenance1_feature
{
/** Commands needed to query extended physical-device features. */
template <class TEnvironment>
concept environment = backend::detail::api_environment<TEnvironment> &&
    requires(TEnvironment const & execution_environment,
             VkPhysicalDevice device,
             VkPhysicalDeviceFeatures2 * features)
{
    {execution_environment.api.get().vk_get_physical_device_features2(device, features)}
        ->std::same_as<void>;
};

/**
 * Plans a query of the shared KHR/EXT swapchain-maintenance1 feature bit.
 *
 * The device must advertise a swapchain-maintenance1 extension. Its parent instance must
 * support Vulkan 1.1 and, together with the borrowed API, outlive execution.
 *
 * @tparam TEnvironment Execution capabilities.
 * @param physical_device Borrowed physical device.
 * @return Reusable ReaderIO providing an independently owned support flag.
 */
template <environment TEnvironment>
[[nodiscard]] constexpr auto create_reader_io(VkPhysicalDevice physical_device)
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // Action providing feature-query IO from the borrowed command implementation.
    auto query = std::bind_front(detail::reader_io_action<TEnvironment>, physical_device);

    // ReaderIO providing the shared maintenance1 feature without exposing a native pointer chain.
    return reader_io::create<"query_swapchain_maintenance1_feature"_ss, TEnvironment>(
        std::move(query));
}
}  // namespace query_swapchain_maintenance1_feature
}  // namespace vulkandemo::vulkan
