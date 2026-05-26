//===--- AST.h - Haskell Abstract Syntax Tree -------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Defines the AST node types for the Haskell frontend.
//
//===----------------------------------------------------------------------===//

#ifndef HLC_AST_AST_H
#define HLC_AST_AST_H

#include "hlc/Basic/SourceLocation.h"
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace hlc {
namespace ast {

// Forward declarations.
struct Expr;
struct Pat;
struct TypeExpr;
struct Decl;

using ExprPtr = std::shared_ptr<Expr>;
using PatPtr = std::shared_ptr<Pat>;
using TypeExprPtr = std::shared_ptr<TypeExpr>;
using DeclPtr = std::shared_ptr<Decl>;

//===----------------------------------------------------------------------===//
// Type expressions (surface syntax)
//===----------------------------------------------------------------------===//

enum class TypeExprKind {
  TyCon,     // Type constructor: Int, Bool, Maybe
  TyVar,     // Type variable: a, b
  TyApp,     // Application: Maybe Int
  TyFun,     // Function arrow: a -> b
  TyList,    // List type: [a]
  TyTuple,   // Tuple type: (a, b)
  TyParen,   // Parenthesized: (a)
  TyForall,  // Forall: forall a. ...
  TyContext, // Context: (Show a) => a -> String
};

struct TypeExpr {
  TypeExprKind Kind;
  SourceLocation Loc;

  // TyCon / TyVar name.
  std::string Name;

  // TyApp, TyFun children; TyList, TyTuple elements.
  std::vector<TypeExprPtr> Children;

  // TyForall bound variables.
  std::vector<std::string> ForallVars;

  // TyContext constraints.
  std::vector<TypeExprPtr> Constraints;

  // The underlying type for TyContext, TyForall, TyParen.
  TypeExprPtr Inner;

  static TypeExprPtr makeCon(SourceLocation L, const std::string &N) {
    auto T = std::make_shared<TypeExpr>();
    T->Kind = TypeExprKind::TyCon;
    T->Loc = L;
    T->Name = N;
    return T;
  }

  static TypeExprPtr makeVar(SourceLocation L, const std::string &N) {
    auto T = std::make_shared<TypeExpr>();
    T->Kind = TypeExprKind::TyVar;
    T->Loc = L;
    T->Name = N;
    return T;
  }

  static TypeExprPtr makeFun(TypeExprPtr From, TypeExprPtr To) {
    auto T = std::make_shared<TypeExpr>();
    T->Kind = TypeExprKind::TyFun;
    T->Loc = From->Loc;
    T->Children.push_back(std::move(From));
    T->Children.push_back(std::move(To));
    return T;
  }

  static TypeExprPtr makeApp(TypeExprPtr Fun, TypeExprPtr Arg) {
    auto T = std::make_shared<TypeExpr>();
    T->Kind = TypeExprKind::TyApp;
    T->Loc = Fun->Loc;
    T->Children.push_back(std::move(Fun));
    T->Children.push_back(std::move(Arg));
    return T;
  }

  static TypeExprPtr makeList(SourceLocation L, TypeExprPtr Elem) {
    auto T = std::make_shared<TypeExpr>();
    T->Kind = TypeExprKind::TyList;
    T->Loc = L;
    T->Children.push_back(std::move(Elem));
    return T;
  }

  static TypeExprPtr makeTuple(SourceLocation L,
                               std::vector<TypeExprPtr> Elems) {
    auto T = std::make_shared<TypeExpr>();
    T->Kind = TypeExprKind::TyTuple;
    T->Loc = L;
    T->Children = std::move(Elems);
    return T;
  }
};

//===----------------------------------------------------------------------===//
// Patterns
//===----------------------------------------------------------------------===//

enum class PatKind {
  PVar,      // x
  PCon,      // Just x
  PLit,      // 42, 'a', "hello"
  PWild,     // _
  PTuple,    // (x, y)
  PList,     // [x, y]
  PAs,       // x@pat
  PParen,    // (pat)
  PNeg,      // -42 (negative literal)
};

struct Pat {
  PatKind Kind;
  SourceLocation Loc;

  std::string Name; // PVar name, PCon constructor name
  std::vector<PatPtr> Children;

  // For PLit: the literal value.
  long long IntVal = 0;
  double FloatVal = 0.0;
  std::string StrVal;
  char CharVal = 0;
  enum LitType { LitInt, LitFloat, LitChar, LitString } LitKind = LitInt;

  static PatPtr makeVar(SourceLocation L, const std::string &N) {
    auto P = std::make_shared<Pat>();
    P->Kind = PatKind::PVar;
    P->Loc = L;
    P->Name = N;
    return P;
  }

  static PatPtr makeWild(SourceLocation L) {
    auto P = std::make_shared<Pat>();
    P->Kind = PatKind::PWild;
    P->Loc = L;
    return P;
  }

  static PatPtr makeCon(SourceLocation L, const std::string &N,
                        std::vector<PatPtr> Args) {
    auto P = std::make_shared<Pat>();
    P->Kind = PatKind::PCon;
    P->Loc = L;
    P->Name = N;
    P->Children = std::move(Args);
    return P;
  }

  static PatPtr makeIntLit(SourceLocation L, long long V) {
    auto P = std::make_shared<Pat>();
    P->Kind = PatKind::PLit;
    P->Loc = L;
    P->IntVal = V;
    P->LitKind = LitInt;
    return P;
  }

  static PatPtr makeStringLit(SourceLocation L, const std::string &V) {
    auto P = std::make_shared<Pat>();
    P->Kind = PatKind::PLit;
    P->Loc = L;
    P->StrVal = V;
    P->LitKind = LitString;
    return P;
  }

  static PatPtr makeTuple(SourceLocation L, std::vector<PatPtr> Elems) {
    auto P = std::make_shared<Pat>();
    P->Kind = PatKind::PTuple;
    P->Loc = L;
    P->Children = std::move(Elems);
    return P;
  }

  static PatPtr makeList(SourceLocation L, std::vector<PatPtr> Elems) {
    auto P = std::make_shared<Pat>();
    P->Kind = PatKind::PList;
    P->Loc = L;
    P->Children = std::move(Elems);
    return P;
  }
};

//===----------------------------------------------------------------------===//
// Expressions
//===----------------------------------------------------------------------===//

enum class ExprKind {
  Var,      // variable reference
  Con,      // constructor
  Lit,      // literal
  App,      // function application
  InfixApp, // infix application: a `op` b
  Neg,      // negation: -e
  Lambda,   // \x -> e
  Let,      // let ... in e
  If,       // if e1 then e2 else e3
  Case,     // case e of { alts }
  Do,       // do { stmts }
  Tuple,    // (e1, e2, ...)
  List,     // [e1, e2, ...]
  ArithSeq, // [e1..e2] or [e1,e2..e3]
  Section,  // (op e) or (e op)
  Paren,    // (e)
  TypeSig,  // e :: t
  ListComp, // [e | quals]
  Where,    // expression with where clause
};

struct Guard {
  ExprPtr Cond;
  ExprPtr Body;
};

struct Alt {
  PatPtr Pattern;
  ExprPtr Body;
  std::vector<Guard> Guards;
  std::vector<DeclPtr> WhereBinds;
};

struct Stmt {
  enum StmtKind { Bind, NoBind, LetStmt };
  StmtKind Kind;
  PatPtr BindPat;  // For Bind: pat <- expr
  ExprPtr StmtExpr;
  std::vector<DeclPtr> LetBinds; // For LetStmt
};

struct Qual {
  enum QualKind { QGenerator, QGuard, QLet };
  QualKind Kind;
  PatPtr GenPat;
  ExprPtr GenExpr;
  std::vector<DeclPtr> LetBinds;
};

struct Expr {
  ExprKind Kind;
  SourceLocation Loc;

  // Var / Con name.
  std::string Name;

  // Literal data.
  long long IntVal = 0;
  double FloatVal = 0.0;
  std::string StrVal;
  char CharVal = 0;
  enum LitType { LitInt, LitFloat, LitChar, LitString } LitKind = LitInt;

  // Children (App: [func, arg]; InfixApp: [lhs, op, rhs]; etc.)
  std::vector<ExprPtr> Children;

  // Lambda parameters.
  std::vector<PatPtr> LamParams;

  // Case alternatives.
  std::vector<Alt> Alts;

  // Do statements.
  std::vector<Stmt> Stmts;

  // List comprehension qualifiers.
  std::vector<Qual> Quals;

  // Let bindings.
  std::vector<DeclPtr> LetBinds;

  // Where bindings.
  std::vector<DeclPtr> WhereBinds;

  // Type annotation.
  TypeExprPtr TypeAnnot;

  // InfixApp operator name.
  std::string OpName;

  // Guards for guarded expressions.
  std::vector<Guard> Guards;

  static ExprPtr makeVar(SourceLocation L, const std::string &N) {
    auto E = std::make_shared<Expr>();
    E->Kind = ExprKind::Var;
    E->Loc = L;
    E->Name = N;
    return E;
  }

  static ExprPtr makeCon(SourceLocation L, const std::string &N) {
    auto E = std::make_shared<Expr>();
    E->Kind = ExprKind::Con;
    E->Loc = L;
    E->Name = N;
    return E;
  }

  static ExprPtr makeIntLit(SourceLocation L, long long V) {
    auto E = std::make_shared<Expr>();
    E->Kind = ExprKind::Lit;
    E->Loc = L;
    E->IntVal = V;
    E->LitKind = LitInt;
    return E;
  }

  static ExprPtr makeFloatLit(SourceLocation L, double V) {
    auto E = std::make_shared<Expr>();
    E->Kind = ExprKind::Lit;
    E->Loc = L;
    E->FloatVal = V;
    E->LitKind = LitFloat;
    return E;
  }

  static ExprPtr makeCharLit(SourceLocation L, char V) {
    auto E = std::make_shared<Expr>();
    E->Kind = ExprKind::Lit;
    E->Loc = L;
    E->CharVal = V;
    E->LitKind = LitChar;
    return E;
  }

  static ExprPtr makeStringLit(SourceLocation L, const std::string &V) {
    auto E = std::make_shared<Expr>();
    E->Kind = ExprKind::Lit;
    E->Loc = L;
    E->StrVal = V;
    E->LitKind = LitString;
    return E;
  }

  static ExprPtr makeApp(ExprPtr Fn, ExprPtr Arg) {
    auto E = std::make_shared<Expr>();
    E->Kind = ExprKind::App;
    E->Loc = Fn->Loc;
    E->Children.push_back(std::move(Fn));
    E->Children.push_back(std::move(Arg));
    return E;
  }

  static ExprPtr makeLambda(SourceLocation L, std::vector<PatPtr> Params,
                            ExprPtr Body) {
    auto E = std::make_shared<Expr>();
    E->Kind = ExprKind::Lambda;
    E->Loc = L;
    E->LamParams = std::move(Params);
    E->Children.push_back(std::move(Body));
    return E;
  }

  static ExprPtr makeIf(SourceLocation L, ExprPtr Cond, ExprPtr Then,
                        ExprPtr Else) {
    auto E = std::make_shared<Expr>();
    E->Kind = ExprKind::If;
    E->Loc = L;
    E->Children.push_back(std::move(Cond));
    E->Children.push_back(std::move(Then));
    E->Children.push_back(std::move(Else));
    return E;
  }

  static ExprPtr makeTuple(SourceLocation L, std::vector<ExprPtr> Elems) {
    auto E = std::make_shared<Expr>();
    E->Kind = ExprKind::Tuple;
    E->Loc = L;
    E->Children = std::move(Elems);
    return E;
  }

  static ExprPtr makeList(SourceLocation L, std::vector<ExprPtr> Elems) {
    auto E = std::make_shared<Expr>();
    E->Kind = ExprKind::List;
    E->Loc = L;
    E->Children = std::move(Elems);
    return E;
  }
};

//===----------------------------------------------------------------------===//
// Declarations
//===----------------------------------------------------------------------===//

enum class DeclKind {
  TypeSig,     // f :: Int -> Int
  FunBind,     // f x = x + 1  (one equation)
  PatBind,     // x = 42
  DataDecl,    // data Maybe a = Nothing | Just a
  TypeAlias,   // type String = [Char]
  NewtypeDecl, // newtype Identity a = Identity a
  ClassDecl,   // class Eq a where ...
  InstDecl,    // instance Eq Int where ...
  FixityDecl,  // infixl 6 +
  ImportDecl,  // import Data.List
  DefaultDecl, // default (Integer, Double)
  ForeignDecl, // foreign import ...
};

struct ConDecl {
  std::string Name;
  std::vector<TypeExprPtr> Fields;
  SourceLocation Loc;
};

struct ClassConstraint {
  std::string ClassName;
  std::vector<TypeExprPtr> Args;
};

struct MatchEq {
  std::vector<PatPtr> Pats;
  ExprPtr Body;
  std::vector<Guard> Guards;
  std::vector<DeclPtr> WhereBinds;
};

struct ImportSpec {
  bool Hiding = false;
  std::vector<std::string> Names;
};

struct Decl {
  DeclKind Kind;
  SourceLocation Loc;

  // TypeSig / FunBind / PatBind: the name.
  std::string Name;

  // TypeSig: the type.
  TypeExprPtr Signature;

  // FunBind: the equations.
  std::vector<MatchEq> Equations;

  // PatBind: the pattern and RHS.
  PatPtr BindPat;
  ExprPtr BindRHS;
  std::vector<Guard> Guards;
  std::vector<DeclPtr> WhereBinds;

  // DataDecl / NewtypeDecl: type variables and constructors.
  std::vector<std::string> TypeParams;
  std::vector<ConDecl> Constructors;
  std::vector<std::string> Deriving;

  // TypeAlias: the aliased type.
  TypeExprPtr AliasedType;

  // ClassDecl: class name, type var, superclass constraints, methods.
  std::string ClassName;
  std::vector<std::string> ClassVars;
  std::vector<ClassConstraint> Supers;
  std::vector<DeclPtr> Methods; // Type sigs and default implementations

  // InstDecl: class name, instance type, method implementations.
  std::string InstClassName;
  TypeExprPtr InstType;
  std::vector<DeclPtr> InstMethods;

  // FixityDecl.
  enum Assoc { AssocLeft, AssocRight, AssocNone };
  Assoc FixAssoc = AssocLeft;
  int FixPrec = 9;
  std::vector<std::string> FixOps;

  // ImportDecl.
  std::string ImportModule;
  bool ImportQualified = false;
  std::string ImportAs;
  std::optional<ImportSpec> ImportSpecs;
};

//===----------------------------------------------------------------------===//
// Module
//===----------------------------------------------------------------------===//

struct Export {
  std::string Name;
  bool ExportAll = false; // Name(..)
};

struct Module {
  std::string Name;
  SourceLocation Loc;
  std::vector<Export> Exports;
  std::vector<DeclPtr> Decls;
};

/// Dump a module AST to a string for debugging.
std::string dumpModule(const Module &M);

} // namespace ast
} // namespace hlc

#endif // HLC_AST_AST_H
