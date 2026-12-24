"""Compile a corrected copy of the Arduino WebServer's Parsing.cpp.

The 3.3.8 multipart parser reads on for ever once a body stops early: a client
that drops there restarts the deck through the task watchdog. arduino-esp32
master has a fix; drop this script when the platform includes it.
The installed package is not touched. Unexpected source text fails the build.
"""

import os
import re

READ_LINE = """\
// One line of a form body; false when the client sent nothing more.
static bool readFormLine(NetworkClient &client, String &line) {
  if (!client.available() && !client.connected()) {
    return false;
  }
  const unsigned long start = millis();
  line = client.readStringUntil('\\r');
  if (line.length() == 0 && millis() - start >= client.getTimeout()) {
    return false;
  }
  client.readStringUntil('\\n');
  return true;
}

"""

ABORTED = """\
bool WebServer::_parseFormUploadAborted() {
  // Fields read so far would answer arg() in later requests.
  delete[] _postArgs;
  _postArgs = nullptr;
  _postArgsLen = 0;
  if (!_currentUpload) {
    return false;
  }
"""

FORM = "bool WebServer::_parseForm("
FORM_END = "String WebServer::urlDecode("
ABORT_HEAD = "bool WebServer::_parseFormUploadAborted() {\n"
LINE = re.compile(r"line = client\.readStringUntil\('\\r'\);\n *client\.readStringUntil\('\\n'\);")
LINES = 5  # part header, two for the other headers, field value, after a file


def fixed(src):
    src = src.replace("\r\n", "\n")
    for text in (FORM, FORM_END, ABORT_HEAD):
        if src.count(text) != 1:
            raise ValueError("%r found %d times" % (text, src.count(text)))
    head, rest = src.split(FORM)
    form, tail = rest.split(FORM_END)
    form, n = LINE.subn("if (!readFormLine(client, line)) {\n return _parseFormUploadAborted();\n}", form)
    if n != LINES:
        raise ValueError("%d form lines, expected %d" % (n, LINES))
    return head + READ_LINE + FORM + form + FORM_END + tail.replace(ABORT_HEAD, ABORTED)


def replace(env, node):
    path = node.srcnode().get_abspath()
    with open(path, encoding="utf-8") as f:
        src = f.read()
    try:
        text = fixed(src)
    except ValueError as e:
        raise SystemExit("webserver_fix: %s changed (%s): check scripts/webserver_fix.py" % (path, e))
    folder = os.path.join(env.subst("$BUILD_DIR"), "webserver_fix")
    out = os.path.join(folder, "Parsing.cpp")
    os.makedirs(folder, exist_ok=True)
    try:
        with open(out, encoding="utf-8") as f:
            same = f.read() == text
    except OSError:
        same = False
    if not same:
        with open(out, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
    print("webserver_fix: using the corrected Parsing.cpp")
    # The copy is outside the library folder: its quoted includes need that folder.
    return env.Object(
        os.path.join(folder, "Parsing.cpp.o"), out, CPPPATH=[os.path.dirname(path)] + list(env.get("CPPPATH", []))
    )


try:
    Import("env")  # noqa: F821 - SCons
    env.AddBuildMiddleware(replace, "*WebServer?src?Parsing.cpp")  # noqa: F821
except NameError:
    pass
