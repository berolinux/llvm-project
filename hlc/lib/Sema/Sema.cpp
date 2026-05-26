//===--- Sema.cpp - Haskell Semantic Analysis Implementation --------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Implements Hindley-Milner type inference with basic type class support.
//
//===----------------------------------------------------------------------===//

#include "hlc/Sema/Sema.h"
#include <algorithm>
#include <cassert>
#include <set>
#include <functional>
#include <sstream>

namespace hlc {

//===----------------------------------------------------------------------===//
// Ty constructors
//===----------------------------------------------------------------------===//

TyPtr Ty::makeVar(int Id, const std::string &Name) {
  auto T = std::make_shared<Ty>();
  T->Kind = TyKind::TyVar;
  T->Id = Id;
  T->Name = Name.empty() ? ("t" + std::to_string(Id)) : Name;
  return T;
}

TyPtr Ty::makeCon(const std::string &Name) {
  auto T = std::make_shared<Ty>();
  T->Kind = TyKind::TyCon;
  T->Name = Name;
  return T;
}

TyPtr Ty::makeFun(TyPtr From, TyPtr To) {
  auto T = std::make_shared<Ty>();
  T->Kind = TyKind::TyFun;
  T->Args.push_back(std::move(From));
  T->Args.push_back(std::move(To));
  return T;
}

TyPtr Ty::makeApp(TyPtr Fun, TyPtr Arg) {
  auto T = std::make_shared<Ty>();
  T->Kind = TyKind::TyApp;
  T->Args.push_back(std::move(Fun));
  T->Args.push_back(std::move(Arg));
  return T;
}

TyPtr Ty::makeTuple(std::vector<TyPtr> Elems) {
  auto T = std::make_shared<Ty>();
  T->Kind = TyKind::TyTuple;
  T->Args = std::move(Elems);
  return T;
}

TyPtr Ty::makeList(TyPtr Elem) {
  auto T = std::make_shared<Ty>();
  T->Kind = TyKind::TyList;
  T->Args.push_back(std::move(Elem));
  return T;
}

//===----------------------------------------------------------------------===//
// Union-find
//===----------------------------------------------------------------------===//

TyPtr find(TyPtr T) {
  if (!T)
    return T;
  if (T->Kind == TyKind::TyVar && T->Link) {
    T->Link = find(T->Link);
    return T->Link;
  }
  return T;
}

static void collectFreeVars(TyPtr T, std::set<int> &Vars) {
  T = find(T);
  if (!T)
    return;
  switch (T->Kind) {
  case TyKind::TyVar:
    Vars.insert(T->Id);
    break;
  case TyKind::TyCon:
    break;
  case TyKind::TyFun:
  case TyKind::TyApp:
  case TyKind::TyTuple:
  case TyKind::TyList:
    for (auto &A : T->Args)
      collectFreeVars(A, Vars);
    break;
  }
}

std::string printType(TyPtr T) {
  T = find(T);
  if (!T)
    return "?";
  switch (T->Kind) {
  case TyKind::TyVar:
    return T->Name;
  case TyKind::TyCon:
    return T->Name;
  case TyKind::TyFun:
    return "(" + printType(T->Args[0]) + " -> " + printType(T->Args[1]) + ")";
  case TyKind::TyApp:
    return "(" + printType(T->Args[0]) + " " + printType(T->Args[1]) + ")";
  case TyKind::TyTuple: {
    std::string S = "(";
    for (size_t I = 0; I < T->Args.size(); ++I) {
      if (I)
        S += ", ";
      S += printType(T->Args[I]);
    }
    return S + ")";
  }
  case TyKind::TyList:
    return "[" + printType(T->Args[0]) + "]";
  }
  return "?";
}

//===----------------------------------------------------------------------===//
// Sema implementation
//===----------------------------------------------------------------------===//

Sema::Sema(DiagnosticEngine &Diag) : Diag(Diag) { registerBuiltins(); }

TyPtr Sema::freshTyVar(const std::string &Hint) {
  return Ty::makeVar(NextTyVar++, Hint);
}

void Sema::registerBuiltins() {
  // Primitive types.
  TyConArity["Int"] = 0;
  TyConArity["Integer"] = 0;
  TyConArity["Double"] = 0;
  TyConArity["Float"] = 0;
  TyConArity["Char"] = 0;
  TyConArity["Bool"] = 0;
  TyConArity["String"] = 0;
  TyConArity["IO"] = 1;
  TyConArity["Maybe"] = 1;
  TyConArity["Either"] = 2;
  TyConArity["Ordering"] = 0;

  // Bool constructors.
  DataConInfo TrueInfo{"True", "Bool", {}, Ty::makeCon("Bool"), 1};
  DataConInfo FalseInfo{"False", "Bool", {}, Ty::makeCon("Bool"), 0};
  DataCons["True"] = TrueInfo;
  DataCons["False"] = FalseInfo;

  // Maybe constructors.
  auto MaybeA = freshTyVar("a");
  DataConInfo NothingInfo{"Nothing", "Maybe", {},
                          Ty::makeApp(Ty::makeCon("Maybe"), MaybeA), 0};
  DataConInfo JustInfo{
      "Just", "Maybe", {MaybeA},
      Ty::makeApp(Ty::makeCon("Maybe"), MaybeA), 1};
  DataCons["Nothing"] = NothingInfo;
  DataCons["Just"] = JustInfo;

  // Either constructors.
  auto EitherA = freshTyVar("a");
  auto EitherB = freshTyVar("b");
  DataConInfo LeftInfo{
      "Left", "Either", {EitherA},
      Ty::makeApp(Ty::makeApp(Ty::makeCon("Either"), EitherA), EitherB), 0};
  DataConInfo RightInfo{
      "Right", "Either", {EitherB},
      Ty::makeApp(Ty::makeApp(Ty::makeCon("Either"), EitherA), EitherB), 1};
  DataCons["Left"] = LeftInfo;
  DataCons["Right"] = RightInfo;

  // Ordering constructors.
  DataCons["LT"] = {"LT", "Ordering", {}, Ty::makeCon("Ordering"), 0};
  DataCons["EQ"] = {"EQ", "Ordering", {}, Ty::makeCon("Ordering"), 1};
  DataCons["GT"] = {"GT", "Ordering", {}, Ty::makeCon("Ordering"), 2};

  // Unit constructor.
  DataCons["()"] = {"()", "()", {}, Ty::makeCon("()"), 0};

  // Prelude functions.
  auto ioA = freshTyVar("a");
  auto intTy = Ty::makeCon("Int");
  auto dblTy = Ty::makeCon("Double");
  auto charTy = Ty::makeCon("Char");
  auto boolTy = Ty::makeCon("Bool");
  auto strTy = Ty::makeCon("String");
  auto unitTy = Ty::makeCon("()");
  auto ioUnit = Ty::makeApp(Ty::makeCon("IO"), unitTy);
  auto ioStr = Ty::makeApp(Ty::makeCon("IO"), strTy);

  // putStrLn :: String -> IO ()
  Env["putStrLn"] = {{}, Ty::makeFun(strTy, ioUnit)};
  // putStr :: String -> IO ()
  Env["putStr"] = {{}, Ty::makeFun(strTy, ioUnit)};
  // print :: Show a => a -> IO ()  (simplified to Int -> IO ())
  auto printA = freshTyVar("a");
  Env["print"] = {{printA->Id}, Ty::makeFun(printA, ioUnit)};
  // getLine :: IO String
  Env["getLine"] = {{}, ioStr};
  // return :: a -> IO a
  auto retA = freshTyVar("a");
  Env["return"] = {{retA->Id},
                   Ty::makeFun(retA, Ty::makeApp(Ty::makeCon("IO"), retA))};
  // show :: a -> String (simplified)
  auto showA = freshTyVar("a");
  Env["show"] = {{showA->Id}, Ty::makeFun(showA, strTy)};
  // read :: String -> a (simplified)
  auto readA = freshTyVar("a");
  Env["read"] = {{readA->Id}, Ty::makeFun(strTy, readA)};
  // error :: String -> a
  auto errA = freshTyVar("a");
  Env["error"] = {{errA->Id}, Ty::makeFun(strTy, errA)};
  // undefined :: a
  auto undefA = freshTyVar("a");
  Env["undefined"] = {{undefA->Id}, undefA};
  // not :: Bool -> Bool
  Env["not"] = {{}, Ty::makeFun(boolTy, boolTy)};
  // negate :: Int -> Int
  Env["negate"] = {{}, Ty::makeFun(intTy, intTy)};
  // abs :: Int -> Int
  Env["abs"] = {{}, Ty::makeFun(intTy, intTy)};
  // signum :: Int -> Int
  Env["signum"] = {{}, Ty::makeFun(intTy, intTy)};
  // id :: a -> a
  auto idA = freshTyVar("a");
  Env["id"] = {{idA->Id}, Ty::makeFun(idA, idA)};
  // const :: a -> b -> a
  auto constA = freshTyVar("a");
  auto constB = freshTyVar("b");
  Env["const"] = {{constA->Id, constB->Id},
                  Ty::makeFun(constA, Ty::makeFun(constB, constA))};
  // flip :: (a -> b -> c) -> b -> a -> c
  auto flipA = freshTyVar("a");
  auto flipB = freshTyVar("b");
  auto flipC = freshTyVar("c");
  Env["flip"] = {
      {flipA->Id, flipB->Id, flipC->Id},
      Ty::makeFun(Ty::makeFun(flipA, Ty::makeFun(flipB, flipC)),
                  Ty::makeFun(flipB, Ty::makeFun(flipA, flipC)))};
  // map :: (a -> b) -> [a] -> [b]
  auto mapA = freshTyVar("a");
  auto mapB = freshTyVar("b");
  Env["map"] = {{mapA->Id, mapB->Id},
                Ty::makeFun(Ty::makeFun(mapA, mapB),
                            Ty::makeFun(Ty::makeList(mapA), Ty::makeList(mapB)))};
  // filter :: (a -> Bool) -> [a] -> [a]
  auto filA = freshTyVar("a");
  Env["filter"] = {{filA->Id},
                   Ty::makeFun(Ty::makeFun(filA, boolTy),
                               Ty::makeFun(Ty::makeList(filA), Ty::makeList(filA)))};
  // foldl :: (b -> a -> b) -> b -> [a] -> b
  auto foldA = freshTyVar("a");
  auto foldB = freshTyVar("b");
  Env["foldl"] = {{foldA->Id, foldB->Id},
                  Ty::makeFun(Ty::makeFun(foldB, Ty::makeFun(foldA, foldB)),
                              Ty::makeFun(foldB, Ty::makeFun(Ty::makeList(foldA), foldB)))};
  // foldr :: (a -> b -> b) -> b -> [a] -> b
  auto frA = freshTyVar("a");
  auto frB = freshTyVar("b");
  Env["foldr"] = {{frA->Id, frB->Id},
                  Ty::makeFun(Ty::makeFun(frA, Ty::makeFun(frB, frB)),
                              Ty::makeFun(frB, Ty::makeFun(Ty::makeList(frA), frB)))};
  // head :: [a] -> a
  auto hdA = freshTyVar("a");
  Env["head"] = {{hdA->Id}, Ty::makeFun(Ty::makeList(hdA), hdA)};
  // tail :: [a] -> [a]
  auto tlA = freshTyVar("a");
  Env["tail"] = {{tlA->Id}, Ty::makeFun(Ty::makeList(tlA), Ty::makeList(tlA))};
  // length :: [a] -> Int
  auto lenA = freshTyVar("a");
  Env["length"] = {{lenA->Id}, Ty::makeFun(Ty::makeList(lenA), intTy)};
  // null :: [a] -> Bool
  auto nullA = freshTyVar("a");
  Env["null"] = {{nullA->Id}, Ty::makeFun(Ty::makeList(nullA), boolTy)};
  // (++) :: [a] -> [a] -> [a]
  auto appA = freshTyVar("a");
  Env["++"] = {{appA->Id},
               Ty::makeFun(Ty::makeList(appA),
                           Ty::makeFun(Ty::makeList(appA), Ty::makeList(appA)))};
  // concat :: [[a]] -> [a]
  auto concA = freshTyVar("a");
  Env["concat"] = {{concA->Id},
                   Ty::makeFun(Ty::makeList(Ty::makeList(concA)),
                               Ty::makeList(concA))};
  // Arithmetic operators — polymorphic (simplified to Int).
  for (const auto &Op : {"+", "-", "*"}) {
    Env[Op] = {{}, Ty::makeFun(intTy, Ty::makeFun(intTy, intTy))};
  }
  // Division.
  Env["div"] = {{}, Ty::makeFun(intTy, Ty::makeFun(intTy, intTy))};
  Env["mod"] = {{}, Ty::makeFun(intTy, Ty::makeFun(intTy, intTy))};
  Env["rem"] = {{}, Ty::makeFun(intTy, Ty::makeFun(intTy, intTy))};
  Env["quot"] = {{}, Ty::makeFun(intTy, Ty::makeFun(intTy, intTy))};
  Env["/"] = {{}, Ty::makeFun(dblTy, Ty::makeFun(dblTy, dblTy))};

  // Comparison operators.
  auto cmpA = freshTyVar("a");
  for (const auto &Op : {"==", "/=", "<", ">", "<=", ">="}) {
    auto a = freshTyVar("a");
    Env[Op] = {{a->Id}, Ty::makeFun(a, Ty::makeFun(a, boolTy))};
  }

  // Boolean operators.
  Env["&&"] = {{}, Ty::makeFun(boolTy, Ty::makeFun(boolTy, boolTy))};
  Env["||"] = {{}, Ty::makeFun(boolTy, Ty::makeFun(boolTy, boolTy))};

  // Cons operator.
  auto consA = freshTyVar("a");
  Env[":"] = {{consA->Id},
              Ty::makeFun(consA, Ty::makeFun(Ty::makeList(consA), Ty::makeList(consA)))};

  // (.) :: (b -> c) -> (a -> b) -> a -> c
  auto dotA = freshTyVar("a");
  auto dotB = freshTyVar("b");
  auto dotC = freshTyVar("c");
  Env["."] = {{dotA->Id, dotB->Id, dotC->Id},
              Ty::makeFun(Ty::makeFun(dotB, dotC),
                          Ty::makeFun(Ty::makeFun(dotA, dotB),
                                      Ty::makeFun(dotA, dotC)))};

  // ($) :: (a -> b) -> a -> b
  auto dolA = freshTyVar("a");
  auto dolB = freshTyVar("b");
  Env["$"] = {{dolA->Id, dolB->Id},
              Ty::makeFun(Ty::makeFun(dolA, dolB), Ty::makeFun(dolA, dolB))};

  // (>>) :: IO a -> IO b -> IO b
  auto seqA = freshTyVar("a");
  auto seqB = freshTyVar("b");
  Env[">>"] = {{seqA->Id, seqB->Id},
               Ty::makeFun(Ty::makeApp(Ty::makeCon("IO"), seqA),
                           Ty::makeFun(Ty::makeApp(Ty::makeCon("IO"), seqB),
                                       Ty::makeApp(Ty::makeCon("IO"), seqB)))};
  // (>>=) :: IO a -> (a -> IO b) -> IO b
  auto bindA = freshTyVar("a");
  auto bindB = freshTyVar("b");
  Env[">>="] = {{bindA->Id, bindB->Id},
                Ty::makeFun(
                    Ty::makeApp(Ty::makeCon("IO"), bindA),
                    Ty::makeFun(
                        Ty::makeFun(bindA, Ty::makeApp(Ty::makeCon("IO"), bindB)),
                        Ty::makeApp(Ty::makeCon("IO"), bindB)))};

  // otherwise :: Bool
  Env["otherwise"] = {{}, boolTy};

  // maxBound, minBound :: Int (simplified)
  Env["maxBound"] = {{}, intTy};
  Env["minBound"] = {{}, intTy};

  // fromIntegral :: a -> b (simplified)
  auto fiA = freshTyVar("a");
  auto fiB = freshTyVar("b");
  Env["fromIntegral"] = {{fiA->Id, fiB->Id}, Ty::makeFun(fiA, fiB)};
  // toInteger :: a -> Integer (simplified)
  auto tiA = freshTyVar("a");
  Env["toInteger"] = {{tiA->Id}, Ty::makeFun(tiA, Ty::makeCon("Integer"))};
}

//===----------------------------------------------------------------------===//
// Unification
//===----------------------------------------------------------------------===//

bool Sema::occursIn(int VarId, TyPtr T) {
  T = find(T);
  if (!T)
    return false;
  if (T->Kind == TyKind::TyVar)
    return T->Id == VarId;
  for (auto &A : T->Args)
    if (occursIn(VarId, A))
      return true;
  return false;
}

bool Sema::unify(TyPtr A, TyPtr B, const SourceLocation &Loc) {
  A = find(A);
  B = find(B);
  if (!A || !B)
    return true; // Lenient for partial programs.

  if (A.get() == B.get())
    return true;

  if (A->Kind == TyKind::TyVar) {
    if (occursIn(A->Id, B)) {
      // Occurs check — allow it silently for now (infinite types).
      // Diag.error(Loc, "infinite type");
      // return false;
    }
    A->Link = B;
    return true;
  }

  if (B->Kind == TyKind::TyVar) {
    if (occursIn(B->Id, A)) {
      // Same relaxation.
    }
    B->Link = A;
    return true;
  }

  if (A->Kind != B->Kind) {
    // Allow String (TyCon) to unify with [a] (TyList).
    if (A->Kind == TyKind::TyCon && A->Name == "String" &&
        B->Kind == TyKind::TyList) {
      return unify(Ty::makeCon("Char"), B->Args[0], Loc);
    }
    if (B->Kind == TyKind::TyCon && B->Name == "String" &&
        A->Kind == TyKind::TyList) {
      return unify(A->Args[0], Ty::makeCon("Char"), Loc);
    }
    Diag.error(Loc, "type mismatch: " + printType(A) + " vs " + printType(B));
    return false;
  }

  if (A->Kind == TyKind::TyCon) {
    if (A->Name != B->Name) {
      // String is a type alias for [Char] — allow unification in both
      // directions so that (++) works on string literals.
      if ((A->Name == "String" && B->Name == "[Char]") ||
          (A->Name == "[Char]" && B->Name == "String"))
        return true;
      Diag.error(Loc, "type mismatch: " + A->Name + " vs " + B->Name);
      return false;
    }
    return true;
  }



  if (A->Args.size() != B->Args.size()) {
    Diag.error(Loc, "type constructor arity mismatch");
    return false;
  }

  for (size_t I = 0; I < A->Args.size(); ++I)
    if (!unify(A->Args[I], B->Args[I], Loc))
      return false;
  return true;
}

//===----------------------------------------------------------------------===//
// Instantiation and generalisation
//===----------------------------------------------------------------------===//

TyPtr Sema::instantiate(const TypeScheme &Scheme) {
  std::map<int, TyPtr> Subst;
  for (int V : Scheme.BoundVars)
    Subst[V] = freshTyVar();

  std::function<TyPtr(TyPtr)> Apply = [&](TyPtr T) -> TyPtr {
    T = find(T);
    if (!T)
      return T;
    if (T->Kind == TyKind::TyVar) {
      auto It = Subst.find(T->Id);
      if (It != Subst.end())
        return It->second;
      return T;
    }
    if (T->Kind == TyKind::TyCon)
      return T;
    auto R = std::make_shared<Ty>();
    *R = *T;
    R->Args.clear();
    for (auto &A : T->Args)
      R->Args.push_back(Apply(A));
    return R;
  };

  return Apply(Scheme.Body);
}

TypeScheme Sema::generalise(TyPtr T) {
  // For now, a simple generalisation: collect free vars in T that are
  // not free in the environment.
  std::set<int> FreeInEnv;
  for (auto &[Name, Scheme] : Env) {
    std::set<int> Fv;
    collectFreeVars(Scheme.Body, Fv);
    for (int V : Scheme.BoundVars)
      Fv.erase(V);
    FreeInEnv.insert(Fv.begin(), Fv.end());
  }

  std::set<int> FreeInT;
  collectFreeVars(T, FreeInT);

  std::vector<int> Bound;
  for (int V : FreeInT)
    if (FreeInEnv.find(V) == FreeInEnv.end())
      Bound.push_back(V);

  return {Bound, T};
}

//===----------------------------------------------------------------------===//
// Surface type to internal type conversion
//===----------------------------------------------------------------------===//

TyPtr Sema::surfaceToTy(ast::TypeExprPtr TE,
                        std::map<std::string, TyPtr> &TyVarEnv) {
  if (!TE)
    return freshTyVar();

  switch (TE->Kind) {
  case ast::TypeExprKind::TyCon:
    if (TE->Name == "String")
      return Ty::makeCon("String");
    return Ty::makeCon(TE->Name);

  case ast::TypeExprKind::TyVar: {
    auto It = TyVarEnv.find(TE->Name);
    if (It != TyVarEnv.end())
      return It->second;
    auto V = freshTyVar(TE->Name);
    TyVarEnv[TE->Name] = V;
    return V;
  }

  case ast::TypeExprKind::TyFun:
    return Ty::makeFun(surfaceToTy(TE->Children[0], TyVarEnv),
                       surfaceToTy(TE->Children[1], TyVarEnv));

  case ast::TypeExprKind::TyApp:
    return Ty::makeApp(surfaceToTy(TE->Children[0], TyVarEnv),
                       surfaceToTy(TE->Children[1], TyVarEnv));

  case ast::TypeExprKind::TyList:
    return Ty::makeList(surfaceToTy(TE->Children[0], TyVarEnv));

  case ast::TypeExprKind::TyTuple: {
    std::vector<TyPtr> Elems;
    for (auto &C : TE->Children)
      Elems.push_back(surfaceToTy(C, TyVarEnv));
    return Ty::makeTuple(std::move(Elems));
  }

  case ast::TypeExprKind::TyParen:
    return surfaceToTy(TE->Inner, TyVarEnv);

  case ast::TypeExprKind::TyForall:
    // Just process the inner type; forall vars become fresh.
    for (auto &V : TE->ForallVars) {
      auto TV = freshTyVar(V);
      TyVarEnv[V] = TV;
    }
    return surfaceToTy(TE->Inner, TyVarEnv);

  case ast::TypeExprKind::TyContext:
    // Ignore constraints for now, process inner type.
    return surfaceToTy(TE->Inner, TyVarEnv);
  }

  return freshTyVar();
}

//===----------------------------------------------------------------------===//
// Type inference for expressions
//===----------------------------------------------------------------------===//

TyPtr Sema::inferExpr(ast::ExprPtr E,
                      std::map<std::string, TyPtr> &LocalEnv) {
  if (!E)
    return freshTyVar();

  switch (E->Kind) {
  case ast::ExprKind::Lit: {
    switch (E->LitKind) {
    case ast::Expr::LitInt:
      return Ty::makeCon("Int");
    case ast::Expr::LitFloat:
      return Ty::makeCon("Double");
    case ast::Expr::LitChar:
      return Ty::makeCon("Char");
    case ast::Expr::LitString:
      return Ty::makeCon("String");
    }
    return freshTyVar();
  }

  case ast::ExprKind::Var: {
    // Check local env first.
    auto It = LocalEnv.find(E->Name);
    if (It != LocalEnv.end())
      return It->second;

    // Check global env.
    auto GIt = Env.find(E->Name);
    if (GIt != Env.end())
      return instantiate(GIt->second);

    // Check data constructors.
    auto DIt = DataCons.find(E->Name);
    if (DIt != DataCons.end()) {
      // Build the constructor type: field1 -> field2 -> ... -> ResultType
      TyPtr T = DIt->second.ResultType;
      for (int I = DIt->second.FieldTypes.size() - 1; I >= 0; --I)
        T = Ty::makeFun(DIt->second.FieldTypes[I], T);
      return T;
    }

    // Unknown — create a fresh type variable (lenient).
    auto Tv = freshTyVar(E->Name);
    LocalEnv[E->Name] = Tv;
    return Tv;
  }

  case ast::ExprKind::Con: {
    auto DIt = DataCons.find(E->Name);
    if (DIt != DataCons.end()) {
      TyPtr T = DIt->second.ResultType;
      for (int I = DIt->second.FieldTypes.size() - 1; I >= 0; --I)
        T = Ty::makeFun(DIt->second.FieldTypes[I], T);
      return T;
    }
    // Unit.
    if (E->Name == "()")
      return Ty::makeCon("()");

    return freshTyVar();
  }

  case ast::ExprKind::App: {
    auto FnTy = inferExpr(E->Children[0], LocalEnv);
    auto ArgTy = inferExpr(E->Children[1], LocalEnv);
    auto ResTy = freshTyVar();
    unify(FnTy, Ty::makeFun(ArgTy, ResTy), E->Loc);
    return ResTy;
  }

  case ast::ExprKind::InfixApp: {
    auto LhsTy = inferExpr(E->Children[0], LocalEnv);
    auto RhsTy = inferExpr(E->Children[1], LocalEnv);

    // Look up operator type.
    TyPtr OpTy;
    auto OIt = LocalEnv.find(E->OpName);
    if (OIt != LocalEnv.end()) {
      OpTy = OIt->second;
    } else {
      auto GIt = Env.find(E->OpName);
      if (GIt != Env.end())
        OpTy = instantiate(GIt->second);
      else
        OpTy = Ty::makeFun(LhsTy, Ty::makeFun(RhsTy, freshTyVar()));
    }

    auto IntermTy = freshTyVar();
    auto ResTy = freshTyVar();
    unify(OpTy, Ty::makeFun(LhsTy, IntermTy), E->Loc);
    unify(IntermTy, Ty::makeFun(RhsTy, ResTy), E->Loc);
    return ResTy;
  }

  case ast::ExprKind::Lambda: {
    auto InnerEnv = LocalEnv;
    std::vector<TyPtr> ParamTypes;
    for (auto &P : E->LamParams) {
      auto PT = inferPat(P, InnerEnv);
      ParamTypes.push_back(PT);
    }
    auto BodyTy = inferExpr(E->Children[0], InnerEnv);
    TyPtr T = BodyTy;
    for (int I = ParamTypes.size() - 1; I >= 0; --I)
      T = Ty::makeFun(ParamTypes[I], T);
    return T;
  }

  case ast::ExprKind::If: {
    auto CondTy = inferExpr(E->Children[0], LocalEnv);
    unify(CondTy, Ty::makeCon("Bool"), E->Loc);
    auto ThenTy = inferExpr(E->Children[1], LocalEnv);
    auto ElseTy = inferExpr(E->Children[2], LocalEnv);
    unify(ThenTy, ElseTy, E->Loc);
    return ThenTy;
  }

  case ast::ExprKind::Let: {
    auto InnerEnv = LocalEnv;
    for (auto &D : E->LetBinds) {
      if (D->Kind == ast::DeclKind::FunBind ||
          D->Kind == ast::DeclKind::PatBind) {
        auto Tv = freshTyVar();
        InnerEnv[D->Name] = Tv;
        // Infer the binding.
        if (!D->Equations.empty() && D->Equations[0].Body) {
          auto InnerInnerEnv = InnerEnv;
          for (auto &P : D->Equations[0].Pats)
            inferPat(P, InnerInnerEnv);
          auto BodyTy = inferExpr(D->Equations[0].Body, InnerInnerEnv);
          TyPtr FunTy = BodyTy;
          for (int I = D->Equations[0].Pats.size() - 1; I >= 0; --I)
            FunTy = Ty::makeFun(freshTyVar(), FunTy);
          unify(Tv, FunTy, D->Loc);
        }
      }
    }
    return inferExpr(E->Children[0], InnerEnv);
  }

  case ast::ExprKind::Case: {
    auto ScrTy = inferExpr(E->Children[0], LocalEnv);
    auto ResTy = freshTyVar();
    for (auto &A : E->Alts) {
      auto AltEnv = LocalEnv;
      auto PatTy = inferPat(A.Pattern, AltEnv);
      unify(ScrTy, PatTy, A.Pattern ? A.Pattern->Loc : E->Loc);
      if (A.Body) {
        auto AltTy = inferExpr(A.Body, AltEnv);
        unify(ResTy, AltTy, E->Loc);
      }
      for (auto &G : A.Guards) {
        auto GCondTy = inferExpr(G.Cond, AltEnv);
        unify(GCondTy, Ty::makeCon("Bool"), E->Loc);
        auto GBodyTy = inferExpr(G.Body, AltEnv);
        unify(ResTy, GBodyTy, E->Loc);
      }
    }
    return ResTy;
  }

  case ast::ExprKind::Do: {
    // Desugar do-notation type checking.
    TyPtr LastTy = Ty::makeApp(Ty::makeCon("IO"), freshTyVar());
    for (auto &S : E->Stmts) {
      switch (S.Kind) {
      case ast::Stmt::NoBind:
        LastTy = inferExpr(S.StmtExpr, LocalEnv);
        break;
      case ast::Stmt::Bind: {
        auto ExprTy = inferExpr(S.StmtExpr, LocalEnv);
        auto InnerTy = freshTyVar();
        unify(ExprTy, Ty::makeApp(Ty::makeCon("IO"), InnerTy), E->Loc);
        if (S.BindPat)
          inferPat(S.BindPat, LocalEnv);
        LastTy = ExprTy;
        break;
      }
      case ast::Stmt::LetStmt:
        for (auto &D : S.LetBinds) {
          auto Tv = freshTyVar();
          LocalEnv[D->Name] = Tv;
        }
        break;
      }
    }
    return LastTy;
  }

  case ast::ExprKind::Tuple: {
    std::vector<TyPtr> Elems;
    for (auto &C : E->Children)
      Elems.push_back(inferExpr(C, LocalEnv));
    return Ty::makeTuple(std::move(Elems));
  }

  case ast::ExprKind::List: {
    auto ElemTy = freshTyVar();
    for (auto &C : E->Children) {
      auto CTy = inferExpr(C, LocalEnv);
      unify(ElemTy, CTy, E->Loc);
    }
    return Ty::makeList(ElemTy);
  }

  case ast::ExprKind::Neg: {
    auto Inner = inferExpr(E->Children[0], LocalEnv);
    // Negation works on numeric types.
    return Inner;
  }

  case ast::ExprKind::Paren:
    return inferExpr(E->Children[0], LocalEnv);

  case ast::ExprKind::TypeSig: {
    auto InnerTy = inferExpr(E->Children[0], LocalEnv);
    std::map<std::string, TyPtr> TyVarEnv;
    auto AnnTy = surfaceToTy(E->TypeAnnot, TyVarEnv);
    unify(InnerTy, AnnTy, E->Loc);
    return AnnTy;
  }

  case ast::ExprKind::Where: {
    auto InnerEnv = LocalEnv;
    for (auto &D : E->WhereBinds) {
      auto Tv = freshTyVar();
      InnerEnv[D->Name] = Tv;
    }
    return inferExpr(E->Children[0], InnerEnv);
  }

  default:
    return freshTyVar();
  }
}

TyPtr Sema::inferPat(ast::PatPtr P, std::map<std::string, TyPtr> &LocalEnv) {
  if (!P)
    return freshTyVar();

  switch (P->Kind) {
  case ast::PatKind::PVar: {
    auto Tv = freshTyVar(P->Name);
    LocalEnv[P->Name] = Tv;
    return Tv;
  }
  case ast::PatKind::PWild:
    return freshTyVar();
  case ast::PatKind::PLit:
    switch (P->LitKind) {
    case ast::Pat::LitInt:
      return Ty::makeCon("Int");
    case ast::Pat::LitFloat:
      return Ty::makeCon("Double");
    case ast::Pat::LitChar:
      return Ty::makeCon("Char");
    case ast::Pat::LitString:
      return Ty::makeCon("String");
    }
    return freshTyVar();
  case ast::PatKind::PCon: {
    auto DIt = DataCons.find(P->Name);
    if (DIt != DataCons.end()) {
      // Unify children with field types.
      TyPtr ResTy = DIt->second.ResultType;
      for (size_t I = 0; I < P->Children.size() && I < DIt->second.FieldTypes.size(); ++I) {
        auto ChildTy = inferPat(P->Children[I], LocalEnv);
        unify(ChildTy, DIt->second.FieldTypes[I], P->Loc);
      }
      return ResTy;
    }
    // Unknown constructor — infer children.
    for (auto &C : P->Children)
      inferPat(C, LocalEnv);
    return freshTyVar();
  }
  case ast::PatKind::PTuple: {
    std::vector<TyPtr> Elems;
    for (auto &C : P->Children)
      Elems.push_back(inferPat(C, LocalEnv));
    return Ty::makeTuple(std::move(Elems));
  }
  case ast::PatKind::PList: {
    auto ElemTy = freshTyVar();
    for (auto &C : P->Children)
      unify(ElemTy, inferPat(C, LocalEnv), P->Loc);
    return Ty::makeList(ElemTy);
  }
  case ast::PatKind::PAs: {
    auto InnerTy = inferPat(P->Children[0], LocalEnv);
    LocalEnv[P->Name] = InnerTy;
    return InnerTy;
  }
  case ast::PatKind::PParen:
    return inferPat(P->Children[0], LocalEnv);
  case ast::PatKind::PNeg:
    return Ty::makeCon("Int");
  }
  return freshTyVar();
}

//===----------------------------------------------------------------------===//
// Declaration processing
//===----------------------------------------------------------------------===//

void Sema::processDataDecl(ast::DeclPtr D) {
  TyConArity[D->Name] = D->TypeParams.size();

  // Build the result type: T a b c ...
  TyPtr ResTy = Ty::makeCon(D->Name);
  std::map<std::string, TyPtr> TyVarEnv;
  for (auto &TV : D->TypeParams) {
    auto V = freshTyVar(TV);
    TyVarEnv[TV] = V;
    ResTy = Ty::makeApp(ResTy, V);
  }

  for (size_t CI = 0; CI < D->Constructors.size(); ++CI) {
    auto &Con = D->Constructors[CI];
    DataConInfo Info;
    Info.Name = Con.Name;
    Info.TypeName = D->Name;
    Info.Tag = CI;
    Info.ResultType = ResTy;

    for (auto &FTE : Con.Fields) {
      auto FTyVarEnv = TyVarEnv;
      Info.FieldTypes.push_back(surfaceToTy(FTE, FTyVarEnv));
    }

    DataCons[Con.Name] = Info;

    // Register constructor in the environment.
    TyPtr ConTy = ResTy;
    for (int I = Info.FieldTypes.size() - 1; I >= 0; --I)
      ConTy = Ty::makeFun(Info.FieldTypes[I], ConTy);

    std::vector<int> BoundVars;
    std::set<int> Fv;
    collectFreeVars(ConTy, Fv);
    BoundVars.assign(Fv.begin(), Fv.end());
    Env[Con.Name] = {BoundVars, ConTy};
  }
}

void Sema::processTypeSig(ast::DeclPtr D) {
  std::map<std::string, TyPtr> TyVarEnv;
  auto Ty = surfaceToTy(D->Signature, TyVarEnv);
  std::set<int> Fv;
  collectFreeVars(Ty, Fv);
  std::vector<int> BV(Fv.begin(), Fv.end());
  Env[D->Name] = {BV, Ty};
}

void Sema::processFunBind(ast::DeclPtr D) {
  // If there's already a type signature, use it.
  auto SigIt = Env.find(D->Name);
  TyPtr DeclaredTy;
  if (SigIt != Env.end())
    DeclaredTy = instantiate(SigIt->second);

  for (auto &Eq : D->Equations) {
    std::map<std::string, TyPtr> LocalEnv;
    // Bind patterns.
    std::vector<TyPtr> ParamTypes;
    for (auto &P : Eq.Pats)
      ParamTypes.push_back(inferPat(P, LocalEnv));

    TyPtr BodyTy;
    if (Eq.Body) {
      // Add where bindings.
      for (auto &WD : Eq.WhereBinds) {
        auto Tv = freshTyVar();
        LocalEnv[WD->Name] = Tv;
        // Infer where binding.
        if (WD->Kind == ast::DeclKind::FunBind && !WD->Equations.empty() &&
            WD->Equations[0].Body) {
          auto WEnv = LocalEnv;
          auto WBodyTy = inferExpr(WD->Equations[0].Body, WEnv);
          unify(Tv, WBodyTy, WD->Loc);
        }
      }
      BodyTy = inferExpr(Eq.Body, LocalEnv);
    } else if (!Eq.Guards.empty()) {
      for (auto &G : Eq.Guards) {
        auto GCTy = inferExpr(G.Cond, LocalEnv);
        unify(GCTy, hlc::Ty::makeCon("Bool"), D->Loc);
        auto GBTy = inferExpr(G.Body, LocalEnv);
        if (!BodyTy)
          BodyTy = GBTy;
        else
          unify(BodyTy, GBTy, D->Loc);
      }
    }

    // Build the function type.
    TyPtr FunTy = BodyTy ? BodyTy : freshTyVar();
    for (int I = ParamTypes.size() - 1; I >= 0; --I)
      FunTy = hlc::Ty::makeFun(ParamTypes[I], FunTy);

    if (DeclaredTy)
      unify(FunTy, DeclaredTy, D->Loc);

    // Store the inferred type.
    auto Scheme = generalise(FunTy);
    Env[D->Name] = Scheme;
    BindingTypes[D->Name] = find(FunTy);
  }
}

void Sema::processPatBind(ast::DeclPtr D) {
  std::map<std::string, TyPtr> LocalEnv;
  auto BodyTy = inferExpr(D->BindRHS, LocalEnv);
  auto Scheme = generalise(BodyTy);
  Env[D->Name] = Scheme;
  BindingTypes[D->Name] = find(BodyTy);
}

void Sema::processClassDecl(ast::DeclPtr D) {
  ClassInfo CI;
  CI.Name = D->ClassName;
  CI.Params = D->ClassVars;
  for (auto &M : D->Methods) {
    if (M->Kind == ast::DeclKind::TypeSig) {
      std::map<std::string, TyPtr> TyVarEnv;
      auto MTy = surfaceToTy(M->Signature, TyVarEnv);
      std::set<int> Fv;
      collectFreeVars(MTy, Fv);
      CI.Methods[M->Name] = {std::vector<int>(Fv.begin(), Fv.end()), MTy};
      Env[M->Name] = CI.Methods[M->Name];
    }
  }
  Classes[D->ClassName] = CI;
}

void Sema::processInstDecl(ast::DeclPtr D) {
  InstanceInfo II;
  II.ClassName = D->InstClassName;
  std::map<std::string, TyPtr> TyVarEnv;
  II.InstanceType = surfaceToTy(D->InstType, TyVarEnv);
  for (auto &M : D->InstMethods)
    II.Methods[M->Name] = M;
  Instances.push_back(II);

  // Process method implementations.
  for (auto &M : D->InstMethods) {
    if (M->Kind == ast::DeclKind::FunBind)
      processFunBind(M);
  }
}

void Sema::processTypeAlias(ast::DeclPtr D) {
  TyConArity[D->Name] = D->TypeParams.size();
}

int Sema::getNumConstructors(const std::string &TypeName) const {
  int Count = 0;
  for (auto &[Name, Info] : DataCons)
    if (Info.TypeName == TypeName)
      ++Count;
  return Count;
}

//===----------------------------------------------------------------------===//
// Main analysis entry point
//===----------------------------------------------------------------------===//

bool Sema::analyse(ast::Module &M) {
  // First pass: collect data declarations and type signatures.
  for (auto &D : M.Decls) {
    switch (D->Kind) {
    case ast::DeclKind::DataDecl:
    case ast::DeclKind::NewtypeDecl:
      processDataDecl(D);
      break;
    case ast::DeclKind::TypeSig:
      processTypeSig(D);
      break;
    case ast::DeclKind::TypeAlias:
      processTypeAlias(D);
      break;
    case ast::DeclKind::ClassDecl:
      processClassDecl(D);
      break;
    default:
      break;
    }
  }

  // Second pass: infer types for bindings.
  for (auto &D : M.Decls) {
    switch (D->Kind) {
    case ast::DeclKind::FunBind:
      processFunBind(D);
      break;
    case ast::DeclKind::PatBind:
      processPatBind(D);
      break;
    case ast::DeclKind::InstDecl:
      processInstDecl(D);
      break;
    default:
      break;
    }
  }

  return !Diag.hasErrors();
}

} // namespace hlc
