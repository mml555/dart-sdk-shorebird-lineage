// Copyright (c) 2026, the Dart project authors.  Please see the AUTHORS file
// for details. All rights reserved. Use of this source code is governed by a
// BSD-style license that can be found in the LICENSE file.

/// Route B (selfhost): the arguments of a `super.member(...)` call.
///
/// A replacement spells the arguments exactly as the patch source does, but
/// hands them to an intrinsic that gives them no context type. `super.f([])`,
/// `super.f(1)` for a `double` and `super.f(dynamicValue)` would each compile
/// to something other than what the call in its class compiled to, and the call
/// emitted is unchecked. So nothing is assumed: every argument is compared
/// with the one at the same call in the patched app's own kernel, which the
/// front end checked against the real parameter type. A difference, or a shape
/// this does not know how to compare, refuses the patch.
library;

import 'package:kernel/ast.dart';
import 'package:kernel/src/printer.dart' show AstTextStrategy;

const _strategy = AstTextStrategy(
  includeLibraryNamesInTypes: true,
  includeLibraryNamesInMembers: true,
);

String _type(DartType? t) => t == null ? 'none' : t.toText(_strategy);

/// A member, named so that the release's kernel and the patched one agree.
///
/// No file offset: the two come from different versions of the source, and an
/// edit earlier in the file moves every declaration after it.
String _member(Member m) =>
    '${m.fileUri}|${m.enclosingClass?.name}|${m.name.text}|'
    '${m is Procedure ? m.kind.name : m.runtimeType}';

/// The shape of [function]'s parameter list, as the analyzer reports it for
/// the release's AOT kernel: type parameters, required positionals, all
/// positionals, then the names, each marked when required.
String shorebirdParameterShape(FunctionNode function) {
  final named = [
    for (final p in function.namedParameters)
      '${p.isRequired ? '!' : ''}${p.parameterName}',
  ]..sort();
  return '${function.typeParameters.length}/'
      '${function.requiredParameterCount}/'
      '${function.positionalParameters.length}/${named.join(',')}';
}

/// Why [given], an argument as the replacement compiled it, is not [site], the
/// same argument in the patched app; null when they are the same.
///
/// [receiver] is the replacement's receiver parameter, which stands for `this`.
String? shorebirdArgumentMismatch(
  Expression site,
  Expression given,
  Variable receiver,
) => _Compare(receiver).expression(site, given);

class _Compare {
  _Compare(this.receiver);

  final Variable receiver;

  String? expression(Expression s, Expression g) {
    if (s is ThisExpression) {
      return g is VariableGet &&
              g.variable == receiver &&
              g.promotedType == null
          ? null
          : 'it is `this` in the class and not the receiver here';
    }
    switch ((s, g)) {
      case (VariableGet s, VariableGet g):
        final name = s.variable.cosmeticName;
        if (name == null || name != g.variable.cosmeticName) {
          return 'it reads a different variable';
        }
        return _same(
              'the type of `$name`',
              _type(s.variable.type),
              _type(g.variable.type),
            ) ??
            _same(
              'the promoted type of `$name`',
              _type(s.promotedType),
              _type(g.promotedType),
            );
      case (IntLiteral(:final value), IntLiteral(value: final other)):
        return _same('a number', '$value', '$other');
      case (DoubleLiteral(:final value), DoubleLiteral(value: final other)):
        return _same('a number', '$value', '$other');
      case (BoolLiteral(:final value), BoolLiteral(value: final other)):
        return _same('a bool', '$value', '$other');
      case (StringLiteral(:final value), StringLiteral(value: final other)):
        return _same('a string', value, other);
      case (NullLiteral(), NullLiteral()):
        return null;
      case (ConstantExpression s, ConstantExpression g):
        return _same(
              'a constant',
              s.constant.toText(_strategy),
              g.constant.toText(_strategy),
            ) ??
            _same('the type of a constant', _type(s.type), _type(g.type));
      case (StringConcatenation s, StringConcatenation g):
        return _list(s.expressions, g.expressions);
      case (InstanceGet s, InstanceGet g):
        return _same(
              'a member',
              _member(s.interfaceTarget),
              _member(g.interfaceTarget),
            ) ??
            _same(
              'the type of a member',
              _type(s.resultType),
              _type(g.resultType),
            ) ??
            expression(s.receiver, g.receiver);
      case (InstanceTearOff s, InstanceTearOff g):
        return _same(
              'a member',
              _member(s.interfaceTarget),
              _member(g.interfaceTarget),
            ) ??
            _same(
              'the type of a member',
              _type(s.resultType),
              _type(g.resultType),
            ) ??
            expression(s.receiver, g.receiver);
      case (InstanceInvocation s, InstanceInvocation g):
        return _same(
              'a call',
              _member(s.interfaceTarget),
              _member(g.interfaceTarget),
            ) ??
            _same(
              'the type of a call',
              _type(s.functionType),
              _type(g.functionType),
            ) ??
            expression(s.receiver, g.receiver) ??
            _arguments(s.arguments, g.arguments);
      case (StaticGet s, StaticGet g):
        return _same('a member', _member(s.target), _member(g.target));
      case (StaticTearOff s, StaticTearOff g):
        return _same('a function', _member(s.target), _member(g.target));
      case (StaticInvocation s, StaticInvocation g):
        return _same('a call', _member(s.target), _member(g.target)) ??
            _arguments(s.arguments, g.arguments);
      case (ConstructorInvocation s, ConstructorInvocation g):
        return _same('a constructor', _member(s.target), _member(g.target)) ??
            _arguments(s.arguments, g.arguments);
      case (ListLiteral s, ListLiteral g):
        return _same(
              'the type of a list',
              _type(s.typeArgument),
              _type(g.typeArgument),
            ) ??
            _list(s.expressions, g.expressions);
      case (AsExpression s, AsExpression g):
        return _same(
              'a cast',
              '${s.flags} ${_type(s.type)}',
              '${g.flags} ${_type(g.type)}',
            ) ??
            expression(s.operand, g.operand);
      case (NullCheck s, NullCheck g):
        return expression(s.operand, g.operand);
      case (Not s, Not g):
        return expression(s.operand, g.operand);
      case (EqualsNull s, EqualsNull g):
        return expression(s.expression, g.expression);
      case (ConditionalExpression s, ConditionalExpression g):
        return _same(
              'the type of a conditional',
              _type(s.staticType),
              _type(g.staticType),
            ) ??
            expression(s.condition, g.condition) ??
            expression(s.then, g.then) ??
            expression(s.otherwise, g.otherwise);
      default:
        const remedy =
            'Put it in a local variable with a written type first, and pass '
            'that';
        return s.runtimeType == g.runtimeType
            ? 'it is a ${s.runtimeType}, which is not compared. $remedy'
            : 'it depends on the type of the parameter (${s.runtimeType} in '
                  'the class, ${g.runtimeType} here). $remedy';
    }
  }

  String? _arguments(Arguments s, Arguments g) {
    final types = _same(
      'type arguments',
      s.types.map(_type).join(', '),
      g.types.map(_type).join(', '),
    );
    if (types != null) return types;
    final positional = _list(s.positional, g.positional);
    if (positional != null) return positional;
    if (s.named.length != g.named.length) return 'its arguments differ';
    for (var i = 0; i < s.named.length; i++) {
      final problem =
          _same('a named argument', s.named[i].name, g.named[i].name) ??
          expression(s.named[i].value, g.named[i].value);
      if (problem != null) return problem;
    }
    return null;
  }

  String? _list(List<Expression> s, List<Expression> g) {
    if (s.length != g.length) return 'its parts differ';
    for (var i = 0; i < s.length; i++) {
      final problem = expression(s[i], g[i]);
      if (problem != null) return problem;
    }
    return null;
  }

  String? _same(String what, String s, String g) =>
      s == g ? null : '$what is $s in the class and $g here';
}
