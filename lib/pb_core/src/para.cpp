// SPDX-License-Identifier: MIT
#include "pb/para.hpp"

namespace pb {

std::string_view folder_name(Place place) noexcept {
  switch (place) {
    case Place::Inbox:
      return "Inbox";
    case Place::Projects:
      return "Projects";
    case Place::Areas:
      return "Areas";
    case Place::Resources:
      return "Resources";
    case Place::Archives:
      return "Archives";
  }
  return "Inbox";
}

std::optional<Place> place_from_folder(std::string_view folder) noexcept {
  for (Place place : kAllPlaces) {
    if (folder_name(place) == folder) {
      return place;
    }
  }
  return std::nullopt;
}

}  // namespace pb
