//===--- hlc.cpp - HLC Haskell Compiler Driver ----------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Driver for the LLVM Haskell compiler.
//
// Usage:
//   hlc hello.hs              # compile and link to ./a.out
//   hlc hello.hs -o hello     # compile and link to ./hello
//   hlc -S hello.hs           # emit LLVM IR to hello.ll
//   hlc -c hello.hs           # emit object file to hello.o
//   hlc --parse-only hello.hs # parse and dump the AST
//   hlc --check hello.hs      # parse and type-check
//
//===----------------------------------------------------------------------===//

#include "hlc/AST/AST.h"
#include "hlc/Basic/Diagnostic.h"
#include "hlc/CodeGen/CodeGen.h"
#include "hlc/Lex/Lexer.h"
#include "hlc/Parse/Parser.h"
#include "hlc/Sema/Sema.h"

#include "llvm/IR/LLVMContext.h"
#include "llvm/Support/CommandLine.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/InitLLVM.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/TargetSelect.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/raw_ostream.h"

#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

using namespace llvm;

static cl::opt<std::string> InputFile(cl::Positional, cl::desc("<input file>"),
                                      cl::Required);
static cl::opt<std::string> OutputFile("o", cl::desc("Output filename"),
                                       cl::value_desc("file"));
static cl::opt<bool> EmitLLVM("S", cl::desc("Emit LLVM IR"));
static cl::opt<bool> CompileOnly("c", cl::desc("Compile to object file only"));
static cl::opt<bool> ParseOnly("parse-only", cl::desc("Parse and dump AST"));
static cl::opt<bool> CheckOnly("check", cl::desc("Parse and type-check only"));
static cl::opt<bool> DumpTokens("dump-tokens", cl::desc("Dump token stream"));

static std::string readFile(const std::string &Path) {
  auto BufOrErr = MemoryBuffer::getFile(Path);
  if (!BufOrErr) {
    std::cerr << "hlc: error: cannot open '" << Path
              << "': " << BufOrErr.getError().message() << "\n";
    return "";
  }
  return (*BufOrErr)->getBuffer().str();
}

/// Determine the runtime library path relative to the compiler binary.
static std::string findRTSLib(const char *Argv0) {
  // Get the directory containing the compiler binary.
  void *P = (void *)(intptr_t)findRTSLib;
  std::string ExePath = llvm::sys::fs::getMainExecutable(Argv0, P);
  llvm::SmallString<256> Dir(ExePath);
  llvm::sys::path::remove_filename(Dir);

  // Search relative to the binary.
  llvm::SmallString<256> Path;
  const char *Suffixes[] = {"lib/libhlc_rts.a", "../lib/libhlc_rts.a",
                            "libhlc_rts.a"};
  for (const char *S : Suffixes) {
    Path = Dir;
    llvm::sys::path::append(Path, S);
    if (llvm::sys::fs::exists(Path))
      return std::string(Path);
  }

  // Also check HLC_RTS_PATH environment variable.
  if (const char *Env = ::getenv("HLC_RTS_PATH"))
    if (llvm::sys::fs::exists(Env))
      return Env;

  // Fallback.
  return "-lhlc_rts";
}

int main(int Argc, const char **Argv) {
  InitLLVM X(Argc, Argv);
  cl::ParseCommandLineOptions(Argc, Argv, "HLC - LLVM Haskell Compiler\n");

  // Initialise LLVM targets.
  InitializeAllTargetInfos();
  InitializeAllTargets();
  InitializeAllTargetMCs();
  InitializeAllAsmParsers();
  InitializeAllAsmPrinters();

  std::string Source = readFile(InputFile);
  if (Source.empty())
    return 1;

  hlc::DiagnosticEngine Diag;

  // Lex.
  hlc::Lexer Lex(Source, InputFile, Diag);
  if (!Lex.tokenize()) {
    Diag.printAll();
    return 1;
  }

  auto Tokens = hlc::applyLayout(Lex.getTokens());

  if (DumpTokens) {
    for (auto &T : Tokens) {
      std::cout << T.Line << ":" << T.Column << " "
                << hlc::tokenKindName(T.Kind) << " '" << T.Text << "'\n";
    }
    return 0;
  }

  // Parse.
  hlc::Parser Parse(Tokens, Diag);
  hlc::ast::Module Mod;
  if (!Parse.parseModule(Mod)) {
    Diag.printAll();
    return 1;
  }

  if (ParseOnly) {
    std::cout << hlc::ast::dumpModule(Mod);
    return 0;
  }

  // Semantic analysis.
  hlc::Sema Sema(Diag);
  if (!Sema.analyse(Mod)) {
    Diag.printAll();
    return 1;
  }

  if (CheckOnly) {
    std::cout << "OK: " << Mod.Name << " type-checks successfully.\n";
    for (auto &[Name, Ty] : Sema.getBindingTypes())
      std::cout << "  " << Name << " :: " << hlc::printType(Ty) << "\n";
    return 0;
  }

  // Code generation.
  LLVMContext Ctx;
  hlc::CodeGen CG(Ctx, Mod.Name, Diag, Sema);
  if (!CG.emit(Mod)) {
    Diag.printAll();
    return 1;
  }

  // Determine output path.
  std::string BaseName = InputFile;
  auto DotPos = BaseName.rfind('.');
  if (DotPos != std::string::npos)
    BaseName = BaseName.substr(0, DotPos);

  if (EmitLLVM) {
    std::string OutPath = OutputFile.empty() ? BaseName + ".ll" : OutputFile;
    std::error_code EC;
    raw_fd_ostream OS(OutPath, EC, sys::fs::OF_Text);
    if (EC) {
      std::cerr << "hlc: error: cannot open output: " << EC.message() << "\n";
      return 1;
    }
    CG.writeIR(OS);
    std::cout << "Wrote LLVM IR to " << OutPath << "\n";
    return 0;
  }

  // Compile to object file.
  std::string ObjPath = BaseName + ".o";
  if (!CG.compileToObject(ObjPath)) {
    Diag.printAll();
    return 1;
  }

  if (CompileOnly) {
    std::string FinalPath = OutputFile.empty() ? ObjPath : OutputFile;
    if (FinalPath != ObjPath)
      llvm::sys::fs::rename(ObjPath, FinalPath);
    std::cout << "Wrote object file to " << FinalPath << "\n";
    return 0;
  }

  // Link.
  std::string ExePath = OutputFile.empty() ? "a.out" : OutputFile.getValue();
  std::string RtsLib = findRTSLib(Argv[0]);
  std::string LinkCmd = "cc " + ObjPath + " " + RtsLib + " -o " + ExePath +
                        " -lm 2>&1";
  int Ret = system(LinkCmd.c_str());
  // Clean up object file.
  llvm::sys::fs::remove(ObjPath);
  if (Ret != 0) {
    std::cerr << "hlc: error: linking failed\n";
    return 1;
  }

  return 0;
}
