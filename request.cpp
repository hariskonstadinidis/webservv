#include "main.hpp"

// Maximum size of the request line + headers (everything before "\r\n\r\n").
static const size_t MAX_HEADER_SIZE = 8192;

static ReadResult checkHeaders(const std::string &request)
{
    size_t headerEnd = request.find("\r\n\r\n");

    if (headerEnd == std::string::npos)
    {
        if (request.size() > MAX_HEADER_SIZE)
            return ReadResult::too_large;
        return ReadResult::incomplete;
    }

    if (headerEnd > MAX_HEADER_SIZE)
        return ReadResult::too_large;
    return ReadResult::complete;
}

ReadResult readRequest(int fd, Client &client)
{
    char buffer[4096];

    ssize_t received = recv(fd, buffer, sizeof(buffer), 0);
    if (received == 0)
        return ReadResult::client_closed;
    if (received < 0)
    {
        std::cerr << "recv failed on fd " << fd << "\n";
        return ReadResult::recv_failed;
    }

    std::cout << "request received\n";
    client.requestBuffer.append(buffer, received);
    return checkHeaders(client.requestBuffer);
}

// Maximum number of bytes discarded while draining before giving up.
static const size_t MAX_DRAIN_SIZE = 65536;

// Reads and discards input after an early error response, so that close() is not
// called with unread data (which makes the kernel send an RST that can destroy the
// response before the client reads it). Returns false once draining should stop:
// the client closed, recv failed, or the client keeps sending past the cap.
bool drainInput(int fd, Client &client)
{
    char buffer[4096];

    ssize_t received = recv(fd, buffer, sizeof(buffer), 0);
    if (received <= 0)
        return false;

    client.bytesDrained += received;
    return client.bytesDrained < MAX_DRAIN_SIZE;
}
