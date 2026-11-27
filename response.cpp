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
