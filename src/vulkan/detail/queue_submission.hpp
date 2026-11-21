// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file vulkan/detail/queue_submission.hpp
 *
 * Native queue submission with retained command resources.
 */
#pragma once

#include <functional>
#include <type_traits>
#include <utility>

#include <vulkan/vulkan_core.h>

#include <fnfelt/monad/io.hpp>
#include <fnfelt/result.hpp>

#include "../clear_commands_types.hpp"
#include "../errors.hpp"
#include "../managed_handles_types.hpp"
#include "../queue_submission_types.hpp"

namespace vulkandemo::vulkan::vk_queue_submit
{
/** Internal actions for native queue submission. */
namespace detail
{
/**
 * Executes queue submission as an IO action retaining its resources.
 *
 * @tparam TApi Command implementation type.
 * @param api Borrowed command implementation.
 * @param device Retained logical device.
 * @param queue Graphics queue from the recording's pool family.
 * @param recording Executable one-time recording.
 * @param wait_semaphore Optional binary semaphore to wait for.
 * @param signal_semaphore Optional binary semaphore to signal.
 * @param completion_fence Unsignaled fence for the accepted work.
 * @return Accepted submission keepalives or the original Vulkan failure.
 */
template <class TApi>
auto io_action(
    std::reference_wrapper<TApi> api,
    device_ptr device,
    VkQueue queue,
    RecordedClearCommands recording,
    semaphore_ptr wait_semaphore,
    semaphore_ptr signal_semaphore,
    fence_ptr completion_fence) -> submitted_clear_commands_result
    pre(device != nullptr && queue != nullptr && recording.command_buffer != nullptr)
        pre(recording.framebuffer != nullptr && recording.render_pass != nullptr)
            pre(completion_fence != nullptr)
{
    namespace result = fnfelt::result;
    VkCommandBuffer command_buffer_handle = recording.command_buffer.get();
    VkSemaphore wait_handle = wait_semaphore.get();
    VkSemaphore signal_handle = signal_semaphore.get();
    VkPipelineStageFlags wait_stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSubmitInfo info{};
    info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    info.waitSemaphoreCount = wait_handle != VK_NULL_HANDLE ? 1 : 0;
    info.pWaitSemaphores = wait_handle != VK_NULL_HANDLE ? &wait_handle : nullptr;
    info.pWaitDstStageMask = wait_handle != VK_NULL_HANDLE ? &wait_stage : nullptr;
    info.commandBufferCount = 1;
    info.pCommandBuffers = &command_buffer_handle;
    info.signalSemaphoreCount = signal_handle != VK_NULL_HANDLE ? 1 : 0;
    info.pSignalSemaphores = signal_handle != VK_NULL_HANDLE ? &signal_handle : nullptr;
    VkResult status = api.get().vk_queue_submit(queue, 1, &info, completion_fence.get());
    if (status != VK_SUCCESS)
    {
        return result::error<submitted_clear_commands_result>(
            VulkanFailure{FallibleVulkanOperation::queue_submit, status});
    }
    return result::success<submitted_clear_commands_result>(SubmittedClearCommands{
        std::move(device),
        std::move(wait_semaphore),
        std::move(signal_semaphore),
        std::move(completion_fence),
        std::move(recording)});
}

/**
 * Provides queue submission from borrowed command capabilities.
 *
 * @tparam TEnvironment Execution capabilities type.
 * @param device Retained logical device.
 * @param queue Graphics queue from the recording's pool family.
 * @param recording Executable one-time recording.
 * @param wait_semaphore Optional binary semaphore to wait for.
 * @param signal_semaphore Optional binary semaphore to signal.
 * @param completion_fence Unsignaled completion fence.
 * @param execution_environment Borrowed command implementation.
 * @return Deferred native submission.
 */
template <class TEnvironment>
constexpr auto reader_io_action(
    device_ptr device,
    VkQueue queue,
    RecordedClearCommands recording,
    semaphore_ptr wait_semaphore,
    semaphore_ptr signal_semaphore,
    fence_ptr completion_fence,
    TEnvironment const & execution_environment)
{
    using fnfelt::literals::operator""_ss;
    using api_type = typename std::remove_cvref_t<decltype(execution_environment.api)>::type;
    namespace io = fnfelt::monad::io;

    // Callable providing one native submission with its command and synchronization owners.
    auto submit = std::bind_front(
        io_action<api_type>,
        execution_environment.api,
        std::move(device),
        queue,
        std::move(recording),
        std::move(wait_semaphore),
        std::move(signal_semaphore),
        std::move(completion_fence));

    // IO providing accepted work keepalives or the native submission failure.
    return io::create<"vk_queue_submit"_ss>(std::move(submit));
}
}  // namespace detail
}  // namespace vulkandemo::vulkan::vk_queue_submit
