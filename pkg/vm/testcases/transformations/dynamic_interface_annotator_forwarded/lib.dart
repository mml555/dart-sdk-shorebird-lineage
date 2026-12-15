// Copyright (c) 2026, the Dart project authors.  Please see the AUTHORS file
// for details. All rights reserved. Use of this source code is governed by a
// BSD-style license that can be found in the LICENSE file.

abstract class State<T> {
  void dispose() {}
  void didUpdate(covariant T old) {}
  int measure(int width, {int times = 2, required T by}) => width * times;
}

// Not in a replaceable library.
class Other extends State<int> {}
