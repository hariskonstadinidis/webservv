<?php                                                           // php-cgi runs everything between these tags
header("Content-Type: text/plain");                             // CGI header (php-cgi adds the blank line itself)
$body = file_get_contents("php://input");                       // request body (empty for GET), read from stdin
echo "language: php\n";                                         // which interpreter ran this
echo "method: " . $_SERVER["REQUEST_METHOD"] . "\n";            // GET / POST
echo "query: " . $_SERVER["QUERY_STRING"] . "\n";               // part after '?'
echo "body: " . $body . "\n";                                   // what was posted
