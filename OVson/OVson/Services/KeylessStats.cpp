#include "KeylessStats.h"

#include "../Utils/Logger.h"

namespace KeylessStats {

bool Errors::allUnreachable() const {
  return abyss == AbyssService::LastError::HttpFailure &&
         bordic == BordicService::LastError::HttpFailure &&
         prism == PrismService::LastError::HttpFailure;
}

bool Errors::rateLimited() const {
  return abyss == AbyssService::LastError::RateLimited ||
         bordic == BordicService::LastError::RateLimited ||
         prism == PrismService::LastError::RateLimited;
}

std::optional<Hypixel::PlayerStats> get(const std::string &uuid, Errors *errors) {
  Errors e;
  const char *source = "Abyss";
  auto stats = AbyssService::getPlayerStats(uuid);
  if (!stats) {
    e.abyss = AbyssService::lastError();
    source = "Bordic";
    stats = BordicService::getPlayerStats(uuid);
  }
  if (!stats) {
    e.bordic = BordicService::lastError();
    source = "Prism";
    stats = PrismService::getPlayerStats(uuid);
  }
  if (!stats) e.prism = PrismService::lastError();

  Logger::info("Keyless stats uuid=%s -> %s (errors: abyss=%d bordic=%d prism=%d)", uuid.c_str(),
               stats ? source : "none", (int)e.abyss, (int)e.bordic, (int)e.prism);
  if (errors) *errors = e;
  return stats;
}

}  // namespace KeylessStats
