// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file vulkan/command_buffer.hpp
 *
 * Deferred allocation of primary command buffers.
 */
#pragma once

#include <concepts>
#include <cstdint>
#include <functional>
#include <utility>

#include <vulkan/vulkan_core.h>

#include <fnfelt/monad/io.hpp>
#include <fnfelt/monad/reader_io.hpp>

#include "../backend/detail/api.hpp"
#include "./managed_handles_types.hpp"
#include "detail/command_buffer.hpp"

namespace vulkandemo::vulkan
{
/** Deferred completion of primary command buffer recording. */
namespace vk_end_command_buffer
{
/** Commands needed to finish recording a command buffer. */
template <class TEnvironment>
concept environment = backend::detail::api_environment<TEnvironment> &&
    requires(TEnvironment const & execution_environment, VkCommandBuffer buffer)
{
    {execution_environment.api.get().vk_end_command_buffer(buffer)}->std::same_as<VkResult>;
};

/**
 * Plans completion of primary command buffer recording.
 *
 * Execute only while the nonempty buffer is recording outside a render pass. Externally
 * synchronize host access to its pool. A successful buffer is executable; native failure
 * makes it invalid. Keep recorded resource owners alive through all subsequent buffer uses.
 * This operation does not submit commands.
 *
 * @tparam TEnvironment Execution capabilities needed to finish recording a command buffer.
 * @param command_buffer Retained recording primary buffer.
 * @return ReaderIO providing the executable buffer or the original Vulkan failure.
 */
template <environment TEnvironment>
[[nodiscard]] constexpr auto create_reader_io(command_buffer_ptr command_buffer)
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // Action providing recording completion with the primary buffer retained.
    auto end_command_buffer =
        std::bind_front(detail::reader_io_action<TEnvironment>, std::move(command_buffer));

    // ReaderIO providing an executable buffer or a native failure.
    return reader_io::create<"vk_end_command_buffer"_ss, TEnvironment>(
        std::move(end_command_buffer));
}
}  // namespace vk_end_command_buffer

/** Deferred one-time recording start for initial-state primary command buffers. */
namespace vk_begin_command_buffer
{
/** Commands needed to begin recording a command buffer. */
template <class TEnvironment>
concept environment = backend::detail::api_environment<TEnvironment> &&
    requires(TEnvironment const & execution_environment,
             VkCommandBuffer buffer,
             VkCommandBufferBeginInfo const * info)
{
    {execution_environment.api.get().vk_begin_command_buffer(buffer, info)}->std::same_as<VkResult>;
};

/**
 * Plans one-time recording of an initial-state primary command buffer.
 *
 * Execute only while the nonempty buffer is in its initial state. Pools created without
 * individual-reset support require a fresh allocation or a pool reset before recording again.
 * Externally synchronize host access to the buffer and its pool throughout recording and cleanup.
 * This operation starts recording; it neither finishes nor submits commands.
 *
 * @tparam TEnvironment Execution capabilities needed to begin recording a command buffer.
 * @param command_buffer Retained initial-state primary buffer.
 * @return ReaderIO providing the recording buffer or the original Vulkan failure.
 */
template <environment TEnvironment>
[[nodiscard]] constexpr auto create_reader_io(command_buffer_ptr command_buffer)
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // Action providing recording start with the primary buffer retained.
    auto begin_command_buffer =
        std::bind_front(detail::reader_io_action<TEnvironment>, std::move(command_buffer));

    // ReaderIO providing a buffer in the recording state or a native failure.
    return reader_io::create<"vk_begin_command_buffer"_ss, TEnvironment>(
        std::move(begin_command_buffer));
}
}  // namespace vk_begin_command_buffer

/** Deferred allocation of primary command buffers. */
namespace vk_allocate_command_buffer
{
/** Commands needed to allocate and release a command buffer. */
template <class TEnvironment>
concept environment = backend::detail::api_environment<TEnvironment> &&
    requires(TEnvironment const & execution_environment,
             VkDevice device,
             VkCommandPool command_pool,
             VkCommandBufferAllocateInfo const * info,
             VkCommandBuffer * command_buffers,
             VkCommandBuffer const * handles,
             std::uint32_t count)
{
    {execution_environment.api.get().vk_allocate_command_buffers(device, info, command_buffers)}
        ->std::same_as<VkResult>;
    {execution_environment.api.get().vk_free_command_buffers(device, command_pool, count, handles)}
        ->std::same_as<void>;
};

/**
 * Provides primary-buffer allocation from a borrowed command implementation.
 *
 * @tparam TApi Command implementation type.
 * @param api Borrowed command implementation.
 * @param device Retained logical device.
 * @param command_pool Pool owning the allocation.
 * @return Deferred primary-buffer allocation.
 */
template <class TApi>
[[nodiscard]] constexpr auto create_io(
    std::reference_wrapper<TApi> api, device_ptr device, command_pool_ptr command_pool)
{
    using fnfelt::literals::operator""_ss;
    namespace io = fnfelt::monad::io;

    // Callable providing one primary buffer with its native parents retained.
    auto allocate_buffer =
        std::bind_front(detail::io_action<TApi>, api, std::move(device), std::move(command_pool));

    // IO providing buffer ownership or the original Vulkan failure.
    return io::create<"vk_allocate_command_buffer"_ss>(std::move(allocate_buffer));
}

/**
 * Plans allocation of one primary command buffer in its initial state.
 *
 * The nonempty pool must belong to the device. Keep the borrowed API alive through cleanup
 * and complete submitted work before final release. Externally synchronize all host access to
 * this pool and its buffers, including allocation, recording, freeing, reset and destruction.
 * Operations and final releases sharing a pool must not run concurrently.
 *
 * @tparam TEnvironment Execution capabilities needed to allocate and release a command buffer.
 * @param device Retained logical device.
 * @param command_pool Retained pool owning the buffer.
 * @return Reusable ReaderIO providing an owned primary buffer or the original Vulkan failure.
 */
template <environment TEnvironment>
[[nodiscard]] constexpr auto create_reader_io(device_ptr device, command_pool_ptr command_pool)
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // Action providing primary-buffer allocation with its pool and device retained.
    auto allocate_command_buffer = std::bind_front(
        detail::reader_io_action<TEnvironment>, std::move(device), std::move(command_pool));

    // ReaderIO providing a single initial-state primary command buffer.
    return reader_io::create<"vk_allocate_command_buffer"_ss, TEnvironment>(
        std::move(allocate_command_buffer));
}
}  // namespace vk_allocate_command_buffer
}  // namespace vulkandemo::vulkan
