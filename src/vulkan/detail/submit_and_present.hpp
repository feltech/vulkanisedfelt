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
#include <fnfelt/monad/state_io.hpp>
#include <fnfelt/result.hpp>
#include <immer/box.hpp>

#include "../clear_commands_types.hpp"
#include "../errors.hpp"
#include "../fence.hpp"
#include "../image_acquisition_types.hpp"
#include "../managed_handles_types.hpp"
#include "../presentation_device_types.hpp"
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
/** Unbounded fence wait enforcing the frame's terminal error policy. */
namespace wait_for_frame_release
{
/**
 * Executes a frame-release wait as an IO action.
 *
 * @tparam TApi Command implementation type.
 * @param api Borrowed command implementation.
 * @param device Retained logical device.
 * @param fence Retained completion fence.
 * @return Success or a device-loss error, both permitting resource release.
 */
template <class TApi>
auto io_action(std::reference_wrapper<TApi> api, device_ptr device, fence_ptr fence)
    -> vulkan_result<void> pre(device != nullptr && fence != nullptr)
{
    namespace result = fnfelt::result;
    VkResult status = vulkan::detail::await_release_status(api, device.get(), fence.get());
    if (status == VK_ERROR_DEVICE_LOST)
    {
        // Device loss prevents further GPU work on this device while permitting resource release.
        return result::error<vulkan_result<void>>(
            VulkanFailure{FallibleVulkanOperation::wait_for_fence, status});
    }
    return result::success<vulkan_result<void>>();
}

/**
 * Provides one completion wait with the frame's terminal policy.
 *
 * @tparam TApi Command implementation type.
 * @param api Borrowed command implementation.
 * @param device Retained logical device.
 * @param fence Fence associated with pending work.
 * @return IO establishing resource release or device loss.
 */
template <class TApi>
constexpr auto create_io(std::reference_wrapper<TApi> api, device_ptr device, fence_ptr fence)
{
    using fnfelt::literals::operator""_ss;
    namespace io = fnfelt::monad::io;
    // Callable providing native completion while retaining its resource owners.
    auto wait = std::bind_front(io_action<TApi>, api, std::move(device), std::move(fence));

    // IO permitting release only after completion or device loss has been established.
    return io::create<"wait_for_frame_release"_ss>(std::move(wait));
}
}  // namespace wait_for_frame_release

/** Original owners retained independently of native operation results. */
struct FrameExecution
{
    /** Presentation-capable device and its queue parents. */
    PresentationDevice context;
    /** Executable clear commands and their render targets. */
    RecordedClearCommands recording;
    /** Host-completed acquisition and its swapchain owner. */
    AcquiredSwapchainImage acquired_image;
    /** Unused binary rendering signal. */
    semaphore_ptr rendering_semaphore;
    /** Unsignaled completion fence for submitted commands. */
    fence_ptr submission_fence;
    /** Unsignaled release fence for presentation resources. */
    fence_ptr presentation_fence;
};

/** Native submission failure recovery within the frame's ownership scope. */
namespace handle_submission_failure
{
/**
 * Handles a native submission failure as an IO action.
 *
 * @tparam TApi Command implementation type.
 * @param api Borrowed command implementation.
 * @param device Device owning the submitted work.
 * @param fence Submission's completion fence.
 * @param failure Native submission failure.
 * @return The original failure after any required completion wait.
 */
template <class TApi>
auto io_action(
    std::reference_wrapper<TApi> api, device_ptr device, fence_ptr fence, VulkanFailure failure)
    -> submitted_clear_commands_result
{
    namespace result = fnfelt::result;
    if (failure.result == VK_ERROR_DEVICE_LOST)
    {
        // Device loss may leave the fence's work in flight; await release before unwinding.
        (void)vulkan::detail::await_release_status(api, device.get(), fence.get());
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
 * Provides submission failure handling within the frame's ownership scope.
 *
 * @tparam TApi Command implementation type.
 * @param api Borrowed command implementation.
 * @param device Device owning the submitted work.
 * @param fence Submission's completion fence.
 * @param failure Native submission failure.
 * @return IO preserving the original failure after any required completion wait.
 */
template <class TApi>
constexpr auto create_io(
    std::reference_wrapper<TApi> api, device_ptr device, fence_ptr fence, VulkanFailure failure)
{
    using fnfelt::literals::operator""_ss;
    namespace io = fnfelt::monad::io;

    // Callable providing the original submission failure after any required completion wait.
    auto handle_failure =
        std::bind_front(io_action<TApi>, api, std::move(device), std::move(fence), failure);

    // IO providing the submission failure only after its pending work permits release.
    return io::create<"handle_submission_failure"_ss>(std::move(handle_failure));
}
}  // namespace handle_submission_failure

/** Native presentation failure recovery within the frame's ownership scope. */
namespace handle_presentation_failure
{
/**
 * Handles a native presentation failure as an IO action.
 *
 * @tparam TApi Command implementation type.
 * @param api Borrowed command implementation.
 * @param device Device owning the presentation work.
 * @param fence Presentation's release fence.
 * @param failure Native presentation failure.
 * @return The original failure after any required completion wait.
 */
template <class TApi>
auto io_action(
    std::reference_wrapper<TApi> api, device_ptr device, fence_ptr fence, VulkanFailure failure)
    -> queued_presentation_result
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
    (void)vulkan::detail::await_release_status(api, device.get(), fence.get());
    return result::error<queued_presentation_result>(failure);
}

/**
 * Provides presentation failure handling within the frame's ownership scope.
 *
 * @tparam TApi Command implementation type.
 * @param api Borrowed command implementation.
 * @param device Device owning the presentation work.
 * @param fence Presentation's release fence.
 * @param failure Native presentation failure.
 * @return IO preserving the original failure after any required completion wait.
 */
template <class TApi>
constexpr auto create_io(
    std::reference_wrapper<TApi> api, device_ptr device, fence_ptr fence, VulkanFailure failure)
{
    using fnfelt::literals::operator""_ss;
    namespace io = fnfelt::monad::io;

    // Callable providing the original presentation failure after any required completion wait.
    auto handle_failure =
        std::bind_front(io_action<TApi>, api, std::move(device), std::move(fence), failure);

    // IO providing the presentation failure only after its pending work permits release.
    return io::create<"handle_presentation_failure"_ss>(std::move(handle_failure));
}
}  // namespace handle_presentation_failure

/** Completion wait for accepted clear-command submission work. */
namespace complete_submission
{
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
    // The enclosing StateIO retains every frame resource throughout this wait.
    return wait_for_frame_release::create_io(
        api, std::move(submission.device), std::move(submission.completion_fence));
}
}  // namespace complete_submission

/** Release wait and summary assembly for a queued presentation request. */
namespace complete_presentation
{
/**
 * Provides a completed presentation after its release wait.
 *
 * @tparam TApi Command implementation type.
 * @param api Borrowed command implementation.
 * @param image_index Acquired swapchain image index.
 * @param is_acquisition_suboptimal Whether acquisition requested future recreation.
 * @param presentation Accepted presentation request.
 * @return IO providing a completed frame or device loss.
 */
template <class TApi>
constexpr auto create_io(
    std::reference_wrapper<TApi> api,
    swapchain_image_index image_index,
    bool is_acquisition_suboptimal,
    QueuedPresentation presentation)
{
    using fnfelt::literals::operator""_ss;
    namespace io = fnfelt::monad::io;
    // IO establishing release of presentation resources before the summary can be returned.
    auto completion = wait_for_frame_release::create_io(
        api, std::move(presentation.device), std::move(presentation.presentation_fence));

    // Summary data survives the wait; resource ownership belongs to the enclosing StateIO.
    CompletedPresentation summary{
        image_index, is_acquisition_suboptimal || presentation.is_suboptimal};
    auto summarize = [summary] { return summary; };
    return io::transform<"completed_presentation"_ss>(std::move(completion), std::move(summarize));
}
}  // namespace complete_presentation

/** Submission and completion wait within the frame's ownership scope. */
namespace submit_frame
{
/**
 * Provides submission and its required completion before presentation may begin.
 *
 * @tparam TApi Command implementation type.
 * @param api Borrowed command implementation.
 * @param frame Original frame owners.
 * @return IO providing submission completion or a failure permitting resource release.
 */
template <class TApi>
constexpr auto create_io(std::reference_wrapper<TApi> api, FrameExecution const & frame)
{
    using fnfelt::literals::operator""_ss;
    namespace io = fnfelt::monad::io;
    // IO providing native submission owners, independently of later wait failures.
    auto submission = vk_queue_submit::create_io(
        api,
        frame.context.device,
        frame.context.graphics_queue,
        frame.recording,
        {},
        frame.rendering_semaphore,
        frame.submission_fence);

    // Recovery applies only to native submission errors inside the frame's ownership scope.
    auto handle_failure = std::bind_front(
        handle_submission_failure::create_io<TApi>,
        api,
        frame.context.device,
        frame.submission_fence);
    auto submission_with_failure_handling = io::or_else<"handle_failed_submission"_ss>(
        std::move(submission), std::move(handle_failure));

    // Continuation waits only after a successful submission; its errors bypass native recovery.
    auto complete_submitted = std::bind_front(complete_submission::create_io<TApi>, api);
    return io::and_then<"complete_submitted_frame"_ss>(
        std::move(submission_with_failure_handling), std::move(complete_submitted));
}
}  // namespace submit_frame

/** Presentation and release wait within the frame's ownership scope. */
namespace present_frame
{
/**
 * Provides presentation and its required release after completed rendering.
 *
 * @tparam TApi Command implementation type.
 * @param api Borrowed command implementation.
 * @param frame Original frame owners.
 * @return IO providing completed presentation or a failure permitting resource release.
 */
template <class TApi>
constexpr auto create_io(std::reference_wrapper<TApi> api, FrameExecution const & frame)
{
    using fnfelt::literals::operator""_ss;
    namespace io = fnfelt::monad::io;
    // IO providing the native presentation outcome after rendering has completed.
    auto presentation = vk_queue_present_khr::create_io(
        api,
        frame.context.device,
        frame.context.present_queue,
        frame.acquired_image,
        frame.rendering_semaphore,
        frame.presentation_fence);

    // Recovery applies only to native presentation errors, including enqueued rejections.
    auto handle_failure = std::bind_front(
        handle_presentation_failure::create_io<TApi>,
        api,
        frame.context.device,
        frame.presentation_fence);
    auto presentation_with_failure_handling = io::or_else<"handle_failed_presentation"_ss>(
        std::move(presentation), std::move(handle_failure));

    // Continuation waits after successful presentation, independently of native-error recovery.
    auto complete_presented = std::bind_front(
        complete_presentation::create_io<TApi>,
        api,
        frame.acquired_image.image_index,
        frame.acquired_image.is_suboptimal);
    return io::and_then<"complete_presented_frame"_ss>(
        std::move(presentation_with_failure_handling), std::move(complete_presented));
}
}  // namespace present_frame

/**
 * Provides bounded queue execution from a borrowed command implementation.
 *
 * @tparam TApi Command implementation type.
 * @param api Borrowed command implementation.
 * @param context Retained presentation device.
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
    PresentationDevice context,
    RecordedClearCommands recording,
    AcquiredSwapchainImage acquired_image,
    semaphore_ptr rendering_semaphore,
    fence_ptr submission_fence,
    fence_ptr presentation_fence)
{
    using fnfelt::literals::operator""_ss;
    namespace io = fnfelt::monad::io;
    namespace state_io = fnfelt::monad::state_io;
    using frame_state = immer::box<FrameExecution>;
    // GCC does not support preconditions on this deduced-return factory.
    contract_assert(rendering_semaphore != nullptr);
    contract_assert(submission_fence != nullptr && presentation_fence != nullptr);
    contract_assert(submission_fence != presentation_fence);
    frame_state state{FrameExecution{
        std::move(context),
        std::move(recording),
        std::move(acquired_image),
        std::move(rendering_semaphore),
        std::move(submission_fence),
        std::move(presentation_fence)}};

    // IO providing submission completion before presentation can begin.
    auto submission = submit_frame::create_io(api, state.get());

    // The borrowed frame belongs to the boxed StateIO scope throughout this continuation.
    auto present = std::bind_front(present_frame::create_io<TApi>, api, std::cref(state.get()));
    auto execution =
        io::and_then<"submit_and_present"_ss>(std::move(submission), std::move(present));

    // StateIO retains the complete frame on success, error and stopped outcomes.
    auto scoped = state_io::lift<"frame_ownership_scope"_ss, frame_state>(std::move(execution));
    auto bound = std::move(scoped).build(std::move(state)).io();

    // Leaving the inner scope forwards its whole Result and discards the retained state.
    return io::transform<"leave_frame_ownership_scope"_ss>(
        std::move(bound),
        [](auto outcome_and_state) { return std::move(outcome_and_state.first); });
}

/**
 * Provides bounded queue execution from borrowed capabilities.
 *
 * @tparam TEnvironment Execution environment supplying command capabilities.
 * @param context Retained presentation device.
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
    PresentationDevice context,
    RecordedClearCommands recording,
    AcquiredSwapchainImage acquired_image,
    semaphore_ptr rendering_semaphore,
    fence_ptr submission_fence,
    fence_ptr presentation_fence,
    TEnvironment const & execution_environment)
{
    return create_frame_io(
        execution_environment.api,
        std::move(context),
        std::move(recording),
        std::move(acquired_image),
        std::move(rendering_semaphore),
        std::move(submission_fence),
        std::move(presentation_fence));
}
}  // namespace detail
}  // namespace vulkandemo::vulkan::submit_and_present
