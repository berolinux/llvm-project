//===--- Token.h - Haskell Token Definitions --------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file defines the Token class and token kinds for the Haskell lexer.
//
//===----------------------------------------------------------------------===//

#ifndef HLC_BASIC_TOKEN_H
#define HLC_BASIC_TOKEN_H

#include "hlc/Basic/SourceLocation.h"
#include <string>

namespace hlc {

/// All token kinds produced by the Haskell lexer.
enum class TokenKind {
  // End of file / error.
  Eof,
  Error,

  // Literals.
  IntegerLit,
  FloatLit,
  CharLit,
  StringLit,

  // Identifiers and operators.
  VarId,      // starts with lowercase
  ConId,      // starts with uppercase
  VarSym,     // operator starting with non-:
  ConSym,     // operator starting with :
  QVarId,     // qualified variable
  QConId,     // qualified constructor
  QVarSym,    // qualified operator
  QConSym,    // qualified constructor operator

  // Keywords.
  KW_case,
  KW_class,
  KW_data,
  KW_default,
  KW_deriving,
  KW_do,
  KW_else,
  KW_foreign,
  KW_if,
  KW_import,
  KW_in,
  KW_infix,
  KW_infixl,
  KW_infixr,
  KW_instance,
  KW_let,
  KW_module,
  KW_newtype,
  KW_of,
  KW_then,
  KW_type,
  KW_where,
  KW_underscore, // _

  // GHC extension keywords.
  KW_forall,
  KW_family,
  KW_role,
  KW_pattern,
  KW_qualified,
  KW_as,
  KW_hiding,

  // Special symbols.
  LParen,     // (
  RParen,     // )
  LBracket,   // [
  RBracket,   // ]
  LBrace,     // {
  RBrace,     // }
  Comma,      // ,
  Semicolon,  // ;
  Backtick,   // `
  DotDot,     // ..

  // Layout tokens (virtual).
  VLBrace,    // virtual {
  VRBrace,    // virtual }
  VSemicolon, // virtual ;

  // Reserved operators.
  Arrow,      // ->
  LArrow,     // <-
  FatArrow,   // =>
  DblColon,   // ::
  Equals,     // =
  Backslash,  // \.
  Pipe,       // |
  At,         // @
  Tilde,      // ~
  Hash,       // #
  Dot,        // .
};

/// A single lexical token from the source.
struct Token {
  TokenKind Kind = TokenKind::Eof;
  std::string Text;
  SourceLocation Loc;
  int Column = 0;
  int Line = 0;

  /// Integer value for IntegerLit tokens.
  long long IntVal = 0;

  /// Floating-point value for FloatLit tokens.
  double FloatVal = 0.0;

  /// String value for StringLit tokens (unescaped).
  std::string StrVal;

  /// Character value for CharLit tokens.
  char CharVal = 0;

  bool is(TokenKind K) const { return Kind == K; }
  bool isNot(TokenKind K) const { return Kind != K; }
  bool isKeyword() const {
    return Kind >= TokenKind::KW_case && Kind <= TokenKind::KW_hiding;
  }
  bool isLiteral() const {
    return Kind >= TokenKind::IntegerLit && Kind <= TokenKind::StringLit;
  }
  bool isIdentifier() const {
    return Kind >= TokenKind::VarId && Kind <= TokenKind::QConSym;
  }
};

/// Return a human-readable name for a token kind.
const char *tokenKindName(TokenKind Kind);

} // namespace hlc

#endif // HLC_BASIC_TOKEN_H
