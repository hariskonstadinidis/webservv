#include "config.hpp"
#include "file_utils.hpp"

#include <algorithm>
#include <unistd.h>

namespace cfg
{

// ---------------------------------------------------------------------------
// Directives allowed in both server and location blocks
// ---------------------------------------------------------------------------

bool parseErrorPage(const Token &name, const std::vector<std::string> &args,
                    std::map<int, std::string> &pages)
{
    if (!argCount(name, args, 2, UNLIMITED))
        return false;
    for (size_t i = 0; i + 1 < args.size(); i++)
    {
        size_t code;
        if (!parseNumber(args[i], 999, code) || code < 300 || code > 599)
            return fail(name.line, "invalid error code '" + args[i] + "'");
        pages[static_cast<int>(code)] = args.back();
    }
    if (!isRegularFile(args.back()) || access(args.back().c_str(), R_OK) == -1)
        return fail(name.line, "cannot read error page '" + args.back() + "'");
    return true;
}

// ---------------------------------------------------------------------------
// Server directives
// ---------------------------------------------------------------------------

bool parseListenDirective(const Token &name, const std::vector<std::string> &args,
                          std::vector<std::pair<std::string, int>> &listens)
{
    if (!argCount(name, args, 1, 1))
        return false;
    std::pair<std::string, int> listen;
    if (!parseListen(args[0], listen.first, listen.second))
        return fail(name.line, "invalid listen address '" + args[0] + "'");
    if (std::find(listens.begin(), listens.end(), listen) != listens.end())
        return fail(name.line, "duplicate listen '" + args[0] + "'");
    listens.push_back(listen);
    return true;
}

bool parseServerNames(const Token &name, const std::vector<std::string> &args,
                      std::set<std::string> &seen, std::vector<std::string> &serverNames)
{
    if (!once(seen, name) || !argCount(name, args, 1, UNLIMITED))
        return false;
    serverNames = args;
    return true;
}

// ---------------------------------------------------------------------------
// Location directives
// ---------------------------------------------------------------------------

bool parseSingleValue(const Token &name, const std::vector<std::string> &args,
                      std::set<std::string> &seen, std::string &out)
{
    if (!once(seen, name) || !argCount(name, args, 1, 1))
        return false;
    out = args[0];
    return true;
}

bool parseMethods(const Token &name, const std::vector<std::string> &args,
                  std::set<std::string> &seen, std::vector<std::string> &methods)
{
    if (!once(seen, name) || !argCount(name, args, 1, 3))
        return false;
    for (const std::string &method : args)
    {
        if (method != "GET" && method != "POST" && method != "DELETE")
            return fail(name.line, "unsupported method '" + method + "'");
        if (std::find(methods.begin(), methods.end(), method) != methods.end())
            return fail(name.line, "duplicate method '" + method + "'");
        methods.push_back(method);
    }
    return true;
}

bool parseAutoindex(const Token &name, const std::vector<std::string> &args,
                    std::set<std::string> &seen, bool &out)
{
    if (!once(seen, name) || !argCount(name, args, 1, 1))
        return false;
    if (args[0] != "on" && args[0] != "off")
        return fail(name.line, "autoindex must be 'on' or 'off'");
    out = (args[0] == "on");
    return true;
}

bool parseReturn(const Token &name, const std::vector<std::string> &args,
                 std::set<std::string> &seen, Location &location)
{
    if (!once(seen, name) || !argCount(name, args, 2, 2))
        return false;
    size_t code;
    if (!parseNumber(args[0], 999, code)
        || (code != 301 && code != 302 && code != 303 && code != 307 && code != 308))
        return fail(name.line, "invalid redirect code '" + args[0] + "'");
    location.redirectCode = static_cast<int>(code);
    location.redirectTarget = args[1];
    return true;
}

bool parseLocationBodySize(const Token &name, const std::vector<std::string> &args,
                           std::set<std::string> &seen, Location &location, bool &hasBodySize)
{
    if (!parseBodySizeOnce(name, args, seen, location.maxBodySize))
        return false;
    hasBodySize = true;
    return true;
}

bool parseCgi(const Token &name, const std::vector<std::string> &args,
              std::map<std::string, std::string> &cgi)
{
    if (!argCount(name, args, 2, 2))
        return false;
    const std::string &extension = args[0];
    if (extension.size() < 2 || extension[0] != '.')
        return fail(name.line, "cgi extension must look like '.php', got '" + extension + "'");
    if (cgi.count(extension))
        return fail(name.line, "duplicate cgi extension '" + extension + "'");
    if (!isRegularFile(args[1]) || access(args[1].c_str(), X_OK) != 0)
        return fail(name.line, "cgi interpreter '" + args[1] + "' is not executable");
    cgi[extension] = args[1];
    return true;
}

} // namespace cfg
