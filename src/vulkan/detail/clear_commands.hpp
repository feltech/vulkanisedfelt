// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file vulkan/detail/clear_commands.hpp
 *
 * Clear-pass recording with retained render targets.
 */
#pragma once

#include <functional>
#include <type_traits>
#include <utility>

#include <vulkan/vulkan_core.h>

#include <fnfelt/monad/io.hpp>
#include <fnfelt/monad/reader_io.hpp>

#include "../clear_commands_types.hpp"
#include "../managed_handles_types.hpp"

namespace vulkandemo::vulkan::record_allocated_clear_commands
{
/** Internal actions and retention helpers for recording into an allocated primary buffer. */
namespace detail
{
/** Clear render-pass recording for an already recording primary command buffer. */
namespace record_clear_render_pass
{
/**
 * Records the clear pass into an already recording primary buffer.
 *
 * @tparam TApi Command implementation type.
 * @param api Borrowed command implementation.
 * @param framebuffer Retained compatible render target.
 * @param render_pass Retained clear-and-present render pass.
 * @param extent Nonzero render area fitting the framebuffer.
 * @param clear_color Floating-point color for the single color attachment.
 * @param command_buffer Recording primary buffer outside a render pass.
 * @return Buffer with its clear pass recorded.
 */
template <class TApi>
auto io_action(
    std::reference_wrapper<TApi> api,
    framebuffer_ptr framebuffer,
    render_pass_ptr render_pass,
    VkExtent2D extent,
    VkClearColorValue clear_color,
    command_buffer_ptr command_buffer) -> command_buffer_ptr
    pre(command_buffer != nullptr && framebuffer != nullptr && render_pass != nullptr)
        pre(extent.width > 0 && extent.height > 0)
{
    VkClearValue clear_value{};
    clear_value.color = clear_color;
    VkRenderPassBeginInfo info{};
    info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    info.renderPass = render_pass.get();
    info.framebuffer = framebuffer.get();
    info.renderArea.extent = extent;
    info.clearValueCount = 1;
    info.pClearValues = &clear_value;
    api.get().vk_cmd_begin_render_pass(command_buffer.get(), &info, VK_SUBPASS_CONTENTS_INLINE);
    // Attachment load/store and final layout transitions provide the clear without draw commands.
    api.get().vk_cmd_end_render_pass(command_buffer.get());
    return command_buffer;
}

/**
 * Provides clear-pass recording from borrowed execution capabilities.
 *
 * @tparam TEnvironment Execution capabilities type.
 * @param framebuffer Retained compatible render target.
 * @param render_pass Retained clear-and-present render pass.
 * @param extent Nonzero render area fitting the framebuffer.
 * @param clear_color Floating-point color for the attachment.
 * @param command_buffer Recording primary buffer.
 * @param execution_environment Borrowed command capabilities.
 * @return Deferred clear-pass recording.
 */
template <class TEnvironment>
constexpr auto reader_io_action(
    framebuffer_ptr framebuffer,
    render_pass_ptr render_pass,
    VkExtent2D extent,
    VkClearColorValue clear_color,
    command_buffer_ptr command_buffer,
    TEnvironment const & execution_environment)
{
    using fnfelt::literals::operator""_ss;
    using api_type = typename std::remove_cvref_t<decltype(execution_environment.api)>::type;
    namespace io = fnfelt::monad::io;

    // Callable providing a clear pass while retaining its buffer and render targets.
    auto record_pass = std::bind_front(
        io_action<api_type>,
        execution_environment.api,
        std::move(framebuffer),
        std::move(render_pass),
        extent,
        clear_color,
        std::move(command_buffer));

    // IO providing the primary buffer after recording its render pass.
    return io::create<"record_clear_render_pass"_ss>(std::move(record_pass));
}

/**
 * Provides clear-pass recording for a buffer in the recording state.
 *
 * @tparam TEnvironment Execution capabilities type.
 * @param framebuffer Retained compatible render target.
 * @param render_pass Retained clear-and-present render pass.
 * @param extent Nonzero render area fitting the framebuffer.
 * @param clear_color Floating-point color for the attachment.
 * @param command_buffer Recording primary buffer.
 * @return ReaderIO providing the buffer with its clear pass recorded.
 */
template <class TEnvironment>
constexpr auto create_reader_io(
    framebuffer_ptr framebuffer,
    render_pass_ptr render_pass,
    VkExtent2D extent,
    VkClearColorValue clear_color,
    command_buffer_ptr command_buffer)
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // Action providing clear-pass recording with all native parents retained.
    auto record_clear_pass = std::bind_front(
        reader_io_action<TEnvironment>,
        std::move(framebuffer),
        std::move(render_pass),
        extent,
        clear_color,
        std::move(command_buffer));

    // ReaderIO providing the primary buffer after its clear-pass commands.
    return reader_io::create<"record_clear_render_pass"_ss, TEnvironment>(
        std::move(record_clear_pass));
}
}  // namespace record_clear_render_pass

/**
 * Retains the resources referenced by an executable clear recording.
 *
 * @param render_pass Compatible recorded render pass.
 * @param framebuffer Recorded render target.
 * @param command_buffer Executable primary buffer.
 * @return Recording with its resource keepalives.
 */
auto make_recorded_clear_commands(
    render_pass_ptr render_pass, framebuffer_ptr framebuffer, command_buffer_ptr command_buffer)
    -> RecordedClearCommands;
}  // namespace detail
}  // namespace vulkandemo::vulkan::record_allocated_clear_commands
