// Copyright (c) 2026, the Dart project authors.  Please see the AUTHORS file
// for details. All rights reserved. Use of this source code is governed by a
// BSD-style license that can be found in the LICENSE file.

// Test for @pragma('dyn-module:replaceable'): what a function of the library
// returns, and what its variables start as, is not written into other code.

@pragma('dyn-module:replaceable')
library;

@pragma('vm:never-inline')
bool isBeta() => false;

@pragma('vm:never-inline')
String? subtitle() => null;

@pragma('vm:never-inline')
String? nickname() => 'nick';

@pragma('vm:never-inline')
num size() => 1;

abstract class Mode {
  bool get on;
}

class Day extends Mode {
  bool get on => false;
}

class Night extends Mode {
  bool get on => false;
}

class Box {
  // An instance field's initializer is not replaced.
  final Object value = 1;
}

Object _make() => Day();

final Object current = _make();

// Written into the program as it is.
final int limit = 10;

main() {
  print(isBeta() ? 'beta' : 'stable');
  print(subtitle()?.length);
  print(nickname() == null);
  print(size() + 1);
  for (final Mode m in [Day(), Night()]) {
    print(m.on ? 'on' : 'off');
  }
  print(current is Day);
  print(Box().value == 1);
  print(limit + 1);
}
