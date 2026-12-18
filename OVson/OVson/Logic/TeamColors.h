#pragma once
#include <cstddef>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace OVson {

class TeamColors {
public:
  std::string get(const std::string &name) const;

  std::string getIgnoreCase(const std::string &name) const;

  bool contains(const std::string &name) const;

  bool setSticky(const std::string &name, const std::string &team, bool fromHelmet);

  void assign(const std::string &name, const std::string &team);

  bool isAuthoritative(const std::string &name) const;

  std::vector<std::pair<std::string, std::string>> snapshot() const;

  std::size_t size() const;
  std::size_t authoritativeCount() const;

  void clear();
  void clearTeams();

private:
  mutable std::mutex m_mutex;
  std::unordered_map<std::string, std::string> m_teams;
  std::unordered_set<std::string> m_authoritative;
};

TeamColors &teamColors();

}  // namespace OVson
