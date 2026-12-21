#include "config.hpp"

#include <iostream>

namespace cfg
{

// ---------------------------------------------------------------------------
// Tokenizer
// ---------------------------------------------------------------------------

static bool isSpecial(char c)
{
    return c == '{' || c == '}' || c == ';';
}

static bool isSpace(char c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f';
}

std::vector<Token> tokenize(const std::string &text)
{
    std::vector<Token> tokens;
    int line = 1;
    size_t i = 0;

    while (i < text.size())
    {
        char c = text[i];
        if (c == '\n')
        {
            line++;
            i++;
        }
        else if (isSpace(c))
            i++;
        else if (c == '#')
        {
            while (i < text.size() && text[i] != '\n')
                i++;
        }
        else if (isSpecial(c))
        {
            tokens.push_back({std::string(1, c), line});
            i++;
        }
        else
        {
            size_t start = i;
            while (i < text.size() && !isSpace(text[i]) && !isSpecial(text[i]) && text[i] != '#')
                i++;
            tokens.push_back({text.substr(start, i - start), line});
        }
    }
    return tokens;
}

// ---------------------------------------------------------------------------
// Errors
// ---------------------------------------------------------------------------

bool fail(int line, const std::string &message)
{
    std::cerr << "config:" << line << ": " << message << "\n";
    return false;
}

// ---------------------------------------------------------------------------
// Value parsers
// ---------------------------------------------------------------------------

// Parses a non-empty string of digits into `out`, rejecting values above `max`.
bool parseNumber(const std::string &s, size_t max, size_t &out)
{
    if (s.empty())
        return false;
    out = 0;
    for (char c : s)
    {
        if (c < '0' || c > '9')
            return false;
        size_t digit = c - '0';
        if (out > (max - digit) / 10)
            return false;
        out = out * 10 + digit;
    }
    return true;
}

// "10", "10K", "10M", "10G" (case-insensitive) -> bytes.
bool parseSize(const std::string &s, size_t &out)
{
    if (s.empty())
        return false;
    size_t multiplier = 1;
    std::string digits = s;
    char last = s.back();
    if (last == 'k' || last == 'K')
        multiplier = 1024;
    else if (last == 'm' || last == 'M')
        multiplier = 1024 * 1024;
    else if (last == 'g' || last == 'G')
        multiplier = 1024 * 1024 * 1024;
    if (multiplier != 1)
        digits.pop_back();

    size_t value;
    if (!parseNumber(digits, std::numeric_limits<size_t>::max() / multiplier, value))
        return false;
    out = value * multiplier;
    return true;
}

// Accepts a dotted IPv4 address (normalized, so "127.000.0.1" == "127.0.0.1")
// or "localhost".
bool parseHost(const std::string &s, std::string &out)
{
    if (s == "localhost")
    {
        out = "127.0.0.1";
        return true;
    }
    std::string normalized;
    size_t start = 0;
    for (int part = 0; part < 4; part++)
    {
        size_t dot = s.find('.', start);
        if ((part < 3) != (dot != std::string::npos))
            return false;
        std::string octet = s.substr(start, dot == std::string::npos ? std::string::npos : dot - start);
        size_t value;
        if (octet.size() > 3 || !parseNumber(octet, 255, value))
            return false;
        normalized += (part ? "." : "") + std::to_string(value);
        start = dot + 1;
    }
    out = normalized;
    return true;
}

// "host:port" or "port" (host defaults to 0.0.0.0).
bool parseListen(const std::string &s, std::string &host, int &port)
{
    size_t colon = s.rfind(':');
    std::string portText = s;
    host = "0.0.0.0";
    if (colon != std::string::npos)
    {
        if (!parseHost(s.substr(0, colon), host))
            return false;
        portText = s.substr(colon + 1);
    }
    size_t value;
    if (!parseNumber(portText, 65535, value) || value == 0)
        return false;
    port = static_cast<int>(value);
    return true;
}

// ---------------------------------------------------------------------------
// Argument checks
// ---------------------------------------------------------------------------

// Rejects a second occurrence of a directive that may appear only once per block.
bool once(std::set<std::string> &seen, const Token &name)
{
    if (!seen.insert(name.text).second)
        return fail(name.line, "duplicate '" + name.text + "'");
    return true;
}

bool argCount(const Token &name, const std::vector<std::string> &args, size_t min, size_t max)
{
    if (args.size() < min || args.size() > max)
        return fail(name.line, "wrong number of arguments for '" + name.text + "'");
    return true;
}

bool parseBodySize(const Token &name, const std::vector<std::string> &args, size_t &out)
{
    if (!argCount(name, args, 1, 1))
        return false;
    if (!parseSize(args[0], out))
        return fail(name.line, "invalid size '" + args[0] + "'");
    return true;
}

bool parseBodySizeOnce(const Token &name, const std::vector<std::string> &args,
                       std::set<std::string> &seen, size_t &out)
{
    return once(seen, name) && parseBodySize(name, args, out);
}

// ---------------------------------------------------------------------------
// Parser: token cursor
// ---------------------------------------------------------------------------

bool Parser::expect(const std::string &text)
{
    if (atEnd())
        return fail(lastLine(), "expected '" + text + "', got end of file");
    const Token &t = next();
    if (t.text != text)
        return fail(t.line, "expected '" + text + "', got '" + t.text + "'");
    return true;
}

// Collects the arguments of a directive up to its ';'.
bool Parser::readArgs(const Token &name, std::vector<std::string> &args)
{
    while (true)
    {
        if (atEnd())
            return fail(name.line, "missing ';' after '" + name.text + "'");
        const Token &t = next();
        if (t.text == ";")
            return true;
        if (t.text == "{" || t.text == "}")
            return fail(name.line, "missing ';' after '" + name.text + "'");
        args.push_back(t.text);
    }
}

} // namespace cfg
