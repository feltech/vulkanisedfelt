// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file vulkan/headless_device.hpp
 *
 * Deferred headless device and queue setup.
 */
#pragma once

#include <utility>

#include <vulkan/vulkan_core.h>

#include <fnfelt/monad/reader_io.hpp>

#include "./device.hpp"
#include "./device_queue.hpp"
#include "./headless_device_types.hpp"
#include "./managed_handles_types.hpp"
#include "./physical_device_selection.hpp"
#include "detail/headless_device.hpp"

namespace vulkandemo::vulkan
{
/** Deferred headless device and queue setup. */
namespace create_headless_device
{
/** Commands needed to discover and create a headless device with its queue. */
template <class TEnvironment>
concept environment = select_headless_physical_device::environment<TEnvironment> &&
    vk_create_device::environment<TEnvironment> && vk_get_device_queue::environment<TEnvironment>;

/**
 * Selects a headless physical device and creates its logical device and queue.
 *
 * Requests one queue at priority 1 without device extensions or optional features. Each run
 * creates an independent logical device. The returned owner retains its instance; the borrowed
 * API must outlive all plans, outstanding operations and resulting owners. Complete GPU work and
 * release device children before releasing the final device owner.
 *
 * @tparam TEnvironment Execution environment type.
 * @param instance Nonempty owner of a live parent instance.
 * @param required_queue_flags Required queue capabilities.
 * @return Reusable ReaderIO producing an owned device and queue or renderer error.
 */
template <environment TEnvironment>
[[nodiscard]] constexpr auto create_reader_io(
    instance_ptr instance, VkQueueFlags required_queue_flags)
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // ReaderIO providing a suitable physical device and queue family, or a discovery failure.
    auto select_physical_device = select_headless_physical_device::create_reader_io<TEnvironment>(
        std::move(instance), required_queue_flags);

    // Continuation providing logical-device creation and queue retrieval for a suitable device.
    auto create_selected_device =
        detail::create_selected_headless_device::create_reader_io<TEnvironment>;

    // ReaderIO providing a complete owned headless device or the first unsuccessful outcome.
    return reader_io::and_then<"create_headless_device"_ss>(
        std::move(select_physical_device), std::move(create_selected_device));
}
}  // namespace create_headless_device
}  // namespace vulkandemo::vulkan
