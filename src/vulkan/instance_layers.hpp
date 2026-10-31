// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file vulkan/instance_layers.hpp
 *
 * Deferred enumeration of global Vulkan instance layers.
 */
#pragma once

#include <concepts>
#include <cstdint>

#include <vulkan/vulkan_core.h>

#include <fnfelt/monad/reader_io.hpp>

#include "../backend/detail/api.hpp"
#include "detail/instance_layers.hpp"

namespace vulkandemo::vulkan
{
/** Deferred enumeration of global Vulkan instance layers. */
namespace vk_enumerate_instance_layer_properties
{
/** Commands needed to enumerate instance layers. */
template <class TEnvironment>
concept environment = backend::detail::api_environment<TEnvironment> &&
    requires(TEnvironment const & execution_environment,
             std::uint32_t * count,
             VkLayerProperties * properties)
{
    {execution_environment.api.get().vk_enumerate_instance_layer_properties(count, properties)}
        ->std::same_as<VkResult>;
};

/**
 * Plans global layer enumeration with at most three count/fill attempts.
 *
 * Incomplete queries and oversized reported counts retry; exhaustion returns VK_INCOMPLETE.
 * The API borrowed through the environment's api reference_wrapper must outlive execution.
 *
 * @tparam TEnvironment Capabilities supplied when building the action.
 * @return Reusable ReaderIO producing immutable properties or Vulkan error.
 */
template <environment TEnvironment>
[[nodiscard]] constexpr auto create_reader_io()
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // ReaderIO producing an owned instance layer snapshot or query failure.
    return reader_io::create<"vk_enumerate_instance_layer_properties"_ss, TEnvironment>(
        detail::reader_io_action<TEnvironment>);
}
}  // namespace vk_enumerate_instance_layer_properties
}  // namespace vulkandemo::vulkan
