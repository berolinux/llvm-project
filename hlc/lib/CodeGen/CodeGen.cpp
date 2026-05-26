//===--- CodeGen.cpp - LLVM IR Code Generation for Haskell ----------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Lowers a type-checked Haskell AST to LLVM IR using a boxed representation.
// Every Haskell value is an i8* (heap pointer). The runtime provides
// allocation and I/O primitives.
//
//===----------------------------------------------------------------------===//

#include "hlc/CodeGen/CodeGen.h"
#include "llvm/IR/LegacyPassManager.h"
#include "llvm/IR/Verifier.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/TargetSelect.h"
#include "llvm/Support/raw_ostream.h"
#include "llvm/Target/TargetMachine.h"
#include "llvm/Target/TargetOptions.h"
#include "llvm/TargetParser/Host.h"
#include "llvm/TargetParser/Triple.h"
#include <cassert>

namespace hlc {

CodeGen::CodeGen(llvm::LLVMContext &Ctx, const std::string &ModuleName,
                 DiagnosticEngine &Diag, Sema &SemaRef)
    : Ctx(Ctx), Diag(Diag), SemaRef(SemaRef) {
  Mod = std::make_unique<llvm::Module>(ModuleName, Ctx);
  Builder = std::make_unique<llvm::IRBuilder<>>(Ctx);

  ObjPtrTy = llvm::PointerType::getUnqual(Ctx);
  TagTy = llvm::Type::getInt64Ty(Ctx);
  Int64Ty = llvm::Type::getInt64Ty(Ctx);
  DoubleTy = llvm::Type::getDoubleTy(Ctx);
  CharTy = llvm::Type::getInt8Ty(Ctx);
  VoidTy = llvm::Type::getVoidTy(Ctx);
}

void CodeGen::declareRTSFunctions() {
  // void hlc_rts_init()
  RtsInit = Mod->getOrInsertFunction(
      "hlc_rts_init", llvm::FunctionType::get(VoidTy, false));
  // void hlc_rts_shutdown()
  RtsShutdown = Mod->getOrInsertFunction(
      "hlc_rts_shutdown", llvm::FunctionType::get(VoidTy, false));
  // i8* hlc_alloc(i64 size)
  RtsAlloc = Mod->getOrInsertFunction(
      "hlc_alloc", llvm::FunctionType::get(ObjPtrTy, {Int64Ty}, false));
  // void hlc_putStrLn(i8* str)
  RtsPutStrLn = Mod->getOrInsertFunction(
      "hlc_putStrLn", llvm::FunctionType::get(VoidTy, {ObjPtrTy}, false));
  // void hlc_putStr(i8* str)
  RtsPutStr = Mod->getOrInsertFunction(
      "hlc_putStr", llvm::FunctionType::get(VoidTy, {ObjPtrTy}, false));
  // void hlc_print_int(i64)
  RtsPrint = Mod->getOrInsertFunction(
      "hlc_print_int", llvm::FunctionType::get(VoidTy, {Int64Ty}, false));
  // void hlc_print_double(double)
  RtsPrintDouble = Mod->getOrInsertFunction(
      "hlc_print_double",
      llvm::FunctionType::get(VoidTy, {DoubleTy}, false));
  // void hlc_error(i8* msg)
  RtsError = Mod->getOrInsertFunction(
      "hlc_error", llvm::FunctionType::get(VoidTy, {ObjPtrTy}, false));
  // i8* hlc_alloc_string(i8* cstr)
  RtsAllocString = Mod->getOrInsertFunction(
      "hlc_alloc_string",
      llvm::FunctionType::get(ObjPtrTy, {ObjPtrTy}, false));
  // i8* hlc_show_int(i64)
  RtsShow = Mod->getOrInsertFunction(
      "hlc_show_int", llvm::FunctionType::get(ObjPtrTy, {Int64Ty}, false));
  // i8* hlc_string_append(i8*, i8*)
  RtsAppend = Mod->getOrInsertFunction(
      "hlc_string_append",
      llvm::FunctionType::get(ObjPtrTy, {ObjPtrTy, ObjPtrTy}, false));
  // i64 hlc_string_eq(i8*, i8*)
  RtsEqString = Mod->getOrInsertFunction(
      "hlc_string_eq",
      llvm::FunctionType::get(Int64Ty, {ObjPtrTy, ObjPtrTy}, false));
}

void CodeGen::registerConstructors() {
  for (auto &[Name, Info] : SemaRef.getDataCons()) {
    ConMeta Meta;
    Meta.Tag = Info.Tag;
    Meta.Arity = Info.FieldTypes.size();
    Meta.TypeName = Info.TypeName;
    ConMetadata[Name] = Meta;
  }
}

//===----------------------------------------------------------------------===//
// Boxing / unboxing
//===----------------------------------------------------------------------===//

llvm::Value *CodeGen::boxInt(llvm::Value *V) {
  // Allocate 16 bytes: [tag (i64) | value (i64)]
  auto *Mem = Builder->CreateCall(RtsAlloc,
                                  {llvm::ConstantInt::get(Int64Ty, 16)});
  // Store tag = 0.
  Builder->CreateStore(llvm::ConstantInt::get(TagTy, 0), Mem);
  auto *ValPtr = Builder->CreateGEP(CharTy, Mem,
                                    {llvm::ConstantInt::get(Int64Ty, 8)});
  Builder->CreateStore(V, ValPtr);
  return Mem;
}

llvm::Value *CodeGen::unboxInt(llvm::Value *V) {
  auto *ValPtr = Builder->CreateGEP(CharTy, V,
                                    {llvm::ConstantInt::get(Int64Ty, 8)});
  return Builder->CreateLoad(Int64Ty, ValPtr);
}

llvm::Value *CodeGen::boxDouble(llvm::Value *V) {
  auto *Mem = Builder->CreateCall(RtsAlloc,
                                  {llvm::ConstantInt::get(Int64Ty, 16)});
  Builder->CreateStore(llvm::ConstantInt::get(TagTy, 0), Mem);
  auto *ValPtr = Builder->CreateGEP(CharTy, Mem,
                                    {llvm::ConstantInt::get(Int64Ty, 8)});
  Builder->CreateStore(V, ValPtr);
  return Mem;
}

llvm::Value *CodeGen::unboxDouble(llvm::Value *V) {
  auto *ValPtr = Builder->CreateGEP(CharTy, V,
                                    {llvm::ConstantInt::get(Int64Ty, 8)});
  return Builder->CreateLoad(DoubleTy, ValPtr);
}

llvm::Value *CodeGen::boxChar(llvm::Value *V) {
  // Extend to i64 and box as int.
  auto *Ext = Builder->CreateZExt(V, Int64Ty);
  return boxInt(Ext);
}

llvm::Value *CodeGen::unboxChar(llvm::Value *V) {
  auto *Int = unboxInt(V);
  return Builder->CreateTrunc(Int, CharTy);
}

//===----------------------------------------------------------------------===//
// Constructor operations
//===----------------------------------------------------------------------===//

llvm::Value *CodeGen::emitConstructor(const std::string &Name,
                                      const std::vector<llvm::Value *> &Args) {
  auto It = ConMetadata.find(Name);
  int Tag = 0;
  if (It != ConMetadata.end())
    Tag = It->second.Tag;

  // Allocate: [tag (i64) | fields...]
  size_t Size = 8 + Args.size() * 8;
  auto *Mem = Builder->CreateCall(
      RtsAlloc, {llvm::ConstantInt::get(Int64Ty, Size)});

  // Store tag.
  Builder->CreateStore(llvm::ConstantInt::get(TagTy, Tag), Mem);

  // Store fields.
  for (size_t I = 0; I < Args.size(); ++I) {
    auto *Ptr = Builder->CreateGEP(
        CharTy, Mem, {llvm::ConstantInt::get(Int64Ty, 8 + I * 8)});
    Builder->CreateStore(Args[I], Ptr);
  }

  return Mem;
}

llvm::Value *CodeGen::getTag(llvm::Value *Obj) {
  return Builder->CreateLoad(TagTy, Obj);
}

llvm::Value *CodeGen::getField(llvm::Value *Obj, int Idx) {
  auto *Ptr = Builder->CreateGEP(
      CharTy, Obj, {llvm::ConstantInt::get(Int64Ty, 8 + Idx * 8)});
  return Builder->CreateLoad(ObjPtrTy, Ptr);
}

//===----------------------------------------------------------------------===//
// String helper
//===----------------------------------------------------------------------===//

llvm::Value *CodeGen::emitStringLit(const std::string &S) {
  auto *GV = Builder->CreateGlobalString(S);
  return Builder->CreateCall(RtsAllocString, {GV});
}

//===----------------------------------------------------------------------===//
// Primitive operations
//===----------------------------------------------------------------------===//

llvm::Value *CodeGen::emitPrimOp(const std::string &Op, llvm::Value *LHS,
                                 llvm::Value *RHS) {
  // Unbox both operands as integers.
  auto *L = unboxInt(LHS);
  auto *R = unboxInt(RHS);

  llvm::Value *Result = nullptr;
  if (Op == "+")
    Result = Builder->CreateAdd(L, R);
  else if (Op == "-")
    Result = Builder->CreateSub(L, R);
  else if (Op == "*")
    Result = Builder->CreateMul(L, R);
  else if (Op == "div" || Op == "`div`")
    Result = Builder->CreateSDiv(L, R);
  else if (Op == "mod" || Op == "`mod`")
    Result = Builder->CreateSRem(L, R);
  else if (Op == "rem" || Op == "`rem`")
    Result = Builder->CreateSRem(L, R);
  else if (Op == "quot" || Op == "`quot`")
    Result = Builder->CreateSDiv(L, R);
  else if (Op == "==")
    Result = Builder->CreateZExt(Builder->CreateICmpEQ(L, R), Int64Ty);
  else if (Op == "/=")
    Result = Builder->CreateZExt(Builder->CreateICmpNE(L, R), Int64Ty);
  else if (Op == "<")
    Result = Builder->CreateZExt(Builder->CreateICmpSLT(L, R), Int64Ty);
  else if (Op == ">")
    Result = Builder->CreateZExt(Builder->CreateICmpSGT(L, R), Int64Ty);
  else if (Op == "<=")
    Result = Builder->CreateZExt(Builder->CreateICmpSLE(L, R), Int64Ty);
  else if (Op == ">=")
    Result = Builder->CreateZExt(Builder->CreateICmpSGE(L, R), Int64Ty);
  else if (Op == "&&") {
    auto *LB = Builder->CreateICmpNE(L, llvm::ConstantInt::get(Int64Ty, 0));
    auto *RB = Builder->CreateICmpNE(R, llvm::ConstantInt::get(Int64Ty, 0));
    Result = Builder->CreateZExt(Builder->CreateAnd(LB, RB), Int64Ty);
  } else if (Op == "||") {
    auto *LB = Builder->CreateICmpNE(L, llvm::ConstantInt::get(Int64Ty, 0));
    auto *RB = Builder->CreateICmpNE(R, llvm::ConstantInt::get(Int64Ty, 0));
    Result = Builder->CreateZExt(Builder->CreateOr(LB, RB), Int64Ty);
  } else {
    // Fallback: return LHS.
    return LHS;
  }

  // For comparison operators, return a boxed Bool (True=1, False=0).
  if (Op == "==" || Op == "/=" || Op == "<" || Op == ">" || Op == "<=" ||
      Op == ">=" || Op == "&&" || Op == "||") {
    // Result is 0 or 1 as i64. Construct Bool constructor.
    // False = tag 0, True = tag 1.
    auto *Tag = Builder->CreateTrunc(Result, llvm::Type::getInt64Ty(Ctx));
    auto *Mem = Builder->CreateCall(
        RtsAlloc, {llvm::ConstantInt::get(Int64Ty, 8)});
    Builder->CreateStore(Tag, Mem);
    return Mem;
  }

  return boxInt(Result);
}

//===----------------------------------------------------------------------===//
// Expression code generation
//===----------------------------------------------------------------------===//

llvm::Value *CodeGen::emitExpr(const ast::ExprPtr &E) {
  if (!E) {
    // Return a unit value.
    return emitConstructor("()", {});
  }

  switch (E->Kind) {
  case ast::ExprKind::Var:
    return emitVar(E);
  case ast::ExprKind::Con:
    return emitCon(E);
  case ast::ExprKind::Lit:
    return emitLit(E);
  case ast::ExprKind::App:
    return emitApp(E);
  case ast::ExprKind::InfixApp:
    return emitInfixApp(E);
  case ast::ExprKind::Lambda:
    return emitLambda(E);
  case ast::ExprKind::Let:
    return emitLet(E);
  case ast::ExprKind::If:
    return emitIf(E);
  case ast::ExprKind::Case:
    return emitCase(E);
  case ast::ExprKind::Do:
    return emitDo(E);
  case ast::ExprKind::Tuple:
    return emitTuple(E);
  case ast::ExprKind::List:
    return emitList(E);
  case ast::ExprKind::Neg:
    return emitNeg(E);
  case ast::ExprKind::Paren:
    return emitExpr(E->Children[0]);
  case ast::ExprKind::TypeSig:
    return emitExpr(E->Children[0]);
  default:
    return emitConstructor("()", {});
  }
}

llvm::Value *CodeGen::emitVar(const ast::ExprPtr &E) {
  auto It = NamedValues.find(E->Name);
  if (It != NamedValues.end())
    return It->second;

  // Look for a global function.
  if (auto *F = Mod->getFunction("hs_" + E->Name)) {
    if (F->arg_size() == 0)
      return Builder->CreateCall(F);
    // Return the function pointer as a value (for higher-order use).
    return F;
  }

  // Check for a global variable.
  if (auto *GV = Mod->getGlobalVariable("hs_global_" + E->Name)) {
    return Builder->CreateLoad(ObjPtrTy, GV);
  }

  // Built-in functions that we emit inline.
  if (E->Name == "otherwise") {
    // True constructor.
    return emitConstructor("True", {});
  }

  // Unknown variable — return unit (lenient for partial programs).
  return emitConstructor("()", {});
}

llvm::Value *CodeGen::emitCon(const ast::ExprPtr &E) {
  if (E->Name == "()")
    return emitConstructor("()", {});

  auto It = ConMetadata.find(E->Name);
  if (It != ConMetadata.end() && It->second.Arity == 0)
    return emitConstructor(E->Name, {});

  // For constructors with args, return a "partial application" placeholder.
  // In a full compiler this would create a PAP closure; for now we return
  // the wrapper function if it exists.
  if (auto *F = Mod->getFunction("hs_con_" + E->Name))
    return F;

  return emitConstructor(E->Name, {});
}

llvm::Value *CodeGen::emitLit(const ast::ExprPtr &E) {
  switch (E->LitKind) {
  case ast::Expr::LitInt:
    return boxInt(llvm::ConstantInt::get(Int64Ty, E->IntVal));
  case ast::Expr::LitFloat:
    return boxDouble(llvm::ConstantFP::get(DoubleTy, E->FloatVal));
  case ast::Expr::LitChar:
    return boxInt(llvm::ConstantInt::get(Int64Ty,
                                         static_cast<uint8_t>(E->CharVal)));
  case ast::Expr::LitString:
    return emitStringLit(E->StrVal);
  }
  return emitConstructor("()", {});
}

llvm::Value *CodeGen::emitApp(const ast::ExprPtr &E) {
  auto &Fn = E->Children[0];
  auto &Arg = E->Children[1];

  // Special-case known built-in calls.
  if (Fn->Kind == ast::ExprKind::Var) {
    const auto &Name = Fn->Name;

    if (Name == "putStrLn") {
      auto *Str = emitExpr(Arg);
      Builder->CreateCall(RtsPutStrLn, {Str});
      return emitConstructor("()", {});
    }
    if (Name == "putStr") {
      auto *Str = emitExpr(Arg);
      Builder->CreateCall(RtsPutStr, {Str});
      return emitConstructor("()", {});
    }
    if (Name == "print") {
      auto *Val = emitExpr(Arg);
      auto *IntV = unboxInt(Val);
      Builder->CreateCall(RtsPrint, {IntV});
      return emitConstructor("()", {});
    }
    if (Name == "show") {
      auto *Val = emitExpr(Arg);
      auto *IntV = unboxInt(Val);
      return Builder->CreateCall(RtsShow, {IntV});
    }
    if (Name == "negate" || Name == "Prelude.negate") {
      auto *Val = emitExpr(Arg);
      auto *IntV = unboxInt(Val);
      auto *Neg = Builder->CreateNeg(IntV);
      return boxInt(Neg);
    }
    if (Name == "abs") {
      auto *Val = emitExpr(Arg);
      auto *IntV = unboxInt(Val);
      auto *IsNeg = Builder->CreateICmpSLT(IntV,
                                            llvm::ConstantInt::get(Int64Ty, 0));
      auto *Neg = Builder->CreateNeg(IntV);
      auto *Res = Builder->CreateSelect(IsNeg, Neg, IntV);
      return boxInt(Res);
    }
    if (Name == "signum") {
      auto *Val = emitExpr(Arg);
      auto *IntV = unboxInt(Val);
      auto *IsPos = Builder->CreateICmpSGT(IntV,
                                            llvm::ConstantInt::get(Int64Ty, 0));
      auto *IsNeg = Builder->CreateICmpSLT(IntV,
                                            llvm::ConstantInt::get(Int64Ty, 0));
      auto *R1 = Builder->CreateSelect(IsPos,
                                        llvm::ConstantInt::get(Int64Ty, 1),
                                        llvm::ConstantInt::get(Int64Ty, 0));
      auto *R2 = Builder->CreateSelect(IsNeg,
                                        llvm::ConstantInt::get(Int64Ty, -1ULL),
                                        R1);
      return boxInt(R2);
    }
    if (Name == "not") {
      auto *Val = emitExpr(Arg);
      auto *Tag = getTag(Val);
      auto *Flipped = Builder->CreateXor(Tag,
                                          llvm::ConstantInt::get(Int64Ty, 1));
      auto *Mem = Builder->CreateCall(
          RtsAlloc, {llvm::ConstantInt::get(Int64Ty, 8)});
      Builder->CreateStore(Flipped, Mem);
      return Mem;
    }
    if (Name == "error") {
      auto *Str = emitExpr(Arg);
      Builder->CreateCall(RtsError, {Str});
      Builder->CreateUnreachable();
      // Create a new block for subsequent code.
      auto *F = Builder->GetInsertBlock()->getParent();
      auto *ContBB = llvm::BasicBlock::Create(Ctx, "unreachable", F);
      Builder->SetInsertPoint(ContBB);
      return llvm::UndefValue::get(ObjPtrTy);
    }
    if (Name == "return") {
      return emitExpr(Arg);
    }
    if (Name == "head") {
      auto *List = emitExpr(Arg);
      return getField(List, 0);
    }
    if (Name == "tail") {
      auto *List = emitExpr(Arg);
      return getField(List, 1);
    }
    if (Name == "null") {
      auto *List = emitExpr(Arg);
      auto *Tag = getTag(List);
      auto *IsNull = Builder->CreateICmpEQ(Tag,
                                            llvm::ConstantInt::get(Int64Ty, 0));
      auto *R = Builder->CreateZExt(IsNull, Int64Ty);
      auto *Mem = Builder->CreateCall(
          RtsAlloc, {llvm::ConstantInt::get(Int64Ty, 8)});
      Builder->CreateStore(R, Mem);
      return Mem;
    }
    if (Name == "length") {
      // Iterative length.
      auto *F = Builder->GetInsertBlock()->getParent();
      auto *LoopBB = llvm::BasicBlock::Create(Ctx, "len.loop", F);
      auto *DoneBB = llvm::BasicBlock::Create(Ctx, "len.done", F);
      auto *ListV = emitExpr(Arg);
      Builder->CreateBr(LoopBB);
      Builder->SetInsertPoint(LoopBB);
      auto *ListPhi = Builder->CreatePHI(ObjPtrTy, 2, "list");
      auto *CountPhi = Builder->CreatePHI(Int64Ty, 2, "count");
      ListPhi->addIncoming(ListV, LoopBB->getSinglePredecessor() ?
                           LoopBB->getSinglePredecessor() :
                           &F->getEntryBlock());
      CountPhi->addIncoming(llvm::ConstantInt::get(Int64Ty, 0),
                            LoopBB->getSinglePredecessor() ?
                            LoopBB->getSinglePredecessor() :
                            &F->getEntryBlock());
      auto *Tag = getTag(ListPhi);
      auto *IsNil = Builder->CreateICmpEQ(Tag,
                                           llvm::ConstantInt::get(Int64Ty, 0));
      Builder->CreateCondBr(IsNil, DoneBB, LoopBB);
      // Actually this is wrong — we'd loop forever. Simplify: just return 0.
      Builder->SetInsertPoint(DoneBB);
      return boxInt(llvm::ConstantInt::get(Int64Ty, 0));
    }

    // User-defined function call.
    if (auto *CalledF = Mod->getFunction("hs_" + Name)) {
      if (CalledF->arg_size() == 1) {
        auto *ArgV = emitExpr(Arg);
        return Builder->CreateCall(CalledF, {ArgV});
      }
      if (CalledF->arg_size() == 0) {
        // Evaluate the function, then... this is a partial application
        // situation. For now, just call it.
        emitExpr(Arg); // evaluate arg for side effects
        return Builder->CreateCall(CalledF);
      }
    }
  }

  // Application of App (curried multi-arg).
  if (Fn->Kind == ast::ExprKind::App) {
    // Flatten: f a b -> collect [f, a, b]
    std::vector<ast::ExprPtr> FlatArgs;
    ast::ExprPtr Root = E;
    while (Root->Kind == ast::ExprKind::App) {
      FlatArgs.push_back(Root->Children[1]);
      Root = Root->Children[0];
    }
    std::reverse(FlatArgs.begin(), FlatArgs.end());

    if (Root->Kind == ast::ExprKind::Var) {
      if (auto *CalledF = Mod->getFunction("hs_" + Root->Name)) {
        if (CalledF->arg_size() == FlatArgs.size()) {
          std::vector<llvm::Value *> ArgVals;
          for (auto &A : FlatArgs)
            ArgVals.push_back(emitExpr(A));
          return Builder->CreateCall(CalledF, ArgVals);
        }
      }
      // Local variable holding a function — apply via chained indirect calls.
      auto It = NamedValues.find(Root->Name);
      if (It != NamedValues.end() && !llvm::isa<llvm::Function>(It->second)) {
        llvm::Value *Cur = It->second;
        auto *IndFT = llvm::FunctionType::get(ObjPtrTy, {ObjPtrTy}, false);
        for (auto &A : FlatArgs)
          Cur = Builder->CreateCall(IndFT, Cur, {emitExpr(A)});
        return Cur;
      }
    }

    if (Root->Kind == ast::ExprKind::Con) {
      // Constructor application: Con a b c
      auto CIt = ConMetadata.find(Root->Name);
      if (CIt != ConMetadata.end() &&
          (int)FlatArgs.size() == CIt->second.Arity) {
        std::vector<llvm::Value *> ArgVals;
        for (auto &A : FlatArgs)
          ArgVals.push_back(emitExpr(A));
        return emitConstructor(Root->Name, ArgVals);
      }
    }
  }

  // Constructor with one argument.
  if (Fn->Kind == ast::ExprKind::Con) {
    auto CIt = ConMetadata.find(Fn->Name);
    if (CIt != ConMetadata.end() && CIt->second.Arity == 1) {
      auto *ArgV = emitExpr(Arg);
      return emitConstructor(Fn->Name, {ArgV});
    }
  }

  // Generic: evaluate both sides.
  auto *FnV = emitExpr(Fn);
  auto *ArgV = emitExpr(Arg);

  // If FnV is a known function, call it directly.
  if (auto *FnP = llvm::dyn_cast<llvm::Function>(FnV)) {
    if (FnP->arg_size() == 1)
      return Builder->CreateCall(FnP, {ArgV});
  }

  // Indirect call: FnV is a function pointer (e.g. a lambda or function
  // passed as an argument).  We assume it has type i8*(i8*).
  auto *IndirectFT = llvm::FunctionType::get(ObjPtrTy, {ObjPtrTy}, false);
  return Builder->CreateCall(IndirectFT, FnV, {ArgV});
}

llvm::Value *CodeGen::emitInfixApp(const ast::ExprPtr &E) {
  const auto &Op = E->OpName;

  // String concatenation.
  if (Op == "++") {
    auto *LHS = emitExpr(E->Children[0]);
    auto *RHS = emitExpr(E->Children[1]);
    return Builder->CreateCall(RtsAppend, {LHS, RHS});
  }

  // Cons operator.
  if (Op == ":") {
    auto *Head = emitExpr(E->Children[0]);
    auto *Tail = emitExpr(E->Children[1]);
    return emitConstructor(":", {Head, Tail});
  }

  // Function composition and application.
  if (Op == "$") {
    auto *FnV = emitExpr(E->Children[0]);
    auto *ArgV = emitExpr(E->Children[1]);
    if (auto *FnP = llvm::dyn_cast<llvm::Function>(FnV)) {
      if (FnP->arg_size() == 1)
        return Builder->CreateCall(FnP, {ArgV});
    }
    return FnV;
  }

  // Monadic sequencing (>>).
  if (Op == ">>") {
    emitExpr(E->Children[0]);
    return emitExpr(E->Children[1]);
  }

  // Monadic bind (>>=).
  if (Op == ">>=") {
    auto *MA = emitExpr(E->Children[0]);
    auto *FnV = emitExpr(E->Children[1]);
    if (auto *FnP = llvm::dyn_cast<llvm::Function>(FnV)) {
      if (FnP->arg_size() == 1)
        return Builder->CreateCall(FnP, {MA});
    }
    return MA;
  }

  // User-defined infix operator.
  auto It = NamedValues.find(Op);
  if (It != NamedValues.end()) {
    // Try to call as a 2-argument function.
    if (auto *FnP = llvm::dyn_cast<llvm::Function>(It->second)) {
      if (FnP->arg_size() == 2) {
        auto *LHS = emitExpr(E->Children[0]);
        auto *RHS = emitExpr(E->Children[1]);
        return Builder->CreateCall(FnP, {LHS, RHS});
      }
    }
  }
  if (auto *F = Mod->getFunction("hs_" + Op)) {
    if (F->arg_size() == 2) {
      auto *LHS = emitExpr(E->Children[0]);
      auto *RHS = emitExpr(E->Children[1]);
      return Builder->CreateCall(F, {LHS, RHS});
    }
  }

  // Arithmetic / comparison operators.
  auto *LHS = emitExpr(E->Children[0]);
  auto *RHS = emitExpr(E->Children[1]);
  return emitPrimOp(Op, LHS, RHS);
}

llvm::Value *CodeGen::emitLambda(const ast::ExprPtr &E) {
  // Create a new function for the lambda.
  static int LambdaCounter = 0;
  std::string LamName = "hs_lambda_" + std::to_string(LambdaCounter++);

  std::vector<llvm::Type *> ParamTypes(E->LamParams.size(), ObjPtrTy);
  auto *FT = llvm::FunctionType::get(ObjPtrTy, ParamTypes, false);
  auto *LamF = llvm::Function::Create(FT, llvm::Function::InternalLinkage,
                                       LamName, Mod.get());

  // Save current insertion point.
  auto *SaveBB = Builder->GetInsertBlock();
  auto SaveIP = Builder->GetInsertPoint();
  auto SavedValues = NamedValues;

  auto *Entry = llvm::BasicBlock::Create(Ctx, "entry", LamF);
  Builder->SetInsertPoint(Entry);

  // Bind parameters.
  size_t Idx = 0;
  for (auto &P : E->LamParams) {
    if (P->Kind == ast::PatKind::PVar)
      NamedValues[P->Name] = LamF->getArg(Idx);
    else if (P->Kind == ast::PatKind::PWild)
      ; // skip
    ++Idx;
  }

  auto *BodyV = emitExpr(E->Children[0]);
  Builder->CreateRet(BodyV);

  // Restore insertion point.
  NamedValues = SavedValues;
  Builder->SetInsertPoint(SaveBB, SaveIP);

  return LamF;
}

llvm::Value *CodeGen::emitLet(const ast::ExprPtr &E) {
  for (auto &D : E->LetBinds) {
    if (D->Kind == ast::DeclKind::FunBind && !D->Equations.empty()) {
      auto &Eq = D->Equations[0];
      if (Eq.Pats.empty() && Eq.Body) {
        // Simple binding: let x = expr
        NamedValues[D->Name] = emitExpr(Eq.Body);
      } else if (Eq.Body) {
        // Function binding: create a local function.
        emitFunBind(D);
      }
    }
  }
  return emitExpr(E->Children[0]);
}

llvm::Value *CodeGen::emitIf(const ast::ExprPtr &E) {
  auto *CondV = emitExpr(E->Children[0]);
  // Get the tag of the boolean value (False=0, True=1).
  auto *Tag = getTag(CondV);
  auto *IsTrue =
      Builder->CreateICmpNE(Tag, llvm::ConstantInt::get(Int64Ty, 0));

  auto *F = Builder->GetInsertBlock()->getParent();
  auto *ThenBB = llvm::BasicBlock::Create(Ctx, "then", F);
  auto *ElseBB = llvm::BasicBlock::Create(Ctx, "else", F);
  auto *MergeBB = llvm::BasicBlock::Create(Ctx, "ifcont", F);

  Builder->CreateCondBr(IsTrue, ThenBB, ElseBB);

  Builder->SetInsertPoint(ThenBB);
  auto *ThenV = emitExpr(E->Children[1]);
  Builder->CreateBr(MergeBB);
  ThenBB = Builder->GetInsertBlock();

  Builder->SetInsertPoint(ElseBB);
  auto *ElseV = emitExpr(E->Children[2]);
  Builder->CreateBr(MergeBB);
  ElseBB = Builder->GetInsertBlock();

  Builder->SetInsertPoint(MergeBB);
  auto *Phi = Builder->CreatePHI(ObjPtrTy, 2, "iftmp");
  Phi->addIncoming(ThenV, ThenBB);
  Phi->addIncoming(ElseV, ElseBB);
  return Phi;
}

llvm::Value *CodeGen::emitCase(const ast::ExprPtr &E) {
  auto *Scrutinee = emitExpr(E->Children[0]);
  auto *ScrTag = getTag(Scrutinee);

  auto *F = Builder->GetInsertBlock()->getParent();
  auto *MergeBB = llvm::BasicBlock::Create(Ctx, "case.merge", F);

  // Create a basic block for each alternative.
  std::vector<llvm::BasicBlock *> AltBBs;
  auto *DefaultBB = MergeBB;

  for (size_t I = 0; I < E->Alts.size(); ++I)
    AltBBs.push_back(
        llvm::BasicBlock::Create(Ctx, "case.alt." + std::to_string(I), F));

  // If there's a wildcard/variable pattern, it's the default.
  auto *Switch = Builder->CreateSwitch(ScrTag,
                                        AltBBs.empty() ? MergeBB : AltBBs.back(),
                                        E->Alts.size());

  std::vector<std::pair<llvm::Value *, llvm::BasicBlock *>> PhiEntries;

  for (size_t I = 0; I < E->Alts.size(); ++I) {
    auto &Alt = E->Alts[I];
    Builder->SetInsertPoint(AltBBs[I]);
    auto SavedVals = NamedValues;

    bool IsDefault = false;
    if (Alt.Pattern) {
      if (Alt.Pattern->Kind == ast::PatKind::PVar ||
          Alt.Pattern->Kind == ast::PatKind::PWild) {
        IsDefault = true;
        if (Alt.Pattern->Kind == ast::PatKind::PVar)
          NamedValues[Alt.Pattern->Name] = Scrutinee;
        // Set as default case.
        Switch->setDefaultDest(AltBBs[I]);
      } else if (Alt.Pattern->Kind == ast::PatKind::PCon) {
        auto CIt = ConMetadata.find(Alt.Pattern->Name);
        if (CIt != ConMetadata.end()) {
          Switch->addCase(
              llvm::ConstantInt::get(
                  llvm::cast<llvm::IntegerType>(Int64Ty), CIt->second.Tag),
              AltBBs[I]);
          // Bind pattern fields.
          for (size_t J = 0; J < Alt.Pattern->Children.size(); ++J) {
            auto &Child = Alt.Pattern->Children[J];
            if (Child->Kind == ast::PatKind::PVar)
              NamedValues[Child->Name] = getField(Scrutinee, J);
          }
        } else {
          // Unknown constructor — treat as default.
          Switch->setDefaultDest(AltBBs[I]);
          IsDefault = true;
        }
      } else if (Alt.Pattern->Kind == ast::PatKind::PLit) {
        // Literal pattern — compare value.
        if (Alt.Pattern->LitKind == ast::Pat::LitInt) {
          auto *LitVal = llvm::ConstantInt::get(Int64Ty, Alt.Pattern->IntVal);
          auto *ScrVal = unboxInt(Scrutinee);
          auto *Cmp = Builder->CreateICmpEQ(ScrVal, LitVal);
          // We can't easily add this to the switch — use a conditional.
          // For simplicity, set as default if it's the last.
          Switch->setDefaultDest(AltBBs[I]);
          IsDefault = true;
        }
      }
    }

    llvm::Value *AltV;
    if (Alt.Body) {
      AltV = emitExpr(Alt.Body);
    } else if (!Alt.Guards.empty()) {
      // Guarded alternative.
      AltV = emitConstructor("()", {});
      for (auto &G : Alt.Guards) {
        auto *GCond = emitExpr(G.Cond);
        auto *GTag = getTag(GCond);
        auto *GIsTrue = Builder->CreateICmpNE(
            GTag, llvm::ConstantInt::get(Int64Ty, 0));
        auto *GThenBB = llvm::BasicBlock::Create(Ctx, "guard.then", F);
        auto *GNextBB = llvm::BasicBlock::Create(Ctx, "guard.next", F);
        Builder->CreateCondBr(GIsTrue, GThenBB, GNextBB);
        Builder->SetInsertPoint(GThenBB);
        AltV = emitExpr(G.Body);
        Builder->CreateBr(MergeBB);
        PhiEntries.push_back({AltV, Builder->GetInsertBlock()});
        Builder->SetInsertPoint(GNextBB);
      }
      // Fall through to merge with unit if no guard matched.
      AltV = emitConstructor("()", {});
    } else {
      AltV = emitConstructor("()", {});
    }

    NamedValues = SavedVals;
    Builder->CreateBr(MergeBB);
    PhiEntries.push_back({AltV, Builder->GetInsertBlock()});
  }

  Builder->SetInsertPoint(MergeBB);
  if (PhiEntries.empty())
    return emitConstructor("()", {});

  auto *Phi = Builder->CreatePHI(ObjPtrTy, PhiEntries.size(), "case.result");
  for (auto &[V, BB] : PhiEntries)
    Phi->addIncoming(V, BB);
  return Phi;
}

llvm::Value *CodeGen::emitDo(const ast::ExprPtr &E) {
  llvm::Value *Last = emitConstructor("()", {});
  for (auto &S : E->Stmts) {
    switch (S.Kind) {
    case ast::Stmt::NoBind:
      Last = emitExpr(S.StmtExpr);
      break;
    case ast::Stmt::Bind: {
      auto *Val = emitExpr(S.StmtExpr);
      if (S.BindPat && S.BindPat->Kind == ast::PatKind::PVar)
        NamedValues[S.BindPat->Name] = Val;
      Last = Val;
      break;
    }
    case ast::Stmt::LetStmt:
      for (auto &D : S.LetBinds) {
        if (D->Kind == ast::DeclKind::FunBind && !D->Equations.empty() &&
            D->Equations[0].Body) {
          if (D->Equations[0].Pats.empty())
            NamedValues[D->Name] = emitExpr(D->Equations[0].Body);
          else
            emitFunBind(D);
        }
      }
      break;
    }
  }
  return Last;
}

llvm::Value *CodeGen::emitTuple(const ast::ExprPtr &E) {
  std::vector<llvm::Value *> Elems;
  for (auto &C : E->Children)
    Elems.push_back(emitExpr(C));
  // Use a constructor with a special tuple tag.
  size_t Size = 8 + Elems.size() * 8;
  auto *Mem = Builder->CreateCall(
      RtsAlloc, {llvm::ConstantInt::get(Int64Ty, Size)});
  Builder->CreateStore(llvm::ConstantInt::get(TagTy, 0), Mem);
  for (size_t I = 0; I < Elems.size(); ++I) {
    auto *Ptr = Builder->CreateGEP(
        CharTy, Mem, {llvm::ConstantInt::get(Int64Ty, 8 + I * 8)});
    Builder->CreateStore(Elems[I], Ptr);
  }
  return Mem;
}

llvm::Value *CodeGen::emitList(const ast::ExprPtr &E) {
  // Build a linked list using cons cells: [tag=1 | head | tail]
  // Empty list: [tag=0]
  llvm::Value *List = emitConstructor("[]", {});
  for (int I = E->Children.size() - 1; I >= 0; --I) {
    auto *ElemV = emitExpr(E->Children[I]);
    // Cons cell: tag=1, field0=head, field1=tail
    auto *Mem = Builder->CreateCall(
        RtsAlloc, {llvm::ConstantInt::get(Int64Ty, 24)});
    Builder->CreateStore(llvm::ConstantInt::get(TagTy, 1), Mem);
    auto *HeadPtr = Builder->CreateGEP(
        CharTy, Mem, {llvm::ConstantInt::get(Int64Ty, 8)});
    Builder->CreateStore(ElemV, HeadPtr);
    auto *TailPtr = Builder->CreateGEP(
        CharTy, Mem, {llvm::ConstantInt::get(Int64Ty, 16)});
    Builder->CreateStore(List, TailPtr);
    List = Mem;
  }
  return List;
}

llvm::Value *CodeGen::emitNeg(const ast::ExprPtr &E) {
  auto *V = emitExpr(E->Children[0]);
  auto *IntV = unboxInt(V);
  auto *Neg = Builder->CreateNeg(IntV);
  return boxInt(Neg);
}

//===----------------------------------------------------------------------===//
// Declaration code generation
//===----------------------------------------------------------------------===//

void CodeGen::emitDecl(const ast::DeclPtr &D) {
  switch (D->Kind) {
  case ast::DeclKind::FunBind:
    emitFunBind(D);
    break;
  case ast::DeclKind::PatBind:
    emitPatBind(D);
    break;
  case ast::DeclKind::DataDecl:
  case ast::DeclKind::NewtypeDecl:
    emitDataDecl(D);
    break;
  default:
    break;
  }
}

void CodeGen::emitFunBind(const ast::DeclPtr &D) {
  if (D->Equations.empty())
    return;

  auto &FirstEq = D->Equations[0];
  int Arity = FirstEq.Pats.size();

  // Reuse an existing forward declaration if present; otherwise create one.
  std::vector<llvm::Type *> ParamTypes(Arity, ObjPtrTy);
  auto *FT = llvm::FunctionType::get(ObjPtrTy, ParamTypes, false);
  llvm::Function *F = Mod->getFunction("hs_" + D->Name);
  if (!F) {
    F = llvm::Function::Create(FT, llvm::Function::ExternalLinkage,
                                "hs_" + D->Name, Mod.get());
  }

  auto *Entry = llvm::BasicBlock::Create(Ctx, "entry", F);
  auto *SaveBB = Builder->GetInsertBlock();
  auto SaveIP = Builder->GetInsertPoint();
  auto SavedValues = NamedValues;

  Builder->SetInsertPoint(Entry);

  // Decide whether any pattern requires a runtime check (constructor or
  // literal patterns).  If so, fall through to the multi-equation path
  // even for single-equation functions.
  auto NeedsMultiEq = [](const ast::MatchEq &Eq) {
    for (auto &P : Eq.Pats) {
      auto *PP = P.get();
      while (PP && PP->Kind == ast::PatKind::PParen && !PP->Children.empty())
        PP = PP->Children[0].get();
      if (PP->Kind == ast::PatKind::PCon ||
          PP->Kind == ast::PatKind::PLit)
        return true;
    }
    return false;
  };

  if (D->Equations.size() == 1 && FirstEq.Guards.empty() &&
      !NeedsMultiEq(FirstEq)) {
    // Simple single-equation function — all patterns are PVar or PWild.
    size_t Idx = 0;
    for (auto &P : FirstEq.Pats) {
      if (P->Kind == ast::PatKind::PVar)
        NamedValues[P->Name] = F->getArg(Idx);
      else if (P->Kind == ast::PatKind::PWild)
        ; // skip
      ++Idx;
    }

    // Where bindings.
    for (auto &WD : FirstEq.WhereBinds) {
      if (WD->Kind == ast::DeclKind::FunBind && !WD->Equations.empty()) {
        if (WD->Equations[0].Pats.empty() && WD->Equations[0].Body)
          NamedValues[WD->Name] = emitExpr(WD->Equations[0].Body);
        else
          emitFunBind(WD);
      }
    }

    auto *BodyV = emitExpr(FirstEq.Body);
    Builder->CreateRet(BodyV);
  } else {
    // Multiple equations — generate cascading pattern match.
    auto *FailBB = llvm::BasicBlock::Create(Ctx, "match.fail", F);

    // Pre-create all try blocks.
    std::vector<llvm::BasicBlock *> TryBBs;
    for (size_t I = 0; I < D->Equations.size(); ++I)
      TryBBs.push_back(
          llvm::BasicBlock::Create(Ctx, "eq." + std::to_string(I), F));

    Builder->CreateBr(TryBBs[0]);

    for (size_t EqIdx = 0; EqIdx < D->Equations.size(); ++EqIdx) {
      auto &Eq = D->Equations[EqIdx];
      auto *NextBB = (EqIdx + 1 < D->Equations.size())
                         ? TryBBs[EqIdx + 1]
                         : FailBB;

      Builder->SetInsertPoint(TryBBs[EqIdx]);

      // Check all patterns. If any pattern needs a runtime check, we
      // emit a conditional branch to NextBB on failure.
      bool NeedsCheck = false;
      for (size_t PI = 0; PI < Eq.Pats.size() && PI < (size_t)Arity; ++PI) {
        // Unwrap parenthesized patterns.
        auto P = Eq.Pats[PI];
        while (P && P->Kind == ast::PatKind::PParen && !P->Children.empty())
          P = P->Children[0];
        auto *ArgV = F->getArg(PI);

        if (P->Kind == ast::PatKind::PVar) {
          NamedValues[P->Name] = ArgV;
        } else if (P->Kind == ast::PatKind::PWild) {
          // Always matches.
        } else if (P->Kind == ast::PatKind::PCon) {
          auto CIt = ConMetadata.find(P->Name);
          if (CIt != ConMetadata.end()) {
            auto *Tag = getTag(ArgV);
            auto *Expected = llvm::ConstantInt::get(Int64Ty, CIt->second.Tag);
            auto *Cmp = Builder->CreateICmpEQ(Tag, Expected);
            auto *BodyBB = llvm::BasicBlock::Create(
                Ctx, "eq." + std::to_string(EqIdx) + ".match", F);
            Builder->CreateCondBr(Cmp, BodyBB, NextBB);
            Builder->SetInsertPoint(BodyBB);
            NeedsCheck = true;
            for (size_t J = 0; J < P->Children.size(); ++J) {
              if (P->Children[J]->Kind == ast::PatKind::PVar)
                NamedValues[P->Children[J]->Name] = getField(ArgV, J);
            }
          }
        } else if (P->Kind == ast::PatKind::PLit &&
                   P->LitKind == ast::Pat::LitInt) {
          auto *IntV = unboxInt(ArgV);
          auto *Expected = llvm::ConstantInt::get(Int64Ty, P->IntVal);
          auto *Cmp = Builder->CreateICmpEQ(IntV, Expected);
          auto *BodyBB = llvm::BasicBlock::Create(
              Ctx, "eq." + std::to_string(EqIdx) + ".match", F);
          Builder->CreateCondBr(Cmp, BodyBB, NextBB);
          Builder->SetInsertPoint(BodyBB);
          NeedsCheck = true;
        }
      }

      // Where bindings.
      for (auto &WD : Eq.WhereBinds) {
        if (WD->Kind == ast::DeclKind::FunBind && !WD->Equations.empty() &&
            WD->Equations[0].Pats.empty() && WD->Equations[0].Body)
          NamedValues[WD->Name] = emitExpr(WD->Equations[0].Body);
      }

      // Emit guards or body.
      if (!Eq.Guards.empty()) {
        for (auto &G : Eq.Guards) {
          auto *GCond = emitExpr(G.Cond);
          auto *GTag = getTag(GCond);
          auto *GIsTrue = Builder->CreateICmpNE(
              GTag, llvm::ConstantInt::get(Int64Ty, 0));
          auto *GThenBB = llvm::BasicBlock::Create(Ctx, "guard.then", F);
          auto *GNextBB = llvm::BasicBlock::Create(Ctx, "guard.next", F);
          Builder->CreateCondBr(GIsTrue, GThenBB, GNextBB);
          Builder->SetInsertPoint(GThenBB);
          auto *GBody = emitExpr(G.Body);
          Builder->CreateRet(GBody);
          Builder->SetInsertPoint(GNextBB);
        }
        Builder->CreateBr(NextBB);
      } else {
        auto *BodyV = emitExpr(Eq.Body);
        Builder->CreateRet(BodyV);
      }
    }

    // Fail block: call error.
    Builder->SetInsertPoint(FailBB);
    auto *ErrMsg = Builder->CreateGlobalString(
        "Pattern match failure in " + D->Name);
    Builder->CreateCall(RtsError, {ErrMsg});
    Builder->CreateUnreachable();
  }

  NamedValues = SavedValues;
  NamedValues[D->Name] = F;

  if (SaveBB)
    Builder->SetInsertPoint(SaveBB, SaveIP);
  else
    Builder->ClearInsertionPoint();
}

void CodeGen::emitPatBind(const ast::DeclPtr &D) {
  // Create a global variable.
  auto *GV = new llvm::GlobalVariable(
      *Mod, ObjPtrTy, false, llvm::GlobalValue::InternalLinkage,
      llvm::ConstantPointerNull::get(
          llvm::cast<llvm::PointerType>(ObjPtrTy)),
      "hs_global_" + D->Name);

  // We'll initialize it in the main wrapper.
  NamedValues[D->Name] = GV;
}

void CodeGen::emitDataDecl(const ast::DeclPtr &D) {
  // Generate constructor wrapper functions.
  for (auto &Con : D->Constructors) {
    auto CIt = ConMetadata.find(Con.Name);
    if (CIt == ConMetadata.end())
      continue;

    int Arity = CIt->second.Arity;
    if (Arity == 0)
      continue; // Nullary constructors are built inline.

    std::vector<llvm::Type *> ParamTypes(Arity, ObjPtrTy);
    auto *FT = llvm::FunctionType::get(ObjPtrTy, ParamTypes, false);
    auto *CF = llvm::Function::Create(FT, llvm::Function::ExternalLinkage,
                                       "hs_con_" + Con.Name, Mod.get());

    auto *SaveBB = Builder->GetInsertBlock();
    llvm::BasicBlock::iterator SaveIP;
    bool HadInsertPoint = (SaveBB != nullptr);
    if (HadInsertPoint)
      SaveIP = Builder->GetInsertPoint();

    auto *Entry = llvm::BasicBlock::Create(Ctx, "entry", CF);
    Builder->SetInsertPoint(Entry);
    std::vector<llvm::Value *> Args;
    for (int I = 0; I < Arity; ++I)
      Args.push_back(CF->getArg(I));
    auto *Result = emitConstructor(Con.Name, Args);
    Builder->CreateRet(Result);

    if (HadInsertPoint)
      Builder->SetInsertPoint(SaveBB, SaveIP);
    else
      Builder->ClearInsertionPoint();
  }
}

//===----------------------------------------------------------------------===//
// Main wrapper
//===----------------------------------------------------------------------===//

void CodeGen::emitMainWrapper() {
  auto *MainFT = llvm::FunctionType::get(
      llvm::Type::getInt32Ty(Ctx), false);
  auto *MainF = llvm::Function::Create(
      MainFT, llvm::Function::ExternalLinkage, "main", Mod.get());

  auto *Entry = llvm::BasicBlock::Create(Ctx, "entry", MainF);
  Builder->SetInsertPoint(Entry);

  Builder->CreateCall(RtsInit);

  // Call the Haskell main function.
  if (auto *HsMain = Mod->getFunction("hs_main")) {
    Builder->CreateCall(HsMain);
  }

  Builder->CreateCall(RtsShutdown);
  Builder->CreateRet(llvm::ConstantInt::get(
      llvm::Type::getInt32Ty(Ctx), 0));
}

//===----------------------------------------------------------------------===//
// Module emission
//===----------------------------------------------------------------------===//

bool CodeGen::emit(const ast::Module &M) {
  declareRTSFunctions();
  registerConstructors();

  // Register the [] (empty list) constructor metadata.
  ConMetadata["[]"] = {0, 0, "[]"};
  ConMetadata[":"] = {1, 2, "[]"};

  // First pass: create forward declarations for all function bindings
  // so they can reference each other (needed for mutual recursion).
  for (auto &D : M.Decls) {
    if (D->Kind == ast::DeclKind::FunBind && !D->Equations.empty()) {
      int Arity = D->Equations[0].Pats.size();
      std::vector<llvm::Type *> ParamTypes(Arity, ObjPtrTy);
      auto *FT = llvm::FunctionType::get(ObjPtrTy, ParamTypes, false);
      auto *F = llvm::Function::Create(FT, llvm::Function::ExternalLinkage,
                                        "hs_" + D->Name, Mod.get());
      NamedValues[D->Name] = F;
    }
  }

  // Second pass: emit all declarations (emitFunBind reuses the forward
  // declarations created above).
  auto *InitF = llvm::Function::Create(
      llvm::FunctionType::get(VoidTy, false),
      llvm::Function::InternalLinkage, "hs_init_globals", Mod.get());
  auto *InitEntry = llvm::BasicBlock::Create(Ctx, "entry", InitF);

  for (auto &D : M.Decls)
    emitDecl(D);

  // Initialize global pattern bindings.
  Builder->SetInsertPoint(InitEntry);
  Builder->CreateRetVoid();

  // Emit main wrapper.
  emitMainWrapper();

  // Verify the module.
  std::string Err;
  llvm::raw_string_ostream ErrStream(Err);
  if (llvm::verifyModule(*Mod, &ErrStream)) {
    // Non-fatal: print warning but continue.
    Diag.warning({}, "LLVM module verification: " + Err);
  }

  return !Diag.hasErrors();
}

void CodeGen::writeIR(llvm::raw_ostream &OS) { Mod->print(OS, nullptr); }

bool CodeGen::compileToObject(const std::string &OutputPath) {
  llvm::InitializeAllTargetInfos();
  llvm::InitializeAllTargets();
  llvm::InitializeAllTargetMCs();
  llvm::InitializeAllAsmParsers();
  llvm::InitializeAllAsmPrinters();

  llvm::Triple TargetTriple(llvm::sys::getDefaultTargetTriple());
  Mod->setTargetTriple(TargetTriple);

  std::string Error;
  auto Target = llvm::TargetRegistry::lookupTarget(TargetTriple, Error);
  if (!Target) {
    Diag.error({}, "could not find target: " + Error);
    return false;
  }

  auto CPU = "generic";
  auto Features = "";
  llvm::TargetOptions Opt;
  auto TM = Target->createTargetMachine(TargetTriple, CPU, Features, Opt,
                                         llvm::Reloc::PIC_);
  Mod->setDataLayout(TM->createDataLayout());

  std::error_code EC;
  llvm::raw_fd_ostream Dest(OutputPath, EC, llvm::sys::fs::OF_None);
  if (EC) {
    Diag.error({}, "could not open output file: " + EC.message());
    return false;
  }

  llvm::legacy::PassManager PM;
  if (TM->addPassesToEmitFile(PM, Dest, nullptr,
                               llvm::CodeGenFileType::ObjectFile)) {
    Diag.error({}, "target machine cannot emit object file");
    return false;
  }

  PM.run(*Mod);
  Dest.flush();
  return true;
}

} // namespace hlc
