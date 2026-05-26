//===--- AST.cpp - Haskell AST Implementation -----------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "hlc/AST/AST.h"
#include <sstream>

namespace hlc {
namespace ast {

static void indent(std::ostringstream &OS, int Level) {
  for (int I = 0; I < Level; ++I)
    OS << "  ";
}

static std::string dumpType(const TypeExprPtr &T, int Level) {
  if (!T)
    return "<null>";
  std::ostringstream OS;
  switch (T->Kind) {
  case TypeExprKind::TyCon:
    OS << T->Name;
    break;
  case TypeExprKind::TyVar:
    OS << T->Name;
    break;
  case TypeExprKind::TyApp:
    OS << "(" << dumpType(T->Children[0], Level) << " "
       << dumpType(T->Children[1], Level) << ")";
    break;
  case TypeExprKind::TyFun:
    OS << "(" << dumpType(T->Children[0], Level) << " -> "
       << dumpType(T->Children[1], Level) << ")";
    break;
  case TypeExprKind::TyList:
    OS << "[" << dumpType(T->Children[0], Level) << "]";
    break;
  case TypeExprKind::TyTuple:
    OS << "(";
    for (size_t I = 0; I < T->Children.size(); ++I) {
      if (I > 0)
        OS << ", ";
      OS << dumpType(T->Children[I], Level);
    }
    OS << ")";
    break;
  case TypeExprKind::TyParen:
    OS << "(" << dumpType(T->Inner, Level) << ")";
    break;
  case TypeExprKind::TyForall:
    OS << "forall";
    for (const auto &V : T->ForallVars)
      OS << " " << V;
    OS << ". " << dumpType(T->Inner, Level);
    break;
  case TypeExprKind::TyContext:
    OS << "(context) => " << dumpType(T->Inner, Level);
    break;
  }
  return OS.str();
}

static std::string dumpExpr(const ExprPtr &E, int Level);

static std::string dumpPat(const PatPtr &P) {
  if (!P)
    return "<null>";
  switch (P->Kind) {
  case PatKind::PVar:
    return P->Name;
  case PatKind::PCon: {
    std::string S = P->Name;
    for (const auto &C : P->Children)
      S += " " + dumpPat(C);
    return S;
  }
  case PatKind::PLit:
    if (P->LitKind == Pat::LitInt)
      return std::to_string(P->IntVal);
    if (P->LitKind == Pat::LitString)
      return "\"" + P->StrVal + "\"";
    return "?lit";
  case PatKind::PWild:
    return "_";
  case PatKind::PTuple: {
    std::string S = "(";
    for (size_t I = 0; I < P->Children.size(); ++I) {
      if (I)
        S += ", ";
      S += dumpPat(P->Children[I]);
    }
    return S + ")";
  }
  default:
    return "?pat";
  }
}

static std::string dumpExpr(const ExprPtr &E, int Level) {
  if (!E)
    return "<null>";
  switch (E->Kind) {
  case ExprKind::Var:
    return E->Name;
  case ExprKind::Con:
    return E->Name;
  case ExprKind::Lit:
    if (E->LitKind == Expr::LitInt)
      return std::to_string(E->IntVal);
    if (E->LitKind == Expr::LitString)
      return "\"" + E->StrVal + "\"";
    if (E->LitKind == Expr::LitChar)
      return std::string("'") + E->CharVal + "'";
    if (E->LitKind == Expr::LitFloat)
      return std::to_string(E->FloatVal);
    return "?lit";
  case ExprKind::App:
    return "(" + dumpExpr(E->Children[0], Level) + " " +
           dumpExpr(E->Children[1], Level) + ")";
  case ExprKind::If:
    return "(if " + dumpExpr(E->Children[0], Level) + " then " +
           dumpExpr(E->Children[1], Level) + " else " +
           dumpExpr(E->Children[2], Level) + ")";
  case ExprKind::Lambda:
    return "(\\... -> " + dumpExpr(E->Children[0], Level) + ")";
  case ExprKind::Let:
    return "(let ... in " +
           dumpExpr(E->Children.empty() ? nullptr : E->Children[0], Level) +
           ")";
  case ExprKind::Case:
    return "(case " + dumpExpr(E->Children[0], Level) + " of ...)";
  case ExprKind::InfixApp:
    return "(" + dumpExpr(E->Children[0], Level) + " " + E->OpName + " " +
           dumpExpr(E->Children[1], Level) + ")";
  default:
    return "?expr";
  }
}

std::string dumpModule(const Module &M) {
  std::ostringstream OS;
  OS << "module " << M.Name << " where\n";
  for (const auto &D : M.Decls) {
    switch (D->Kind) {
    case DeclKind::TypeSig:
      OS << D->Name << " :: " << dumpType(D->Signature, 0) << "\n";
      break;
    case DeclKind::FunBind:
      OS << D->Name << " = <funbind with " << D->Equations.size()
         << " equations>\n";
      break;
    case DeclKind::PatBind:
      OS << dumpPat(D->BindPat) << " = " << dumpExpr(D->BindRHS, 0) << "\n";
      break;
    case DeclKind::DataDecl:
      OS << "data " << D->Name;
      for (const auto &TV : D->TypeParams)
        OS << " " << TV;
      OS << " = ...(" << D->Constructors.size() << " cons)\n";
      break;
    case DeclKind::ImportDecl:
      OS << "import " << D->ImportModule << "\n";
      break;
    default:
      OS << "<decl " << static_cast<int>(D->Kind) << ">\n";
      break;
    }
  }
  return OS.str();
}

} // namespace ast
} // namespace hlc
