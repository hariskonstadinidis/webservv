#include "main.hpp"
#include "file_utils.hpp"
#include "post_checks.hpp"
#include "string_utils.hpp"

#include <algorithm>
#include <cstdlib>
#include <sys/wait.h>

static const std::chrono::seconds CGI_TIMEOUT(5);   // a script running longer gets a 504
static const int MAX_RUNNING_CGI = 64;              // more at once get a 503
static int g_runningCgi = 0;
static std::unordered_map<int, int> g_pipeOwner;    // pipe fd -> client fd

// The interpreter for the path's extension in this location (".py" -> "/usr/bin/python3"),
// or "" when the path is not a CGI script.
static std::string cgiInterpreter(const Location &loc, const std::string &path)
{
    size_t dot = path.rfind('.');
    if (dot == std::string::npos || path.find('/', dot) != std::string::npos)
        return "";                              // no extension (a dot in a folder name doesn't count)
    auto it = loc.cgi.find(path.substr(dot));
    return it == loc.cgi.end() ? "" : it->second;
}

// The "NAME=value" strings the script reads its request from (CGI/1.1).
static std::vector<std::string> cgiEnv(const Request &req, const std::string &script, const std::string &host, int port)
{
    std::vector<std::string> env = {
        "GATEWAY_INTERFACE=CGI/1.1", "SERVER_PROTOCOL=HTTP/1.1",
        "REDIRECT_STATUS=200",                  // php-cgi refuses to run without it
        "REQUEST_METHOD=" + req.method, "QUERY_STRING=" + req.query,
        "SCRIPT_NAME=" + req.gpath, "PATH_INFO=" + req.gpath,
        "REQUEST_URI=" + req.gpath + (req.query.empty() ? "" : "?" + req.query),
        "SCRIPT_FILENAME=" + script.substr(script.rfind('/') + 1),   // the child chdirs next to the script
        "CONTENT_LENGTH=" + std::to_string(req.body.size()),         // the body is already un-chunked
        "SERVER_NAME=" + host, "SERVER_PORT=" + std::to_string(port) };
    for (const auto &h : req.headers)
    {
        if (h.first == "proxy" || h.first.find('_') != std::string::npos)
            continue;                           // HTTP_PROXY would set a proxy; '_' could fake other names
        std::string name = "HTTP_" + h.first;   // "user-agent" -> "HTTP_USER_AGENT"
        for (char &c : name)
            c = c == '-' ? '_' : static_cast<char>(toupper(static_cast<unsigned char>(c)));
        env.push_back(name + "=" + h.second);
        if (h.first == "content-type")
            env.push_back("CONTENT_TYPE=" + h.second);
    }
    return env;
}

// Two pipes: in = server -> script's stdin, out = script's stdout -> server.
// Our ends are non-blocking and close-on-exec. The child's ends are only close-on-exec,
// because O_NONBLOCK would survive dup2 and break the script's reads. On failure
// everything is closed again.
static bool cgiPipes(int in[2], int out[2])
{
    in[0] = in[1] = out[0] = out[1] = -1;
    if (pipe(in) == 0 && pipe(out) == 0 && setupFd(in[1]) && setupFd(out[0])
        && fcntl(in[0], F_SETFD, FD_CLOEXEC) != -1 && fcntl(out[1], F_SETFD, FD_CLOEXEC) != -1)
        return true;
    for (int fd : {in[0], in[1], out[0], out[1]})
        if (fd != -1)
            close(fd);
    return false;
}

// Runs in the child only: pipes onto stdin/stdout, enter the script's folder, become
// the interpreter. Never returns.
static void cgiChild(int in, int out, const std::string &interp, const std::string &script, const std::vector<std::string> &env)
{
    std::vector<char *> envp;
    for (const std::string &s : env)
        envp.push_back(const_cast<char *>(s.c_str()));
    envp.push_back(nullptr);
    if (dup2(in, 0) == -1 || dup2(out, 1) == -1)
        std::exit(1);
    size_t slash = script.rfind('/');
    std::string dir = slash == std::string::npos ? "." : script.substr(0, slash + 1);
    std::string file = "./" + script.substr(slash + 1);
    char *argv[] = { const_cast<char *>(interp.c_str()), const_cast<char *>(file.c_str()), nullptr };
    signal(SIGPIPE, SIG_DFL);                   // the server ignores it, and that would survive execve
    if (chdir(dir.c_str()) == -1)
        std::exit(1);
    execve(interp.c_str(), argv, envp.data());
    std::exit(1);                               // only reached if the interpreter can't run
}

// Creates the pipes and forks the script. On false the caller must call stopCgi.
static bool startCgi(CgiState &cgi, const std::string &interp, const std::string &script, const std::vector<std::string> &env)
{
    int in[2], out[2];
    if (!cgiPipes(in, out))
        return false;
    std::cout.flush();                          // the child would inherit unwritten log lines
    cgi.pid = fork();
    if (cgi.pid == 0)
        cgiChild(in[0], out[1], interp, script, env);
    close(in[0]);                               // the child's ends; read() on out[0] only
    close(out[1]);                              // sees EOF once every write end is closed
    cgi.inFd = in[1];
    cgi.outFd = out[0];
    cgi.start = std::chrono::steady_clock::now();
    if (cgi.pid > 0)
        g_runningCgi++;
    return cgi.pid != -1;                       // on a failed fork the fds are kept so stopCgi closes them
}

// Removes a pipe end from epoll and the owner table, closes it and sets it to -1.
static void closePipe(int &fd, int poll_fd)
{
    epoll_ctl(poll_fd, EPOLL_CTL_DEL, fd, nullptr);
    g_pipeOwner.erase(fd);                      // the fd number can be reused right after close
    close(fd);
    g_closedThisRound.insert(fd);
    fd = -1;
}

static bool watchPipe(int fd, uint32_t events, int clientFd, int poll_fd)
{
    epoll_event ev{};
    ev.events = events;
    ev.data.fd = fd;
    g_pipeOwner[fd] = clientFd;
    return epoll_ctl(poll_fd, EPOLL_CTL_ADD, fd, &ev) != -1;
}

// Pauses the client while its script runs and watches both pipes.
// On false the caller must call stopCgi.
static bool watchCgi(CgiState &cgi, int clientFd, int poll_fd)
{
    epoll_event ev{};
    ev.events = 0;                              // only HUP/ERR get through: a disconnect is noticed, nothing is read
    ev.data.fd = clientFd;
    return epoll_ctl(poll_fd, EPOLL_CTL_MOD, clientFd, &ev) != -1
        && watchPipe(cgi.outFd, EPOLLIN, clientFd, poll_fd)
        && watchPipe(cgi.inFd, EPOLLOUT, clientFd, poll_fd);
}

int cgiOwner(int fd)
{
    auto it = g_pipeOwner.find(fd);
    return it == g_pipeOwner.end() ? -1 : it->second;
}

void stopCgi(CgiState &cgi, int poll_fd)
{
    for (int *fd : {&cgi.inFd, &cgi.outFd})
        if (*fd != -1)
            closePipe(*fd, poll_fd);
    if (cgi.pid > 0)                            // never kill(-1 or 0): that would hit the server
    {
        kill(cgi.pid, SIGKILL);
        waitpid(cgi.pid, nullptr, 0);           // reap it so no zombie stays behind
        g_runningCgi--;
    }
    cgi = CgiState();
}

// Writes the next piece of the body to the script's stdin. Closes the pipe when
// everything is written (or the script stopped reading) so the script sees EOF.
static void cgiWrite(CgiState &cgi, const std::string &body, int poll_fd)
{
    ssize_t n = 0;
    if (cgi.bodySent < body.size())
        n = write(cgi.inFd, body.data() + cgi.bodySent, body.size() - cgi.bodySent);
    if (n > 0)
        cgi.bodySent += n;
    if (n <= 0 || cgi.bodySent == body.size())
        closePipe(cgi.inFd, poll_fd);           // errno must not be checked after read/write
}

// Turns the script's output (headers, blank line, body) into an HTTP response.
// Returns "" when the output is not valid.
static std::string cgiResponse(const std::string &out)
{
    size_t crlf = out.find("\r\n\r\n"), lf = out.find("\n\n");   // scripts use either
    size_t end = std::min(crlf, lf);
    if (end == std::string::npos)
        return "";
    std::string body = out.substr(end + (end == crlf ? 4 : 2));
    std::string status = "200 OK", headers, line;
    std::istringstream lines(out.substr(0, end));
    while (std::getline(lines, line))
    {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        size_t colon = line.find(':');
        if (colon == std::string::npos)
            return "";
        if (colon == 0 || line.find('\r') != std::string::npos
            || line.find_first_of(" \t") < colon)
            return "";
        std::string name = toLower(line.substr(0, colon));
        size_t value = line.find_first_not_of(' ', colon + 1);
        if (name == "status" && value != std::string::npos)
        {
            status = line.substr(value);        // "404 Not Found"
            if (status.size() < 3 || status.find_first_not_of("0123456789") < 3
                || (status.size() > 3 && status[3] != ' '))
                return "";
            if (status.size() == 3)
                status += " ";
        }
        else if (name != "content-length" && name != "transfer-encoding" && name != "connection")
            headers += line + "\r\n";           // we set these three ourselves
    }
    return "HTTP/1.1 " + status + "\r\n" + headers
         + "Content-Length: " + std::to_string(body.size()) + "\r\nConnection: close\r\n\r\n" + body;
}

// Stops the script and queues `response`: the client's turn to be written to.
static void cgiRespond(Client &client, int clientFd, const std::string &response, int poll_fd, std::unordered_map<int, Client> &clients)
{
    stopCgi(client.cgi, poll_fd);
    client.responseBuffer = response;
    touch(client);
    epoll_event ev{};
    ev.events = EPOLLOUT;
    ev.data.fd = clientFd;
    if (epoll_ctl(poll_fd, EPOLL_CTL_MOD, clientFd, &ev) == -1)
        drop_client(poll_fd, clientFd, clients);
}

bool tryCgi(Client &client, int clientFd, int poll_fd, std::unordered_map<int, Client> &clients,
            const Location &loc, const std::string &script, const std::string &host, int port)
{
    std::string interp = cgiInterpreter(loc, script);
    if (interp.empty())
        return false;
    int missing = access(script.c_str(), F_OK) == -1 ? 404
                : access(script.c_str(), R_OK) == -1 ? 403 : 0;
    if (missing)
    {
        cgiRespond(client, clientFd, buildErrorResponse(missing, errorPagesFor(client)), poll_fd, clients);
        return true;
    }
    if (g_runningCgi >= MAX_RUNNING_CGI)
    {
        cgiRespond(client, clientFd, buildErrorResponse(503, errorPagesFor(client)), poll_fd, clients);
        return true;
    }
    if (!startCgi(client.cgi, interp, script, cgiEnv(client.request, script, host, port))
        || !watchCgi(client.cgi, clientFd, poll_fd))
        cgiRespond(client, clientFd, buildErrorResponse(500, errorPagesFor(client)), poll_fd, clients);
    return true;
}

void cgiEvent(int fd, int poll_fd, std::unordered_map<int, Client> &clients)
{
    auto it = clients.find(cgiOwner(fd));
    if (it == clients.end())
        return;
    CgiState &cgi = it->second.cgi;
    if (fd == cgi.inFd)
    {
        cgiWrite(cgi, it->second.request.body, poll_fd);
        return;
    }
    char buf[4096];
    ssize_t n = read(fd, buf, sizeof(buf));
    if (n > 0)
    {
        cgi.output.append(buf, n);
        touch(it->second);                      // the script is still working for this client
        return;
    }
    std::string response = n == 0 ? cgiResponse(cgi.output) : "";   // EOF: build it; read error: invalid
    cgiRespond(it->second, it->first, response.empty() ? buildErrorResponse(502, errorPagesFor(it->second)) : response, poll_fd, clients);
}

void checkCgiTimeouts(int poll_fd, std::unordered_map<int, Client> &clients)
{
    std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
    std::vector<int> expired;                   // collect first: responding may erase clients
    for (auto &entry : clients)
        if (entry.second.cgi.pid != -1 && now - entry.second.cgi.start > CGI_TIMEOUT)
            expired.push_back(entry.first);
    for (int fd : expired)
        cgiRespond(clients[fd], fd, buildErrorResponse(504, errorPagesFor(clients[fd])), poll_fd, clients);
}

bool isCgi(const Location *loc, const std::string &path)
{
    return loc && !cgiInterpreter(*loc, path).empty();
}

bool cgiRequest(Client &client, int clientFd, int poll_fd, std::unordered_map<int, Client> &clients)
{
    const Location *loc = client.location;
    if (!loc || !client.listener)
        return false;
    const std::vector<std::string> &m = loc->methods;
    if (isCgi(loc, client.request.gpath)
        && std::find(m.begin(), m.end(), client.request.method) == m.end())
    {
        cgiRespond(client, clientFd, buildMethodNotAllowedResponse(*loc), poll_fd, clients);
        return true;
    }
    return tryCgi(client, clientFd, poll_fd, clients, *loc, pathOnDisk(*loc, client.request.gpath),
                  client.listener->host, client.listener->port);
}
