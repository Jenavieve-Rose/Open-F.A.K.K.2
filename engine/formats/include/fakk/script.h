// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - tokenizer for Ritual's text formats (TIKI, shaders,
// URC, sound alias lists).
//
// Quake III script rules: whitespace separates tokens, `//` and `/* */`
// comment (not nested), double quotes group, `{` and `}` are tokens of their
// own. Every token records its line, so parsers can read "the rest of this
// line". The DOS end-of-file byte (0x1A), present in one retail file, is
// whitespace.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace fakk {

constexpr size_t kScriptMaxTokenLength = 1024; // MAX_TOKEN_CHARS
constexpr size_t kScriptMaxBytes       = 8u << 20;

struct ScriptToken {
    std::string text;
    int32_t     line   = 0;
    int32_t     file   = 0; // which file, when included files are spliced in
    bool        quoted = false;
};

// Splits a whole file into tokens. Fails on an unterminated quote, a token
// over kScriptMaxTokenLength, or a file over kScriptMaxBytes. An unterminated
// block comment runs to the end of the file, as in Quake III.
bool Tokenize(std::string_view text, std::vector<ScriptToken> &out, std::string *error);

// Walks a token list.
class ScriptCursor {
public:
    explicit ScriptCursor(const std::vector<ScriptToken> &tokens) : tokens_(tokens) {}

    bool atEnd() const { return pos_ >= tokens_.size(); }
    const ScriptToken &peek() const { return tokens_[pos_]; }
    const ScriptToken &next() { return tokens_[pos_++]; }
    // A further token on the same line as the last one returned.
    bool onSameLine() const
    {
        return !atEnd() && pos_ > 0 && tokens_[pos_].line == tokens_[pos_ - 1].line
            && tokens_[pos_].file == tokens_[pos_ - 1].file;
    }
    int32_t line() const { return pos_ > 0 ? tokens_[pos_ - 1].line : (atEnd() ? 0 : tokens_[0].line); }
    // Remaining tokens of the current line.
    std::vector<std::string> restOfLine();
    // Skips to the token after the `}` that closes the block just opened.
    bool skipBlock();

private:
    const std::vector<ScriptToken> &tokens_;
    size_t                          pos_ = 0;
};

bool EqualsNoCase(std::string_view a, std::string_view b);

} // namespace fakk
