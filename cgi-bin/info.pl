local $/;                                                       # read mode: everything at once instead of per line
my $body = <STDIN>;                                             # request body (empty for GET), read until EOF
$body = "" unless defined $body;                                # nothing on stdin gives undef, make it an empty string
print "Content-Type: text/plain\n\n";                           # CGI header + blank line
print "language: perl\n";                                       # which interpreter ran this
print "method: $ENV{REQUEST_METHOD}\n";                         # GET / POST
print "query: $ENV{QUERY_STRING}\n";                            # part after '?'
print "body: $body\n";                                          # what was posted
