// SELFHOST: tests for snapshot_ref_order.h. No isolate needed.

#include "vm/snapshot_ref_order.h"

#include <string>
#include <vector>

#include "platform/assert.h"
#include "vm/unit_test.h"

namespace dart {
namespace snapshot_ref_order {

namespace {

BaseOrder ParseOrDie(const std::string& text) {
  BaseOrder base;
  std::string error;
  EXPECT(BaseOrder::Parse(text.data(), text.size(), &base, &error));
  return base;
}

std::string Header() {
  return kHeader;
}

}  // namespace

UNIT_TEST_CASE(SnapshotRefOrder_FormatParseRoundTrip) {
  std::vector<Entry> entries = {
      {Kind::kClass, "package:a/a.dart::A"},
      {Kind::kFunction, "package:a/a.dart::A.run"},
      {Kind::kField, "package:a/a.dart::A.x"},
      {Kind::kCode, "F:package:a/a.dart::A.run"},
      // Characters that need escaping.
      {Kind::kFunction, "weird\tname\nwith\\slash\rend"},
  };
  const std::string text = FormatOrder(entries);
  EXPECT(text.compare(0, Header().size(), Header()) == 0);
  BaseOrder base = ParseOrDie(text);
  EXPECT_EQ(5u, base.size());
  EXPECT_EQ(1u, base.CountOf(Kind::kClass));
  EXPECT_EQ(2u, base.CountOf(Kind::kFunction));
  EXPECT_EQ(0, base.Rank(Kind::kClass, "package:a/a.dart::A"));
  EXPECT_EQ(0, base.Rank(Kind::kFunction, "package:a/a.dart::A.run"));
  EXPECT_EQ(1, base.Rank(Kind::kFunction, "weird\tname\nwith\\slash\rend"));
  EXPECT_EQ(0, base.Rank(Kind::kCode, "F:package:a/a.dart::A.run"));
  // Ranks are per kind, and a key is only found under its own kind.
  EXPECT_EQ(-1, base.Rank(Kind::kField, "package:a/a.dart::A"));
  EXPECT_EQ(-1, base.Rank(Kind::kClass, "missing"));
}

UNIT_TEST_CASE(SnapshotRefOrder_ParseRejectsBadInput) {
  BaseOrder base;
  std::string error;

  const std::string no_header = "C\tfoo\n";
  EXPECT(!BaseOrder::Parse(no_header.data(), no_header.size(), &base, &error));
  EXPECT(!error.empty());

  const std::string empty;
  EXPECT(!BaseOrder::Parse(empty.data(), empty.size(), &base, &error));

  const std::string unknown_tag = Seal("Z\tfoo\n", "t");
  EXPECT(!BaseOrder::Parse(unknown_tag.data(), unknown_tag.size(), &base,
                           &error));
  EXPECT(error.find("line 3") != std::string::npos);

  const std::string no_tab = Seal("Cfoo\n", "t");
  EXPECT(!BaseOrder::Parse(no_tab.data(), no_tab.size(), &base, &error));

  const std::string bad_escape = Seal("C\tfoo\\q\n", "t");
  EXPECT(!BaseOrder::Parse(bad_escape.data(), bad_escape.size(), &base,
                           &error));

  const std::string dangling_escape = Seal("C\tfoo\\", "t");
  EXPECT(!BaseOrder::Parse(dangling_escape.data(), dangling_escape.size(),
                           &base, &error));

  // A failed parse leaves nothing behind.
  EXPECT_EQ(0u, base.size());
}

// A known SHA-256 vector, so a bug in the hash cannot hide behind round trips.
UNIT_TEST_CASE(SnapshotRefOrder_Sha256KnownVectors) {
  EXPECT_STREQ(
      "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855",
      Sha256Hex("", 0).c_str());
  EXPECT_STREQ(
      "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
      Sha256Hex("abc", 3).c_str());
  const std::string two_blocks =
      "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
  EXPECT_STREQ(
      "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1",
      Sha256Hex(two_blocks.data(), two_blocks.size()).c_str());
}

UNIT_TEST_CASE(SnapshotRefOrder_ProducerIsRecorded) {
  const std::string text =
      FormatOrder({{Kind::kClass, "a"}}, "abc123\nrest");
  BaseOrder base;
  std::string error;
  std::string producer;
  EXPECT(BaseOrder::Parse(text.data(), text.size(), &base, &error, &producer));
  EXPECT_STREQ("abc123 rest", producer.c_str());
}

UNIT_TEST_CASE(SnapshotRefOrder_ParseRejectsTruncatedOrEditedFile) {
  const std::string good =
      FormatOrder({{Kind::kClass, "a"}, {Kind::kClass, "b"}}, "p");
  BaseOrder base;
  std::string error;
  EXPECT(BaseOrder::Parse(good.data(), good.size(), &base, &error));
  // Every shorter prefix is rejected.
  for (size_t n = 0; n < good.size(); n++) {
    EXPECT(!BaseOrder::Parse(good.data(), n, &base, &error));
    EXPECT_EQ(0u, base.size());
  }
  // Editing any one byte of the body is rejected.
  for (size_t i = 0; i + 73 < good.size(); i++) {
    std::string edited = good;
    edited[i] = static_cast<char>(edited[i] ^ 1);
    EXPECT(!BaseOrder::Parse(edited.data(), edited.size(), &base, &error));
  }
  // So is a file with the checksum line removed or appended to.
  const std::string no_sum = good.substr(0, good.size() - 73);
  EXPECT(!BaseOrder::Parse(no_sum.data(), no_sum.size(), &base, &error));
  const std::string extra = good + "C\tz\n";
  EXPECT(!BaseOrder::Parse(extra.data(), extra.size(), &base, &error));
}

// v1 keys named closures by source position; a v1 file must not be matched
// against v2 keys, even with a valid checksum.
UNIT_TEST_CASE(SnapshotRefOrder_ParseRejectsV1File) {
  std::string v1 = "# selfhost snapshot ref order v1\n# dart t\nF\ta\n";
  v1 += "# sha256 " + Sha256Hex(v1.data(), v1.size()) + "\n";
  BaseOrder base;
  std::string error;
  EXPECT(!BaseOrder::Parse(v1.data(), v1.size(), &base, &error));
  EXPECT_EQ(0u, base.size());
}

UNIT_TEST_CASE(SnapshotRefOrder_ParseRejectsEmptyKey) {
  BaseOrder base;
  std::string error;
  const std::string text = Seal("C\ta\nF\t\n", "t");
  EXPECT(!BaseOrder::Parse(text.data(), text.size(), &base, &error));
  EXPECT(error.find("empty key") != std::string::npos);
  EXPECT(error.find("line 4") != std::string::npos);
}

UNIT_TEST_CASE(SnapshotRefOrder_ParseEnforcesSizeBounds) {
  BaseOrder base;
  std::string error;
  // A line one byte over the bound.
  const std::string long_line =
      Seal("C\t" + std::string(kMaxLineBytes - 2 + 1, 'k') + "\n", "t");
  EXPECT(!BaseOrder::Parse(long_line.data(), long_line.size(), &base, &error));
  EXPECT(error.find("longer than") != std::string::npos);
  // One exactly at the bound is fine.
  const std::string max_line =
      Seal("C\t" + std::string(kMaxLineBytes - 2, 'k') + "\n", "t");
  EXPECT(BaseOrder::Parse(max_line.data(), max_line.size(), &base, &error));
  // A file over the size bound is rejected before it is looked at: the length
  // alone decides, so a null buffer is never touched.
  EXPECT(!BaseOrder::Parse(nullptr, kMaxFileBytes + 1, &base, &error));
  EXPECT(error.find("larger than") != std::string::npos);
  // Too many entries, in a file under the size bound.
  std::string many;
  many.reserve((kMaxEntries + 1) * 4);
  for (size_t i = 0; i < kMaxEntries + 1; i++) many += "C\tk\n";
  const std::string too_many = Seal(many, "t");
  EXPECT(too_many.size() < kMaxFileBytes);
  EXPECT(!BaseOrder::Parse(too_many.data(), too_many.size(), &base, &error));
  EXPECT(error.find("entries") != std::string::npos);
}

UNIT_TEST_CASE(SnapshotRefOrder_ParseToleratesBlankLines) {
  const std::string text = Seal("C\ta\n\nC\tb", "t");
  BaseOrder base = ParseOrDie(text);
  EXPECT_EQ(2u, base.size());
  EXPECT_EQ(0, base.Rank(Kind::kClass, "a"));
  EXPECT_EQ(1, base.Rank(Kind::kClass, "b"));
}

UNIT_TEST_CASE(SnapshotRefOrder_ParseFirstOccurrenceWins) {
  const std::string text = Seal("C\ta\nC\tb\nC\ta\n", "t");
  BaseOrder base = ParseOrDie(text);
  EXPECT_EQ(2u, base.size());
  EXPECT_EQ(0, base.Rank(Kind::kClass, "a"));
  EXPECT_EQ(1, base.Rank(Kind::kClass, "b"));
}

UNIT_TEST_CASE(SnapshotRefOrder_KeyDisambiguator) {
  KeyDisambiguator d;
  EXPECT_STREQ("f", d.Make(Kind::kFunction, "f").c_str());
  EXPECT_STREQ("f#2", d.Make(Kind::kFunction, "f").c_str());
  EXPECT_STREQ("f#3", d.Make(Kind::kFunction, "f").c_str());
  // A different kind has its own count.
  EXPECT_STREQ("f", d.Make(Kind::kClass, "f").c_str());
  EXPECT_STREQ("g", d.Make(Kind::kFunction, "g").c_str());
}

UNIT_TEST_CASE(SnapshotRefOrder_ComputeOrderFollowsBase) {
  const BaseOrder base =
      ParseOrDie(FormatOrder({{Kind::kFunction, "a"},
                              {Kind::kFunction, "b"},
                              {Kind::kFunction, "c"},
                              {Kind::kFunction, "d"}}));
  // The patch reaches them in a different order, drops "b", adds "x" and "y".
  const std::vector<std::string> keys = {"d", "x", "a", "c", "y"};
  size_t matched = 0;
  const std::vector<size_t> order =
      ComputeOrder(base, Kind::kFunction, keys, &matched);
  EXPECT_EQ(3u, matched);
  // Known keys in base order (a, c, d), each new key right after the known
  // key it followed: y after c, x after d.
  const std::vector<size_t> expected = {2, 3, 4, 0, 1};
  EXPECT_EQ(expected.size(), order.size());
  for (size_t i = 0; i < expected.size(); i++) {
    EXPECT_EQ(expected[i], order[i]);
  }
}

UNIT_TEST_CASE(SnapshotRefOrder_ComputeOrderIsAPermutation) {
  const BaseOrder base = ParseOrDie(FormatOrder(
      {{Kind::kCode, "q"}, {Kind::kCode, "r"}, {Kind::kClass, "s"}}));
  // Includes an empty key, a key only present under another kind, and repeats
  // of nothing: every index must appear exactly once.
  const std::vector<std::string> keys = {"", "s", "r", "zz", "q", ""};
  size_t matched = 0;
  const std::vector<size_t> order =
      ComputeOrder(base, Kind::kCode, keys, &matched);
  EXPECT_EQ(2u, matched);
  std::vector<int> seen(keys.size(), 0);
  for (const size_t index : order) {
    EXPECT(index < keys.size());
    seen[index]++;
  }
  EXPECT_EQ(keys.size(), order.size());
  for (const int count : seen) EXPECT_EQ(1, count);
  // The two unmatched objects before any match stay in front; then q (rank 0)
  // with the "" that followed it, then r (rank 1) with "zz".
  const std::vector<size_t> expected = {0, 1, 4, 5, 2, 3};
  for (size_t i = 0; i < expected.size(); i++) {
    EXPECT_EQ(expected[i], order[i]);
  }
}

UNIT_TEST_CASE(SnapshotRefOrder_ComputeOrderWithEmptyBaseIsIdentity) {
  const BaseOrder base = ParseOrDie(Seal("", "t"));
  const std::vector<std::string> keys = {"c", "a", "b"};
  size_t matched = 99;
  const std::vector<size_t> order =
      ComputeOrder(base, Kind::kClass, keys, &matched);
  EXPECT_EQ(0u, matched);
  for (size_t i = 0; i < keys.size(); i++) EXPECT_EQ(i, order[i]);
}

UNIT_TEST_CASE(SnapshotRefOrder_ComputeOrderEmptyInput) {
  const BaseOrder base = ParseOrDie(FormatOrder({{Kind::kClass, "a"}}));
  const std::vector<size_t> order =
      ComputeOrder(base, Kind::kClass, {}, nullptr);
  EXPECT(order.empty());
}

// The e5 case: one object renamed in the middle of a cluster (a closure whose
// key changed) must not move, or everything after its old place shifts.
UNIT_TEST_CASE(SnapshotRefOrder_ComputeOrderKeepsUnmatchedInPlace) {
  const BaseOrder base = ParseOrDie(FormatOrder({{Kind::kCode, "a"},
                                                 {Kind::kCode, "b"},
                                                 {Kind::kCode, "old"},
                                                 {Kind::kCode, "c"},
                                                 {Kind::kCode, "d"}}));
  const std::vector<std::string> keys = {"a", "b", "new", "c", "d"};
  size_t matched = 0;
  const std::vector<size_t> order =
      ComputeOrder(base, Kind::kCode, keys, &matched);
  EXPECT_EQ(4u, matched);
  for (size_t i = 0; i < keys.size(); i++) EXPECT_EQ(i, order[i]);
}

// A run of unmatched objects moves with the matched object it follows, keeps
// its natural order, and unmatched objects before the first match stay first.
UNIT_TEST_CASE(SnapshotRefOrder_ComputeOrderMovesUnmatchedWithNeighbour) {
  const BaseOrder base = ParseOrDie(FormatOrder({{Kind::kFunction, "p"},
                                                 {Kind::kFunction, "q"},
                                                 {Kind::kFunction, "r"}}));
  // Natural: n0, r, n1, n2, p, q, n3. Base order is p, q, r.
  const std::vector<std::string> keys = {"n0", "r", "n1", "n2", "p", "q", "n3"};
  size_t matched = 0;
  const std::vector<size_t> order =
      ComputeOrder(base, Kind::kFunction, keys, &matched);
  EXPECT_EQ(3u, matched);
  // n0, p, q, n3, r, n1, n2.
  const std::vector<size_t> expected = {0, 4, 5, 6, 1, 2, 3};
  EXPECT_EQ(expected.size(), order.size());
  for (size_t i = 0; i < expected.size(); i++) {
    EXPECT_EQ(expected[i], order[i]);
  }
}

// Ordering a patch against its own release's order is a no-op, and ordering
// twice (a patch of a patch) is stable.
UNIT_TEST_CASE(SnapshotRefOrder_ReorderingIsIdempotent) {
  const std::vector<std::string> release_keys = {"m", "k", "p", "n"};
  std::vector<Entry> entries;
  for (const auto& k : release_keys) entries.push_back({Kind::kField, k});
  const BaseOrder base = ParseOrDie(FormatOrder(entries));
  const std::vector<std::string> patch_keys = {"n", "new1", "m", "p", "k"};
  const auto first = ComputeOrder(base, Kind::kField, patch_keys, nullptr);
  std::vector<std::string> reordered;
  std::vector<Entry> reordered_entries;
  for (const size_t i : first) {
    reordered.push_back(patch_keys[i]);
    reordered_entries.push_back({Kind::kField, patch_keys[i]});
  }
  const auto second = ComputeOrder(base, Kind::kField, reordered, nullptr);
  for (size_t i = 0; i < second.size(); i++) EXPECT_EQ(i, second[i]);
  // And the order a patch prints is itself a valid base for the next one.
  const BaseOrder next = ParseOrDie(FormatOrder(reordered_entries));
  EXPECT_EQ(0, next.Rank(Kind::kField, "m"));
  EXPECT_EQ(4, next.Rank(Kind::kField, "new1"));
}

}  // namespace snapshot_ref_order
}  // namespace dart
