// Pocket Brain core: the PARA places of the notebook stored on the microSD card.
// SPDX-License-Identifier: MIT
#pragma once

#include <array>
#include <optional>
#include <string_view>

namespace pb {

// The top-level folders of a Pocket Brain card, following the PARA method
// (Projects, Areas, Resources, Archives) plus an Inbox for quick capture.
enum class Place { Inbox, Projects, Areas, Resources, Archives };

inline constexpr std::array<Place, 5> kAllPlaces = {Place::Inbox, Place::Projects, Place::Areas,
                                                    Place::Resources, Place::Archives};

// Folder name of a place at the root of the card, e.g. "Projects".
std::string_view folder_name(Place place) noexcept;

// The place whose folder name matches `folder` exactly (case-sensitive),
// or nothing when `folder` is not a PARA folder.
std::optional<Place> place_from_folder(std::string_view folder) noexcept;

}  // namespace pb
