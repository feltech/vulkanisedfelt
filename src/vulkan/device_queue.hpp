// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file vulkan/device_queue.hpp
 *
 * Deferred retrieval of a logical device's queues.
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
#include "detail/device_queue.hpp"

namespace vulkandemo::vulkan
{
/** Deferred retrieval of a logical device's queues. */
namespace vk_get_device_queue
{
/** Commands needed to retrieve a device queue. */
template <class TEnvironment>
concept environment = backend::detail::api_environment<TEnvironment> &&
    requires(TEnvironment const & execution_environment,
             VkDevice device,
             std::uint32_t family,
             std::uint32_t index,
             VkQueue * queue)
{
    {execution_environment.api.get().vk_get_device_queue(device, family, index, queue)}
        ->std::same_as<void>;
};

/**
 * Retrieves a queue while retaining its owning device through execution.
 *
 * The family and index must identify a queue requested during device creation with zero flags.
 * The returned handle borrows the device; retain a device owner throughout subsequent queue use.
 * The execution and cleanup APIs must outlive their deferred operations and retained owners.
 *
 * @tparam TEnvironment Execution environment type.
 * @param device Nonempty owner of the logical device.
 * @param queue_family_index Requested queue family.
 * @param queue_index Index within the family's requested queues.
 * @return Reusable ReaderIO producing a borrowed queue handle.
 */
template <environment TEnvironment>
[[nodiscard]] constexpr auto create_reader_io(
    device_ptr device, queue_family_index queue_family_index, queue_index queue_index)
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // Action providing queue-retrieval IO from an execution environment.
    auto get_device_queue = std::bind_front(
        detail::reader_io_action<TEnvironment>, std::move(device), queue_family_index, queue_index);

    // ReaderIO providing a borrowed queue while its plan retains the device.
    return reader_io::create<"vk_get_device_queue"_ss, TEnvironment>(std::move(get_device_queue));
}
}  // namespace vk_get_device_queue
}  // namespace vulkandemo::vulkan
