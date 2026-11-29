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

  const std::string unknown_tag = Header() + "Z\tfoo\n";
  EXPECT(!BaseOrder::Parse(unknown_tag.data(), unknown_tag.size(), &base,
                           &error));
  EXPECT(error.find("line 2") != std::string::npos);

  const std::string no_tab = Header() + "Cfoo\n";
  EXPECT(!BaseOrder::Parse(no_tab.data(), no_tab.size(), &base, &error));

  const std::string bad_escape = Header() + "C\tfoo\\q\n";
  EXPECT(!BaseOrder::Parse(bad_escape.data(), bad_escape.size(), &base,
                           &error));

  const std::string dangling_escape = Header() + "C\tfoo\\";
  EXPECT(!BaseOrder::Parse(dangling_escape.data(), dangling_escape.size(),
                           &base, &error));

  // A failed parse leaves nothing behind.
  EXPECT_EQ(0u, base.size());
}

UNIT_TEST_CASE(SnapshotRefOrder_ParseToleratesBlankLinesAndMissingFinalNewline) {
  const std::string text = Header() + "C\ta\n\nC\tb";
  BaseOrder base = ParseOrDie(text);
  EXPECT_EQ(2u, base.size());
  EXPECT_EQ(0, base.Rank(Kind::kClass, "a"));
  EXPECT_EQ(1, base.Rank(Kind::kClass, "b"));
}

UNIT_TEST_CASE(SnapshotRefOrder_ParseFirstOccurrenceWins) {
  const std::string text = Header() + "C\ta\nC\tb\nC\ta\n";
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
  // Known keys in base order (a, c, d), then the new ones in natural order.
  const std::vector<size_t> expected = {2, 3, 0, 1, 4};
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
  // q (rank 0) and r (rank 1) lead; the rest keep their natural order.
  const std::vector<size_t> expected = {4, 2, 0, 1, 3, 5};
  for (size_t i = 0; i < expected.size(); i++) {
    EXPECT_EQ(expected[i], order[i]);
  }
}

UNIT_TEST_CASE(SnapshotRefOrder_ComputeOrderWithEmptyBaseIsIdentity) {
  const BaseOrder base = ParseOrDie(Header());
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
