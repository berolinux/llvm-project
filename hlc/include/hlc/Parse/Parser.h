//===--- Parser.h - Haskell Parser ------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef HLC_PARSE_PARSER_H
#define HLC_PARSE_PARSER_H

#include "hlc/AST/AST.h"
#include "hlc/Basic/Diagnostic.h"
#include "hlc/Basic/Token.h"
#include <vector>

namespace hlc {

/// Recursive descent parser for Haskell 2010 with common GHC extensions.
class Parser {
public:
  Parser(const std::vector<Token> &Tokens, DiagnosticEngine &Diag);

  /// Parse a complete module.
  bool parseModule(ast::Module &M);

private:
  const std::vector<Token> &Toks;
  DiagnosticEngine &Diag;
  size_t Pos = 0;

  // Token access.
  const Token &peek() const;
  const Token &peekAt(size_t Offset) const;
  const Token &advance();
  bool expect(TokenKind K);
  bool consume(TokenKind K);
  bool atEnd() const;
  SourceLocation currentLoc() const;

  // Module level.
  bool parseModuleHeader(ast::Module &M);
  bool parseExportList(ast::Module &M);
  bool parseBody(ast::Module &M);

  // Declarations.
  ast::DeclPtr parseDecl();
  ast::DeclPtr parseTypeSig(const std::string &Name);
  ast::DeclPtr parseFunBind(const std::string &Name);
  ast::DeclPtr parseDataDecl();
  ast::DeclPtr parseTypeAlias();
  ast::DeclPtr parseNewtypeDecl();
  ast::DeclPtr parseClassDecl();
  ast::DeclPtr parseInstDecl();
  ast::DeclPtr parseFixityDecl();
  ast::DeclPtr parseImportDecl();
  ast::DeclPtr parseDefaultDecl();

  std::vector<ast::ConDecl> parseConDecls();
  ast::ConDecl parseConDecl();

  // Types.
  ast::TypeExprPtr parseType();
  ast::TypeExprPtr parseTypeApp();
  ast::TypeExprPtr parseTypeAtom();
  ast::TypeExprPtr parseContext();

  // Expressions.
  ast::ExprPtr parseExpr();
  ast::ExprPtr parseInfixExpr();
  ast::ExprPtr parsePrefixExpr();
  ast::ExprPtr parseFexp(); // function application
  ast::ExprPtr parseAexp(); // atomic expression
  ast::ExprPtr parseLambda();
  ast::ExprPtr parseLet();
  ast::ExprPtr parseIf();
  ast::ExprPtr parseCase();
  ast::ExprPtr parseDo();

  // Case alternatives.
  ast::Alt parseAlt();

  // Guards.
  std::vector<ast::Guard> parseGuards();

  // Patterns.
  ast::PatPtr parsePat();
  ast::PatPtr parsePatAtom();

  // Declarations in let/where.
  std::vector<ast::DeclPtr> parseLocalDecls();
  std::vector<ast::DeclPtr> parseWhereClause();

  // Utility: skip layout block tokens.
  bool enterBlock();
  bool exitBlock();
  bool blockSep();
};

} // namespace hlc

#endif // HLC_PARSE_PARSER_H
