// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file vulkan/device_extensions.hpp
 *
 * Deferred enumeration of global Vulkan device extensions.
 */
#pragma once

#include <concepts>
#include <cstdint>
#include <functional>
#include <utility>

#include <vulkan/vulkan_core.h>

#include <fnfelt/monad/reader_io.hpp>

#include "../backend/detail/api.hpp"
#include "detail/device_extensions.hpp"

namespace vulkandemo::vulkan
{
/** Deferred enumeration of Vulkan device extensions. */
namespace vk_enumerate_device_extension_properties
{
/** Commands needed to enumerate device extensions. */
template <class TEnvironment>
concept environment = backend::detail::api_environment<TEnvironment> &&
    requires(TEnvironment const & execution_environment,
             VkPhysicalDevice device,
             char const * layer,
             std::uint32_t * count,
             VkExtensionProperties * properties)
{
    {execution_environment.api.get().vk_enumerate_device_extension_properties(
         device, layer, count, properties)}
        ->std::same_as<VkResult>;
};

/**
 * Plans global device extension enumeration with at most three count/fill attempts.
 *
 * Incomplete queries and oversized reported counts retry; exhaustion returns VK_INCOMPLETE.
 * The API borrowed through the environment's api reference_wrapper must outlive execution.
 * The physical device's parent instance must outlive execution.
 *
 * @tparam TEnvironment Capabilities supplied when building the action.
 * @param physical_device Borrowed physical device to query.
 * @return Reusable ReaderIO producing immutable properties or Vulkan error.
 */
template <environment TEnvironment>
[[nodiscard]] constexpr auto create_reader_io(VkPhysicalDevice physical_device)
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // Action producing device-extension IO from an execution environment.
    auto enumerate_device_extension_properties =
        std::bind_front(detail::reader_io_action<TEnvironment>, physical_device);

    // ReaderIO producing an owned device extension snapshot or query failure.
    return reader_io::create<"vk_enumerate_device_extension_properties"_ss, TEnvironment>(
        std::move(enumerate_device_extension_properties));
}
}  // namespace vk_enumerate_device_extension_properties
}  // namespace vulkandemo::vulkan
