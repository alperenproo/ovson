#include "TeamColors.h"

#include "StatsTracker.internal.h"  // isRealBedwarsTeam

#include <cctype>

namespace OVson {

static bool equalsIgnoreCase(const std::string &a, const std::string &b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); ++i) {
    if (std::tolower((unsigned char)a[i]) != std::tolower((unsigned char)b[i])) return false;
  }
  return true;
}

std::string TeamColors::get(const std::string &name) const {
  std::lock_guard<std::mutex> lock(m_mutex);
  auto it = m_teams.find(name);
  return it == m_teams.end() ? std::string() : it->second;
}

std::string TeamColors::getIgnoreCase(const std::string &name) const {
  std::lock_guard<std::mutex> lock(m_mutex);
  auto it = m_teams.find(name);
  if (it != m_teams.end() && !it->second.empty()) return it->second;
  for (const auto &entry : m_teams) {
    if (!entry.second.empty() && equalsIgnoreCase(entry.first, name)) return entry.second;
  }
  return std::string();
}

bool TeamColors::contains(const std::string &name) const {
  std::lock_guard<std::mutex> lock(m_mutex);
  return m_teams.count(name) != 0;
}

bool TeamColors::setSticky(const std::string &name, const std::string &team, bool fromHelmet) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (fromHelmet) {
    m_authoritative.insert(name);
  } else if (m_authoritative.count(name)) {
    return false;
  }
  auto it = m_teams.find(name);
  if (!fromHelmet && it != m_teams.end() && isRealBedwarsTeam(it->second) &&
      (team == "Gray" || team == "Grey")) {
    return false;
  }
  m_teams[name] = team;
  return true;
}

void TeamColors::assign(const std::string &name, const std::string &team) {
  std::lock_guard<std::mutex> lock(m_mutex);
  m_teams[name] = team;
  m_authoritative.insert(name);
}

bool TeamColors::isAuthoritative(const std::string &name) const {
  std::lock_guard<std::mutex> lock(m_mutex);
  return m_authoritative.count(name) != 0;
}

std::vector<std::pair<std::string, std::string>> TeamColors::snapshot() const {
  std::lock_guard<std::mutex> lock(m_mutex);
  return {m_teams.begin(), m_teams.end()};
}

std::size_t TeamColors::size() const {
  std::lock_guard<std::mutex> lock(m_mutex);
  return m_teams.size();
}

std::size_t TeamColors::authoritativeCount() const {
  std::lock_guard<std::mutex> lock(m_mutex);
  return m_authoritative.size();
}

void TeamColors::clear() {
  std::lock_guard<std::mutex> lock(m_mutex);
  m_teams.clear();
  m_authoritative.clear();
}

void TeamColors::clearTeams() {
  std::lock_guard<std::mutex> lock(m_mutex);
  m_teams.clear();
}

TeamColors &teamColors() {
  static TeamColors instance;
  return instance;
}

}  // namespace OVson
