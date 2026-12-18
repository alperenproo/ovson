#pragma once

#include "AbyssService.h"
#include "BordicService.h"
#include "Hypixel.h"
#include "PrismService.h"

#include <optional>
#include <string>

namespace KeylessStats {

struct Errors {
  AbyssService::LastError abyss = AbyssService::LastError::None;
  BordicService::LastError bordic = BordicService::LastError::None;
  PrismService::LastError prism = PrismService::LastError::None;

  bool allUnreachable() const;
  bool rateLimited() const;
};

std::optional<Hypixel::PlayerStats> get(const std::string &uuid, Errors *errors = nullptr);

}  // namespace KeylessStats
