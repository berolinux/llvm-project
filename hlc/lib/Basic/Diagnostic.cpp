//===--- Diagnostic.cpp - HLC Diagnostic Reporting -------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "hlc/Basic/Diagnostic.h"
#include <iostream>

namespace hlc {

void DiagnosticEngine::error(const SourceLocation &Loc,
                             const std::string &Msg) {
  Diags.push_back({DiagKind::Error, Loc, Msg});
  ++ErrorCount;
}

void DiagnosticEngine::warning(const SourceLocation &Loc,
                               const std::string &Msg) {
  Diags.push_back({DiagKind::Warning, Loc, Msg});
}

void DiagnosticEngine::note(const SourceLocation &Loc,
                            const std::string &Msg) {
  Diags.push_back({DiagKind::Note, Loc, Msg});
}

void DiagnosticEngine::printAll() const {
  for (const auto &D : Diags) {
    const char *KindStr = "note";
    if (D.Kind == DiagKind::Error)
      KindStr = "error";
    else if (D.Kind == DiagKind::Warning)
      KindStr = "warning";

    std::cerr << D.Loc.toString() << ": " << KindStr << ": " << D.Message
              << "\n";
  }
}

} // namespace hlc
