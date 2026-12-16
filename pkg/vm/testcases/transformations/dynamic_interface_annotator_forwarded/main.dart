// Copyright (c) 2026, the Dart project authors.  Please see the AUTHORS file
// for details. All rights reserved. Use of this source code is governed by a
// BSD-style license that can be found in the LICENSE file.

// Test for the 'forwarded-overrides' section: each class of a replaceable
// library gets an override of the methods it inherits and does not declare.

import 'lib.dart';

class Empty extends State<String> {}

// Before its superclass, and forwards to the one that gets.
class EmptySub extends EmptyMid {}

class EmptyMid extends State<String> {}

class Own extends State<String> {
  @override
  void dispose() {
    super.dispose();
  }
}

// Forwards to the override of `Own`, not to `State`'s.
class OwnSub extends Own {}

class Generic<E> extends State<List<E>> {}

// Not given any: an override in a mixin is copied to every class it is applied
// to.
mixin Mixed on State<String> {}

class WithMixed extends State<String> with Mixed {}

mixin class MixinClass {}

// Nothing to forward to.
abstract class Implements implements State<String> {}

class Unrelated {}

main() {}
