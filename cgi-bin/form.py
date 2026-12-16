print("Content-Type: text/html")                                # this script returns an html page
print()                                                         # blank line: end of the headers
print("""<!doctype html>
<html><body style="font-family: sans-serif; max-width: 40em; margin: 2em auto">
<h1>CGI demo</h1>
<h2>GET (query string)</h2>
<ul>
  <li><a href="info.py?lang=python&x=1">info.py?lang=python&amp;x=1</a></li>
  <li><a href="info.pl?lang=perl&x=1">info.pl?lang=perl&amp;x=1</a></li>
  <li><a href="info.sh?lang=shell&x=1">info.sh?lang=shell&amp;x=1</a></li>
</ul>
<h2>POST (request body)</h2>
<form method="post">
  <textarea name="message" rows="4" cols="40">hello from the browser</textarea><br>
  <button formaction="info.py">send to python</button>
  <button formaction="info.pl">send to perl</button>
  <button formaction="info.sh">send to shell</button>
</form>
<h2>Errors</h2>
<ul>
  <li><a href="loop.py">loop.py</a>: never finishes, 504 after 5 seconds</li>
  <li><a href="crash.py">crash.py</a>: crashes without output, 502</li>
</ul>
</body></html>""")                                               # the page: links send GETs, the form's buttons POST the textarea
