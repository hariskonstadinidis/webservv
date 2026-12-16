import os, sys                                                  # environment variables, stdin
body = sys.stdin.read()                                         # request body (empty for GET), read until EOF
print("Content-Type: text/plain")                               # CGI header
print()                                                         # blank line: end of the headers
print("language: python")                                       # which interpreter ran this
print("method:", os.environ.get("REQUEST_METHOD"))              # GET / POST
print("query:", os.environ.get("QUERY_STRING"))                 # part after '?'
print("body:", body)                                            # what was posted
