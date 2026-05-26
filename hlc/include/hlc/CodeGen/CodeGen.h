//===--- CodeGen.h - LLVM IR Code Generation for Haskell --------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Generates LLVM IR from a type-checked Haskell AST. Uses a boxed
// representation: every Haskell value is a pointer to a heap object.
//
//===----------------------------------------------------------------------===//

#ifndef HLC_CODEGEN_CODEGEN_H
#define HLC_CODEGEN_CODEGEN_H

#include "hlc/AST/AST.h"
#include "hlc/Basic/Diagnostic.h"
#include "hlc/Sema/Sema.h"

#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/LLVMContext.h"
#include "llvm/IR/Module.h"
#include "llvm/Target/TargetMachine.h"

#include <map>
#include <memory>
#include <string>

namespace hlc {

/// Code generator that lowers a Haskell module to LLVM IR.
///
/// Calling convention / data representation:
///   - Every Haskell value is represented as an i8* (boxed pointer).
///   - Heap objects start with a 64-bit tag word:
///       bits [63:2] = payload-specific
///       bits [1:0]  = object kind (0 = constructor, 1 = function/PAP,
///                                   2 = thunk, 3 = indirection)
///   - Constructors: [tag_word | field0 | field1 | ...]
///   - Int#: [tag_word | i64 value]
///   - String: C string pointer stored as payload
class CodeGen {
public:
  CodeGen(llvm::LLVMContext &Ctx, const std::string &ModuleName,
          DiagnosticEngine &Diag, Sema &SemaRef);

  /// Emit LLVM IR for the entire module.
  bool emit(const ast::Module &M);

  /// Get the generated LLVM module.
  std::unique_ptr<llvm::Module> takeModule() { return std::move(Mod); }

  /// Write the module as LLVM IR text.
  void writeIR(llvm::raw_ostream &OS);

  /// Compile to an object file.
  bool compileToObject(const std::string &OutputPath);

private:
  llvm::LLVMContext &Ctx;
  std::unique_ptr<llvm::Module> Mod;
  std::unique_ptr<llvm::IRBuilder<>> Builder;
  DiagnosticEngine &Diag;
  Sema &SemaRef;

  // Commonly used types.
  llvm::Type *ObjPtrTy;   // i8*
  llvm::Type *TagTy;      // i64
  llvm::Type *Int64Ty;    // i64
  llvm::Type *DoubleTy;   // double
  llvm::Type *CharTy;     // i8
  llvm::Type *VoidTy;     // void

  // Runtime function declarations.
  llvm::FunctionCallee RtsAlloc;       // hlc_alloc(size) -> i8*
  llvm::FunctionCallee RtsPutStrLn;    // hlc_putStrLn(i8*) -> void
  llvm::FunctionCallee RtsPutStr;      // hlc_putStr(i8*) -> void
  llvm::FunctionCallee RtsPrint;       // hlc_print_int(i64) -> void
  llvm::FunctionCallee RtsPrintDouble; // hlc_print_double(double) -> void
  llvm::FunctionCallee RtsError;       // hlc_error(i8*) -> void
  llvm::FunctionCallee RtsInit;        // hlc_rts_init() -> void
  llvm::FunctionCallee RtsShutdown;    // hlc_rts_shutdown() -> void
  llvm::FunctionCallee RtsAllocString; // hlc_alloc_string(i8*) -> i8*
  llvm::FunctionCallee RtsShow;        // hlc_show_int(i64) -> i8*
  llvm::FunctionCallee RtsAppend;      // hlc_string_append(i8*, i8*) -> i8*
  llvm::FunctionCallee RtsEqString;    // hlc_string_eq(i8*, i8*) -> i64

  // Symbol table: name -> LLVM value (globals, functions, locals).
  std::map<std::string, llvm::Value *> NamedValues;

  // Constructor metadata.
  struct ConMeta {
    int Tag;
    int Arity;
    std::string TypeName;
  };
  std::map<std::string, ConMeta> ConMetadata;

  // Setup.
  void declareRTSFunctions();
  void registerConstructors();

  // Code generation for declarations.
  void emitDecl(const ast::DeclPtr &D);
  void emitFunBind(const ast::DeclPtr &D);
  void emitPatBind(const ast::DeclPtr &D);
  void emitDataDecl(const ast::DeclPtr &D);

  // Code generation for expressions.
  llvm::Value *emitExpr(const ast::ExprPtr &E);
  llvm::Value *emitVar(const ast::ExprPtr &E);
  llvm::Value *emitCon(const ast::ExprPtr &E);
  llvm::Value *emitLit(const ast::ExprPtr &E);
  llvm::Value *emitApp(const ast::ExprPtr &E);
  llvm::Value *emitInfixApp(const ast::ExprPtr &E);
  llvm::Value *emitLambda(const ast::ExprPtr &E);
  llvm::Value *emitLet(const ast::ExprPtr &E);
  llvm::Value *emitIf(const ast::ExprPtr &E);
  llvm::Value *emitCase(const ast::ExprPtr &E);
  llvm::Value *emitDo(const ast::ExprPtr &E);
  llvm::Value *emitTuple(const ast::ExprPtr &E);
  llvm::Value *emitList(const ast::ExprPtr &E);
  llvm::Value *emitNeg(const ast::ExprPtr &E);

  // Primitive operations.
  llvm::Value *emitPrimOp(const std::string &Op, llvm::Value *LHS,
                          llvm::Value *RHS);

  // Boxing / unboxing.
  llvm::Value *boxInt(llvm::Value *V);
  llvm::Value *unboxInt(llvm::Value *V);
  llvm::Value *boxDouble(llvm::Value *V);
  llvm::Value *unboxDouble(llvm::Value *V);
  llvm::Value *boxChar(llvm::Value *V);
  llvm::Value *unboxChar(llvm::Value *V);

  // Constructors.
  llvm::Value *emitConstructor(const std::string &Name,
                               const std::vector<llvm::Value *> &Args);
  llvm::Value *getTag(llvm::Value *Obj);
  llvm::Value *getField(llvm::Value *Obj, int Idx);

  // Pattern matching.
  void emitPatternMatch(llvm::Value *Scrutinee, const ast::Alt &A,
                        llvm::BasicBlock *SuccBB, llvm::BasicBlock *FailBB,
                        std::map<std::string, llvm::Value *> &Bindings);

  // String helpers.
  llvm::Value *emitStringLit(const std::string &S);

  // Main function wrapper.
  void emitMainWrapper();
};

} // namespace hlc

#endif // HLC_CODEGEN_CODEGEN_H
