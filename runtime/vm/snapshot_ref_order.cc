// SELFHOST: see snapshot_ref_order.h.

#include "vm/snapshot_ref_order.h"

#include <algorithm>
#include <cstring>

namespace dart {
namespace snapshot_ref_order {

const char kHeader[] = "# selfhost snapshot ref order v1\n";

namespace {

int KindIndex(Kind kind) {
  switch (kind) {
    case Kind::kClass:
      return 0;
    case Kind::kFunction:
      return 1;
    case Kind::kField:
      return 2;
    case Kind::kCode:
      return 3;
  }
  return 0;
}

bool KindFromTag(char tag, Kind* kind) {
  switch (tag) {
    case 'C':
      *kind = Kind::kClass;
      return true;
    case 'F':
      *kind = Kind::kFunction;
      return true;
    case 'D':
      *kind = Kind::kField;
      return true;
    case 'X':
      *kind = Kind::kCode;
      return true;
  }
  return false;
}

std::string MapKey(Kind kind, const std::string& key) {
  std::string result(1, static_cast<char>(kind));
  result += key;
  return result;
}

// Returns false on a dangling or unknown escape.
bool Unescape(const std::string& in, std::string* out) {
  out->clear();
  for (size_t i = 0; i < in.size(); i++) {
    const char c = in[i];
    if (c != '\\') {
      out->push_back(c);
      continue;
    }
    if (++i >= in.size()) return false;
    switch (in[i]) {
      case '\\':
        out->push_back('\\');
        break;
      case 't':
        out->push_back('\t');
        break;
      case 'r':
        out->push_back('\r');
        break;
      case 'n':
        out->push_back('\n');
        break;
      default:
        return false;
    }
  }
  return true;
}

}  // namespace

std::string KeyDisambiguator::Make(Kind kind, const std::string& key) {
  const int n = ++counts_[MapKey(kind, key)];
  if (n == 1) return key;
  return key + "#" + std::to_string(n);
}

std::string EscapeKey(const std::string& key) {
  std::string out;
  out.reserve(key.size());
  for (const char c : key) {
    switch (c) {
      case '\\':
        out += "\\\\";
        break;
      case '\t':
        out += "\\t";
        break;
      case '\r':
        out += "\\r";
        break;
      case '\n':
        out += "\\n";
        break;
      default:
        out.push_back(c);
    }
  }
  return out;
}

std::string FormatOrder(const std::vector<Entry>& entries) {
  std::string out = kHeader;
  for (const Entry& entry : entries) {
    out.push_back(static_cast<char>(entry.kind));
    out.push_back('\t');
    out += EscapeKey(entry.key);
    out.push_back('\n');
  }
  return out;
}

bool BaseOrder::Parse(const char* text,
                      size_t length,
                      BaseOrder* out,
                      std::string* error) {
  *out = BaseOrder();
  const size_t header_length = strlen(kHeader);
  if (length < header_length || memcmp(text, kHeader, header_length) != 0) {
    *error = "not a ref order file (missing or unknown header)";
    return false;
  }
  BaseOrder result;
  size_t pos = header_length;
  size_t line_number = 1;
  while (pos < length) {
    line_number++;
    const char* start = text + pos;
    const char* newline =
        static_cast<const char*>(memchr(start, '\n', length - pos));
    const size_t line_length =
        (newline == nullptr) ? (length - pos) : (newline - start);
    pos += line_length + 1;
    if (line_length == 0) continue;  // Tolerate blank lines.
    Kind kind = Kind::kClass;
    if (line_length < 2 || start[1] != '\t' || !KindFromTag(start[0], &kind)) {
      *error = "malformed line " + std::to_string(line_number);
      return false;
    }
    std::string key;
    if (!Unescape(std::string(start + 2, line_length - 2), &key)) {
      *error = "bad escape on line " + std::to_string(line_number);
      return false;
    }
    // The first occurrence wins; a well-formed file has no repeats.
    const long rank = static_cast<long>(result.counts_[KindIndex(kind)]);
    if (result.ranks_.emplace(MapKey(kind, key), rank).second) {
      result.counts_[KindIndex(kind)]++;
      result.size_++;
    }
  }
  *out = std::move(result);
  return true;
}

long BaseOrder::Rank(Kind kind, const std::string& key) const {
  const auto it = ranks_.find(MapKey(kind, key));
  return (it == ranks_.end()) ? -1 : it->second;
}

size_t BaseOrder::CountOf(Kind kind) const {
  return counts_[KindIndex(kind)];
}

std::vector<size_t> ComputeOrder(const BaseOrder& base,
                                 Kind kind,
                                 const std::vector<std::string>& keys,
                                 size_t* matched) {
  struct Item {
    long rank;
    size_t index;
  };
  std::vector<Item> known;
  std::vector<size_t> unknown;
  for (size_t i = 0; i < keys.size(); i++) {
    const long rank = keys[i].empty() ? -1 : base.Rank(kind, keys[i]);
    if (rank < 0) {
      unknown.push_back(i);
    } else {
      known.push_back({rank, i});
    }
  }
  // Ranks are unique per kind, but break ties by index so the result never
  // depends on the sort implementation.
  std::sort(known.begin(), known.end(), [](const Item& a, const Item& b) {
    return (a.rank != b.rank) ? (a.rank < b.rank) : (a.index < b.index);
  });
  std::vector<size_t> result;
  result.reserve(keys.size());
  for (const Item& item : known) result.push_back(item.index);
  for (const size_t index : unknown) result.push_back(index);
  if (matched != nullptr) *matched = known.size();
  return result;
}

}  // namespace snapshot_ref_order
}  // namespace dart
