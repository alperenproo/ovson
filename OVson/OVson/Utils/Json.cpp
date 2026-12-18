#include "Json.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace Json {

std::optional<Value> parse(std::string_view text) {
  Value v = Value::parse(text.begin(), text.end(), nullptr, /*allow_exceptions=*/false);
  if (v.is_discarded()) return std::nullopt;
  return v;
}

const Value *member(const Value *obj, std::string_view key) {
  if (!obj || !obj->is_object()) return nullptr;
  for (auto it = obj->begin(); it != obj->end(); ++it) {
    if (it.key() == key) return &*it;
  }
  return nullptr;
}

const Value *find(const Value *v, std::string_view key) {
  if (!v) return nullptr;
  if (v->is_object()) {
    for (auto it = v->begin(); it != v->end(); ++it) {
      if (it.key() == key) return &*it;
      if (const Value *r = find(&*it, key)) return r;
    }
  } else if (v->is_array()) {
    for (const Value &e : *v) {
      if (const Value *r = find(&e, key)) return r;
    }
  }
  return nullptr;
}

bool asString(const Value *v, std::string &out) {
  if (!v || !v->is_string()) return false;
  out = v->get_ref<const std::string &>();
  return true;
}

bool asInt64(const Value *v, long long &out) {
  if (!v) return false;
  if (v->is_number_integer()) {
    out = v->is_number_unsigned()
              ? (long long)(std::min)(v->get<unsigned long long>(), (unsigned long long)LLONG_MAX)
              : v->get<long long>();
    return true;
  }
  if (v->is_number_float()) {
    const double d = v->get<double>();
    if (!std::isfinite(d)) return false;
    out = d >= 9.2e18 ? LLONG_MAX : d <= -9.2e18 ? LLONG_MIN : (long long)d;
    return true;
  }
  return false;
}

bool asInt(const Value *v, int &out) {
  long long l = 0;
  if (!asInt64(v, l)) return false;
  out = l > INT_MAX ? INT_MAX : l < INT_MIN ? INT_MIN : (int)l;
  return true;
}

bool asDouble(const Value *v, double &out) {
  if (!v) return false;
  if (v->is_number()) {
    out = v->get<double>();
    return true;
  }
  if (v->is_string()) {
    const std::string &s = v->get_ref<const std::string &>();
    char *end = nullptr;
    const double d = std::strtod(s.c_str(), &end);
    if (end == s.c_str()) return false;
    out = d;
    return true;
  }
  return false;
}

bool asBool(const Value *v, bool &out) {
  if (!v || !v->is_boolean()) return false;
  out = v->get<bool>();
  return true;
}

std::string escape(std::string_view s) {
  std::string out;
  out.reserve(s.size() + 8);
  for (char c : s) {
    switch (c) {
    case '"': out += "\\\""; break;
    case '\\': out += "\\\\"; break;
    case '\b': out += "\\b"; break;
    case '\f': out += "\\f"; break;
    case '\n': out += "\\n"; break;
    case '\r': out += "\\r"; break;
    case '\t': out += "\\t"; break;
    default:
      if ((unsigned char)c < 0x20) {
        char buf[8];
        std::snprintf(buf, sizeof(buf), "\\u%04x", (unsigned char)c);
        out += buf;
      } else {
        out += c;  // UTF-8 passes through
      }
    }
  }
  return out;
}

}  // namespace Json
