#include "AuroraService.h"
#include "../Net/Http.h"
#include "../Utils/Json.h"
#include <string>

namespace Aurora {

static const Json::Value *firstArray(const Json::Value *v) {
  if (!v) return nullptr;
  if (v->is_array()) return v;
  if (v->is_object()) {
    for (auto it = v->begin(); it != v->end(); ++it) {
      if (const Json::Value *r = firstArray(&*it)) return r;
    }
  }
  return nullptr;
}

std::optional<QueryResult> queryStats(const std::string &type,
                                      const std::string &value, int range,
                                      int maxResults,
                                      const std::string &apiKey) {
  if (apiKey.empty() || value.empty() || type.empty())
    return std::nullopt;

  std::string endpoint = (type == "beds") ? "beds" : "finals";
  std::string url = "https://bordic.xyz/api/v2/resources/lookup/" + endpoint +
                    "?key=" + apiKey + "&value=" + value +
                    "&range=" + std::to_string(range) +
                    "&max=" + std::to_string(maxResults);

  std::string body;
  bool ok = Http::get(url, body);
  if (!ok || body.empty())
    return std::nullopt;

  const auto doc = Json::parse(body);
  const Json::Value *root = Json::root(doc);
  if (!root)
    return std::nullopt;

  QueryResult result;
  result.success = false;
  if (root->is_array()) {
    result.success = true;  // a bare array of matches
  } else {
    Json::findBool(root, "success", result.success);
    if (!result.success)
      return std::nullopt;
  }

  const Json::Value *arr = firstArray(root);
  if (!arr)
    return result;

  for (const Json::Value &obj : *arr) {
    if (!obj.is_object())
      continue;
    PlayerMatch match;
    match.distance = -1;
    Json::getString(&obj, "name", match.name);
    Json::getInt(&obj, "distance", match.distance);
    if (match.distance == -1)
      Json::getInt(&obj, "diff", match.distance);

    if (!match.name.empty()) {
      result.data.push_back(match);
    }
  }

  return result;
}

std::optional<PingResult> queryPingHistory(const std::string &uuid,
                                           const std::string &apiKey) {
  if (apiKey.empty() || uuid.empty())
    return std::nullopt;

  std::string url = "https://bordic.xyz/api/v2/resources/ping?key=" + apiKey +
                    "&uuid=" + uuid;
  std::string body;
  bool ok = Http::get(url, body);
  if (!ok || body.empty())
    return std::nullopt;

  const auto doc = Json::parse(body);
  const Json::Value *root = Json::root(doc);

  PingResult result;
  result.success = false;
  Json::findBool(root, "success", result.success);
  if (!result.success)
    return std::nullopt;

  const Json::Value *arr = firstArray(root);
  if (!arr)
    return result;

  for (const Json::Value &obj : *arr) {
    if (!obj.is_object())
      continue;
    PingEntry entry;
    entry.min = -1;
    entry.avg = -1;
    entry.max = -1;
    entry.timestamp = 0;
    Json::getInt(&obj, "min", entry.min);
    Json::getInt(&obj, "avg", entry.avg);
    Json::getInt(&obj, "max", entry.max);
    Json::getInt64(&obj, "timestamp", entry.timestamp);

    if (entry.avg != -1) {
      result.data.push_back(entry);
    }
  }

  return result;
}

} // namespace Aurora
