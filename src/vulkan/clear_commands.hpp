// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file vulkan/clear_commands.hpp
 *
 * Deferred one-time clear-pass command recording.
 */
#pragma once

#include <concepts>
#include <functional>
#include <utility>

#include <vulkan/vulkan_core.h>

#include <fnfelt/monad/reader_io.hpp>

#include "./command_buffer.hpp"
#include "./managed_handles_types.hpp"
#include "detail/clear_commands.hpp"

namespace vulkandemo::vulkan
{
/** Clear-pass recording and resource retention for an allocated primary command buffer. */
namespace record_allocated_clear_commands
{
/** Capabilities needed to record clear commands into an allocated primary buffer. */
template <class TEnvironment>
concept environment = vk_begin_command_buffer::environment<TEnvironment> &&
    vk_end_command_buffer::environment<TEnvironment> &&
    requires(TEnvironment const & execution_environment,
             VkCommandBuffer buffer,
             VkRenderPassBeginInfo const * info)
{
    {execution_environment.api.get().vk_cmd_begin_render_pass(
         buffer, info, VK_SUBPASS_CONTENTS_INLINE)}
        ->std::same_as<void>;
    {execution_environment.api.get().vk_cmd_end_render_pass(buffer)}->std::same_as<void>;
};

/**
 * Plans clear commands into an already allocated primary buffer.
 *
 * @tparam TEnvironment Execution capabilities needed to record and finish a clear pass.
 * @param framebuffer Retained render target.
 * @param render_pass Retained compatible clear-and-present render pass.
 * @param extent Nonzero render area fitting the framebuffer.
 * @param clear_color Floating-point color for the color attachment.
 * @param command_buffer Retained initial-state primary buffer.
 * @return Reusable ReaderIO providing executable commands with retained render targets, or a
 * Vulkan failure.
 */
template <environment TEnvironment>
[[nodiscard]] constexpr auto create_reader_io(
    framebuffer_ptr framebuffer,
    render_pass_ptr render_pass,
    VkExtent2D extent,
    VkClearColorValue clear_color,
    command_buffer_ptr command_buffer)
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // ReaderIO providing the fresh buffer in one-time recording state.
    auto recording_buffer =
        vk_begin_command_buffer::create_reader_io<TEnvironment>(std::move(command_buffer));

    // Continuation providing the clear and final-layout transition commands for this target.
    auto record_pass = std::bind_front(
        detail::record_clear_render_pass::create_reader_io<TEnvironment>,
        framebuffer,
        render_pass,
        extent,
        clear_color);
    auto clear_pass = reader_io::and_then<"record_clear_pass"_ss>(
        std::move(recording_buffer), std::move(record_pass));

    // ReaderIO providing an executable buffer only when native recording completion succeeds.
    auto executable_buffer = reader_io::and_then<"end_clear_commands"_ss>(
        std::move(clear_pass), vk_end_command_buffer::create_reader_io<TEnvironment>);

    // Callable providing executable commands together with all recorded resource keepalives.
    auto retain_targets = std::bind_front(
        detail::make_recorded_clear_commands, std::move(render_pass), std::move(framebuffer));
    return reader_io::transform<"retain_clear_command_resources"_ss>(
        std::move(executable_buffer), std::move(retain_targets));
}
}  // namespace record_allocated_clear_commands

/** Deferred one-time clear-pass command recording. */
namespace record_clear_commands
{
/** Capabilities needed to allocate and record a primary clear pass. */
template <class TEnvironment>
concept environment = vk_allocate_command_buffer::environment<TEnvironment> &&
    record_allocated_clear_commands::environment<TEnvironment>;

/**
 * Plans a fresh executable primary buffer containing one color clear pass.
 *
 * The pool must belong to a graphics queue family requested on the device. The framebuffer
 * and clear-and-present render pass must belong to that device, have one single-sample color
 * attachment and cover the nonzero extent. Use floating-point clear values for its UNORM format.
 * Externally serialize host access to the pool and all its buffers, including final releases.
 * Retain the complete recording through all uses and GPU completion; aliases to its buffer alone
 * do not retain the recorded targets. Do not reset or re-record a relied-on recording.
 * Each execution allocates a fresh buffer. Recording neither acquires swapchain images nor
 * submits GPU work; acquisition and submission synchronization are separate requirements.
 *
 * @tparam TEnvironment Execution capabilities needed to allocate and record a primary clear pass.
 * @param device Retained logical device.
 * @param command_pool Retained pool for the graphics queue family.
 * @param framebuffer Retained render target.
 * @param render_pass Retained compatible clear-and-present render pass.
 * @param extent Render area from the selected framebuffer configuration.
 * @param clear_color Floating-point clear color.
 * @return Reusable ReaderIO providing a recording with its resources, or a Vulkan failure.
 */
template <environment TEnvironment>
[[nodiscard]] constexpr auto create_reader_io(
    device_ptr device,
    command_pool_ptr command_pool,
    framebuffer_ptr framebuffer,
    render_pass_ptr render_pass,
    VkExtent2D extent,
    VkClearColorValue clear_color)
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // ReaderIO providing a fresh primary buffer for every execution of this recording plan.
    auto allocated_buffer = vk_allocate_command_buffer::create_reader_io<TEnvironment>(
        std::move(device), std::move(command_pool));

    // Continuation providing clear-pass recording and resource retention for the allocated buffer.
    auto record_commands = std::bind_front(
        record_allocated_clear_commands::create_reader_io<TEnvironment>,
        std::move(framebuffer),
        std::move(render_pass),
        extent,
        clear_color);

    return reader_io::and_then<"record_clear_commands"_ss>(
        std::move(allocated_buffer), std::move(record_commands));
}
}  // namespace record_clear_commands
}  // namespace vulkandemo::vulkan
