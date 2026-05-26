//===--- Diagnostic.h - HLC Diagnostic Reporting ----------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef HLC_BASIC_DIAGNOSTIC_H
#define HLC_BASIC_DIAGNOSTIC_H

#include "hlc/Basic/SourceLocation.h"
#include <string>
#include <vector>

namespace hlc {

enum class DiagKind { Error, Warning, Note };

struct Diagnostic {
  DiagKind Kind;
  SourceLocation Loc;
  std::string Message;
};

/// Collects diagnostics emitted during compilation.
class DiagnosticEngine {
public:
  void error(const SourceLocation &Loc, const std::string &Msg);
  void warning(const SourceLocation &Loc, const std::string &Msg);
  void note(const SourceLocation &Loc, const std::string &Msg);

  bool hasErrors() const { return ErrorCount > 0; }
  unsigned getErrorCount() const { return ErrorCount; }

  const std::vector<Diagnostic> &getDiagnostics() const { return Diags; }

  /// Print all diagnostics to stderr.
  void printAll() const;

private:
  std::vector<Diagnostic> Diags;
  unsigned ErrorCount = 0;
};

} // namespace hlc

#endif // HLC_BASIC_DIAGNOSTIC_H
