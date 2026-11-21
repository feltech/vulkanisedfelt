// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file vulkan/framebuffer.hpp
 *
 * Deferred creation of presentation framebuffers.
 */
#pragma once

#include <concepts>
#include <functional>
#include <utility>

#include <vulkan/vulkan_core.h>

#include <fnfelt/monad/reader_io.hpp>

#include "../backend/detail/api.hpp"
#include "./managed_handles_types.hpp"
#include "detail/framebuffer.hpp"

namespace vulkandemo::vulkan
{
/** Deferred creation of presentation framebuffers. */
namespace vk_create_framebuffer
{
/** Commands needed to create and release a framebuffer. */
template <class TEnvironment>
concept environment = backend::detail::api_environment<TEnvironment> &&
    requires(TEnvironment const & execution_environment,
             VkDevice device,
             VkFramebufferCreateInfo const * info,
             VkFramebuffer * framebuffer,
             VkFramebuffer handle)
{
    {execution_environment.api.get().vk_create_framebuffer(device, info, nullptr, framebuffer)}
        ->std::same_as<VkResult>;
    {execution_environment.api.get().vk_destroy_framebuffer(device, handle, nullptr)}
        ->std::same_as<void>;
};

/**
 * Plans creation of a framebuffer with one color attachment.
 *
 * The nonempty parents must share a device. The view must match the render pass's single
 * color attachment and support the nonzero extent with one layer. The extent must fit the
 * device's framebuffer limits. Keep the borrowed API
 * alive through cleanup, finish GPU work and synchronize host access before final release.
 *
 * @param device Retained logical device.
 * @param render_pass Compatible render pass.
 * @param image_view Retained color attachment.
 * @param extent Selected swapchain extent.
 * @return Reusable ReaderIO providing an owned framebuffer or the original Vulkan failure.
 */
template <environment TEnvironment>
[[nodiscard]] constexpr auto create_reader_io(
    device_ptr device, render_pass_ptr render_pass, image_view_ptr image_view, VkExtent2D extent)
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // Action providing framebuffer creation with retained native parents.
    auto create_framebuffer = std::bind_front(
        detail::reader_io_action<TEnvironment>,
        std::move(device),
        std::move(render_pass),
        std::move(image_view),
        extent);

    // ReaderIO providing an attachment-sized framebuffer with independently retained parents.
    return reader_io::create<"vk_create_framebuffer"_ss, TEnvironment>(
        std::move(create_framebuffer));
}
}  // namespace vk_create_framebuffer
}  // namespace vulkandemo::vulkan
