//===--- Parser.cpp - Haskell Parser Implementation -----------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Recursive descent parser for a substantial subset of Haskell 2010 with
// common GHC extensions (MultiParamTypeClasses, FlexibleInstances,
// FlexibleContexts, ScopedTypeVariables, GADTs basics, etc.).
//
//===----------------------------------------------------------------------===//

#include "hlc/Parse/Parser.h"
#include <cassert>
#include <iostream>

namespace hlc {

Parser::Parser(const std::vector<Token> &Tokens, DiagnosticEngine &Diag)
    : Toks(Tokens), Diag(Diag) {}

const Token &Parser::peek() const {
  if (Pos >= Toks.size()) {
    static Token EofTok;
    EofTok.Kind = TokenKind::Eof;
    return EofTok;
  }
  return Toks[Pos];
}

const Token &Parser::peekAt(size_t Offset) const {
  size_t P = Pos + Offset;
  if (P >= Toks.size()) {
    static Token EofTok;
    EofTok.Kind = TokenKind::Eof;
    return EofTok;
  }
  return Toks[P];
}

const Token &Parser::advance() {
  const Token &T = Toks[Pos];
  if (Pos < Toks.size())
    ++Pos;
  return T;
}

bool Parser::expect(TokenKind K) {
  if (peek().Kind != K) {
    Diag.error(currentLoc(),
               std::string("expected '") + tokenKindName(K) + "' but found '" +
                   tokenKindName(peek().Kind) + "' (" + peek().Text + ")");
    return false;
  }
  advance();
  return true;
}

bool Parser::consume(TokenKind K) {
  if (peek().Kind == K) {
    advance();
    return true;
  }
  return false;
}

bool Parser::atEnd() const { return peek().Kind == TokenKind::Eof; }

SourceLocation Parser::currentLoc() const { return peek().Loc; }

bool Parser::enterBlock() {
  return consume(TokenKind::VLBrace) || consume(TokenKind::LBrace);
}

bool Parser::exitBlock() {
  return consume(TokenKind::VRBrace) || consume(TokenKind::RBrace);
}

bool Parser::blockSep() {
  return consume(TokenKind::VSemicolon) || consume(TokenKind::Semicolon);
}

//===----------------------------------------------------------------------===//
// Module parsing
//===----------------------------------------------------------------------===//

bool Parser::parseModule(ast::Module &M) {
  // Optional module header.
  if (peek().Kind == TokenKind::KW_module) {
    if (!parseModuleHeader(M))
      return false;
  } else {
    M.Name = "Main";
  }

  return parseBody(M);
}

bool Parser::parseModuleHeader(ast::Module &M) {
  expect(TokenKind::KW_module);

  // Module name (possibly qualified).
  if (peek().Kind == TokenKind::ConId || peek().Kind == TokenKind::QConId) {
    M.Name = advance().Text;
  } else {
    Diag.error(currentLoc(), "expected module name");
    return false;
  }

  // Optional export list.
  if (peek().Kind == TokenKind::LParen) {
    if (!parseExportList(M))
      return false;
  }

  if (!expect(TokenKind::KW_where))
    return false;

  return true;
}

bool Parser::parseExportList(ast::Module &M) {
  expect(TokenKind::LParen);
  while (peek().Kind != TokenKind::RParen && !atEnd()) {
    ast::Export Exp;
    if (peek().Kind == TokenKind::VarId || peek().Kind == TokenKind::ConId ||
        peek().Kind == TokenKind::KW_module) {
      if (peek().Kind == TokenKind::KW_module) {
        advance();
        Exp.Name = "module " + advance().Text;
      } else {
        Exp.Name = advance().Text;
      }
      if (consume(TokenKind::LParen)) {
        if (consume(TokenKind::DotDot)) {
          Exp.ExportAll = true;
        }
        expect(TokenKind::RParen);
      }
    } else {
      // Operator in parens.
      if (peek().Kind == TokenKind::LParen) {
        advance();
        Exp.Name = advance().Text;
        expect(TokenKind::RParen);
      } else {
        Exp.Name = advance().Text;
      }
    }
    M.Exports.push_back(Exp);
    if (!consume(TokenKind::Comma))
      break;
  }
  expect(TokenKind::RParen);
  return true;
}

bool Parser::parseBody(ast::Module &M) {
  // The body may be wrapped in a virtual brace from the layout rule.
  bool InBlock = enterBlock();

  while (!atEnd()) {
    // Skip separators.
    while (blockSep())
      ;
    if (atEnd() || peek().Kind == TokenKind::VRBrace ||
        peek().Kind == TokenKind::RBrace)
      break;

    auto D = parseDecl();
    if (D)
      M.Decls.push_back(D);
    else if (Diag.hasErrors())
      return false;
  }

  if (InBlock)
    exitBlock();

  return true;
}

//===----------------------------------------------------------------------===//
// Declaration parsing
//===----------------------------------------------------------------------===//

ast::DeclPtr Parser::parseDecl() {
  // Import declaration.
  if (peek().Kind == TokenKind::KW_import)
    return parseImportDecl();

  // Data declaration.
  if (peek().Kind == TokenKind::KW_data)
    return parseDataDecl();

  // Type alias.
  if (peek().Kind == TokenKind::KW_type)
    return parseTypeAlias();

  // Newtype.
  if (peek().Kind == TokenKind::KW_newtype)
    return parseNewtypeDecl();

  // Class declaration.
  if (peek().Kind == TokenKind::KW_class)
    return parseClassDecl();

  // Instance declaration.
  if (peek().Kind == TokenKind::KW_instance)
    return parseInstDecl();

  // Fixity declaration.
  if (peek().Kind == TokenKind::KW_infixl ||
      peek().Kind == TokenKind::KW_infixr ||
      peek().Kind == TokenKind::KW_infix)
    return parseFixityDecl();

  // Default declaration.
  if (peek().Kind == TokenKind::KW_default)
    return parseDefaultDecl();

  // Type signature or function binding.
  // Look ahead: name :: ... is a type sig; name pats = ... is a funbind.
  if (peek().Kind == TokenKind::VarId || peek().Kind == TokenKind::LParen) {
    std::string Name;
    size_t SavePos = Pos;

    if (peek().Kind == TokenKind::LParen) {
      // Operator definition: (+) :: ... or (+) a b = ...
      advance(); // (
      if (peek().Kind == TokenKind::VarSym || peek().Kind == TokenKind::ConSym) {
        Name = advance().Text;
        expect(TokenKind::RParen);
      } else {
        Pos = SavePos;
        // Not a declaration we recognise — skip.
        Diag.error(currentLoc(), "unexpected token in declaration");
        advance();
        return nullptr;
      }
    } else {
      Name = advance().Text;
    }

    // Type signature?
    if (peek().Kind == TokenKind::DblColon) {
      return parseTypeSig(Name);
    }

    // Otherwise it's a function binding.
    Pos = SavePos;
    return parseFunBind(Name);
  }

  // Constructor pattern binding (e.g. at top level — unusual but valid).
  if (peek().Kind == TokenKind::ConId) {
    // Could be a function or pattern; treat as function.
    std::string Name = peek().Text;
    return parseFunBind(Name);
  }

  // Skip unrecognised tokens.
  Diag.error(currentLoc(),
             "unexpected token at top level: " + peek().Text);
  advance();
  return nullptr;
}

ast::DeclPtr Parser::parseTypeSig(const std::string &Name) {
  auto D = std::make_shared<ast::Decl>();
  D->Kind = ast::DeclKind::TypeSig;
  D->Loc = currentLoc();
  D->Name = Name;
  expect(TokenKind::DblColon);
  D->Signature = parseType();
  return D;
}

ast::DeclPtr Parser::parseFunBind(const std::string &NameHint) {
  auto D = std::make_shared<ast::Decl>();
  D->Kind = ast::DeclKind::FunBind;
  D->Loc = currentLoc();

  // Parse one or more equations (same name at the same indent level).
  // For now, parse a single equation.
  std::string Name;

  // Handle operator form: (op) pat pat = ...
  if (peek().Kind == TokenKind::LParen &&
      (peekAt(1).Kind == TokenKind::VarSym ||
       peekAt(1).Kind == TokenKind::ConSym)) {
    advance(); // (
    Name = advance().Text;
    expect(TokenKind::RParen);
  } else if (peek().Kind == TokenKind::VarId) {
    Name = advance().Text;
  } else if (peek().Kind == TokenKind::ConId) {
    Name = advance().Text;
  } else {
    Diag.error(currentLoc(), "expected function name");
    return nullptr;
  }

  D->Name = Name;

  // Parse equation(s).
  ast::MatchEq Eq;

  // Parse patterns until = or |
  while (peek().Kind != TokenKind::Equals && peek().Kind != TokenKind::Pipe &&
         peek().Kind != TokenKind::KW_where && !atEnd() &&
         peek().Kind != TokenKind::VSemicolon &&
         peek().Kind != TokenKind::VRBrace) {
    auto P = parsePatAtom();
    if (!P)
      break;
    Eq.Pats.push_back(P);
  }

  // Guards or simple RHS.
  if (peek().Kind == TokenKind::Pipe) {
    // Guarded equations.
    while (consume(TokenKind::Pipe)) {
      ast::Guard G;
      G.Cond = parseInfixExpr();
      expect(TokenKind::Equals);
      G.Body = parseExpr();
      Eq.Guards.push_back(G);
    }
  } else {
    expect(TokenKind::Equals);
    Eq.Body = parseExpr();
  }

  // Optional where clause.
  Eq.WhereBinds = parseWhereClause();

  D->Equations.push_back(Eq);

  // Check for additional equations (same name at same indent).
  // For simplicity, we rely on the layout rule: same-indent entries produce
  // VSemicolon, and then we look for the same name again.
  while (peek().Kind == TokenKind::VSemicolon ||
         peek().Kind == TokenKind::Semicolon) {
    size_t Save = Pos;
    advance(); // skip separator

    // Check if next token is the same function name.
    bool SameName = false;
    if (peek().Kind == TokenKind::LParen &&
        (peekAt(1).Kind == TokenKind::VarSym ||
         peekAt(1).Kind == TokenKind::ConSym)) {
      if (peekAt(1).Text == Name)
        SameName = true;
    } else if (peek().Kind == TokenKind::VarId && peek().Text == Name) {
      SameName = true;
    }

    if (!SameName) {
      Pos = Save;
      break;
    }

    // Skip the name.
    if (peek().Kind == TokenKind::LParen) {
      advance();
      advance();
      expect(TokenKind::RParen);
    } else {
      advance();
    }

    ast::MatchEq NextEq;
    while (peek().Kind != TokenKind::Equals && peek().Kind != TokenKind::Pipe &&
           peek().Kind != TokenKind::KW_where && !atEnd() &&
           peek().Kind != TokenKind::VSemicolon &&
           peek().Kind != TokenKind::VRBrace) {
      auto P = parsePatAtom();
      if (!P)
        break;
      NextEq.Pats.push_back(P);
    }

    if (peek().Kind == TokenKind::Pipe) {
      while (consume(TokenKind::Pipe)) {
        ast::Guard G;
        G.Cond = parseInfixExpr();
        expect(TokenKind::Equals);
        G.Body = parseExpr();
        NextEq.Guards.push_back(G);
      }
    } else {
      expect(TokenKind::Equals);
      NextEq.Body = parseExpr();
    }

    NextEq.WhereBinds = parseWhereClause();
    D->Equations.push_back(NextEq);
  }

  return D;
}

ast::DeclPtr Parser::parseDataDecl() {
  auto D = std::make_shared<ast::Decl>();
  D->Kind = ast::DeclKind::DataDecl;
  D->Loc = currentLoc();
  expect(TokenKind::KW_data);

  if (peek().Kind != TokenKind::ConId) {
    Diag.error(currentLoc(), "expected type name in data declaration");
    return nullptr;
  }
  D->Name = advance().Text;

  // Type parameters.
  while (peek().Kind == TokenKind::VarId) {
    D->TypeParams.push_back(advance().Text);
  }

  if (consume(TokenKind::Equals)) {
    D->Constructors = parseConDecls();
  }

  // Deriving clause.
  if (consume(TokenKind::KW_deriving)) {
    if (consume(TokenKind::LParen)) {
      while (peek().Kind == TokenKind::ConId) {
        D->Deriving.push_back(advance().Text);
        if (!consume(TokenKind::Comma))
          break;
      }
      expect(TokenKind::RParen);
    } else if (peek().Kind == TokenKind::ConId) {
      D->Deriving.push_back(advance().Text);
    }
  }

  return D;
}

std::vector<ast::ConDecl> Parser::parseConDecls() {
  std::vector<ast::ConDecl> Cons;
  Cons.push_back(parseConDecl());
  while (consume(TokenKind::Pipe))
    Cons.push_back(parseConDecl());
  return Cons;
}

ast::ConDecl Parser::parseConDecl() {
  ast::ConDecl C;
  C.Loc = currentLoc();
  if (peek().Kind != TokenKind::ConId) {
    Diag.error(currentLoc(), "expected constructor name");
    return C;
  }
  C.Name = advance().Text;

  // Fields: type atoms until we hit | or deriving or end.
  while (peek().Kind != TokenKind::Pipe &&
         peek().Kind != TokenKind::KW_deriving && !atEnd() &&
         peek().Kind != TokenKind::VSemicolon &&
         peek().Kind != TokenKind::VRBrace &&
         peek().Kind != TokenKind::Semicolon) {
    auto T = parseTypeAtom();
    if (!T)
      break;
    C.Fields.push_back(T);
  }

  return C;
}

ast::DeclPtr Parser::parseTypeAlias() {
  auto D = std::make_shared<ast::Decl>();
  D->Kind = ast::DeclKind::TypeAlias;
  D->Loc = currentLoc();
  expect(TokenKind::KW_type);

  D->Name = advance().Text;

  while (peek().Kind == TokenKind::VarId)
    D->TypeParams.push_back(advance().Text);

  expect(TokenKind::Equals);
  D->AliasedType = parseType();
  return D;
}

ast::DeclPtr Parser::parseNewtypeDecl() {
  auto D = std::make_shared<ast::Decl>();
  D->Kind = ast::DeclKind::NewtypeDecl;
  D->Loc = currentLoc();
  expect(TokenKind::KW_newtype);

  D->Name = advance().Text;

  while (peek().Kind == TokenKind::VarId)
    D->TypeParams.push_back(advance().Text);

  expect(TokenKind::Equals);

  ast::ConDecl Con;
  Con.Loc = currentLoc();
  Con.Name = advance().Text;
  auto FieldTy = parseTypeAtom();
  if (FieldTy)
    Con.Fields.push_back(FieldTy);
  D->Constructors.push_back(Con);

  if (consume(TokenKind::KW_deriving)) {
    if (consume(TokenKind::LParen)) {
      while (peek().Kind == TokenKind::ConId) {
        D->Deriving.push_back(advance().Text);
        if (!consume(TokenKind::Comma))
          break;
      }
      expect(TokenKind::RParen);
    } else if (peek().Kind == TokenKind::ConId) {
      D->Deriving.push_back(advance().Text);
    }
  }

  return D;
}

ast::DeclPtr Parser::parseClassDecl() {
  auto D = std::make_shared<ast::Decl>();
  D->Kind = ast::DeclKind::ClassDecl;
  D->Loc = currentLoc();
  expect(TokenKind::KW_class);

  // Optional context: (Eq a) =>
  // Simple heuristic: if we see ConId VarId => then it's a context.
  size_t Save = Pos;
  bool HasContext = false;
  // Try to see if there's a => ahead.
  for (size_t I = Pos; I < Toks.size() && I < Pos + 20; ++I) {
    if (Toks[I].Kind == TokenKind::FatArrow) {
      HasContext = true;
      break;
    }
    if (Toks[I].Kind == TokenKind::KW_where)
      break;
  }

  if (HasContext) {
    // Parse context constraints.
    while (peek().Kind != TokenKind::FatArrow && !atEnd()) {
      // Skip context tokens for now — simple constraint parsing.
      if (peek().Kind == TokenKind::LParen) {
        advance();
        while (peek().Kind != TokenKind::RParen && !atEnd())
          advance();
        consume(TokenKind::RParen);
      } else {
        advance();
      }
    }
    expect(TokenKind::FatArrow);
  }

  // Class name.
  D->ClassName = advance().Text;
  D->Name = D->ClassName;

  // Type variables.
  while (peek().Kind == TokenKind::VarId)
    D->ClassVars.push_back(advance().Text);

  if (consume(TokenKind::KW_where)) {
    D->Methods = parseLocalDecls();
  }

  return D;
}

ast::DeclPtr Parser::parseInstDecl() {
  auto D = std::make_shared<ast::Decl>();
  D->Kind = ast::DeclKind::InstDecl;
  D->Loc = currentLoc();
  expect(TokenKind::KW_instance);

  // Optional context.
  size_t Save = Pos;
  bool HasContext = false;
  for (size_t I = Pos; I < Toks.size() && I < Pos + 20; ++I) {
    if (Toks[I].Kind == TokenKind::FatArrow) {
      HasContext = true;
      break;
    }
    if (Toks[I].Kind == TokenKind::KW_where)
      break;
  }

  if (HasContext) {
    while (peek().Kind != TokenKind::FatArrow && !atEnd())
      advance();
    expect(TokenKind::FatArrow);
  }

  // Class name.
  D->InstClassName = advance().Text;

  // Instance type.
  D->InstType = parseTypeApp();

  if (consume(TokenKind::KW_where)) {
    D->InstMethods = parseLocalDecls();
  }

  return D;
}

ast::DeclPtr Parser::parseFixityDecl() {
  auto D = std::make_shared<ast::Decl>();
  D->Kind = ast::DeclKind::FixityDecl;
  D->Loc = currentLoc();

  if (peek().Kind == TokenKind::KW_infixl) {
    D->FixAssoc = ast::Decl::AssocLeft;
  } else if (peek().Kind == TokenKind::KW_infixr) {
    D->FixAssoc = ast::Decl::AssocRight;
  } else {
    D->FixAssoc = ast::Decl::AssocNone;
  }
  advance();

  if (peek().Kind == TokenKind::IntegerLit) {
    D->FixPrec = static_cast<int>(peek().IntVal);
    advance();
  }

  // Operator names.
  while (peek().Kind == TokenKind::VarSym ||
         peek().Kind == TokenKind::ConSym ||
         peek().Kind == TokenKind::Backtick) {
    if (peek().Kind == TokenKind::Backtick) {
      advance();
      D->FixOps.push_back(advance().Text);
      consume(TokenKind::Backtick);
    } else {
      D->FixOps.push_back(advance().Text);
    }
    consume(TokenKind::Comma);
  }

  return D;
}

ast::DeclPtr Parser::parseImportDecl() {
  auto D = std::make_shared<ast::Decl>();
  D->Kind = ast::DeclKind::ImportDecl;
  D->Loc = currentLoc();
  expect(TokenKind::KW_import);

  D->ImportQualified = consume(TokenKind::KW_qualified);

  if (peek().Kind == TokenKind::ConId || peek().Kind == TokenKind::QConId) {
    D->ImportModule = advance().Text;
  } else {
    Diag.error(currentLoc(), "expected module name in import");
    return D;
  }

  // 'qualified' can also appear after module name (ImportQualifiedPost).
  if (!D->ImportQualified)
    D->ImportQualified = consume(TokenKind::KW_qualified);

  if (consume(TokenKind::KW_as)) {
    D->ImportAs = advance().Text;
  }

  if (peek().Kind == TokenKind::KW_hiding || peek().Kind == TokenKind::LParen) {
    ast::ImportSpec Spec;
    Spec.Hiding = consume(TokenKind::KW_hiding);
    if (consume(TokenKind::LParen)) {
      while (peek().Kind != TokenKind::RParen && !atEnd()) {
        if (peek().Kind == TokenKind::VarId ||
            peek().Kind == TokenKind::ConId) {
          Spec.Names.push_back(advance().Text);
          if (consume(TokenKind::LParen)) {
            // Skip sub-list like Foo(..)
            while (peek().Kind != TokenKind::RParen && !atEnd())
              advance();
            consume(TokenKind::RParen);
          }
        } else if (peek().Kind == TokenKind::LParen) {
          advance();
          if (peek().Kind == TokenKind::VarSym ||
              peek().Kind == TokenKind::ConSym) {
            Spec.Names.push_back(advance().Text);
          }
          consume(TokenKind::RParen);
        } else {
          advance();
        }
        if (!consume(TokenKind::Comma))
          break;
      }
      consume(TokenKind::RParen);
    }
    D->ImportSpecs = Spec;
  }

  return D;
}

ast::DeclPtr Parser::parseDefaultDecl() {
  auto D = std::make_shared<ast::Decl>();
  D->Kind = ast::DeclKind::DefaultDecl;
  D->Loc = currentLoc();
  expect(TokenKind::KW_default);
  if (consume(TokenKind::LParen)) {
    while (peek().Kind != TokenKind::RParen && !atEnd()) {
      advance();
      consume(TokenKind::Comma);
    }
    consume(TokenKind::RParen);
  }
  return D;
}

//===----------------------------------------------------------------------===//
// Type parsing
//===----------------------------------------------------------------------===//

ast::TypeExprPtr Parser::parseType() {
  // context => type
  // Check for context by looking ahead for =>
  size_t Save = Pos;
  bool HasContext = false;
  int Depth = 0;
  for (size_t I = Pos; I < Toks.size() && I < Pos + 50; ++I) {
    if (Toks[I].Kind == TokenKind::LParen)
      ++Depth;
    if (Toks[I].Kind == TokenKind::RParen)
      --Depth;
    if (Depth < 0)
      break;
    if (Depth == 0 && Toks[I].Kind == TokenKind::FatArrow) {
      HasContext = true;
      break;
    }
    if (Toks[I].Kind == TokenKind::Equals || Toks[I].Kind == TokenKind::KW_where)
      break;
  }

  if (HasContext) {
    auto Ctx = std::make_shared<ast::TypeExpr>();
    Ctx->Kind = ast::TypeExprKind::TyContext;
    Ctx->Loc = currentLoc();
    // Parse constraints.
    if (peek().Kind == TokenKind::LParen) {
      advance();
      while (peek().Kind != TokenKind::RParen && !atEnd()) {
        auto C = parseTypeApp();
        if (C)
          Ctx->Constraints.push_back(C);
        if (!consume(TokenKind::Comma))
          break;
      }
      consume(TokenKind::RParen);
    } else {
      auto C = parseTypeApp();
      if (C)
        Ctx->Constraints.push_back(C);
    }
    expect(TokenKind::FatArrow);
    Ctx->Inner = parseType();
    return Ctx;
  }

  // forall a b . type
  if (peek().Kind == TokenKind::KW_forall) {
    auto FA = std::make_shared<ast::TypeExpr>();
    FA->Kind = ast::TypeExprKind::TyForall;
    FA->Loc = currentLoc();
    advance();
    while (peek().Kind == TokenKind::VarId)
      FA->ForallVars.push_back(advance().Text);
    expect(TokenKind::Dot);
    FA->Inner = parseType();
    return FA;
  }

  // btype -> btype
  auto Left = parseTypeApp();
  if (peek().Kind == TokenKind::Arrow) {
    advance();
    auto Right = parseType();
    return ast::TypeExpr::makeFun(Left, Right);
  }
  return Left;
}

ast::TypeExprPtr Parser::parseTypeApp() {
  auto T = parseTypeAtom();
  if (!T)
    return nullptr;

  while (peek().Kind == TokenKind::ConId || peek().Kind == TokenKind::VarId ||
         peek().Kind == TokenKind::QConId || peek().Kind == TokenKind::LParen ||
         peek().Kind == TokenKind::LBracket) {
    auto Arg = parseTypeAtom();
    if (!Arg)
      break;
    T = ast::TypeExpr::makeApp(T, Arg);
  }
  return T;
}

ast::TypeExprPtr Parser::parseTypeAtom() {
  SourceLocation Loc = currentLoc();

  if (peek().Kind == TokenKind::ConId || peek().Kind == TokenKind::QConId) {
    return ast::TypeExpr::makeCon(Loc, advance().Text);
  }

  if (peek().Kind == TokenKind::VarId) {
    return ast::TypeExpr::makeVar(Loc, advance().Text);
  }

  if (peek().Kind == TokenKind::LParen) {
    advance();
    if (peek().Kind == TokenKind::RParen) {
      advance();
      return ast::TypeExpr::makeCon(Loc, "()");
    }

    // Could be tuple or parenthesized type or (->).
    if (peek().Kind == TokenKind::Arrow) {
      advance();
      expect(TokenKind::RParen);
      return ast::TypeExpr::makeCon(Loc, "->");
    }

    auto First = parseType();
    if (peek().Kind == TokenKind::Comma) {
      // Tuple type.
      std::vector<ast::TypeExprPtr> Elems;
      Elems.push_back(First);
      while (consume(TokenKind::Comma))
        Elems.push_back(parseType());
      expect(TokenKind::RParen);
      return ast::TypeExpr::makeTuple(Loc, std::move(Elems));
    }
    expect(TokenKind::RParen);
    auto Paren = std::make_shared<ast::TypeExpr>();
    Paren->Kind = ast::TypeExprKind::TyParen;
    Paren->Loc = Loc;
    Paren->Inner = First;
    return Paren;
  }

  if (peek().Kind == TokenKind::LBracket) {
    advance();
    if (peek().Kind == TokenKind::RBracket) {
      advance();
      return ast::TypeExpr::makeCon(Loc, "[]");
    }
    auto Elem = parseType();
    expect(TokenKind::RBracket);
    return ast::TypeExpr::makeList(Loc, Elem);
  }

  return nullptr;
}

//===----------------------------------------------------------------------===//
// Expression parsing
//===----------------------------------------------------------------------===//

ast::ExprPtr Parser::parseExpr() {
  auto E = parseInfixExpr();
  if (!E)
    return nullptr;

  // Type annotation: e :: t
  if (peek().Kind == TokenKind::DblColon) {
    advance();
    auto TE = std::make_shared<ast::Expr>();
    TE->Kind = ast::ExprKind::TypeSig;
    TE->Loc = E->Loc;
    TE->Children.push_back(E);
    TE->TypeAnnot = parseType();
    return TE;
  }

  return E;
}

ast::ExprPtr Parser::parseInfixExpr() {
  auto Left = parsePrefixExpr();
  if (!Left)
    return nullptr;

  // Infix operators and backtick-applied functions.
  while (true) {
    std::string Op;
    bool IsBacktick = false;

    if (peek().Kind == TokenKind::VarSym ||
        peek().Kind == TokenKind::ConSym ||
        peek().Kind == TokenKind::QVarSym ||
        peek().Kind == TokenKind::QConSym) {
      Op = peek().Text;
      advance();
    } else if (peek().Kind == TokenKind::Backtick) {
      advance();
      if (peek().Kind == TokenKind::VarId ||
          peek().Kind == TokenKind::ConId) {
        Op = advance().Text;
        expect(TokenKind::Backtick);
        IsBacktick = true;
      } else {
        // Error recovery.
        break;
      }
    } else {
      break;
    }

    auto Right = parsePrefixExpr();
    if (!Right) {
      Diag.error(currentLoc(), "expected expression after operator '" + Op + "'");
      return Left;
    }

    auto Infix = std::make_shared<ast::Expr>();
    Infix->Kind = ast::ExprKind::InfixApp;
    Infix->Loc = Left->Loc;
    Infix->OpName = Op;
    Infix->Children.push_back(Left);
    Infix->Children.push_back(Right);
    Left = Infix;
  }

  return Left;
}

ast::ExprPtr Parser::parsePrefixExpr() {
  // Negation.
  if (peek().Kind == TokenKind::VarSym && peek().Text == "-") {
    SourceLocation Loc = currentLoc();
    advance();
    auto E = parseFexp();
    auto Neg = std::make_shared<ast::Expr>();
    Neg->Kind = ast::ExprKind::Neg;
    Neg->Loc = Loc;
    Neg->Children.push_back(E);
    return Neg;
  }
  return parseFexp();
}

ast::ExprPtr Parser::parseFexp() {
  auto Fn = parseAexp();
  if (!Fn)
    return nullptr;

  // Function application: f a b c ...
  while (true) {
    // Check if next token can start an aexp.
    auto K = peek().Kind;
    if (K == TokenKind::VarId || K == TokenKind::ConId ||
        K == TokenKind::QVarId || K == TokenKind::QConId ||
        K == TokenKind::IntegerLit || K == TokenKind::FloatLit ||
        K == TokenKind::CharLit || K == TokenKind::StringLit ||
        K == TokenKind::LParen || K == TokenKind::LBracket) {
      auto Arg = parseAexp();
      if (!Arg)
        break;
      Fn = ast::Expr::makeApp(Fn, Arg);
    } else {
      break;
    }
  }

  return Fn;
}

ast::ExprPtr Parser::parseAexp() {
  SourceLocation Loc = currentLoc();

  // Lambda.
  if (peek().Kind == TokenKind::Backslash)
    return parseLambda();

  // Let.
  if (peek().Kind == TokenKind::KW_let)
    return parseLet();

  // If.
  if (peek().Kind == TokenKind::KW_if)
    return parseIf();

  // Case.
  if (peek().Kind == TokenKind::KW_case)
    return parseCase();

  // Do.
  if (peek().Kind == TokenKind::KW_do)
    return parseDo();

  // Variable.
  if (peek().Kind == TokenKind::VarId || peek().Kind == TokenKind::QVarId)
    return ast::Expr::makeVar(Loc, advance().Text);

  // Constructor.
  if (peek().Kind == TokenKind::ConId || peek().Kind == TokenKind::QConId)
    return ast::Expr::makeCon(Loc, advance().Text);

  // Integer literal.
  if (peek().Kind == TokenKind::IntegerLit) {
    long long V = peek().IntVal;
    advance();
    return ast::Expr::makeIntLit(Loc, V);
  }

  // Float literal.
  if (peek().Kind == TokenKind::FloatLit) {
    double V = peek().FloatVal;
    advance();
    return ast::Expr::makeFloatLit(Loc, V);
  }

  // Char literal.
  if (peek().Kind == TokenKind::CharLit) {
    char V = peek().CharVal;
    advance();
    return ast::Expr::makeCharLit(Loc, V);
  }

  // String literal.
  if (peek().Kind == TokenKind::StringLit) {
    std::string V = peek().StrVal;
    advance();
    return ast::Expr::makeStringLit(Loc, V);
  }

  // Parenthesized expression, tuple, or section.
  if (peek().Kind == TokenKind::LParen) {
    advance();

    // Unit: ()
    if (peek().Kind == TokenKind::RParen) {
      advance();
      return ast::Expr::makeCon(Loc, "()");
    }

    // Operator section: (op) used as a variable.
    if (peek().Kind == TokenKind::VarSym || peek().Kind == TokenKind::ConSym) {
      std::string Op = advance().Text;
      if (peek().Kind == TokenKind::RParen) {
        advance();
        return ast::Expr::makeVar(Loc, Op);
      }
      // Right section: (op expr)
      auto E = parseExpr();
      expect(TokenKind::RParen);
      // Desugar as a lambda.
      auto Param = ast::Pat::makeVar(Loc, "$x");
      auto Var = ast::Expr::makeVar(Loc, "$x");
      auto OpVar = ast::Expr::makeVar(Loc, Op);
      auto App1 = ast::Expr::makeApp(OpVar, Var);
      auto App2 = ast::Expr::makeApp(App1, E);
      return ast::Expr::makeLambda(Loc, {Param}, App2);
    }

    auto First = parseExpr();

    // Tuple.
    if (peek().Kind == TokenKind::Comma) {
      std::vector<ast::ExprPtr> Elems;
      Elems.push_back(First);
      while (consume(TokenKind::Comma))
        Elems.push_back(parseExpr());
      expect(TokenKind::RParen);
      return ast::Expr::makeTuple(Loc, std::move(Elems));
    }

    expect(TokenKind::RParen);
    auto Paren = std::make_shared<ast::Expr>();
    Paren->Kind = ast::ExprKind::Paren;
    Paren->Loc = Loc;
    Paren->Children.push_back(First);
    return Paren;
  }

  // List literal or list comprehension.
  if (peek().Kind == TokenKind::LBracket) {
    advance();

    if (peek().Kind == TokenKind::RBracket) {
      advance();
      return ast::Expr::makeList(Loc, {});
    }

    auto First = parseExpr();

    // List comprehension: [e | quals]
    if (peek().Kind == TokenKind::Pipe) {
      advance();
      auto LC = std::make_shared<ast::Expr>();
      LC->Kind = ast::ExprKind::ListComp;
      LC->Loc = Loc;
      LC->Children.push_back(First);

      while (true) {
        ast::Qual Q;
        // Try to detect generator: pat <- expr
        size_t Save = Pos;
        bool IsGen = false;
        // Heuristic: look for <- in the next few tokens.
        for (size_t I = Pos; I < Toks.size() && I < Pos + 20; ++I) {
          if (Toks[I].Kind == TokenKind::LArrow) {
            IsGen = true;
            break;
          }
          if (Toks[I].Kind == TokenKind::Comma ||
              Toks[I].Kind == TokenKind::RBracket)
            break;
        }

        if (IsGen) {
          Q.Kind = ast::Qual::QGenerator;
          Q.GenPat = parsePat();
          expect(TokenKind::LArrow);
          Q.GenExpr = parseExpr();
        } else if (peek().Kind == TokenKind::KW_let) {
          advance();
          Q.Kind = ast::Qual::QLet;
          Q.LetBinds = parseLocalDecls();
        } else {
          Q.Kind = ast::Qual::QGuard;
          Q.GenExpr = parseExpr();
        }

        LC->Quals.push_back(Q);
        if (!consume(TokenKind::Comma))
          break;
      }

      expect(TokenKind::RBracket);
      return LC;
    }

    // Arithmetic sequence: [e1..] or [e1..e2] or [e1,e2..e3]
    if (peek().Kind == TokenKind::DotDot) {
      advance();
      auto AS = std::make_shared<ast::Expr>();
      AS->Kind = ast::ExprKind::ArithSeq;
      AS->Loc = Loc;
      AS->Children.push_back(First);
      if (peek().Kind != TokenKind::RBracket) {
        AS->Children.push_back(parseExpr());
      }
      expect(TokenKind::RBracket);
      return AS;
    }

    // Regular list.
    std::vector<ast::ExprPtr> Elems;
    Elems.push_back(First);

    if (peek().Kind == TokenKind::Comma) {
      while (consume(TokenKind::Comma)) {
        // Check for [e1,e2..e3]
        if (Elems.size() == 1 && peek().Kind != TokenKind::RBracket) {
          auto Second = parseExpr();
          if (peek().Kind == TokenKind::DotDot) {
            advance();
            auto AS = std::make_shared<ast::Expr>();
            AS->Kind = ast::ExprKind::ArithSeq;
            AS->Loc = Loc;
            AS->Children.push_back(First);
            AS->Children.push_back(Second);
            if (peek().Kind != TokenKind::RBracket)
              AS->Children.push_back(parseExpr());
            expect(TokenKind::RBracket);
            return AS;
          }
          Elems.push_back(Second);
        } else if (peek().Kind != TokenKind::RBracket) {
          Elems.push_back(parseExpr());
        }
      }
    }

    expect(TokenKind::RBracket);
    return ast::Expr::makeList(Loc, std::move(Elems));
  }

  return nullptr;
}

ast::ExprPtr Parser::parseLambda() {
  SourceLocation Loc = currentLoc();
  expect(TokenKind::Backslash);

  std::vector<ast::PatPtr> Params;
  while (peek().Kind != TokenKind::Arrow && !atEnd()) {
    auto P = parsePatAtom();
    if (!P)
      break;
    Params.push_back(P);
  }

  expect(TokenKind::Arrow);
  auto Body = parseExpr();
  return ast::Expr::makeLambda(Loc, std::move(Params), Body);
}

ast::ExprPtr Parser::parseLet() {
  SourceLocation Loc = currentLoc();
  expect(TokenKind::KW_let);

  auto LE = std::make_shared<ast::Expr>();
  LE->Kind = ast::ExprKind::Let;
  LE->Loc = Loc;
  LE->LetBinds = parseLocalDecls();
  expect(TokenKind::KW_in);
  LE->Children.push_back(parseExpr());
  return LE;
}

ast::ExprPtr Parser::parseIf() {
  SourceLocation Loc = currentLoc();
  expect(TokenKind::KW_if);

  auto Cond = parseExpr();
  expect(TokenKind::KW_then);
  auto Then = parseExpr();
  expect(TokenKind::KW_else);
  auto Else = parseExpr();
  return ast::Expr::makeIf(Loc, Cond, Then, Else);
}

ast::ExprPtr Parser::parseCase() {
  SourceLocation Loc = currentLoc();
  expect(TokenKind::KW_case);

  auto Scrutinee = parseExpr();
  expect(TokenKind::KW_of);

  auto CE = std::make_shared<ast::Expr>();
  CE->Kind = ast::ExprKind::Case;
  CE->Loc = Loc;
  CE->Children.push_back(Scrutinee);

  bool InBlock = enterBlock();
  while (!atEnd() && peek().Kind != TokenKind::VRBrace &&
         peek().Kind != TokenKind::RBrace) {
    CE->Alts.push_back(parseAlt());
    blockSep();
  }
  if (InBlock)
    exitBlock();

  return CE;
}

ast::Alt Parser::parseAlt() {
  ast::Alt A;
  A.Pattern = parsePat();

  if (peek().Kind == TokenKind::Pipe) {
    // Guarded alternative.
    while (consume(TokenKind::Pipe)) {
      ast::Guard G;
      G.Cond = parseInfixExpr();
      expect(TokenKind::Arrow);
      G.Body = parseExpr();
      A.Guards.push_back(G);
    }
  } else {
    expect(TokenKind::Arrow);
    A.Body = parseExpr();
  }

  A.WhereBinds = parseWhereClause();
  return A;
}

ast::ExprPtr Parser::parseDo() {
  SourceLocation Loc = currentLoc();
  expect(TokenKind::KW_do);

  auto DE = std::make_shared<ast::Expr>();
  DE->Kind = ast::ExprKind::Do;
  DE->Loc = Loc;

  bool InBlock = enterBlock();
  while (!atEnd() && peek().Kind != TokenKind::VRBrace &&
         peek().Kind != TokenKind::RBrace) {
    ast::Stmt S;

    // Try to detect bind: pat <- expr
    size_t Save = Pos;
    bool IsBind = false;
    for (size_t I = Pos; I < Toks.size() && I < Pos + 30; ++I) {
      if (Toks[I].Kind == TokenKind::LArrow) {
        IsBind = true;
        break;
      }
      if (Toks[I].Kind == TokenKind::VSemicolon ||
          Toks[I].Kind == TokenKind::Semicolon ||
          Toks[I].Kind == TokenKind::VRBrace ||
          Toks[I].Kind == TokenKind::RBrace)
        break;
    }

    if (peek().Kind == TokenKind::KW_let) {
      advance();
      S.Kind = ast::Stmt::LetStmt;
      S.LetBinds = parseLocalDecls();
    } else if (IsBind) {
      S.Kind = ast::Stmt::Bind;
      S.BindPat = parsePat();
      expect(TokenKind::LArrow);
      S.StmtExpr = parseExpr();
    } else {
      S.Kind = ast::Stmt::NoBind;
      S.StmtExpr = parseExpr();
    }

    DE->Stmts.push_back(S);
    blockSep();
  }
  if (InBlock)
    exitBlock();

  return DE;
}

//===----------------------------------------------------------------------===//
// Pattern parsing
//===----------------------------------------------------------------------===//

ast::PatPtr Parser::parsePat() {
  auto P = parsePatAtom();
  if (!P)
    return nullptr;

  // Constructor application: Con p1 p2 ...
  if (P->Kind == ast::PatKind::PCon || P->Kind == ast::PatKind::PVar) {
    bool IsCon = P->Kind == ast::PatKind::PCon;
    // If it's a ConId, it might have arguments.
    if (IsCon) {
      while (peek().Kind == TokenKind::VarId ||
             peek().Kind == TokenKind::ConId ||
             peek().Kind == TokenKind::IntegerLit ||
             peek().Kind == TokenKind::StringLit ||
             peek().Kind == TokenKind::CharLit ||
             peek().Kind == TokenKind::KW_underscore ||
             peek().Kind == TokenKind::LParen ||
             peek().Kind == TokenKind::LBracket) {
        auto Arg = parsePatAtom();
        if (!Arg)
          break;
        P->Children.push_back(Arg);
      }
    }
  }

  // As-pattern: var@pat
  // (handled in patAtom for simplicity)

  return P;
}

ast::PatPtr Parser::parsePatAtom() {
  SourceLocation Loc = currentLoc();

  // Wildcard.
  if (peek().Kind == TokenKind::KW_underscore) {
    advance();
    return ast::Pat::makeWild(Loc);
  }

  // Variable.
  if (peek().Kind == TokenKind::VarId) {
    std::string Name = advance().Text;
    // Check for as-pattern.
    if (peek().Kind == TokenKind::At) {
      advance();
      auto Inner = parsePatAtom();
      auto As = std::make_shared<ast::Pat>();
      As->Kind = ast::PatKind::PAs;
      As->Loc = Loc;
      As->Name = Name;
      As->Children.push_back(Inner);
      return As;
    }
    return ast::Pat::makeVar(Loc, Name);
  }

  // Constructor (no args at this level).
  if (peek().Kind == TokenKind::ConId || peek().Kind == TokenKind::QConId) {
    std::string Name = advance().Text;
    return ast::Pat::makeCon(Loc, Name, {});
  }

  // Integer literal.
  if (peek().Kind == TokenKind::IntegerLit) {
    long long V = peek().IntVal;
    advance();
    return ast::Pat::makeIntLit(Loc, V);
  }

  // String literal.
  if (peek().Kind == TokenKind::StringLit) {
    std::string V = peek().StrVal;
    advance();
    return ast::Pat::makeStringLit(Loc, V);
  }

  // Char literal.
  if (peek().Kind == TokenKind::CharLit) {
    auto P = std::make_shared<ast::Pat>();
    P->Kind = ast::PatKind::PLit;
    P->Loc = Loc;
    P->CharVal = peek().CharVal;
    P->IntVal = static_cast<long long>(static_cast<unsigned char>(peek().CharVal));
    P->LitKind = ast::Pat::LitChar;
    advance();
    return P;
  }

  // Negative literal.
  if (peek().Kind == TokenKind::VarSym && peek().Text == "-") {
    advance();
    if (peek().Kind == TokenKind::IntegerLit) {
      long long V = -peek().IntVal;
      advance();
      return ast::Pat::makeIntLit(Loc, V);
    }
  }

  // Parenthesized pattern or tuple pattern.
  if (peek().Kind == TokenKind::LParen) {
    advance();
    if (peek().Kind == TokenKind::RParen) {
      advance();
      return ast::Pat::makeCon(Loc, "()", {});
    }

    auto First = parsePat();
    if (peek().Kind == TokenKind::Comma) {
      std::vector<ast::PatPtr> Elems;
      Elems.push_back(First);
      while (consume(TokenKind::Comma))
        Elems.push_back(parsePat());
      expect(TokenKind::RParen);
      return ast::Pat::makeTuple(Loc, std::move(Elems));
    }
    expect(TokenKind::RParen);
    auto Paren = std::make_shared<ast::Pat>();
    Paren->Kind = ast::PatKind::PParen;
    Paren->Loc = Loc;
    Paren->Children.push_back(First);
    return Paren;
  }

  // List pattern.
  if (peek().Kind == TokenKind::LBracket) {
    advance();
    if (peek().Kind == TokenKind::RBracket) {
      advance();
      return ast::Pat::makeList(Loc, {});
    }
    std::vector<ast::PatPtr> Elems;
    Elems.push_back(parsePat());
    while (consume(TokenKind::Comma))
      Elems.push_back(parsePat());
    expect(TokenKind::RBracket);
    return ast::Pat::makeList(Loc, std::move(Elems));
  }

  return nullptr;
}

//===----------------------------------------------------------------------===//
// Guard and where clause parsing
//===----------------------------------------------------------------------===//

std::vector<ast::Guard> Parser::parseGuards() {
  std::vector<ast::Guard> Guards;
  while (consume(TokenKind::Pipe)) {
    ast::Guard G;
    G.Cond = parseInfixExpr();
    expect(TokenKind::Equals);
    G.Body = parseExpr();
    Guards.push_back(G);
  }
  return Guards;
}

std::vector<ast::DeclPtr> Parser::parseWhereClause() {
  if (!consume(TokenKind::KW_where))
    return {};
  return parseLocalDecls();
}

std::vector<ast::DeclPtr> Parser::parseLocalDecls() {
  std::vector<ast::DeclPtr> Decls;
  bool InBlock = enterBlock();

  while (!atEnd() && peek().Kind != TokenKind::VRBrace &&
         peek().Kind != TokenKind::RBrace &&
         peek().Kind != TokenKind::KW_in) {
    while (blockSep())
      ;
    if (atEnd() || peek().Kind == TokenKind::VRBrace ||
        peek().Kind == TokenKind::RBrace || peek().Kind == TokenKind::KW_in)
      break;

    auto D = parseDecl();
    if (D)
      Decls.push_back(D);
    else
      break;
  }

  if (InBlock)
    exitBlock();
  return Decls;
}

} // namespace hlc
