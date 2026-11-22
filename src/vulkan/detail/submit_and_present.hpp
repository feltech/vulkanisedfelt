// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file vulkan/detail/submit_and_present.hpp
 *
 * Bounded queue execution and safe resource release.
 */
#pragma once

#include <concepts>
#include <cstdint>
#include <functional>
#include <limits>
#include <utility>

#include <vulkan/vulkan_core.h>

#include <fnfelt/monad/io.hpp>
#include <fnfelt/result.hpp>

#include "../clear_commands_types.hpp"
#include "../errors.hpp"
#include "../fence.hpp"
#include "../image_acquisition_types.hpp"
#include "../managed_handles_types.hpp"
#include "../queue_presentation.hpp"
#include "../queue_presentation_types.hpp"
#include "../queue_submission.hpp"
#include "../queue_submission_types.hpp"
#include "../submit_and_present_types.hpp"

namespace vulkandemo::vulkan::detail
{
/** Capabilities needed to await resource release or report a fatal completion failure. */
template <class TEnvironment>
concept frame_release_environment = vk_wait_for_fence::environment<TEnvironment> &&
    requires(TEnvironment const & execution_environment, VulkanFailure failure)
{
    {execution_environment.api.get().report_fatal_error(failure)}->std::same_as<void>;
};

/**
 * Waits until resources are safe to release or reports an unrecoverable failure.
 *
 * @tparam TApi Command implementation type.
 * @param api Borrowed command implementation.
 * @param device Device owning the pending operations.
 * @param fence Fence associated with those operations.
 * @return Native success or device loss permitting resource release.
 */
template <class TApi>
auto await_release_status(std::reference_wrapper<TApi> api, VkDevice device, VkFence fence)
    -> VkResult pre(device != VK_NULL_HANDLE && fence != VK_NULL_HANDLE)
{
    constexpr std::uint64_t indefinitely = std::numeric_limits<std::uint64_t>::max();
    VkResult status = api.get().vk_wait_for_fences(device, 1, &fence, VK_TRUE, indefinitely);
    if (status != VK_SUCCESS && status != VK_ERROR_DEVICE_LOST)
    {
        // Any status other than signaled or device loss leaves completion unproven and is fatal.
        api.get().report_fatal_error(
            VulkanFailure{FallibleVulkanOperation::wait_for_fence, status});
    }
    return status;
}
}  // namespace vulkandemo::vulkan::detail

namespace vulkandemo::vulkan::submit_and_present
{
/** Internal steps for bounded queue submission and presentation. */
namespace detail
{
/** Resources retained through native submission failure recovery. */
struct SubmissionResources
{
    /** Device owning the submitted resources and completion fence. */
    device_ptr device;
    /** Binary semaphore signaled by the submission. */
    semaphore_ptr rendering_semaphore;
    /** Completion fence associated with the submission. */
    fence_ptr submission_fence;
    // Release the command buffer before the synchronization objects and logical device.
    /** Recording retaining its framebuffer and render pass. */
    RecordedClearCommands recording;
};

/** Resources retained through native presentation failure recovery. */
struct PresentationResources
{
    /** Device owning the presented resources. */
    device_ptr device;
    /** Binary semaphore consumed by presentation. */
    semaphore_ptr rendering_semaphore;
    /** Presentation-resource release fence associated with the request. */
    fence_ptr presentation_fence;
    // Release the swapchain and acquisition owners before the synchronization objects and device.
    /** Acquired image and its swapchain owner. */
    AcquiredSwapchainImage acquired_image;
};

/** Native submission failure recovery retaining submitted resources. */
namespace handle_submission_failure
{
/**
 * Handles a native submission failure as an IO action.
 *
 * @tparam TApi Command implementation type.
 * @param api Borrowed command implementation.
 * @param resources Retained submission resources and fence.
 * @param failure Native submission failure.
 * @return The original failure after any required completion wait.
 */
template <class TApi>
auto io_action(
    std::reference_wrapper<TApi> api, SubmissionResources resources, VulkanFailure failure)
    -> submitted_clear_commands_result
    pre(resources.device != nullptr && resources.submission_fence != nullptr)
{
    namespace result = fnfelt::result;
    if (failure.result == VK_ERROR_DEVICE_LOST)
    {
        // Device loss may leave the fence's work in flight; await release before unwinding.
        (void)vulkan::detail::await_release_status(
            api, resources.device.get(), resources.submission_fence.get());
    }
    else if (
        failure.result != VK_ERROR_OUT_OF_HOST_MEMORY &&
        failure.result != VK_ERROR_OUT_OF_DEVICE_MEMORY)
    {
        // Non-allocation failures other than device loss cannot be safely recovered.
        api.get().report_fatal_error(failure);
    }
    return result::error<submitted_clear_commands_result>(failure);
}

/**
 * Provides submission failure handling while retaining submitted resources.
 *
 * @tparam TApi Command implementation type.
 * @param api Borrowed command implementation.
 * @param resources Retained submission resources and fence.
 * @param failure Native submission failure.
 * @return IO preserving the original failure after any required completion wait.
 */
template <class TApi>
constexpr auto create_io(
    std::reference_wrapper<TApi> api, SubmissionResources resources, VulkanFailure failure)
{
    using fnfelt::literals::operator""_ss;
    namespace io = fnfelt::monad::io;

    // Callable providing the original submission failure after any required completion wait.
    auto handle_failure = std::bind_front(io_action<TApi>, api, std::move(resources), failure);

    // IO providing the submission failure only after its pending work permits release.
    return io::create<"handle_submission_failure"_ss>(std::move(handle_failure));
}
}  // namespace handle_submission_failure

/** Native presentation failure recovery retaining presented resources. */
namespace handle_presentation_failure
{
/**
 * Handles a native presentation failure as an IO action.
 *
 * @tparam TApi Command implementation type.
 * @param api Borrowed command implementation.
 * @param resources Retained presentation resources and fence.
 * @param failure Native presentation failure.
 * @return The original failure after any required completion wait.
 */
template <class TApi>
auto io_action(
    std::reference_wrapper<TApi> api, PresentationResources resources, VulkanFailure failure)
    -> queued_presentation_result
    pre(resources.device != nullptr && resources.presentation_fence != nullptr)
{
    namespace result = fnfelt::result;
    if (failure.result == VK_ERROR_OUT_OF_HOST_MEMORY ||
        failure.result == VK_ERROR_OUT_OF_DEVICE_MEMORY)
    {
        // Allocation failure leaves the presentation fence unassociated.
        return result::error<queued_presentation_result>(failure);
    }
    if (failure.result != VK_ERROR_OUT_OF_DATE_KHR && failure.result != VK_ERROR_SURFACE_LOST_KHR &&
        failure.result != VK_ERROR_FULL_SCREEN_EXCLUSIVE_MODE_LOST_EXT &&
        failure.result != VK_ERROR_DEVICE_LOST)
    {
        // Unexpected presentation rejections violate assumptions and cannot be safely recovered.
        api.get().report_fatal_error(failure);
    }
    // Rejections may enqueue waits; device loss during the wait does not replace their error.
    (void)vulkan::detail::await_release_status(
        api, resources.device.get(), resources.presentation_fence.get());
    return result::error<queued_presentation_result>(failure);
}

/**
 * Provides presentation failure handling while retaining presented resources.
 *
 * @tparam TApi Command implementation type.
 * @param api Borrowed command implementation.
 * @param resources Retained presentation resources and fence.
 * @param failure Native presentation failure.
 * @return IO preserving the original failure after any required completion wait.
 */
template <class TApi>
constexpr auto create_io(
    std::reference_wrapper<TApi> api, PresentationResources resources, VulkanFailure failure)
{
    using fnfelt::literals::operator""_ss;
    namespace io = fnfelt::monad::io;

    // Callable providing the original presentation failure after any required completion wait.
    auto handle_failure = std::bind_front(io_action<TApi>, api, std::move(resources), failure);

    // IO providing the presentation failure only after its pending work permits release.
    return io::create<"handle_presentation_failure"_ss>(std::move(handle_failure));
}
}  // namespace handle_presentation_failure

/** Completion wait retaining accepted clear-command submission resources. */
namespace complete_submission
{
/**
 * Awaits submission completion while retaining submitted resources as an IO action.
 *
 * @tparam TApi Command implementation type.
 * @param api Borrowed command implementation.
 * @param submission Accepted submission and keepalives.
 * @return Success or device loss, both permitting release of @p submission.
 */
template <class TApi>
auto io_action(std::reference_wrapper<TApi> api, SubmittedClearCommands submission)
    -> vulkan_result<void> pre(
        submission.device != nullptr && submission.completion_fence != nullptr)
{
    namespace result = fnfelt::result;
    VkResult status = vulkan::detail::await_release_status(
        api, submission.device.get(), submission.completion_fence.get());
    if (status == VK_ERROR_DEVICE_LOST)
    {
        // Device loss prevents further GPU work on this device while permitting resource release.
        return result::error<vulkan_result<void>>(
            VulkanFailure{FallibleVulkanOperation::wait_for_fence, status});
    }
    return result::success<vulkan_result<void>>();
}

/**
 * Provides completion of accepted submission work.
 *
 * @tparam TApi Command implementation type.
 * @param api Borrowed command implementation.
 * @param submission Accepted submission.
 * @return IO permitting resource release on success or device loss.
 */
template <class TApi>
constexpr auto create_io(std::reference_wrapper<TApi> api, SubmittedClearCommands submission)
{
    using fnfelt::literals::operator""_ss;
    namespace io = fnfelt::monad::io;

    // Callable awaiting submission completion while retaining the recording and fence.
    auto complete = std::bind_front(io_action<TApi>, api, std::move(submission));

    // IO permitting release of submitted resources after completion or device loss.
    return io::create<"complete_submission"_ss>(std::move(complete));
}
}  // namespace complete_submission

/** Release wait retaining queued presentation resources and summarizing completion. */
namespace complete_presentation
{
/**
 * Awaits presentation release while retaining presentation resources as an IO action.
 *
 * @tparam TApi Command implementation type.
 * @param api Borrowed command implementation.
 * @param presentation Accepted presentation request and keepalives.
 * @return Completed presentation summary or device loss, both permitting release.
 */
template <class TApi>
auto io_action(std::reference_wrapper<TApi> api, QueuedPresentation presentation)
    -> completed_presentation_result
    pre(presentation.device != nullptr && presentation.presentation_fence != nullptr)
{
    namespace result = fnfelt::result;
    VkResult status = vulkan::detail::await_release_status(
        api, presentation.device.get(), presentation.presentation_fence.get());
    if (status == VK_ERROR_DEVICE_LOST)
    {
        // Device loss prevents further GPU work on this device while permitting resource release.
        return result::error<completed_presentation_result>(
            VulkanFailure{FallibleVulkanOperation::wait_for_fence, status});
    }
    return result::success<completed_presentation_result>(CompletedPresentation{
        presentation.acquired_image.image_index,
        presentation.acquired_image.is_suboptimal || presentation.is_suboptimal});
}

/**
 * Provides a completed presentation after its release wait.
 *
 * @tparam TApi Command implementation type.
 * @param api Borrowed command implementation.
 * @param presentation Accepted presentation request.
 * @return IO providing a completed frame or device loss.
 */
template <class TApi>
constexpr auto create_io(std::reference_wrapper<TApi> api, QueuedPresentation presentation)
{
    using fnfelt::literals::operator""_ss;
    namespace io = fnfelt::monad::io;

    // Callable awaiting presentation release while retaining the swapchain, semaphore and fence.
    auto complete = std::bind_front(io_action<TApi>, api, std::move(presentation));

    // IO providing a completed frame summary only after presentation resources permit release.
    return io::create<"complete_presentation"_ss>(std::move(complete));
}
}  // namespace complete_presentation

/** Submission and completion wait retaining submitted resources through release. */
namespace submit_frame
{
/**
 * Provides submission and its required completion before presentation may begin.
 *
 * @tparam TApi Command implementation type.
 * @param api Borrowed command implementation.
 * @param device Retained logical device.
 * @param graphics_queue Graphics queue compatible with @p recording.
 * @param recording Executable clear commands and their render targets.
 * @param rendering_semaphore Unused binary rendering semaphore.
 * @param submission_fence Unsignaled completion fence.
 * @return IO providing submission completion or a failure permitting resource release.
 */
template <class TApi>
constexpr auto create_io(
    std::reference_wrapper<TApi> api,
    device_ptr device,
    VkQueue graphics_queue,
    RecordedClearCommands recording,
    semaphore_ptr rendering_semaphore,
    fence_ptr submission_fence)
{
    using fnfelt::literals::operator""_ss;
    namespace io = fnfelt::monad::io;

    // Copy resource owners for failure recovery before moving them into native submission.
    SubmissionResources failure_resources{device, rendering_semaphore, submission_fence, recording};

    // IO providing native submission owners, independently of later wait failures.
    auto submission = vk_queue_submit::create_io(
        api,
        std::move(device),
        graphics_queue,
        std::move(recording),
        {},
        std::move(rendering_semaphore),
        std::move(submission_fence));

    // Recovery applies only to native submission errors while retaining submitted resources.
    auto handle_failure = std::bind_front(
        handle_submission_failure::create_io<TApi>, api, std::move(failure_resources));
    auto submission_with_failure_handling = io::or_else<"handle_failed_submission"_ss>(
        std::move(submission), std::move(handle_failure));

    // Continuation waits only after a successful submission; its errors bypass native recovery.
    auto complete_submitted = std::bind_front(complete_submission::create_io<TApi>, api);
    return io::and_then<"complete_submitted_frame"_ss>(
        std::move(submission_with_failure_handling), std::move(complete_submitted));
}
}  // namespace submit_frame

/** Presentation and release wait retaining presented resources through release. */
namespace present_frame
{
/**
 * Provides presentation and its required release after completed rendering.
 *
 * @tparam TApi Command implementation type.
 * @param api Borrowed command implementation.
 * @param device Retained logical device.
 * @param present_queue Presentation-capable queue for the acquired swapchain's surface.
 * @param acquired_image Completed image acquisition and its swapchain owner.
 * @param rendering_semaphore Rendering-completion binary semaphore.
 * @param presentation_fence Unsignaled presentation-release fence.
 * @return IO providing completed presentation or a failure permitting resource release.
 */
template <class TApi>
constexpr auto create_io(
    std::reference_wrapper<TApi> api,
    device_ptr device,
    VkQueue present_queue,
    AcquiredSwapchainImage acquired_image,
    semaphore_ptr rendering_semaphore,
    fence_ptr presentation_fence)
{
    using fnfelt::literals::operator""_ss;
    namespace io = fnfelt::monad::io;

    // Copy resource owners for failure recovery before moving them into native presentation.
    PresentationResources failure_resources{
        device, rendering_semaphore, presentation_fence, acquired_image};

    // IO providing the native presentation outcome after rendering has completed.
    auto presentation = vk_queue_present_khr::create_io(
        api,
        std::move(device),
        present_queue,
        std::move(acquired_image),
        std::move(rendering_semaphore),
        std::move(presentation_fence));

    // Recovery applies only to native presentation errors, including enqueued rejections.
    auto handle_failure = std::bind_front(
        handle_presentation_failure::create_io<TApi>, api, std::move(failure_resources));
    auto presentation_with_failure_handling = io::or_else<"handle_failed_presentation"_ss>(
        std::move(presentation), std::move(handle_failure));

    // Continuation waits after successful presentation, independently of native-error recovery.
    auto complete_presented = std::bind_front(complete_presentation::create_io<TApi>, api);
    return io::and_then<"complete_presented_frame"_ss>(
        std::move(presentation_with_failure_handling), std::move(complete_presented));
}
}  // namespace present_frame

/**
 * Provides bounded queue execution from a borrowed command implementation.
 *
 * @tparam TApi Command implementation type.
 * @param api Borrowed command implementation.
 * @param queues Retained logical device and queues.
 * @param recording Executable recording.
 * @param acquired_image Completed acquisition.
 * @param rendering_semaphore Unused rendering semaphore.
 * @param submission_fence Unused submission fence.
 * @param presentation_fence Unused presentation fence.
 * @return IO providing a completed frame or a failure permitting resource release.
 */
template <class TApi>
constexpr auto create_frame_io(
    std::reference_wrapper<TApi> api,
    PresentationQueues queues,
    RecordedClearCommands recording,
    AcquiredSwapchainImage acquired_image,
    semaphore_ptr rendering_semaphore,
    fence_ptr submission_fence,
    fence_ptr presentation_fence)
{
    using fnfelt::literals::operator""_ss;
    namespace io = fnfelt::monad::io;
    // GCC does not support preconditions on this deduced-return factory.
    contract_assert(queues.device != nullptr);
    contract_assert(queues.graphics_queue != nullptr && queues.present_queue != nullptr);
    contract_assert(rendering_semaphore != nullptr);
    contract_assert(submission_fence != nullptr && presentation_fence != nullptr);
    contract_assert(submission_fence != presentation_fence);

    // IO providing submission completion before presentation can begin.
    auto submission = submit_frame::create_io(
        api,
        queues.device,
        queues.graphics_queue,
        std::move(recording),
        rendering_semaphore,
        std::move(submission_fence));

    // Continuation owning presentation inputs on the enclosing composition while submission runs.
    auto present = std::bind_front(
        present_frame::create_io<TApi>,
        api,
        std::move(queues.device),
        queues.present_queue,
        std::move(acquired_image),
        std::move(rendering_semaphore),
        std::move(presentation_fence));
    return io::and_then<"submit_and_present"_ss>(std::move(submission), std::move(present));
}

/**
 * Provides bounded queue execution from borrowed capabilities.
 *
 * @tparam TEnvironment Execution environment supplying command capabilities.
 * @param queues Retained logical device and queues.
 * @param recording Executable recording.
 * @param acquired_image Completed acquisition.
 * @param rendering_semaphore Unused rendering semaphore.
 * @param submission_fence Unused submission fence.
 * @param presentation_fence Unused presentation fence.
 * @param execution_environment Borrowed command capabilities.
 * @return IO providing a completed frame or a failure permitting resource release.
 */
template <class TEnvironment>
constexpr auto reader_io_action(
    PresentationQueues queues,
    RecordedClearCommands recording,
    AcquiredSwapchainImage acquired_image,
    semaphore_ptr rendering_semaphore,
    fence_ptr submission_fence,
    fence_ptr presentation_fence,
    TEnvironment const & execution_environment)
{
    return create_frame_io(
        execution_environment.api,
        std::move(queues),
        std::move(recording),
        std::move(acquired_image),
        std::move(rendering_semaphore),
        std::move(submission_fence),
        std::move(presentation_fence));
}
}  // namespace detail
}  // namespace vulkandemo::vulkan::submit_and_present
