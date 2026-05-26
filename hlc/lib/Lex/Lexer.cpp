//===--- Lexer.cpp - Haskell Lexer Implementation -------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "hlc/Lex/Lexer.h"
#include <algorithm>
#include <cassert>
#include <cctype>
#include <unordered_map>

namespace hlc {

static const std::unordered_map<std::string, TokenKind> Keywords = {
    {"case", TokenKind::KW_case},
    {"class", TokenKind::KW_class},
    {"data", TokenKind::KW_data},
    {"default", TokenKind::KW_default},
    {"deriving", TokenKind::KW_deriving},
    {"do", TokenKind::KW_do},
    {"else", TokenKind::KW_else},
    {"foreign", TokenKind::KW_foreign},
    {"if", TokenKind::KW_if},
    {"import", TokenKind::KW_import},
    {"in", TokenKind::KW_in},
    {"infix", TokenKind::KW_infix},
    {"infixl", TokenKind::KW_infixl},
    {"infixr", TokenKind::KW_infixr},
    {"instance", TokenKind::KW_instance},
    {"let", TokenKind::KW_let},
    {"module", TokenKind::KW_module},
    {"newtype", TokenKind::KW_newtype},
    {"of", TokenKind::KW_of},
    {"then", TokenKind::KW_then},
    {"type", TokenKind::KW_type},
    {"where", TokenKind::KW_where},
    {"_", TokenKind::KW_underscore},
    {"forall", TokenKind::KW_forall},
    {"family", TokenKind::KW_family},
    {"role", TokenKind::KW_role},
    {"pattern", TokenKind::KW_pattern},
    {"qualified", TokenKind::KW_qualified},
    {"as", TokenKind::KW_as},
    {"hiding", TokenKind::KW_hiding},
};

static bool isSymbolChar(char C) {
  return C == '!' || C == '#' || C == '$' || C == '%' || C == '&' ||
         C == '*' || C == '+' || C == '.' || C == '/' || C == '<' ||
         C == '=' || C == '>' || C == '?' || C == '@' || C == '\\' ||
         C == '^' || C == '|' || C == '-' || C == '~' || C == ':';
}

static bool isIdentChar(char C) {
  return std::isalnum(static_cast<unsigned char>(C)) || C == '_' || C == '\'';
}

Lexer::Lexer(const std::string &Source, const std::string &Filename,
             DiagnosticEngine &Diag)
    : Src(Source), Filename(Filename), Diag(Diag) {}

char Lexer::peek() const {
  if (Pos >= Src.size())
    return '\0';
  return Src[Pos];
}

char Lexer::peekAt(size_t Offset) const {
  size_t P = Pos + Offset;
  if (P >= Src.size())
    return '\0';
  return Src[P];
}

char Lexer::advance() {
  char C = Src[Pos++];
  if (C == '\n') {
    ++Line;
    Col = 1;
  } else {
    ++Col;
  }
  return C;
}

SourceLocation Lexer::currentLoc() const {
  return {Filename, Line, Col};
}

Token Lexer::makeToken(TokenKind K, const std::string &Text, int StartLine,
                       int StartCol) const {
  Token T;
  T.Kind = K;
  T.Text = Text;
  T.Loc = {Filename, StartLine, StartCol};
  T.Line = StartLine;
  T.Column = StartCol;
  return T;
}

void Lexer::skipLineComment() {
  // Skip past --
  while (!atEnd() && peek() != '\n')
    advance();
}

bool Lexer::skipBlockComment() {
  // We've already consumed {-
  int Depth = 1;
  while (!atEnd() && Depth > 0) {
    if (peek() == '{' && peekAt(1) == '-') {
      advance();
      advance();
      ++Depth;
    } else if (peek() == '-' && peekAt(1) == '}') {
      advance();
      advance();
      --Depth;
    } else {
      advance();
    }
  }
  return Depth == 0;
}

void Lexer::skipWhitespaceAndComments() {
  while (!atEnd()) {
    char C = peek();
    if (C == ' ' || C == '\t' || C == '\r' || C == '\n' || C == '\f') {
      advance();
    } else if (C == '-' && peekAt(1) == '-' && !isSymbolChar(peekAt(2))) {
      skipLineComment();
    } else if (C == '{' && peekAt(1) == '-') {
      advance();
      advance();
      if (!skipBlockComment()) {
        Diag.error(currentLoc(), "unterminated block comment");
        return;
      }
    } else {
      break;
    }
  }
}

void Lexer::lexNumber() {
  int StartLine = Line, StartCol = Col;
  std::string Num;
  bool IsFloat = false;

  // Handle hex/octal.
  if (peek() == '0' && (peekAt(1) == 'x' || peekAt(1) == 'X')) {
    Num += advance();
    Num += advance();
    while (!atEnd() && std::isxdigit(static_cast<unsigned char>(peek())))
      Num += advance();
    Token T = makeToken(TokenKind::IntegerLit, Num, StartLine, StartCol);
    T.IntVal = std::stoll(Num, nullptr, 16);
    Tokens.push_back(T);
    return;
  }
  if (peek() == '0' && (peekAt(1) == 'o' || peekAt(1) == 'O')) {
    Num += advance();
    Num += advance();
    while (!atEnd() && peek() >= '0' && peek() <= '7')
      Num += advance();
    Token T = makeToken(TokenKind::IntegerLit, Num, StartLine, StartCol);
    T.IntVal = std::stoll(Num, nullptr, 8);
    Tokens.push_back(T);
    return;
  }

  while (!atEnd() && std::isdigit(static_cast<unsigned char>(peek())))
    Num += advance();

  if (peek() == '.' && std::isdigit(static_cast<unsigned char>(peekAt(1)))) {
    IsFloat = true;
    Num += advance(); // .
    while (!atEnd() && std::isdigit(static_cast<unsigned char>(peek())))
      Num += advance();
  }

  if (peek() == 'e' || peek() == 'E') {
    IsFloat = true;
    Num += advance();
    if (peek() == '+' || peek() == '-')
      Num += advance();
    while (!atEnd() && std::isdigit(static_cast<unsigned char>(peek())))
      Num += advance();
  }

  if (IsFloat) {
    Token T = makeToken(TokenKind::FloatLit, Num, StartLine, StartCol);
    T.FloatVal = std::stod(Num);
    Tokens.push_back(T);
  } else {
    Token T = makeToken(TokenKind::IntegerLit, Num, StartLine, StartCol);
    T.IntVal = std::stoll(Num);
    Tokens.push_back(T);
  }
}

void Lexer::lexString() {
  int StartLine = Line, StartCol = Col;
  advance(); // opening "
  std::string Val;
  std::string Raw = "\"";

  while (!atEnd() && peek() != '"') {
    if (peek() == '\\') {
      Raw += advance();
      if (atEnd())
        break;
      char Esc = advance();
      Raw += Esc;
      switch (Esc) {
      case 'n':
        Val += '\n';
        break;
      case 't':
        Val += '\t';
        break;
      case '\\':
        Val += '\\';
        break;
      case '"':
        Val += '"';
        break;
      case '\'':
        Val += '\'';
        break;
      case '0':
        Val += '\0';
        break;
      case 'a':
        Val += '\a';
        break;
      case 'b':
        Val += '\b';
        break;
      case 'f':
        Val += '\f';
        break;
      case 'r':
        Val += '\r';
        break;
      case 'v':
        Val += '\v';
        break;
      default:
        Val += Esc;
        break;
      }
    } else {
      char C = advance();
      Val += C;
      Raw += C;
    }
  }

  if (!atEnd())
    advance(); // closing "
  Raw += '"';

  Token T = makeToken(TokenKind::StringLit, Raw, StartLine, StartCol);
  T.StrVal = Val;
  Tokens.push_back(T);
}

void Lexer::lexChar() {
  int StartLine = Line, StartCol = Col;
  advance(); // opening '
  char Val = 0;
  std::string Raw = "'";

  if (peek() == '\\') {
    Raw += advance();
    char Esc = advance();
    Raw += Esc;
    switch (Esc) {
    case 'n':
      Val = '\n';
      break;
    case 't':
      Val = '\t';
      break;
    case '\\':
      Val = '\\';
      break;
    case '\'':
      Val = '\'';
      break;
    case '0':
      Val = '\0';
      break;
    default:
      Val = Esc;
      break;
    }
  } else {
    Val = advance();
    Raw += Val;
  }

  if (peek() == '\'') {
    advance();
    Raw += '\'';
  } else {
    Diag.error(currentLoc(), "unterminated character literal");
  }

  Token T = makeToken(TokenKind::CharLit, Raw, StartLine, StartCol);
  T.CharVal = Val;
  T.IntVal = static_cast<long long>(static_cast<unsigned char>(Val));
  Tokens.push_back(T);
}

void Lexer::lexIdentOrKeyword() {
  int StartLine = Line, StartCol = Col;
  std::string Ident;
  bool StartsUpper = std::isupper(static_cast<unsigned char>(peek()));

  while (!atEnd() && isIdentChar(peek()))
    Ident += advance();

  // Check for qualified name: Foo.bar or Foo.Bar or Foo.(+)
  if (StartsUpper && peek() == '.') {
    char Next = peekAt(1);
    if (std::islower(static_cast<unsigned char>(Next)) ||
        std::isupper(static_cast<unsigned char>(Next)) ||
        Next == '(') {
      // Could be qualified — but for simplicity, only handle Mod.name
      std::string Qualifier = Ident;
      size_t SavePos = Pos;
      int SaveLine = Line, SaveCol = Col;
      advance(); // skip dot
      std::string Rest;

      if (std::isalpha(static_cast<unsigned char>(peek())) || peek() == '_') {
        while (!atEnd() && isIdentChar(peek()))
          Rest += advance();
        std::string Full = Qualifier + "." + Rest;
        bool RestUpper =
            std::isupper(static_cast<unsigned char>(Rest[0]));
        TokenKind K = RestUpper ? TokenKind::QConId : TokenKind::QVarId;
        Tokens.push_back(makeToken(K, Full, StartLine, StartCol));
        return;
      }

      if (isSymbolChar(peek())) {
        while (!atEnd() && isSymbolChar(peek()))
          Rest += advance();
        std::string Full = Qualifier + "." + Rest;
        TokenKind K =
            Rest[0] == ':' ? TokenKind::QConSym : TokenKind::QVarSym;
        Tokens.push_back(makeToken(K, Full, StartLine, StartCol));
        return;
      }

      // Not a qualified name — backtrack.
      Pos = SavePos;
      Line = SaveLine;
      Col = SaveCol;
    }
  }

  // Check for keyword.
  auto It = Keywords.find(Ident);
  if (It != Keywords.end()) {
    Tokens.push_back(makeToken(It->second, Ident, StartLine, StartCol));
    return;
  }

  TokenKind K = StartsUpper ? TokenKind::ConId : TokenKind::VarId;
  Tokens.push_back(makeToken(K, Ident, StartLine, StartCol));
}

void Lexer::lexOperator() {
  int StartLine = Line, StartCol = Col;
  std::string Op;

  while (!atEnd() && isSymbolChar(peek()))
    Op += advance();

  // Reserved operators.
  if (Op == "->") {
    Tokens.push_back(makeToken(TokenKind::Arrow, Op, StartLine, StartCol));
  } else if (Op == "<-") {
    Tokens.push_back(makeToken(TokenKind::LArrow, Op, StartLine, StartCol));
  } else if (Op == "=>") {
    Tokens.push_back(makeToken(TokenKind::FatArrow, Op, StartLine, StartCol));
  } else if (Op == "::") {
    Tokens.push_back(makeToken(TokenKind::DblColon, Op, StartLine, StartCol));
  } else if (Op == "=") {
    Tokens.push_back(makeToken(TokenKind::Equals, Op, StartLine, StartCol));
  } else if (Op == "\\") {
    Tokens.push_back(
        makeToken(TokenKind::Backslash, Op, StartLine, StartCol));
  } else if (Op == "|") {
    Tokens.push_back(makeToken(TokenKind::Pipe, Op, StartLine, StartCol));
  } else if (Op == "@") {
    Tokens.push_back(makeToken(TokenKind::At, Op, StartLine, StartCol));
  } else if (Op == "~") {
    Tokens.push_back(makeToken(TokenKind::Tilde, Op, StartLine, StartCol));
  } else if (Op == "..") {
    Tokens.push_back(makeToken(TokenKind::DotDot, Op, StartLine, StartCol));
  } else if (Op == ".") {
    Tokens.push_back(makeToken(TokenKind::Dot, Op, StartLine, StartCol));
  } else if (Op == "#") {
    Tokens.push_back(makeToken(TokenKind::Hash, Op, StartLine, StartCol));
  } else {
    TokenKind K = (Op[0] == ':') ? TokenKind::ConSym : TokenKind::VarSym;
    Tokens.push_back(makeToken(K, Op, StartLine, StartCol));
  }
}

bool Lexer::tokenize() {
  while (!atEnd()) {
    skipWhitespaceAndComments();
    if (atEnd())
      break;

    int StartLine = Line, StartCol = Col;
    char C = peek();

    if (std::isdigit(static_cast<unsigned char>(C))) {
      lexNumber();
    } else if (C == '"') {
      lexString();
    } else if (C == '\'' && (peekAt(1) != '\'' || peekAt(2) == '\'')) {
      // Character literal — but not an identifier tick like x'
      // Heuristic: if next char is a closing quote or backslash-something-quote
      lexChar();
    } else if (std::isalpha(static_cast<unsigned char>(C)) || C == '_') {
      lexIdentOrKeyword();
    } else if (C == '(') {
      advance();
      Tokens.push_back(makeToken(TokenKind::LParen, "(", StartLine, StartCol));
    } else if (C == ')') {
      advance();
      Tokens.push_back(makeToken(TokenKind::RParen, ")", StartLine, StartCol));
    } else if (C == '[') {
      advance();
      Tokens.push_back(
          makeToken(TokenKind::LBracket, "[", StartLine, StartCol));
    } else if (C == ']') {
      advance();
      Tokens.push_back(
          makeToken(TokenKind::RBracket, "]", StartLine, StartCol));
    } else if (C == '{') {
      advance();
      Tokens.push_back(makeToken(TokenKind::LBrace, "{", StartLine, StartCol));
    } else if (C == '}') {
      advance();
      Tokens.push_back(makeToken(TokenKind::RBrace, "}", StartLine, StartCol));
    } else if (C == ',') {
      advance();
      Tokens.push_back(makeToken(TokenKind::Comma, ",", StartLine, StartCol));
    } else if (C == ';') {
      advance();
      Tokens.push_back(
          makeToken(TokenKind::Semicolon, ";", StartLine, StartCol));
    } else if (C == '`') {
      advance();
      Tokens.push_back(
          makeToken(TokenKind::Backtick, "`", StartLine, StartCol));
    } else if (isSymbolChar(C)) {
      lexOperator();
    } else {
      Diag.error(currentLoc(),
                 std::string("unexpected character: '") + C + "'");
      advance();
    }
  }

  Tokens.push_back(makeToken(TokenKind::Eof, "", Line, Col));
  return !Diag.hasErrors();
}

const char *tokenKindName(TokenKind Kind) {
  switch (Kind) {
  case TokenKind::Eof:
    return "EOF";
  case TokenKind::Error:
    return "error";
  case TokenKind::IntegerLit:
    return "integer";
  case TokenKind::FloatLit:
    return "float";
  case TokenKind::CharLit:
    return "char";
  case TokenKind::StringLit:
    return "string";
  case TokenKind::VarId:
    return "varid";
  case TokenKind::ConId:
    return "conid";
  case TokenKind::VarSym:
    return "varsym";
  case TokenKind::ConSym:
    return "consym";
  case TokenKind::QVarId:
    return "qvarid";
  case TokenKind::QConId:
    return "qconid";
  case TokenKind::QVarSym:
    return "qvarsym";
  case TokenKind::QConSym:
    return "qconsym";
  case TokenKind::KW_case:
    return "case";
  case TokenKind::KW_class:
    return "class";
  case TokenKind::KW_data:
    return "data";
  case TokenKind::KW_default:
    return "default";
  case TokenKind::KW_deriving:
    return "deriving";
  case TokenKind::KW_do:
    return "do";
  case TokenKind::KW_else:
    return "else";
  case TokenKind::KW_foreign:
    return "foreign";
  case TokenKind::KW_if:
    return "if";
  case TokenKind::KW_import:
    return "import";
  case TokenKind::KW_in:
    return "in";
  case TokenKind::KW_infix:
    return "infix";
  case TokenKind::KW_infixl:
    return "infixl";
  case TokenKind::KW_infixr:
    return "infixr";
  case TokenKind::KW_instance:
    return "instance";
  case TokenKind::KW_let:
    return "let";
  case TokenKind::KW_module:
    return "module";
  case TokenKind::KW_newtype:
    return "newtype";
  case TokenKind::KW_of:
    return "of";
  case TokenKind::KW_then:
    return "then";
  case TokenKind::KW_type:
    return "type";
  case TokenKind::KW_where:
    return "where";
  case TokenKind::KW_underscore:
    return "_";
  case TokenKind::KW_forall:
    return "forall";
  case TokenKind::KW_family:
    return "family";
  case TokenKind::KW_role:
    return "role";
  case TokenKind::KW_pattern:
    return "pattern";
  case TokenKind::KW_qualified:
    return "qualified";
  case TokenKind::KW_as:
    return "as";
  case TokenKind::KW_hiding:
    return "hiding";
  case TokenKind::LParen:
    return "(";
  case TokenKind::RParen:
    return ")";
  case TokenKind::LBracket:
    return "[";
  case TokenKind::RBracket:
    return "]";
  case TokenKind::LBrace:
    return "{";
  case TokenKind::RBrace:
    return "}";
  case TokenKind::Comma:
    return ",";
  case TokenKind::Semicolon:
    return ";";
  case TokenKind::Backtick:
    return "`";
  case TokenKind::DotDot:
    return "..";
  case TokenKind::VLBrace:
    return "{v";
  case TokenKind::VRBrace:
    return "}v";
  case TokenKind::VSemicolon:
    return ";v";
  case TokenKind::Arrow:
    return "->";
  case TokenKind::LArrow:
    return "<-";
  case TokenKind::FatArrow:
    return "=>";
  case TokenKind::DblColon:
    return "::";
  case TokenKind::Equals:
    return "=";
  case TokenKind::Backslash:
    return "\\";
  case TokenKind::Pipe:
    return "|";
  case TokenKind::At:
    return "@";
  case TokenKind::Tilde:
    return "~";
  case TokenKind::Hash:
    return "#";
  case TokenKind::Dot:
    return ".";
  }
  return "unknown";
}

} // namespace hlc
