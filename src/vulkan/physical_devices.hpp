// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file vulkan/physical_devices.hpp
 *
 * Deferred enumeration of borrowed physical devices belonging to a Vulkan instance.
 */
#pragma once

#include <concepts>
#include <cstdint>
#include <functional>
#include <utility>

#include <vulkan/vulkan_core.h>

#include <fnfelt/monad/reader_io.hpp>

#include "../backend/detail/api.hpp"
#include "detail/physical_devices.hpp"

namespace vulkandemo::vulkan
{
/** Deferred enumeration of borrowed physical devices belonging to a Vulkan instance. */
namespace vk_enumerate_physical_devices
{
/** Commands needed to enumerate physical devices. */
template <class TEnvironment>
concept environment = backend::detail::api_environment<TEnvironment> &&
    requires(TEnvironment const & execution_environment,
             VkInstance instance,
             std::uint32_t * count,
             VkPhysicalDevice * devices)
{
    {execution_environment.api.get().vk_enumerate_physical_devices(instance, count, devices)}
        ->std::same_as<VkResult>;
};

/**
 * Plans instance-scoped physical device enumeration with at most three count/fill attempts.
 *
 * Incomplete queries and oversized reported counts retry; exhaustion returns VK_INCOMPLETE.
 * The API borrowed through the environment's api reference_wrapper must outlive execution.
 * The instance must outlive execution and all uses of the returned borrowed handles.
 *
 * @tparam TEnvironment Capabilities supplied when building the action.
 * @param instance Borrowed instance to query.
 * @return Reusable ReaderIO producing borrowed device handles or Vulkan error.
 */
template <environment TEnvironment>
[[nodiscard]] constexpr auto create_reader_io(VkInstance instance)
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // Action producing physical-device IO from an execution environment.
    auto enumerate_physical_devices =
        std::bind_front(detail::reader_io_action<TEnvironment>, instance);

    // ReaderIO producing an immutable snapshot of borrowed physical-device handles or query
    // failure.
    return reader_io::create<"vk_enumerate_physical_devices"_ss, TEnvironment>(
        std::move(enumerate_physical_devices));
}
}  // namespace vk_enumerate_physical_devices
}  // namespace vulkandemo::vulkan
