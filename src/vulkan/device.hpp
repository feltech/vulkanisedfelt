// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file vulkan/device.hpp
 *
 * Deferred creation of a configured Vulkan device.
 */
#pragma once

#include <concepts>
#include <functional>
#include <utility>

#include <vulkan/vulkan_core.h>

#include <fnfelt/monad/reader_io.hpp>
#include <immer/array.hpp>

#include "../backend/detail/api.hpp"
#include "../text/string.hpp"
#include "./managed_handles_types.hpp"
#include "./queue_types.hpp"
#include "detail/device.hpp"

namespace vulkandemo::vulkan
{
/** Deferred creation of a configured Vulkan device. */
namespace vk_create_device
{
/** Commands needed to acquire and release a logical device. */
template <class TEnvironment>
concept environment = backend::detail::api_environment<TEnvironment> &&
    requires(TEnvironment const & execution_environment,
             VkPhysicalDevice physical_device,
             VkDeviceCreateInfo const * info,
             VkAllocationCallbacks const * allocator,
             VkDevice * device)
{
    {execution_environment.api.get().vk_create_device(physical_device, info, allocator, device)}
        ->std::same_as<VkResult>;
    {execution_environment.api.get().vk_destroy_device(*device, allocator)}->std::same_as<void>;
};

/**
 * Plans one queue per distinct requested family at priority 1.
 *
 * At least one family is required. Repeated families are requested only once, preserving order.
 * Requests the supplied extensions without optional features or custom allocation.
 * The physical device must belong to parent. Idle and device-child cleanup precede final release.
 * The environment exposes an api reference_wrapper supporting device creation and destruction.
 * Its API must remain alive through execution and final device release.
 *
 * @tparam TEnvironment Capabilities supplied when building the action.
 * @param parent Instance retained through device destruction.
 * @param physical_device Borrowed physical device belonging to parent.
 * @param queue_families Families containing at least one queue each.
 * @param extension_names Owned extension names.
 * @return Reusable ReaderIO producing a device owner or Vulkan error.
 */
template <environment TEnvironment>
[[nodiscard]] constexpr auto create_reader_io(
    instance_ptr parent,
    VkPhysicalDevice physical_device,
    immer::array<queue_family_index> queue_families,
    immer::array<text::String> extension_names = {})
{
    // GCC currently rejects preconditions on this deduced-return factory.
    contract_assert(!queue_families.empty());

    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // Action producing device-acquisition IO from an execution environment.
    auto create_device = std::bind_front(
        detail::reader_io_action<TEnvironment>,
        std::move(parent),
        physical_device,
        std::move(queue_families),
        std::move(extension_names));

    // ReaderIO producing a device owner or acquisition failure.
    return reader_io::create<"vk_create_device"_ss, TEnvironment>(std::move(create_device));
}
}  // namespace vk_create_device
}  // namespace vulkandemo::vulkan
