import sys                                                      # stdin / stdout
body = sys.stdin.read()                                         # read the request body until EOF
print("Content-Type: text/plain")                               # CGI header
print("Status: 201 Created")                                    # custom status line
print()                                                         # end of the headers
print("got", len(body), "bytes:", body)                         # echo the body back
