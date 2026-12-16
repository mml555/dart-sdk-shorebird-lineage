// Copyright (c) 2026, the Dart project authors.  Please see the AUTHORS file
// for details. All rights reserved. Use of this source code is governed by a
// BSD-style license that can be found in the LICENSE file.

// Test for @pragma('dyn-module:callable-if-used').

class A {
  // Used with one constant: keeps its parameter, and passes it on.
  @pragma('dyn-module:callable-if-used')
  Object opened(String s) => _search(s);

  // Only called by `opened`, so its argument is not known either.
  Object _search(String s) => s.length;

  // The same without the pragma: the constant is written into the body.
  Object closed(String s) => _find(s);

  Object _find(String s) => s.length;

  // Not used, so not kept.
  @pragma('dyn-module:callable-if-used')
  Object unused(String s) => s;
}

class B {
  // Comes into use only through the unknown argument of `opened2`.
  @pragma('dyn-module:callable-if-used')
  Object late(int i) => _late(i);

  Object _late(int i) => i + 1;

  @pragma('dyn-module:callable-if-used')
  Object opened2(bool b) => b ? late(1) : 0;
}

main() {
  final a = A();
  print(a.opened('x'));
  print(a.closed('x'));
  print(B().opened2(false));
}
