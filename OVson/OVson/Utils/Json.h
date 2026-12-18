#pragma once
#pragma push_macro("min")
#pragma push_macro("max")
#undef min
#undef max
#include "../ThirdParty/nlohmann/json.hpp"
#pragma pop_macro("max")
#pragma pop_macro("min")

#include <optional>
#include <string>
#include <string_view>

namespace Json {

using Value = nlohmann::ordered_json;

std::optional<Value> parse(std::string_view text);

inline const Value *root(const std::optional<Value> &doc) { return doc ? &*doc : nullptr; }

const Value *member(const Value *obj, std::string_view key);

const Value *find(const Value *v, std::string_view key);

inline const Value *object(const Value *v) { return v && v->is_object() ? v : nullptr; }
inline const Value *array(const Value *v) { return v && v->is_array() ? v : nullptr; }

bool asString(const Value *v, std::string &out);  // strings only
bool asInt(const Value *v, int &out);             // numbers (fractions truncated, clamped to int)
bool asInt64(const Value *v, long long &out);     // numbers
bool asDouble(const Value *v, double &out);       // numbers, or strings holding a number
bool asBool(const Value *v, bool &out);           // true / false

inline bool getString(const Value *obj, std::string_view key, std::string &out) { return asString(member(obj, key), out); }
inline bool getInt(const Value *obj, std::string_view key, int &out) { return asInt(member(obj, key), out); }
inline bool getInt64(const Value *obj, std::string_view key, long long &out) { return asInt64(member(obj, key), out); }
inline bool getDouble(const Value *obj, std::string_view key, double &out) { return asDouble(member(obj, key), out); }
inline bool getBool(const Value *obj, std::string_view key, bool &out) { return asBool(member(obj, key), out); }

inline bool findString(const Value *v, std::string_view key, std::string &out) { return asString(find(v, key), out); }
inline bool findInt(const Value *v, std::string_view key, int &out) { return asInt(find(v, key), out); }
inline bool findInt64(const Value *v, std::string_view key, long long &out) { return asInt64(find(v, key), out); }
inline bool findDouble(const Value *v, std::string_view key, double &out) { return asDouble(find(v, key), out); }
inline bool findBool(const Value *v, std::string_view key, bool &out) { return asBool(find(v, key), out); }

std::string escape(std::string_view s);

inline std::string quote(std::string_view s) { return "\"" + escape(s) + "\""; }

}  // namespace Json
