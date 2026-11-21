// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file vulkan/detail/presentation_instance_configuration.hpp
 *
 * Owned platform queries and result normalization for presentation instance configuration.
 */
#pragma once

#include <tuple>

#include <vulkan/vulkan_core.h>

#include <immer/array.hpp>

#include "../../sdl/errors.hpp"
#include "../errors.hpp"
#include "../extension_types.hpp"
#include "../renderer_errors.hpp"

namespace vulkandemo::vulkan::discover_presentation_instance_configuration
{
/** Internal presentation-instance extension discovery and sequencing steps. */
namespace detail
{
/** Successful platform requirements and globally available properties. */
using presentation_instance_query_values =
    std::tuple<immer::array<extension_name>, immer::array<VkExtensionProperties>>;

/**
 * Sequences extension queries with cancellation before errors and platform errors first.
 *
 * @param required_names Platform-query outcome.
 * @param available_extensions Global Vulkan-query outcome.
 * @return Successful values, any stop, or the first query failure.
 */
auto sequence_presentation_instance_query_results(
    sdl::sdl_result<immer::array<extension_name>> required_names,
    vulkan_result<immer::array<VkExtensionProperties>> available_extensions)
    -> renderer_result<presentation_instance_query_values>;
}  // namespace detail
}  // namespace vulkandemo::vulkan::discover_presentation_instance_configuration
