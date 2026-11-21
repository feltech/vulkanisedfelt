// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file vulkan/detail/fence.hpp
 *
 * Creation of owned unsignaled fences.
 */
#pragma once

#include <functional>
#include <type_traits>
#include <utility>

#include <vulkan/vulkan_core.h>

#include <fnfelt/monad/io.hpp>
#include <fnfelt/result.hpp>

#include "../errors.hpp"
#include "../fence_types.hpp"
#include "../managed_handles.hpp"
#include "../managed_handles_types.hpp"
#include "../synchronization_types.hpp"

namespace vulkandemo::vulkan::vk_wait_for_fence
{
/** Internal actions for host fence waits. */
namespace detail
{
/**
 * Interprets a fence wait without treating timeout as a Vulkan failure.
 *
 * @param status Native fence-wait status.
 * @return Signaled, timed out, or the original Vulkan failure.
 */
constexpr auto fence_wait_outcome(VkResult status) -> vulkan_result<FenceWaitStatus>
{
    namespace result = fnfelt::result;
    using result_type = vulkan_result<FenceWaitStatus>;
    if (status == VK_SUCCESS)
    {
        return result::success<result_type>(FenceWaitStatus::signaled);
    }
    if (status == VK_TIMEOUT)
    {
        return result::success<result_type>(FenceWaitStatus::timed_out);
    }
    return result::error<result_type>(
        VulkanFailure{FallibleVulkanOperation::wait_for_fence, status});
}

/**
 * Executes a fence-wait IO action with retained owners.
 *
 * @tparam TApi Command implementation type.
 * @param api Borrowed command implementation.
 * @param device Retained logical device.
 * @param fence Retained fence.
 * @param timeout Maximum wait in nanoseconds.
 * @return Signaled, timed out, or the original Vulkan failure.
 */
template <class TApi>
auto io_action(
    std::reference_wrapper<TApi> api,
    device_ptr device,
    fence_ptr fence,
    timeout_nanoseconds timeout)
    -> vulkan_result<FenceWaitStatus> pre(device != nullptr && fence != nullptr)
{
    VkFence fence_handle = fence.get();
    VkResult status =
        api.get().vk_wait_for_fences(device.get(), 1, &fence_handle, VK_TRUE, value_of(timeout));
    return fence_wait_outcome(status);
}

/**
 * Provides a fence wait from borrowed execution capabilities.
 *
 * @tparam TEnvironment Execution capabilities type.
 * @param device Retained logical device.
 * @param fence Retained fence.
 * @param timeout Maximum wait in nanoseconds.
 * @param execution_environment Borrowed command capabilities.
 * @return Deferred fence wait.
 */
template <class TEnvironment>
constexpr auto reader_io_action(
    device_ptr device,
    fence_ptr fence,
    timeout_nanoseconds timeout,
    TEnvironment const & execution_environment)
{
    using fnfelt::literals::operator""_ss;
    using api_type = typename std::remove_cvref_t<decltype(execution_environment.api)>::type;
    namespace io = fnfelt::monad::io;

    // Callable providing one fence's completion status while retaining its parents.
    auto wait = std::bind_front(
        io_action<api_type>,
        execution_environment.api,
        std::move(device),
        std::move(fence),
        timeout);

    // IO providing completion, timeout or the original Vulkan failure.
    return io::create<"vk_wait_for_fence"_ss>(std::move(wait));
}
}  // namespace detail
}  // namespace vulkandemo::vulkan::vk_wait_for_fence

namespace vulkandemo::vulkan::vk_create_fence
{
/** Internal actions for unsignaled fence creation. */
namespace detail
{
/**
 * Executes fence creation as an IO action retaining its device.
 *
 * @tparam TApi Command implementation type.
 * @param api Borrowed command implementation.
 * @param device Retained logical device.
 * @return Owned fence or the original creation failure.
 */
template <class TApi>
auto io_action(std::reference_wrapper<TApi> api, device_ptr device)
    -> vulkan_result<fence_ptr> pre(device != nullptr)
{
    namespace result = fnfelt::result;
    using result_type = vulkan_result<fence_ptr>;
    VkFenceCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    VkFence handle = VK_NULL_HANDLE;
    VkResult status = api.get().vk_create_fence(device.get(), &info, nullptr, &handle);
    if (status != VK_SUCCESS)
    {
        return result::error<result_type>(
            VulkanFailure{FallibleVulkanOperation::create_fence, status});
    }
    return result::success<result_type>(make_fence_ptr(handle, std::move(device), api.get()));
}

/**
 * Provides fence creation from borrowed execution capabilities.
 *
 * @tparam TEnvironment Execution capabilities type.
 * @param device Retained logical device.
 * @param execution_environment Borrowed command capabilities.
 * @return Deferred fence creation.
 */
template <class TEnvironment>
constexpr auto reader_io_action(device_ptr device, TEnvironment const & execution_environment)
{
    using fnfelt::literals::operator""_ss;
    using api_type = typename std::remove_cvref_t<decltype(execution_environment.api)>::type;
    namespace io = fnfelt::monad::io;

    // Callable providing an owned unsignaled fence with its device retained.
    auto create_fence_with_device =
        std::bind_front(io_action<api_type>, execution_environment.api, std::move(device));

    // IO providing fence ownership or the original Vulkan failure.
    return io::create<"vk_create_fence"_ss>(std::move(create_fence_with_device));
}
}  // namespace detail
}  // namespace vulkandemo::vulkan::vk_create_fence
