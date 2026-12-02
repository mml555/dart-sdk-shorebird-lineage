// SELFHOST: see snapshot_ref_order.h.

#include "vm/snapshot_ref_order.h"

#include <algorithm>
#include <cstdint>
#include <cstring>

namespace dart {
namespace snapshot_ref_order {

const char kHeader[] = "# selfhost snapshot ref order v2\n";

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


// Plain SHA-256 (FIPS 180-4). The VM has no SHA-256 of its own (only the
// platform's code-signing constants), and this file must stay free of VM types.
class Sha256 {
 public:
  void Update(const uint8_t* data, size_t length) {
    total_ += length;
    while (length > 0) {
      const size_t take = std::min(length, sizeof(block_) - used_);
      memcpy(block_ + used_, data, take);
      used_ += take;
      data += take;
      length -= take;
      if (used_ == sizeof(block_)) {
        Compress();
        used_ = 0;
      }
    }
  }

  std::string HexDigest() {
    const uint64_t bits = total_ * 8;
    const uint8_t pad = 0x80;
    Update(&pad, 1);
    const uint8_t zero = 0;
    while (used_ != 56) Update(&zero, 1);
    uint8_t len[8];
    for (int i = 0; i < 8; i++) len[i] = static_cast<uint8_t>(bits >> (56 - 8 * i));
    Update(len, 8);
    static const char kHex[] = "0123456789abcdef";
    std::string out;
    for (int i = 0; i < 8; i++) {
      for (int shift = 28; shift >= 0; shift -= 4) {
        out.push_back(kHex[(h_[i] >> shift) & 0xf]);
      }
    }
    return out;
  }

 private:
  static uint32_t Rotr(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

  void Compress() {
    static const uint32_t kK[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1,
        0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3,
        0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786,
        0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147,
        0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13,
        0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b,
        0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a,
        0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208,
        0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
    uint32_t w[64];
    for (int i = 0; i < 16; i++) {
      w[i] = (uint32_t{block_[4 * i]} << 24) | (uint32_t{block_[4 * i + 1]} << 16) |
             (uint32_t{block_[4 * i + 2]} << 8) | uint32_t{block_[4 * i + 3]};
    }
    for (int i = 16; i < 64; i++) {
      const uint32_t s0 = Rotr(w[i - 15], 7) ^ Rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
      const uint32_t s1 = Rotr(w[i - 2], 17) ^ Rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
      w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = h_[0], b = h_[1], c = h_[2], d = h_[3];
    uint32_t e = h_[4], f = h_[5], g = h_[6], h = h_[7];
    for (int i = 0; i < 64; i++) {
      const uint32_t s1 = Rotr(e, 6) ^ Rotr(e, 11) ^ Rotr(e, 25);
      const uint32_t ch = (e & f) ^ (~e & g);
      const uint32_t t1 = h + s1 + ch + kK[i] + w[i];
      const uint32_t s0 = Rotr(a, 2) ^ Rotr(a, 13) ^ Rotr(a, 22);
      const uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
      const uint32_t t2 = s0 + maj;
      h = g; g = f; f = e; e = d + t1;
      d = c; c = b; b = a; a = t1 + t2;
    }
    h_[0] += a; h_[1] += b; h_[2] += c; h_[3] += d;
    h_[4] += e; h_[5] += f; h_[6] += g; h_[7] += h;
  }

  uint32_t h_[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                    0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
  uint8_t block_[64];
  size_t used_ = 0;
  uint64_t total_ = 0;
};

const char kDartPrefix[] = "# dart ";
const char kSumPrefix[] = "# sha256 ";
// "# sha256 " + 64 hex digits + "\n".
constexpr size_t kTrailerLength = 9 + 64 + 1;

// Returns false on a dangling or unknown escape.
bool Unescape(const char* in, size_t length, std::string* out) {
  out->clear();
  for (size_t i = 0; i < length; i++) {
    const char c = in[i];
    if (c != '\\') {
      out->push_back(c);
      continue;
    }
    if (++i >= length) return false;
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

std::string Sha256Hex(const void* data, size_t length) {
  Sha256 sha;
  sha.Update(static_cast<const uint8_t*>(data), length);
  return sha.HexDigest();
}

std::string Seal(const std::string& entry_lines, const std::string& producer) {
  std::string clean = producer;
  for (char& ch : clean) {
    if (ch == '\n' || ch == '\r') ch = ' ';
  }
  std::string out = kHeader;
  out += kDartPrefix;
  out += clean;
  out.push_back('\n');
  out += entry_lines;
  if (!entry_lines.empty() && entry_lines.back() != '\n') out.push_back('\n');
  const std::string sum = Sha256Hex(out.data(), out.size());
  out += kSumPrefix;
  out += sum;
  out.push_back('\n');
  return out;
}

std::string FormatOrder(const std::vector<Entry>& entries,
                        const std::string& producer) {
  std::string lines;
  for (const Entry& entry : entries) {
    lines.push_back(static_cast<char>(entry.kind));
    lines.push_back('\t');
    lines += EscapeKey(entry.key);
    lines.push_back('\n');
  }
  return Seal(lines, producer);
}

bool BaseOrder::Parse(const char* text,
                      size_t length,
                      BaseOrder* out,
                      std::string* error,
                      std::string* producer) {
  *out = BaseOrder();
  if (length > kMaxFileBytes) {
    *error = "file is larger than " + std::to_string(kMaxFileBytes) + " bytes";
    return false;
  }
  const size_t header_length = strlen(kHeader);
  if (length < header_length || memcmp(text, kHeader, header_length) != 0) {
    *error = "not a ref order file (missing or unknown header)";
    return false;
  }
  // The checksum trailer covers everything before it.
  if (length < header_length + kTrailerLength) {
    *error = "truncated (no checksum line)";
    return false;
  }
  const size_t body_end = length - kTrailerLength;
  const char* trailer = text + body_end;
  if (memcmp(trailer, kSumPrefix, strlen(kSumPrefix)) != 0 ||
      trailer[kTrailerLength - 1] != '\n' ||
      Sha256Hex(text, body_end).compare(0, 64, trailer + strlen(kSumPrefix),
                                        64) != 0) {
    *error = "checksum mismatch (the file is truncated or was edited)";
    return false;
  }
  // The producer line.
  size_t pos = header_length;
  const size_t dart_length = strlen(kDartPrefix);
  const char* nl = static_cast<const char*>(memchr(text + pos, '\n', body_end - pos));
  if (nl == nullptr || static_cast<size_t>(nl - (text + pos)) < dart_length ||
      memcmp(text + pos, kDartPrefix, dart_length) != 0) {
    *error = "missing producer line";
    return false;
  }
  if (producer != nullptr) {
    producer->assign(text + pos + dart_length, nl - (text + pos + dart_length));
  }
  pos = (nl - text) + 1;

  BaseOrder result;
  size_t line_number = 2;
  size_t lines = 0;
  std::string key;
  while (pos < body_end) {
    line_number++;
    const char* start = text + pos;
    const char* newline =
        static_cast<const char*>(memchr(start, '\n', body_end - pos));
    const size_t line_length =
        (newline == nullptr) ? (body_end - pos) : (newline - start);
    pos += line_length + 1;
    if (line_length == 0) continue;  // Tolerate blank lines.
    if (line_length > kMaxLineBytes) {
      *error = "line " + std::to_string(line_number) + " is longer than " +
               std::to_string(kMaxLineBytes) + " bytes";
      return false;
    }
    if (++lines > kMaxEntries) {
      *error = "more than " + std::to_string(kMaxEntries) + " entries";
      return false;
    }
    Kind kind = Kind::kClass;
    if (line_length < 2 || start[1] != '\t' || !KindFromTag(start[0], &kind)) {
      *error = "malformed line " + std::to_string(line_number);
      return false;
    }
    if (!Unescape(start + 2, line_length - 2, &key)) {
      *error = "bad escape on line " + std::to_string(line_number);
      return false;
    }
    if (key.empty()) {
      *error = "empty key on line " + std::to_string(line_number);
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
  // Unmatched objects stay glued to the matched object before them in natural
  // order. Moving them to the end instead shifts every object after their old
  // place and moves their code away from the code that calls it, and one
  // renamed closure then costs more patch bytes than the edit that renamed it.
  struct Item {
    long rank;
    size_t index;
    // Position of this item among the matched objects in natural order.
    size_t slot;
  };
  std::vector<Item> known;
  // Unmatched indices in natural order. The ones following matched slot k are
  // unknown[follow_begin[k], follow_begin[k + 1]) (or up to the end for the
  // last slot); the ones before any matched object are
  // unknown[0, follow_begin[0]) (or all of them when nothing matched).
  std::vector<size_t> unknown;
  std::vector<size_t> follow_begin;
  for (size_t i = 0; i < keys.size(); i++) {
    const long rank = keys[i].empty() ? -1 : base.Rank(kind, keys[i]);
    if (rank < 0) {
      unknown.push_back(i);
    } else {
      known.push_back({rank, i, known.size()});
      follow_begin.push_back(unknown.size());
    }
  }
  auto follow_end = [&](size_t slot) {
    return (slot + 1 < follow_begin.size()) ? follow_begin[slot + 1]
                                            : unknown.size();
  };
  // Ranks are unique per kind, but break ties by index so the result never
  // depends on the sort implementation.
  std::sort(known.begin(), known.end(), [](const Item& a, const Item& b) {
    return (a.rank != b.rank) ? (a.rank < b.rank) : (a.index < b.index);
  });
  std::vector<size_t> result;
  result.reserve(keys.size());
  const size_t leading =
      follow_begin.empty() ? unknown.size() : follow_begin[0];
  for (size_t u = 0; u < leading; u++) result.push_back(unknown[u]);
  for (const Item& item : known) {
    result.push_back(item.index);
    for (size_t u = follow_begin[item.slot]; u < follow_end(item.slot); u++) {
      result.push_back(unknown[u]);
    }
  }
  if (matched != nullptr) *matched = known.size();
  return result;
}

}  // namespace snapshot_ref_order
}  // namespace dart
