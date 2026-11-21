// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file vulkan/detail/command_buffer.hpp
 *
 * Allocation of owned primary command buffers.
 */
#pragma once

#include <functional>
#include <type_traits>
#include <utility>

#include <vulkan/vulkan_core.h>

#include <fnfelt/monad/io.hpp>
#include <fnfelt/result.hpp>

#include "../errors.hpp"
#include "../managed_handles.hpp"
#include "../managed_handles_types.hpp"

namespace vulkandemo::vulkan::vk_end_command_buffer
{
/** Internal actions for completing command-buffer recording. */
namespace detail
{
/**
 * Executes recording completion as an IO action.
 *
 * @tparam TApi Command implementation type.
 * @param api Borrowed command implementation.
 * @param command_buffer Recording primary buffer outside a render pass.
 * @return Executable buffer or the original Vulkan failure.
 */
template <class TApi>
auto io_action(std::reference_wrapper<TApi> api, command_buffer_ptr command_buffer)
    -> vulkan_result<command_buffer_ptr> pre(command_buffer != nullptr)
{
    namespace result = fnfelt::result;
    using result_type = vulkan_result<command_buffer_ptr>;
    VkResult status = api.get().vk_end_command_buffer(command_buffer.get());
    if (status != VK_SUCCESS)
    {
        // A failed native end leaves the buffer invalid rather than executable.
        return result::error<result_type>(
            VulkanFailure{FallibleVulkanOperation::end_command_buffer, status});
    }
    return result::success<result_type>(std::move(command_buffer));
}

/**
 * Provides recording completion from borrowed execution capabilities.
 *
 * @tparam TEnvironment Execution capabilities type.
 * @param command_buffer Recording primary buffer outside a render pass.
 * @param execution_environment Borrowed command capabilities.
 * @return Deferred recording completion.
 */
template <class TEnvironment>
constexpr auto reader_io_action(
    command_buffer_ptr command_buffer, TEnvironment const & execution_environment)
{
    using fnfelt::literals::operator""_ss;
    using api_type = typename std::remove_cvref_t<decltype(execution_environment.api)>::type;
    namespace io = fnfelt::monad::io;

    // Callable providing recording completion with the buffer and its parents retained.
    auto end_recording =
        std::bind_front(io_action<api_type>, execution_environment.api, std::move(command_buffer));

    // IO providing an executable buffer or the original Vulkan failure.
    return io::create<"vk_end_command_buffer"_ss>(std::move(end_recording));
}
}  // namespace detail
}  // namespace vulkandemo::vulkan::vk_end_command_buffer

namespace vulkandemo::vulkan::vk_begin_command_buffer
{
/** Internal actions for starting command-buffer recording. */
namespace detail
{
/**
 * Executes one-time recording start as an IO action.
 *
 * @tparam TApi Command implementation type.
 * @param api Borrowed command implementation.
 * @param command_buffer Initial-state primary buffer.
 * @return Recording buffer or the original Vulkan failure.
 */
template <class TApi>
auto io_action(std::reference_wrapper<TApi> api, command_buffer_ptr command_buffer)
    -> vulkan_result<command_buffer_ptr> pre(command_buffer != nullptr)
{
    namespace result = fnfelt::result;
    using result_type = vulkan_result<command_buffer_ptr>;
    VkCommandBufferBeginInfo info{};
    info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    VkResult status = api.get().vk_begin_command_buffer(command_buffer.get(), &info);
    if (status != VK_SUCCESS)
    {
        return result::error<result_type>(
            VulkanFailure{FallibleVulkanOperation::begin_command_buffer, status});
    }
    return result::success<result_type>(std::move(command_buffer));
}

/**
 * Provides recording start from borrowed execution capabilities.
 *
 * @tparam TEnvironment Execution capabilities type.
 * @param command_buffer Initial-state primary buffer.
 * @param execution_environment Borrowed command capabilities.
 * @return Deferred recording start.
 */
template <class TEnvironment>
constexpr auto reader_io_action(
    command_buffer_ptr command_buffer, TEnvironment const & execution_environment)
{
    using fnfelt::literals::operator""_ss;
    using api_type = typename std::remove_cvref_t<decltype(execution_environment.api)>::type;
    namespace io = fnfelt::monad::io;

    // Callable providing recording start with the buffer and its parents retained.
    auto begin_recording =
        std::bind_front(io_action<api_type>, execution_environment.api, std::move(command_buffer));

    // IO providing a recording buffer or the original Vulkan failure.
    return io::create<"vk_begin_command_buffer"_ss>(std::move(begin_recording));
}
}  // namespace detail
}  // namespace vulkandemo::vulkan::vk_begin_command_buffer

namespace vulkandemo::vulkan::vk_allocate_command_buffer
{
/** Internal actions for primary command-buffer allocation. */
namespace detail
{
/**
 * Executes primary-buffer allocation as an IO action.
 *
 * @tparam TApi Command implementation type.
 * @param api Borrowed command implementation.
 * @param device Retained logical device.
 * @param command_pool Pool owning the allocation.
 * @return Owned buffer or the original allocation failure.
 */
template <class TApi>
auto io_action(std::reference_wrapper<TApi> api, device_ptr device, command_pool_ptr command_pool)
    -> vulkan_result<command_buffer_ptr> pre(device != nullptr && command_pool != nullptr)
{
    namespace result = fnfelt::result;
    using result_type = vulkan_result<command_buffer_ptr>;
    VkCommandBufferAllocateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    info.commandPool = command_pool.get();
    info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    info.commandBufferCount = 1;
    VkCommandBuffer handle = VK_NULL_HANDLE;
    VkResult status = api.get().vk_allocate_command_buffers(device.get(), &info, &handle);
    if (status != VK_SUCCESS)
    {
        // Vulkan frees any allocations from this failed call; no owner is published.
        return result::error<result_type>(
            VulkanFailure{FallibleVulkanOperation::allocate_command_buffer, status});
    }
    return result::success<result_type>(
        make_command_buffer_ptr(handle, std::move(device), std::move(command_pool), api.get()));
}

/**
 * Provides primary-buffer allocation from borrowed execution capabilities.
 *
 * @tparam TEnvironment Execution capabilities type.
 * @param device Retained logical device.
 * @param command_pool Pool owning the allocation.
 * @param execution_environment Borrowed command capabilities.
 * @return Deferred primary-buffer allocation.
 */
template <class TEnvironment>
constexpr auto reader_io_action(
    device_ptr device, command_pool_ptr command_pool, TEnvironment const & execution_environment)
{
    using fnfelt::literals::operator""_ss;
    using api_type = typename std::remove_cvref_t<decltype(execution_environment.api)>::type;
    namespace io = fnfelt::monad::io;

    // Callable providing one primary buffer with its native parents retained.
    auto allocate_buffer = std::bind_front(
        io_action<api_type>, execution_environment.api, std::move(device), std::move(command_pool));

    // IO providing buffer ownership or the original Vulkan failure.
    return io::create<"vk_allocate_command_buffer"_ss>(std::move(allocate_buffer));
}
}  // namespace detail
}  // namespace vulkandemo::vulkan::vk_allocate_command_buffer
