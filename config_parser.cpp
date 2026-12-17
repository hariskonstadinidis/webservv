#include "config.hpp"
#include "file_utils.hpp"

#include <algorithm>
#include <fstream>
#include <iostream>
#include <sstream>

namespace cfg
{

bool Parser::parse(std::vector<ServerConfig> &servers)
{
    while (!atEnd())
    {
        const Token &t = next();
        if (t.text != "server")
            return fail(t.line, "expected 'server', got '" + t.text + "'");
        if (!expect("{"))
            return false;
        ServerConfig server;
        if (!parseServer(server, t.line))
            return false;
        servers.push_back(server);
    }
    if (servers.empty())
        return fail(lastLine(), "no server block");
    return checkConflicts(servers);
}

// ---------------------------------------------------------------------------
// server { ... }
// ---------------------------------------------------------------------------

bool Parser::parseServer(ServerConfig &server, int serverLine)
{
    std::set<std::string> seen;
    std::vector<bool> locationHasBodySize;

    _serverLines.push_back(serverLine);
    while (true)
    {
        if (atEnd())
            return fail(lastLine(), "unclosed 'server' block");
        const Token &name = next();
        if (name.text == "}")
            break;
        if (name.text == "{" || name.text == ";")
            return fail(name.line, "unexpected '" + name.text + "'");

        bool ok;
        if (name.text == "location")
            ok = parseLocationBlock(server, name, locationHasBodySize);
        else
            ok = parseServerDirective(server, name, seen);
        if (!ok)
            return false;
    }

    if (server.listens.empty())
        return fail(serverLine, "server block has no 'listen'");
    if (server.locations.empty())
        return fail(serverLine, "server block has no 'location'");
    for (const Location &script : server.locations)
        for (const Location &upload : server.locations)
            if (!script.cgi.empty() && !upload.uploadStore.empty()
                && (upload.uploadStore == script.root
                    || upload.uploadStore.compare(0, script.root.size() + 1, script.root + "/") == 0))
                return fail(serverLine, "location '" + upload.path
                    + "' stores uploads where location '" + script.path + "' runs CGI scripts");
    finishServer(server, locationHasBodySize);
    return true;
}

// Reads the arguments of a server-level directive and dispatches on its name.
bool Parser::parseServerDirective(ServerConfig &server, const Token &name, std::set<std::string> &seen)
{
    std::vector<std::string> args;
    if (!readArgs(name, args))
        return false;

    if (name.text == "listen")
        return parseListenDirective(name, args, server.listens);
    if (name.text == "server_name")
        return parseServerNames(name, args, seen, server.serverNames);
    if (name.text == "error_page")
        return parseErrorPage(name, args, server.errorPages);
    if (name.text == "client_max_body_size")
        return parseBodySizeOnce(name, args, seen, server.maxBodySize);
    return fail(name.line, "unknown directive '" + name.text + "' in server block");
}

// Parses a nested location block and adds it to the server.
bool Parser::parseLocationBlock(ServerConfig &server, const Token &name, std::vector<bool> &locationHasBodySize)
{
    Location location;
    bool hasBodySize = false;
    if (!parseLocation(location, hasBodySize))
        return false;
    for (const Location &other : server.locations)
        if (other.path == location.path)
            return fail(name.line, "duplicate location '" + location.path + "'");
    server.locations.push_back(location);
    locationHasBodySize.push_back(hasBodySize);
    return true;
}

// Copies the server's body size and error pages into locations that didn't set
// their own, then sorts locations longest-path first.
void Parser::finishServer(ServerConfig &server, const std::vector<bool> &locationHasBodySize)
{
    for (size_t i = 0; i < server.locations.size(); i++)
    {
        Location &location = server.locations[i];
        if (!locationHasBodySize[i])
            location.maxBodySize = server.maxBodySize;
        location.errorPages.insert(server.errorPages.begin(), server.errorPages.end());
    }
    std::stable_sort(server.locations.begin(), server.locations.end(),
        [](const Location &a, const Location &b) { return a.path.size() > b.path.size(); });
}

// ---------------------------------------------------------------------------
// location <path> { ... }
// ---------------------------------------------------------------------------

bool Parser::parseLocation(Location &location, bool &hasBodySize)
{
    if (atEnd())
        return fail(lastLine(), "missing path after 'location'");
    const Token &pathToken = next();
    if (pathToken.text.empty() || pathToken.text[0] != '/')
        return fail(pathToken.line, "location path must start with '/', got '" + pathToken.text + "'");
    location.path = pathToken.text;
    if (!expect("{"))
        return false;

    std::set<std::string> seen;
    while (true)
    {
        if (atEnd())
            return fail(lastLine(), "unclosed 'location' block");
        const Token &name = next();
        if (name.text == "}")
            break;
        if (name.text == "{" || name.text == ";")
            return fail(name.line, "unexpected '" + name.text + "'");

        std::vector<std::string> args;
        if (!readArgs(name, args))
            return false;

        bool ok;
        if (name.text == "root")
            ok = parseSingleValue(name, args, seen, location.root);
        else if (name.text == "index")
            ok = parseSingleValue(name, args, seen, location.index);
        else if (name.text == "upload_store")
        {
            ok = parseSingleValue(name, args, seen, location.uploadStore);
            if (ok && !isDirectory(location.uploadStore))
                ok = fail(name.line, "upload_store '" + location.uploadStore + "' is not a directory");
        }
        else if (name.text == "methods")
            ok = parseMethods(name, args, seen, location.methods);
        else if (name.text == "autoindex")
            ok = parseAutoindex(name, args, seen, location.autoindex);
        else if (name.text == "return")
            ok = parseReturn(name, args, seen, location);
        else if (name.text == "error_page")
            ok = parseErrorPage(name, args, location.errorPages);
        else if (name.text == "client_max_body_size")
            ok = parseLocationBodySize(name, args, seen, location, hasBodySize);
        else if (name.text == "cgi")
            ok = parseCgi(name, args, location.cgi);
        else
            ok = fail(name.line, "unknown directive '" + name.text + "' in location block");
        if (!ok)
            return false;
    }

    if (location.methods.empty())
        location.methods.push_back("GET");
    if (location.redirectCode == 0 && location.root.empty())
        return fail(pathToken.line, "location '" + location.path + "' needs 'root' or 'return'");
    return true;
}

// ---------------------------------------------------------------------------
// Checks across servers
// ---------------------------------------------------------------------------

// Two servers on the same host:port must be distinguishable by server_name.
// A server without server_name counts as the name "".
bool Parser::checkConflicts(const std::vector<ServerConfig> &servers) const
{
    std::set<std::string> taken;
    std::map<int, std::string> hostOnPort;
    for (size_t i = 0; i < servers.size(); i++)
    {
        std::vector<std::string> names = servers[i].serverNames;
        if (names.empty())
            names.push_back("");
        for (const auto &listen : servers[i].listens)
        {
            auto other = hostOnPort.find(listen.second);
            if (other != hostOnPort.end() && other->second != listen.first
                && (other->second == "0.0.0.0" || listen.first == "0.0.0.0"))
                return fail(_serverLines[i], "port " + std::to_string(listen.second)
                    + " is used both on all addresses and on a specific address");
            hostOnPort[listen.second] = listen.first;
            for (const std::string &name : names)
            {
                std::string key = listen.first + ":" + std::to_string(listen.second) + " " + name;
                if (!taken.insert(key).second)
                    return fail(_serverLines[i], "another server already uses "
                        + listen.first + ":" + std::to_string(listen.second)
                        + (name.empty() ? " without server_name" : " with server_name '" + name + "'"));
            }
        }
    }
    return true;
}

} // namespace cfg

bool parseConfig(const std::string &path, std::vector<ServerConfig> &servers)
{
    std::ifstream file(path);
    if (!file)
    {
        std::cerr << "config: cannot open '" << path << "'\n";
        return false;
    }
    std::stringstream content;
    content << file.rdbuf();

    std::vector<cfg::Token> tokens = cfg::tokenize(content.str());
    cfg::Parser parser(tokens);
    servers.clear();
    return parser.parse(servers);
}
