//===--- Layout.cpp - Haskell Layout Rule Implementation ------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Implements the Haskell offside (layout) rule, inserting virtual braces
// and semicolons into the token stream.
//
//===----------------------------------------------------------------------===//

#include "hlc/Lex/Lexer.h"
#include <stack>

namespace hlc {

/// Returns true if the token introduces a layout context (where, let, do, of).
static bool isLayoutKeyword(TokenKind K) {
  return K == TokenKind::KW_where || K == TokenKind::KW_let ||
         K == TokenKind::KW_do || K == TokenKind::KW_of;
}

std::vector<Token> applyLayout(const std::vector<Token> &Tokens) {
  std::vector<Token> Out;
  std::stack<int> IndentStack; // stack of layout context indentation levels
  IndentStack.push(0);        // module-level context at column 0

  auto makeVirtual = [](TokenKind K, const Token &Ref) {
    Token T;
    T.Kind = K;
    T.Line = Ref.Line;
    T.Column = Ref.Column;
    T.Loc = Ref.Loc;
    return T;
  };

  size_t I = 0;
  size_t N = Tokens.size();

  while (I < N) {
    const Token &Tok = Tokens[I];

    if (Tok.Kind == TokenKind::Eof) {
      // Close all open layout contexts.
      while (IndentStack.size() > 1) {
        Out.push_back(makeVirtual(TokenKind::VRBrace, Tok));
        IndentStack.pop();
      }
      Out.push_back(Tok);
      break;
    }

    // If this is a layout keyword, the *next* token determines the context.
    if (isLayoutKeyword(Tok.Kind)) {
      Out.push_back(Tok);
      ++I;

      // Skip to next meaningful token.
      if (I < N && Tokens[I].Kind == TokenKind::LBrace) {
        // Explicit brace — no layout context added.
        Out.push_back(Tokens[I]);
        ++I;
        IndentStack.push(-1); // -1 means explicit brace context
        continue;
      }

      if (I < N) {
        int NewIndent = Tokens[I].Column;
        if (NewIndent > IndentStack.top()) {
          IndentStack.push(NewIndent);
          Out.push_back(makeVirtual(TokenKind::VLBrace, Tokens[I]));
        } else {
          // Empty context.
          Out.push_back(makeVirtual(TokenKind::VLBrace, Tokens[I]));
          Out.push_back(makeVirtual(TokenKind::VRBrace, Tokens[I]));
        }
      }
      continue;
    }

    // Handle indentation-driven layout.
    if (!Out.empty()) {
      const Token &Prev = Out.back();
      // If we're at the start of a new line (different line from prev token).
      if (Tok.Line > Prev.Line && IndentStack.top() > 0) {
        int Ctx = IndentStack.top();
        if (Tok.Column == Ctx) {
          // Same indentation — insert virtual semicolon.
          Out.push_back(makeVirtual(TokenKind::VSemicolon, Tok));
        } else if (Tok.Column < Ctx) {
          // Dedent — close layout context(s).
          while (IndentStack.size() > 1 && IndentStack.top() > 0 &&
                 Tok.Column < IndentStack.top()) {
            Out.push_back(makeVirtual(TokenKind::VRBrace, Tok));
            IndentStack.pop();
          }
          if (IndentStack.top() > 0 && Tok.Column == IndentStack.top()) {
            Out.push_back(makeVirtual(TokenKind::VSemicolon, Tok));
          }
        }
      }
    }

    // Explicit braces tracking.
    if (Tok.Kind == TokenKind::LBrace) {
      IndentStack.push(-1);
    } else if (Tok.Kind == TokenKind::RBrace) {
      if (!IndentStack.empty() && IndentStack.top() == -1)
        IndentStack.pop();
    }

    Out.push_back(Tok);
    ++I;
  }

  return Out;
}

} // namespace hlc
