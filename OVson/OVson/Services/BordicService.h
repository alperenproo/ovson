#pragma once
#include "Hypixel.h"
#include <optional>
#include <string>

namespace BordicService {

enum class LastError { None, HttpFailure, NoPlayerData, RateLimited };

std::optional<Hypixel::PlayerStats> getPlayerStats(const std::string &uuid);
LastError lastError();

}  // namespace BordicService
