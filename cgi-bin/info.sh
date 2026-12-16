body=$(cat)                                                     # request body (empty for GET), read until EOF
printf 'Content-Type: text/plain\n\n'                           # CGI header + blank line
echo "language: shell"                                          # which interpreter ran this
echo "method: $REQUEST_METHOD"                                  # GET / POST
echo "query: $QUERY_STRING"                                     # part after '?'
echo "body: $body"                                              # what was posted
