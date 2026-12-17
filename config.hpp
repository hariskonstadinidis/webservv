#pragma once

#include <string>
#include <vector>
#include <map>
#include <set>
#include <utility>
#include <limits>
#include <cstddef>

// ---------------------------------------------------------------------------
// Parsed configuration (what the rest of the server works with)
// ---------------------------------------------------------------------------

using ErrorPages = std::map<int, std::string>;

// One `location <path> { ... }` block: the rules for every URL starting with `path`.
struct Location
{
    std::string path;                       // URL prefix, always starts with '/'
    std::string root;                       // directory the prefix maps to (prefix is stripped)
    std::string index;                      // file served when the URL is a directory
    std::vector<std::string> methods;       // accepted methods, default {"GET"}
    bool        autoindex = false;          // directory listing
    int         redirectCode = 0;           // 0 = no redirect
    std::string redirectTarget;
    std::string uploadStore;                // empty = uploads disabled
    size_t      maxBodySize = 0;            // inherited from the server when not set
    std::map<int, std::string> errorPages;  // merged with the server's pages
    std::map<std::string, std::string> cgi; // ".php" -> "/usr/bin/php-cgi" (not executed yet)
};

// One `server { ... }` block: one website.
struct ServerConfig
{
    std::vector<std::pair<std::string, int>> listens;   // host, port
    std::vector<std::string> serverNames;
    std::map<int, std::string> errorPages;
    size_t      maxBodySize = 1024 * 1024;
    std::vector<Location> locations;        // sorted longest path first
};

// Parses and validates the config file. On error, prints "config:<line>: <message>"
// to std::cerr and returns false.
bool parseConfig(const std::string &path, std::vector<ServerConfig> &servers);

// ---------------------------------------------------------------------------
// Parser internals (used by the config_*.cpp files only)
// ---------------------------------------------------------------------------

namespace cfg
{

// "No upper limit" for argument counts.
const size_t UNLIMITED = std::numeric_limits<size_t>::max();

struct Token
{
    std::string text;
    int         line;
};

// config_utils.cpp ---------------------------------------------------------

// Splits the file into words and the single-character tokens { } ;
// '#' starts a comment that runs to the end of the line.
std::vector<Token> tokenize(const std::string &text);

// Prints "config:<line>: <message>" and returns false, so errors can be `return fail(...)`.
bool fail(int line, const std::string &message);

// Value parsers.
bool parseNumber(const std::string &s, size_t max, size_t &out);   // digits only, <= max
bool parseSize(const std::string &s, size_t &out);                 // "10", "10K", "10M", "10G" -> bytes
bool parseHost(const std::string &s, std::string &out);            // dotted IPv4 or "localhost"
bool parseListen(const std::string &s, std::string &host, int &port); // "host:port" or "port"

// Argument checks shared by the directive parsers.
bool once(std::set<std::string> &seen, const Token &name);
bool argCount(const Token &name, const std::vector<std::string> &args, size_t min, size_t max);
bool parseBodySize(const Token &name, const std::vector<std::string> &args, size_t &out);
bool parseBodySizeOnce(const Token &name, const std::vector<std::string> &args,
                       std::set<std::string> &seen, size_t &out);

// config_directives.cpp ----------------------------------------------------
// One function per directive: validates the arguments and stores the result.

bool parseErrorPage(const Token &name, const std::vector<std::string> &args,
                    std::map<int, std::string> &pages);                          // server + location
bool parseListenDirective(const Token &name, const std::vector<std::string> &args,
                          std::vector<std::pair<std::string, int>> &listens);    // server
bool parseServerNames(const Token &name, const std::vector<std::string> &args,
                      std::set<std::string> &seen, std::vector<std::string> &serverNames);
bool parseSingleValue(const Token &name, const std::vector<std::string> &args,
                      std::set<std::string> &seen, std::string &out);            // location: root, index, upload_store
bool parseMethods(const Token &name, const std::vector<std::string> &args,
                  std::set<std::string> &seen, std::vector<std::string> &methods);
bool parseAutoindex(const Token &name, const std::vector<std::string> &args,
                    std::set<std::string> &seen, bool &out);
bool parseReturn(const Token &name, const std::vector<std::string> &args,
                 std::set<std::string> &seen, Location &location);
bool parseLocationBodySize(const Token &name, const std::vector<std::string> &args,
                           std::set<std::string> &seen, Location &location, bool &hasBodySize);
bool parseCgi(const Token &name, const std::vector<std::string> &args,
              std::map<std::string, std::string> &cgi);

// config_parser.cpp --------------------------------------------------------

// Recursive-descent parser over the token list: server blocks, location blocks
// and the checks that span several servers.
class Parser
{
public:
    explicit Parser(const std::vector<Token> &tokens) : _tokens(tokens), _pos(0) {}

    bool parse(std::vector<ServerConfig> &servers);

private:
    const std::vector<Token> &_tokens;
    size_t _pos;
    std::vector<int> _serverLines;  // line of each `server` keyword, for conflict errors

    // token cursor (config_utils.cpp for expect/readArgs)
    bool atEnd() const { return _pos >= _tokens.size(); }
    const Token &next() { return _tokens[_pos++]; }
    int lastLine() const { return _tokens.empty() ? 1 : _tokens.back().line; }
    bool expect(const std::string &text);
    bool readArgs(const Token &name, std::vector<std::string> &args);   // up to the ';'

    // server block
    bool parseServer(ServerConfig &server, int serverLine);
    bool parseServerDirective(ServerConfig &server, const Token &name, std::set<std::string> &seen);
    bool parseLocationBlock(ServerConfig &server, const Token &name, std::vector<bool> &locationHasBodySize);
    static void finishServer(ServerConfig &server, const std::vector<bool> &locationHasBodySize);

    // location block
    bool parseLocation(Location &location, bool &hasBodySize);

    bool checkConflicts(const std::vector<ServerConfig> &servers) const;
};

} // namespace cfg
