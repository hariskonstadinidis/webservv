#include "main.hpp"

static std::string readFile(const std::string &path)
{
    std::ifstream file(path);
    std::stringstream content;
    content << file.rdbuf();
    return content.str();
}

std::string buildHtmlResponse(const std::string &path)
{
    std::string body = readFile(path);

    return "HTTP/1.1 200 OK\r\n"
           "Content-Type: text/html\r\n"
           "Content-Length: " + std::to_string(body.size()) + "\r\n"
           "Connection: close\r\n"
           "\r\n"
           + body;
}

static std::string statusText(int code)
{
    switch (code)
    {
        case 301: return "Moved Permanently";
        case 302: return "Found";
        case 303: return "See Other";
        case 307: return "Temporary Redirect";
        case 308: return "Permanent Redirect";
        case 400: return "Bad Request";
        case 403: return "Forbidden";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        case 411: return "Length Required";
        case 413: return "Content Too Large";
        case 431: return "Request Header Fields Too Large";
        case 500: return "Internal Server Error";
        case 501: return "Not Implemented";
        case 503: return "Service Unavailable";
        // ---- CGI (added) ----
        case 502: return "Bad Gateway";
        case 504: return "Gateway Timeout";
        // ---- end CGI ----
        case 505: return "HTTP Version Not Supported";
        default:  return "Error";
    }
}

// Builds a full error response for `code`. Uses errors/<code>.html when it
// exists, otherwise falls back to a generated page so an error can never fail
// because its page is missing.
const ErrorPages &errorPagesFor(const Client &client)
{
    static const ErrorPages none;

    if (client.location)
        return client.location->errorPages;
    if (client.server)
        return client.server->errorPages;
    if (client.listener && !client.listener->servers.empty())
        return client.listener->servers[0]->errorPages;
    return none;
}

std::string buildErrorResponse(int code, const ErrorPages &pages)
{
    std::string reason = statusText(code);
    std::string status = std::to_string(code) + " " + reason;
    std::string body;

    ErrorPages::const_iterator page = pages.find(code);
    if (page != pages.end())
        body = readFile(page->second);
    if (body.empty())
        body = readFile("errors/" + std::to_string(code) + ".html");
    if (body.empty())
        body = "<html><body><h1>" + status + "</h1></body></html>\n";

    return "HTTP/1.1 " + status + "\r\n"
           "Content-Type: text/html\r\n"
           "Content-Length: " + std::to_string(body.size()) + "\r\n"
           "Connection: close\r\n"
           "\r\n"
           + body;
}

// Builds a redirect (`return <code> <target>` in the config): the client is told to
// request `target` instead. The small body is for clients that don't follow redirects.
std::string buildRedirectResponse(int code, const std::string &target)
{
    std::string status = std::to_string(code) + " " + statusText(code);
    std::string body = "<html><body><h1>" + status + "</h1>"
                       "<a href=\"" + target + "\">" + target + "</a></body></html>\n";

    return "HTTP/1.1 " + status + "\r\n"
           "Location: " + target + "\r\n"
           "Content-Type: text/html\r\n"
           "Content-Length: " + std::to_string(body.size()) + "\r\n"
           "Connection: close\r\n"
           "\r\n"
           + body;
}

SendResult sendResponse(int fd, Client &client)
{
    const char *unsentData = client.responseBuffer.data() + client.bytesSent;
    size_t unsentSize = client.responseBuffer.size() - client.bytesSent;

    ssize_t sent = send(fd, unsentData, unsentSize, 0);
    if (sent <= 0)
        return SendResult::failed;

    client.bytesSent += sent;

    if (client.bytesSent == client.responseBuffer.size())
        return SendResult::finished;
    return SendResult::in_progress;
}
