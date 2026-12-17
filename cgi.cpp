#include "main.hpp"                 // Client, Request, epoll/unistd/fcntl, setupFd, buildErrorResponse, touch, drop_client
#include <cstdlib>                  // std::exit
#include <algorithm>                // std::min, std::find
#include <sys/wait.h>               // waitpid
#include "post_checks.hpp"          // buildMethodNotAllowedResponse (405 + Allow header)

static const std::chrono::seconds CGI_TIMEOUT(5);   // a script may run at most 5 seconds, then the client gets 504
static const int MAX_RUNNING_CGI = 64;
static int g_runningCgi = 0;
static std::unordered_map<int, int> g_pipeOwner;     // pipe fd -> client fd, so a pipe event reaches the right client

// interpreter for the path's extension in this location (".py" -> "/usr/bin/python3"), or "" when it is not CGI
static std::string cgiInterpreter(const Location &loc, const std::string &path)
{
    size_t dot = path.rfind('.');                                               // last '.', so "a.b.py" gives ".py"
    if (dot == std::string::npos || path.find('/', dot) != std::string::npos)   // no dot, or the dot is in a directory name
        return "";                                                              // -> no extension, not CGI
    auto it = loc.cgi.find(path.substr(dot));                                   // look the extension up in the config's cgi map
    return it == loc.cgi.end() ? "" : it->second;                               // not configured -> "", else the interpreter
}

// the "NAME=value" environment strings through which the script gets all request info (CGI/1.1 standard)
static std::vector<std::string> cgiEnv(const Request &req, const std::string &script, const std::string &host, int port)
{
    std::vector<std::string> env = {
        "GATEWAY_INTERFACE=CGI/1.1", "SERVER_PROTOCOL=HTTP/1.1",            // CGI version, HTTP version
        "REDIRECT_STATUS=200",                                              // php-cgi refuses to run without it
        "REQUEST_METHOD=" + req.method, "QUERY_STRING=" + req.query,        // GET/POST/DELETE, part after '?' (still encoded)
        "SCRIPT_NAME=" + req.gpath, "PATH_INFO=" + req.gpath,               // url path of the script
        "REQUEST_URI=" + req.gpath + (req.query.empty() ? "" : "?" + req.query),  // path + query, as the client asked it
        "SCRIPT_FILENAME=" + script.substr(script.rfind('/') + 1),          // file name only: the child chdir's next to it
        "CONTENT_LENGTH=" + std::to_string(req.body.size()),                // decoded body size = bytes readable on stdin
        "SERVER_NAME=" + host, "SERVER_PORT=" + std::to_string(port) };     // where the request came in
    for (const auto &h : req.headers)                                       // every header (names already lowercase)
    {
        if (h.first == "proxy" || h.first.find('_') != std::string::npos)
            continue;
        std::string name = "HTTP_" + h.first;                               // "user-agent" -> "HTTP_user-agent"
        for (char &c : name)                                                // change each character in place
            c = c == '-' ? '_' : static_cast<char>(toupper(static_cast<unsigned char>(c)));  // -> "HTTP_USER_AGENT"
        env.push_back(name + "=" + h.second);                               // "HTTP_USER_AGENT=curl/8.0"
        if (h.first == "content-type")                                      // scripts parse form data with this one
            env.push_back("CONTENT_TYPE=" + h.second);                      // so it also gets its own variable
    }
    return env;
}

// two pipes: in = server -> script's stdin, out = script's stdout -> server; on failure everything is closed again
static bool cgiPipes(int in[2], int out[2])
{
    in[0] = in[1] = out[0] = out[1] = -1;                                   // -1 = not created (pipe() leaves it on failure)
    // our ends non-blocking + close-on-exec; the child's ends only close-on-exec (O_NONBLOCK would survive dup2 and
    // break the script's reads; close-on-exec keeps other CGI children from holding them open, which would block EOF)
    if (pipe(in) == 0 && pipe(out) == 0 && setupFd(in[1]) && setupFd(out[0])
        && fcntl(in[0], F_SETFD, FD_CLOEXEC) != -1 && fcntl(out[1], F_SETFD, FD_CLOEXEC) != -1)
        return true;
    for (int fd : {in[0], in[1], out[0], out[1]})                           // something failed: every fd
        if (fd != -1)                                                       // that was actually created
            close(fd);                                                      // gets closed, nothing leaks
    return false;
}

// runs only in the child: pipes onto stdin/stdout, enter the script's directory, become the interpreter; never returns
static void cgiChild(int in, int out, const std::string &interp, const std::string &script, const std::vector<std::string> &env)
{
    std::vector<char *> envp;                                               // execve wants a C array of char*
    for (const std::string &s : env)
        envp.push_back(const_cast<char *>(s.c_str()));                      // point at the strings, execve doesn't modify them
    envp.push_back(nullptr);                                                // the array must end with a null pointer
    if (dup2(in, 0) == -1 || dup2(out, 1) == -1)                            // stdin = input pipe, stdout = output pipe
        std::exit(1);                                                       // never return into the server code
    size_t slash = script.rfind('/');                                       // split "cgi-bin/test.py"
    std::string dir = slash == std::string::npos ? "." : script.substr(0, slash + 1);  // "cgi-bin/" (or "." without '/')
    std::string file = "./" + script.substr(slash + 1);
    char *argv[] = { const_cast<char *>(interp.c_str()), const_cast<char *>(file.c_str()), nullptr };  // "python3 test.py"
    signal(SIGPIPE, SIG_DFL);                                               // the server ignores SIGPIPE; ignoring survives execve
    if (chdir(dir.c_str()) == -1)                                           // run next to the script (relative paths work)
        std::exit(1);
    execve(interp.c_str(), argv, envp.data());                              // become the interpreter; only returns on failure
    std::exit(1);                                                           // interpreter missing / not executable
}

// starts the script: pipes + fork; on false the caller must call stopCgi
static bool startCgi(CgiState &cgi, const std::string &interp, const std::string &script, const std::vector<std::string> &env)
{
    int in[2], out[2];                                                      // [0] = read end, [1] = write end
    if (!cgiPipes(in, out))
        return false;                                                       // nothing opened, nothing to clean up
    std::cout.flush();                                                      // else the child inherits unwritten log lines
    cgi.pid = fork();                                                       // child gets 0, parent the child's pid, -1 = failed
    if (cgi.pid == 0)
        cgiChild(in[0], out[1], interp, script, env);                       // child becomes the script, never comes back
    close(in[0]);                                                           // parent: close the child's ends; read() on out[0]
    close(out[1]);                                                          // only returns 0 (EOF) once every write end is closed
    cgi.inFd = in[1];                                                       // keep our write end (script's stdin)
    cgi.outFd = out[0];                                                     // keep our read end (script's stdout)
    cgi.start = std::chrono::steady_clock::now();                           // timeout counts from here
    if (cgi.pid > 0)
        g_runningCgi++;
    return cgi.pid != -1;                                                   // fork failed: fds are stored so stopCgi closes them
}

// unregisters, forgets and closes one pipe end, then marks it closed
static void closePipe(int &fd, int poll_fd)
{
    epoll_ctl(poll_fd, EPOLL_CTL_DEL, fd, nullptr);                         // explicit: close() only does it when no copy exists
    g_pipeOwner.erase(fd);                                                  // the fd number can be reused right after close
    close(fd);
    g_closedThisRound.insert(fd);
    fd = -1;                                                                // by reference, so the CgiState field changes
}

// adds one pipe end to epoll for `events` and remembers which client owns it
static bool watchPipe(int fd, uint32_t events, int clientFd, int poll_fd)
{
    epoll_event ev{};
    ev.events = events;                                                     // what to report for this fd
    ev.data.fd = fd;                                                        // epoll hands this fd back in the event
    g_pipeOwner[fd] = clientFd;                                             // remember the owner (stopCgi erases it again)
    return epoll_ctl(poll_fd, EPOLL_CTL_ADD, fd, &ev) != -1;
}

// pauses the client while the script runs and watches both pipes; on false the caller must call stopCgi
static bool watchCgi(CgiState &cgi, int clientFd, int poll_fd)
{
    epoll_event ev{};
    ev.events = 0;                                                          // client: only HUP/ERR (always reported) get through,
    ev.data.fd = clientFd;                                                  // so a disconnect is noticed but nothing is read
    return epoll_ctl(poll_fd, EPOLL_CTL_MOD, clientFd, &ev) != -1
        && watchPipe(cgi.outFd, EPOLLIN, clientFd, poll_fd)                 // output: tell us when the script printed or exited
        && watchPipe(cgi.inFd, EPOLLOUT, clientFd, poll_fd);                // input: tell us when there is room for the body
}

int cgiOwner(int fd)
{
    auto it = g_pipeOwner.find(fd);
    return it == g_pipeOwner.end() ? -1 : it->second;                       // -1 = not a CGI pipe
}

void stopCgi(CgiState &cgi, int poll_fd)
{
    for (int *fd : {&cgi.inFd, &cgi.outFd})                                 // pointers, so closePipe can set them to -1
        if (*fd != -1)                                                      // skip ends that are already closed
            closePipe(*fd, poll_fd);
    if (cgi.pid > 0)                                                        // only a real child: kill(-1/0) would hit the server
    {
        kill(cgi.pid, SIGKILL);                                             // stops even an infinite loop; no-op on a finished child
        waitpid(cgi.pid, nullptr, 0);                                       // reap it so no zombie stays behind (microseconds)
        g_runningCgi--;
    }
    cgi = CgiState();                                                       // back to "not in use", a second call does nothing
}

// writes the next piece of the body into the script's stdin; closes it when done so the script sees EOF
static void cgiWrite(CgiState &cgi, const std::string &body, int poll_fd)
{
    ssize_t n = 0;
    if (cgi.bodySent < body.size())                                         // still something left to write
        n = write(cgi.inFd, body.data() + cgi.bodySent, body.size() - cgi.bodySent);
    if (n > 0)
        cgi.bodySent += n;                                                  // continue from here on the next EPOLLOUT
    if (n <= 0 || cgi.bodySent == body.size())                              // done, empty body, or script stopped reading
        closePipe(cgi.inFd, poll_fd);                                       // (no errno check: forbidden after read/write)
}

// turns the script's output ("Header: value" lines, blank line, body) into an HTTP response; "" = invalid output
static std::string cgiResponse(const std::string &out)
{
    size_t crlf = out.find("\r\n\r\n"), lf = out.find("\n\n");              // scripts end the headers with either
    size_t end = std::min(crlf, lf);                                        // whichever comes first (npos is the largest)
    if (end == std::string::npos)
        return "";                                                          // no header block at all
    std::string body = out.substr(end + (end == crlf ? 4 : 2));             // everything after the blank line
    std::string status = "200 OK", headers, line;                           // 200 unless the script sends "Status:"
    std::istringstream lines(out.substr(0, end));                           // the header block, read line by line
    while (std::getline(lines, line))
    {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();                                                // "\r\n" endings: drop the '\r'
        size_t colon = line.find(':');
        if (colon == std::string::npos)
            return "";                                                      // not a "Name: value" line
        if (colon == 0 || line.find('\r') != std::string::npos
            || line.find_first_of(" \t") < colon)
            return "";
        std::string name = line.substr(0, colon);
        for (char &c : name)
            c = static_cast<char>(tolower(static_cast<unsigned char>(c)));  // header names are case-insensitive
        size_t value = line.find_first_not_of(' ', colon + 1);              // start of the value, after the spaces
        if (name == "status" && value != std::string::npos)                 // "Status: 404 Not Found"
        {
            status = line.substr(value);                                    // -> "HTTP/1.1 404 Not Found"
            if (status.size() < 3 || status.find_first_not_of("0123456789") < 3
                || (status.size() > 3 && status[3] != ' '))
                return "";
            if (status.size() == 3)
                status += " ";
        }
        else if (name != "content-length" && name != "transfer-encoding" && name != "connection")
            headers += line + "\r\n";                                       // pass every other header on
    }
    return "HTTP/1.1 " + status + "\r\n" + headers
         + "Content-Length: " + std::to_string(body.size()) + "\r\nConnection: close\r\n\r\n" + body;
}

// stops the CGI and queues `response` for the client (switches the client to EPOLLOUT)
static void cgiRespond(Client &client, int clientFd, const std::string &response, int poll_fd, std::unordered_map<int, Client> &clients)
{
    stopCgi(client.cgi, poll_fd);                                           // close pipes, reap the child
    client.responseBuffer = response;
    touch(client);                                                          // restart the client's idle timer
    epoll_event ev{};
    ev.events = EPOLLOUT;                                                   // client.cpp's send path takes over from here
    ev.data.fd = clientFd;
    if (epoll_ctl(poll_fd, EPOLL_CTL_MOD, clientFd, &ev) == -1)
        drop_client(poll_fd, clientFd, clients);
}

bool tryCgi(Client &client, int clientFd, int poll_fd, std::unordered_map<int, Client> &clients,
            const Location &loc, const std::string &script, const std::string &host, int port)
{
    std::string interp = cgiInterpreter(loc, script);
    if (interp.empty())
        return false;                                                       // not CGI: the caller serves it normally
    int missing = access(script.c_str(), F_OK) == -1 ? 404                  // no such script
                : access(script.c_str(), R_OK) == -1 ? 403 : 0;             // exists, but the interpreter can't read it
    if (missing)
    {
        cgiRespond(client, clientFd, buildErrorResponse(missing, errorPagesFor(client)), poll_fd, clients);  // answer now, nothing was started
        return true;
    }
    if (g_runningCgi >= MAX_RUNNING_CGI)
    {
        cgiRespond(client, clientFd, buildErrorResponse(503, errorPagesFor(client)), poll_fd, clients);
        return true;
    }
    if (!startCgi(client.cgi, interp, script, cgiEnv(client.request, script, host, port))
        || !watchCgi(client.cgi, clientFd, poll_fd))
        cgiRespond(client, clientFd, buildErrorResponse(500, errorPagesFor(client)), poll_fd, clients);  // also cleans up what was started
    return true;
}

void cgiEvent(int fd, int poll_fd, std::unordered_map<int, Client> &clients)
{
    auto it = clients.find(cgiOwner(fd));                                   // the client this pipe belongs to
    if (it == clients.end())
        return;                                                             // already gone
    CgiState &cgi = it->second.cgi;
    if (fd == cgi.inFd)                                                     // room in the stdin pipe:
    {
        cgiWrite(cgi, it->second.request.body, poll_fd);                    // write the next piece of the body
        return;
    }
    char buf[4096];
    ssize_t n = read(fd, buf, sizeof(buf));                                 // output pipe: printed data, or EOF when done
    if (n > 0)
    {
        cgi.output.append(buf, n);                                          // collect it, wait for more
        touch(it->second);                                                  // the client is still being served
        return;
    }
    std::string response = n == 0 ? cgiResponse(cgi.output) : "";          // EOF: build the response; read error: invalid
    cgiRespond(it->second, it->first, response.empty() ? buildErrorResponse(502, errorPagesFor(it->second)) : response, poll_fd, clients);
}

void checkCgiTimeouts(int poll_fd, std::unordered_map<int, Client> &clients)
{
    std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
    std::vector<int> expired;                                               // collect first: responding may erase clients
    for (auto &entry : clients)
        if (entry.second.cgi.pid != -1 && now - entry.second.cgi.start > CGI_TIMEOUT)
            expired.push_back(entry.first);
    for (int fd : expired)
        cgiRespond(clients[fd], fd, buildErrorResponse(504, errorPagesFor(clients[fd])), poll_fd, clients);  // kills the script, answers 504
}

// ---- glue to the routing (client.cpp): the location was already chosen at headers_done ----

bool isCgi(const Location *loc, const std::string &path)
{
    return loc && !cgiInterpreter(*loc, path).empty();                     // a location matched and has a cgi entry for this extension
}

bool cgiRequest(Client &client, int clientFd, int poll_fd, std::unordered_map<int, Client> &clients)
{
    const Location *loc = client.location;                                  // chosen by findLocation (longest matching path)
    if (!loc || !client.listener)
        return false;                                                       // no location matched: not CGI
    const std::vector<std::string> &m = loc->methods;                       // the location's allowed methods
    if (isCgi(loc, client.request.gpath)
        && std::find(m.begin(), m.end(), client.request.method) == m.end())  // a script, but this method is not allowed
    {
        cgiRespond(client, clientFd, buildMethodNotAllowedResponse(*loc), poll_fd, clients);  // 405 with an Allow header
        return true;
    }
    std::string rest = client.request.gpath.substr(loc->path.size());       // "/info.py" (part after the location path)
    std::string script = loc->root + (rest.empty() || rest[0] == '/' ? "" : "/") + rest;  // "cgi-bin" + "/info.py" = file on disk
    return tryCgi(client, clientFd, poll_fd, clients, *loc, script, client.listener->host, client.listener->port);
}
