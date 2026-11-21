// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file vulkan/command_pool.hpp
 *
 * Deferred creation of command pools.
 */
#pragma once

#include <concepts>
#include <functional>
#include <utility>

#include <vulkan/vulkan_core.h>

#include <fnfelt/monad/reader_io.hpp>

#include "../backend/detail/api.hpp"
#include "./managed_handles_types.hpp"
#include "./queue_types.hpp"
#include "detail/command_pool.hpp"

namespace vulkandemo::vulkan
{
/** Deferred creation of command pools. */
namespace vk_create_command_pool
{
/** Commands needed to create and release a command pool. */
template <class TEnvironment>
concept environment = backend::detail::api_environment<TEnvironment> &&
    requires(TEnvironment const & execution_environment,
             VkDevice device,
             VkCommandPoolCreateInfo const * info,
             VkCommandPool * command_pool,
             VkCommandPool handle)
{
    {execution_environment.api.get().vk_create_command_pool(device, info, nullptr, command_pool)}
        ->std::same_as<VkResult>;
    {execution_environment.api.get().vk_destroy_command_pool(device, handle, nullptr)}
        ->std::same_as<void>;
};

/**
 * Plans creation of a command pool for one requested queue family.
 *
 * The nonempty device must have requested a queue in the selected family. The pool uses no
 * optional flags; individual command-buffer reset is not enabled. Keep the borrowed API alive
 * through cleanup, complete submitted work before final release, and externally synchronize
 * all host access to the pool, including allocation, recording, freeing and destruction.
 *
 * @tparam TEnvironment Execution capabilities needed to create and release a command pool.
 * @param device Retained logical device.
 * @param queue_family Queue family to which the pool's command buffers may be submitted.
 * @return Reusable ReaderIO providing an owned pool or the original Vulkan failure.
 */
template <environment TEnvironment>
[[nodiscard]] constexpr auto create_reader_io(device_ptr device, queue_family_index queue_family)
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // Action providing command-pool creation with the device retained.
    auto create_command_pool =
        std::bind_front(detail::reader_io_action<TEnvironment>, std::move(device), queue_family);

    // ReaderIO providing a command pool for the selected queue family.
    return reader_io::create<"vk_create_command_pool"_ss, TEnvironment>(
        std::move(create_command_pool));
}
}  // namespace vk_create_command_pool
}  // namespace vulkandemo::vulkan
