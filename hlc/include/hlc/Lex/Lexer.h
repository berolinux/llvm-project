//===--- Lexer.h - Haskell Lexer --------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Haskell 2010 lexer with GHC extension support and the layout rule.
//
//===----------------------------------------------------------------------===//

#ifndef HLC_LEX_LEXER_H
#define HLC_LEX_LEXER_H

#include "hlc/Basic/Diagnostic.h"
#include "hlc/Basic/Token.h"
#include <string>
#include <vector>

namespace hlc {

/// Tokenise a Haskell source file. Produces a flat list of tokens
/// *before* applying the layout rule.
class Lexer {
public:
  Lexer(const std::string &Source, const std::string &Filename,
        DiagnosticEngine &Diag);

  /// Tokenise the entire input. Returns false on error.
  bool tokenize();

  /// Access the token stream.
  const std::vector<Token> &getTokens() const { return Tokens; }

private:
  const std::string &Src;
  std::string Filename;
  DiagnosticEngine &Diag;
  std::vector<Token> Tokens;

  size_t Pos = 0;
  int Line = 1;
  int Col = 1;

  char peek() const;
  char peekAt(size_t Offset) const;
  char advance();
  bool atEnd() const { return Pos >= Src.size(); }
  void skipWhitespaceAndComments();
  void skipLineComment();
  bool skipBlockComment();

  Token makeToken(TokenKind K, const std::string &Text, int StartLine,
                  int StartCol) const;
  SourceLocation currentLoc() const;

  void lexNumber();
  void lexString();
  void lexChar();
  void lexIdentOrKeyword();
  void lexOperator();
};

/// Apply the Haskell layout rule to a raw token stream, inserting
/// virtual braces and semicolons.
std::vector<Token> applyLayout(const std::vector<Token> &Tokens);

} // namespace hlc

#endif // HLC_LEX_LEXER_H
