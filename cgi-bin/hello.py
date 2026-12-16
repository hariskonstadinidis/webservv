import os                                                       # access to the environment variables
print("Content-Type: text/plain")                               # CGI header
print()                                                         # blank line: end of the headers
print("method:", os.environ.get("REQUEST_METHOD"))              # GET / POST
print("query:", os.environ.get("QUERY_STRING"))                 # part after '?'
