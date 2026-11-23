// SPDX-License-Identifier: GPL-2.0-or-later
// Open-F.A.K.K.2 - tokenizer for Ritual's text formats.

#include "fakk/script.h"

#include "util.h"

namespace fakk {

using detail::SetError;

namespace {

bool IsSpace(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f' || c == '\v' || c == 0x1a || c == 0; }

} // namespace

bool EqualsNoCase(std::string_view a, std::string_view b)
{
    if (a.size() != b.size()) {
        return false;
    }
    for (size_t i = 0; i < a.size(); ++i) {
        char x = a[i], y = b[i];
        x      = (x >= 'A' && x <= 'Z') ? static_cast<char>(x - 'A' + 'a') : x;
        y      = (y >= 'A' && y <= 'Z') ? static_cast<char>(y - 'A' + 'a') : y;
        if (x != y) {
            return false;
        }
    }
    return true;
}

bool Tokenize(std::string_view text, std::vector<ScriptToken> &out, std::string *error)
{
    out.clear();
    if (text.size() > kScriptMaxBytes) {
        SetError(error, "script: file is larger than " + std::to_string(kScriptMaxBytes) + " bytes");
        return false;
    }
    int32_t line = 1;
    size_t  i    = 0;
    const size_t n = text.size();
    while (i < n) {
        const char c = text[i];
        if (c == '\n') {
            ++line;
            ++i;
            continue;
        }
        if (IsSpace(c)) {
            ++i;
            continue;
        }
        if (c == '/' && i + 1 < n && text[i + 1] == '/') {
            while (i < n && text[i] != '\n') {
                ++i;
            }
            continue;
        }
        if (c == '/' && i + 1 < n && text[i + 1] == '*') {
            const int32_t start = line;
            i += 2;
            while (i + 1 < n && !(text[i] == '*' && text[i + 1] == '/')) {
                line += text[i] == '\n';
                ++i;
            }
            // Quake III's parser lets a block comment run to the end of the
            // file; one retail TIKI file ends inside one.
            (void)start;
            i = i + 1 >= n ? n : i + 2;
            continue;
        }
        ScriptToken token;
        token.line = line;
        if (c == '"') {
            token.quoted = true;
            ++i;
            while (i < n && text[i] != '"') {
                if (text[i] == '\n') {
                    SetError(error, "script: quote opened on line " + std::to_string(line) + " is not closed");
                    return false;
                }
                token.text.push_back(text[i++]);
            }
            if (i >= n) {
                SetError(error, "script: quote opened on line " + std::to_string(line) + " is not closed");
                return false;
            }
            ++i;
        } else if (c == '{' || c == '}') {
            token.text.assign(1, c);
            ++i;
        } else {
            while (i < n && !IsSpace(text[i]) && text[i] != '{' && text[i] != '}' && text[i] != '"'
                   && !(text[i] == '/' && i + 1 < n && (text[i + 1] == '/' || text[i + 1] == '*'))) {
                token.text.push_back(text[i++]);
            }
        }
        if (token.text.size() > kScriptMaxTokenLength) {
            SetError(error, "script: token on line " + std::to_string(line) + " exceeds the token size limit");
            return false;
        }
        out.push_back(std::move(token));
    }
    return true;
}

std::vector<std::string> ScriptCursor::restOfLine()
{
    std::vector<std::string> args;
    while (onSameLine() && (peek().quoted || (peek().text != "{" && peek().text != "}"))) {
        args.push_back(next().text);
    }
    return args;
}

bool ScriptCursor::skipBlock()
{
    int depth = 1;
    while (!atEnd()) {
        const ScriptToken &t = next();
        if (t.quoted) {
            continue;
        }
        if (t.text == "{") {
            ++depth;
        } else if (t.text == "}" && --depth == 0) {
            return true;
        }
    }
    return false;
}

} // namespace fakk
