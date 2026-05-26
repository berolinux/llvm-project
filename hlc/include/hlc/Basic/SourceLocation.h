//===--- SourceLocation.h - Haskell Source Locations -------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef HLC_BASIC_SOURCELOCATION_H
#define HLC_BASIC_SOURCELOCATION_H

#include <string>

namespace hlc {

/// A location in a source file.
struct SourceLocation {
  std::string Filename;
  int Line = 1;
  int Column = 1;

  std::string toString() const {
    return Filename + ":" + std::to_string(Line) + ":" +
           std::to_string(Column);
  }
};

/// A range in a source file.
struct SourceRange {
  SourceLocation Begin;
  SourceLocation End;
};

} // namespace hlc

#endif // HLC_BASIC_SOURCELOCATION_H
