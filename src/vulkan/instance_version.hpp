// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file vulkan/instance_version.hpp
 *
 * Deferred discovery of instance-level Vulkan support.
 */
#pragma once

#include <concepts>

#include <vulkan/vulkan_core.h>

#include <fnfelt/monad/reader_io.hpp>

#include "../backend/detail/api.hpp"
#include "detail/instance_version.hpp"

namespace vulkandemo::vulkan
{
/** Instance API version discovery with Vulkan 1.0 fallback. */
namespace vk_enumerate_instance_version
{
/** Commands needed to discover the instance API version. */
template <class TEnvironment>
concept environment = backend::detail::api_environment<TEnvironment> &&
    requires(TEnvironment const & execution_environment, VkInstance instance, char const * name)
{
    {execution_environment.api.get().vk_get_instance_proc_addr(instance, name)}
        ->std::same_as<PFN_vkVoidFunction>;
};

/**
 * Plans instance API version discovery with Vulkan 1.0 fallback.
 *
 * The borrowed API must outlive execution. The reported instance version does not establish
 * support on any particular physical device.
 *
 * @tparam TEnvironment Capabilities supplied when building the action.
 * @return Reusable ReaderIO producing an API version or Vulkan error.
 */
template <environment TEnvironment>
[[nodiscard]] constexpr auto create_reader_io()
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // ReaderIO providing instance API support or the original query failure.
    return reader_io::create<"vk_enumerate_instance_version"_ss, TEnvironment>(
        detail::reader_io_action<TEnvironment>);
}
}  // namespace vk_enumerate_instance_version
}  // namespace vulkandemo::vulkan
