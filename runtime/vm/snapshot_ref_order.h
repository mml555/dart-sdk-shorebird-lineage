// SELFHOST: clean-room implementation of the snapshot "ref order" feature that
// Shorebird's private Dart fork exposes as `--print_ref_order_to` and
// `--base_ref_order`. Nothing here is derived from that fork's source (it is
// not public); the file format and the matching rules are our own. See
// selfhost/SNAPSHOT_ORDER.md in the shorebird repo for the design.
//
// What it is for: an Android patch ships as a binary diff of libapp.so. The AOT
// snapshot writer numbers objects (and lays out code) in the order the
// precompiler happened to reach them, so one small source change can shuffle
// large parts of the file and make the diff big. A release run records the order
// of its Class, Function, Field and Code objects (--print_ref_order_to); a patch
// run reads that file (--base_ref_order) and writes the objects it shares with
// the release in the release's order, with new objects after them.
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

// First line of every file. The version changes if the meaning of a key does.
extern const char kHeader[];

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

// The whole file: kHeader, then one `<tag>\t<escaped key>\n` line per entry.
std::string FormatOrder(const std::vector<Entry>& entries);

// The order read from a release's file: first-occurrence rank per (kind, key).
class BaseOrder {
 public:
  // Parses `FormatOrder` output. Returns false and sets `error` on a missing
  // header or a malformed line; `out` is then left empty.
  static bool Parse(const char* text, size_t length, BaseOrder* out,
                    std::string* error);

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
// to put at position i. Objects whose key is in `base` come first, by their
// rank in `base`; all others follow in their natural order (so new code lands
// at the end, where a binary diff absorbs it cheaply). An empty key means "no
// key" and counts as not in `base`. `matched`, if given, receives how many
// objects were found in `base`.
std::vector<size_t> ComputeOrder(const BaseOrder& base,
                                 Kind kind,
                                 const std::vector<std::string>& keys,
                                 size_t* matched);

}  // namespace snapshot_ref_order
}  // namespace dart

#endif  // RUNTIME_VM_SNAPSHOT_REF_ORDER_H_
