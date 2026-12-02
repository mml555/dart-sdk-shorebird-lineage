// SELFHOST: clean-room implementation of the snapshot "ref order" feature that
// Shorebird's private Dart fork exposes as `--print_ref_order_to` and
// `--base_ref_order`. Nothing here is derived from that fork's source (it is
// not public); the file format and the matching rules are our own. See
// selfhost/SNAPSHOT_ORDER.md in the shorebird repo for the design.
//
// What it is for: an Android patch ships as a binary diff of libapp.so. The AOT
// snapshot writer numbers objects (and lays out code) in the order the
// precompiler happened to reach them, so one small source change can shuffle
// large parts of the file and make the diff big. A release run records the
// order of its Class, Function, Field and Code objects (--print_ref_order_to);
// a patch run reads that file (--base_ref_order) and writes the objects it
// shares with the release in the release's order, each new object right after
// the shared object it followed in the patch's own order.
//
// This is a heuristic about layout ONLY. It never decides what is in the
// snapshot, only the order of objects inside a cluster, and the order inside a
// cluster is not semantically meaningful to the deserializer. A missing,
// unparsable or mismatched base file means "number objects as usual".
//
// This header is deliberately free of VM types so the matching and the file
// format are unit-testable without an isolate.

#ifndef RUNTIME_VM_SNAPSHOT_REF_ORDER_H_
#define RUNTIME_VM_SNAPSHOT_REF_ORDER_H_

#include <cstddef>
#include <string>
#include <unordered_map>
#include <vector>

namespace dart {
namespace snapshot_ref_order {

// The clusters whose order is recorded. The character is the line tag in the
// file. ObjectPool is absent on purpose: AOT bare-instructions snapshots hold a
// single global pool, so there is nothing to order.
enum class Kind : char {
  kClass = 'C',
  kFunction = 'F',
  kField = 'D',
  kCode = 'X',
};

// First line of every file. The version changes if the meaning of a key or the
// file layout does. v2: a closure is named by its enclosing functions, not by
// its source position (which every edit above it moved).
//
// A file is: kHeader, a `# dart <producer>` line naming the Dart build that
// wrote it, one `<tag>\t<escaped key>\n` line per entry, then a last
// `# sha256 <64 hex digits>\n` line holding the SHA-256 of every byte before it.
// That is an integrity check against truncation and accidental edits, not
// authentication: anyone who can write the file can write a matching sum.
// A truncated or edited file fails the check and is not used.
extern const char kHeader[];

// Bounds applied while parsing a base file. Parsing never allocates more than
// a small multiple of kMaxFileBytes, and a file over any bound is rejected as a
// whole (the caller falls back to natural order).
//
// kMaxFileBytes: a release of a large app has on the order of 10^5 ordered
// objects at ~100 bytes a line, i.e. ~10 MiB. 64 MiB is several times that,
// and keeps the worst case (the file, plus ~kMaxEntries map nodes) to a few
// hundred MiB, which gen_snapshot can always afford.
// kMaxLineBytes: the longest real key is a deeply nested generic type name;
// 64 KiB is far beyond that.
// kMaxEntries: bounds the map built from the file independently of its size.
constexpr size_t kMaxFileBytes = 64u * 1024 * 1024;
constexpr size_t kMaxLineBytes = 64u * 1024;
constexpr size_t kMaxEntries = 2000000;

// SHA-256 of `data`, as 64 lower-case hex digits.
std::string Sha256Hex(const void* data, size_t length);

struct Entry {
  Kind kind;
  std::string key;
};

// Makes keys unique within one kind: the first occurrence of `key` is returned
// unchanged, the n-th (n >= 2) is returned as `key#n`. Two objects can print
// the same name (two closures in one function, say); suffixing in the order
// they are met keeps lookups deterministic for one compiler run.
class KeyDisambiguator {
 public:
  std::string Make(Kind kind, const std::string& key);

 private:
  std::unordered_map<std::string, int> counts_;
};

// Escapes `\`, tab, CR and LF so a key fits on one tab-separated line.
std::string EscapeKey(const std::string& key);

// Wraps already-formatted entry lines (each ending in a newline, or the last
// one without) in the header, the producer line and the checksum trailer.
// `producer` identifies the Dart build; newlines in it are replaced by spaces.
std::string Seal(const std::string& entry_lines, const std::string& producer);

// The whole file for `entries`; see kHeader.
std::string FormatOrder(const std::vector<Entry>& entries,
                        const std::string& producer = std::string());

// The order read from a release's file: first-occurrence rank per (kind, key).
class BaseOrder {
 public:
  // Parses `FormatOrder` output straight from the caller's buffer. Returns
  // false and sets `error` on a file over a kMax* bound, a missing header, a
  // missing or wrong checksum, or a malformed line (including an empty key);
  // `out` is then left empty. `producer`, if given, receives the Dart build
  // named in the file.
  static bool Parse(const char* text,
                    size_t length,
                    BaseOrder* out,
                    std::string* error,
                    std::string* producer = nullptr);

  // The position of `key` within its kind in the base file, or -1.
  long Rank(Kind kind, const std::string& key) const;
  size_t size() const { return size_; }
  size_t CountOf(Kind kind) const;

 private:
  // Key is the tag character followed by the key.
  std::unordered_map<std::string, long> ranks_;
  size_t counts_[4] = {0, 0, 0, 0};
  size_t size_ = 0;
};

// Given the keys of one cluster's objects in their natural order, returns the
// new order as a permutation: result[i] is the index into `keys` of the object
// to put at position i. Objects whose key is in `base` are ordered by their
// rank in `base`. Every other object keeps its natural neighbour: it goes right
// after the matched object it followed in natural order (objects before the
// first matched one stay at the front), and such objects keep their natural
// order among themselves. A binary diff then sees new code where the edit put
// it rather than everything after its old place shifting. An empty key means
// "no key" and counts as not in `base`. `matched`, if given, receives how many
// objects were found in `base`.
std::vector<size_t> ComputeOrder(const BaseOrder& base,
                                 Kind kind,
                                 const std::vector<std::string>& keys,
                                 size_t* matched);

}  // namespace snapshot_ref_order
}  // namespace dart

#endif  // RUNTIME_VM_SNAPSHOT_REF_ORDER_H_
