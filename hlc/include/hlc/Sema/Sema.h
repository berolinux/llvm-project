//===--- Sema.h - Haskell Semantic Analysis ---------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Hindley-Milner type inference and type checking for Haskell.
//
//===----------------------------------------------------------------------===//

#ifndef HLC_SEMA_SEMA_H
#define HLC_SEMA_SEMA_H

#include "hlc/AST/AST.h"
#include "hlc/Basic/Diagnostic.h"
#include <map>
#include <set>
#include <string>
#include <vector>

namespace hlc {

//===----------------------------------------------------------------------===//
// Internal type representation for type inference.
//===----------------------------------------------------------------------===//

enum class TyKind {
  TyVar,   // Unification variable or rigid variable.
  TyCon,   // Type constructor: Int, Bool, Char, IO, etc.
  TyApp,   // Application: f a
  TyFun,   // Function: a -> b
  TyTuple, // Tuple: (a, b)
  TyList,  // List: [a]
};

struct Ty;
using TyPtr = std::shared_ptr<Ty>;

struct Ty {
  TyKind Kind;
  std::string Name;        // TyVar / TyCon name
  std::vector<TyPtr> Args; // TyApp / TyTuple
  TyPtr Link;              // For union-find (TyVar only)
  int Id = 0;              // Unique id for TyVar

  static TyPtr makeVar(int Id, const std::string &Name = "");
  static TyPtr makeCon(const std::string &Name);
  static TyPtr makeFun(TyPtr From, TyPtr To);
  static TyPtr makeApp(TyPtr Fun, TyPtr Arg);
  static TyPtr makeTuple(std::vector<TyPtr> Elems);
  static TyPtr makeList(TyPtr Elem);
};

/// Find the representative of a type variable (path compression).
TyPtr find(TyPtr T);

/// Pretty-print a type.
std::string printType(TyPtr T);

//===----------------------------------------------------------------------===//
// Type environment and type class infrastructure.
//===----------------------------------------------------------------------===//

struct TypeScheme {
  std::vector<int> BoundVars; // universally quantified variable IDs
  TyPtr Body;
};

struct ClassInfo {
  std::string Name;
  std::vector<std::string> Params;
  std::map<std::string, TypeScheme> Methods;
};

struct InstanceInfo {
  std::string ClassName;
  TyPtr InstanceType;
  std::map<std::string, ast::DeclPtr> Methods;
};

/// Data constructor information.
struct DataConInfo {
  std::string Name;
  std::string TypeName;
  std::vector<TyPtr> FieldTypes;
  TyPtr ResultType;
  int Tag; // tag index for this constructor
};

//===----------------------------------------------------------------------===//
// Semantic analyser (type inference + checking).
//===----------------------------------------------------------------------===//

class Sema {
public:
  Sema(DiagnosticEngine &Diag);

  /// Analyse a parsed module. Returns false on error.
  bool analyse(ast::Module &M);

  /// Access the inferred types.
  const std::map<std::string, TyPtr> &getBindingTypes() const {
    return BindingTypes;
  }

  /// Access data constructor info.
  const std::map<std::string, DataConInfo> &getDataCons() const {
    return DataCons;
  }

  /// Access type constructor arity.
  const std::map<std::string, int> &getTyConArity() const {
    return TyConArity;
  }

  /// Get the number of constructors for a type.
  int getNumConstructors(const std::string &TypeName) const;

private:
  DiagnosticEngine &Diag;

  // Fresh type variable counter.
  int NextTyVar = 0;
  TyPtr freshTyVar(const std::string &Hint = "");

  // Environments.
  std::map<std::string, TypeScheme> Env;   // variable -> type scheme
  std::map<std::string, TyPtr> BindingTypes;
  std::map<std::string, DataConInfo> DataCons;
  std::map<std::string, int> TyConArity;
  std::map<std::string, ClassInfo> Classes;
  std::vector<InstanceInfo> Instances;

  // Unification.
  bool unify(TyPtr A, TyPtr B, const SourceLocation &Loc);
  bool occursIn(int VarId, TyPtr T);

  // Instantiation and generalisation.
  TyPtr instantiate(const TypeScheme &Scheme);
  TypeScheme generalise(TyPtr T);

  // Type inference.
  TyPtr inferExpr(ast::ExprPtr E,
                  std::map<std::string, TyPtr> &LocalEnv);
  TyPtr inferPat(ast::PatPtr P,
                 std::map<std::string, TyPtr> &LocalEnv);

  // Declaration processing.
  void processDataDecl(ast::DeclPtr D);
  void processTypeSig(ast::DeclPtr D);
  void processFunBind(ast::DeclPtr D);
  void processPatBind(ast::DeclPtr D);
  void processClassDecl(ast::DeclPtr D);
  void processInstDecl(ast::DeclPtr D);
  void processTypeAlias(ast::DeclPtr D);

  // Convert surface type to internal type.
  TyPtr surfaceToTy(ast::TypeExprPtr TE,
                    std::map<std::string, TyPtr> &TyVarEnv);

  // Register built-in types and prelude.
  void registerBuiltins();
};

} // namespace hlc

#endif // HLC_SEMA_SEMA_H
