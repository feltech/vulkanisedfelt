// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file vulkan/render_pass.hpp
 *
 * Deferred creation of clear-and-present render passes.
 */
#pragma once

#include <concepts>
#include <functional>
#include <utility>

#include <vulkan/vulkan_core.h>

#include <fnfelt/monad/reader_io.hpp>

#include "../backend/detail/api.hpp"
#include "./managed_handles_types.hpp"
#include "detail/render_pass.hpp"

namespace vulkandemo::vulkan
{
/** Deferred creation of clear-and-present render passes. */
namespace vk_create_render_pass
{
/** Commands needed to create and release a render pass. */
template <class TEnvironment>
concept environment = backend::detail::api_environment<TEnvironment> &&
    requires(TEnvironment const & execution_environment,
             VkDevice device,
             VkRenderPassCreateInfo const * info,
             VkRenderPass * render_pass,
             VkRenderPass handle)
{
    {execution_environment.api.get().vk_create_render_pass(device, info, nullptr, render_pass)}
        ->std::same_as<VkResult>;
    {execution_environment.api.get().vk_destroy_render_pass(device, handle, nullptr)}
        ->std::same_as<void>;
};

/**
 * Plans a render pass that clears and stores one presentation attachment.
 *
 * The selected swapchain format must support a single-sample color attachment. Keep the
 * borrowed API alive through cleanup, finish submitted commands using the render pass,
 * and synchronize host access before releasing its final owner.
 *
 * @param device Retained logical device.
 * @param format Selected swapchain image format.
 * @return Reusable ReaderIO providing an owned render pass or the original Vulkan failure.
 */
template <environment TEnvironment>
[[nodiscard]] constexpr auto create_reader_io(device_ptr device, VkFormat format)
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // Action providing render pass creation with its device retained.
    auto create_render_pass =
        std::bind_front(detail::reader_io_action<TEnvironment>, std::move(device), format);

    // ReaderIO providing one clear-and-present render pass.
    return reader_io::create<"vk_create_render_pass"_ss, TEnvironment>(
        std::move(create_render_pass));
}
}  // namespace vk_create_render_pass
}  // namespace vulkandemo::vulkan
