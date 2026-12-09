# embed_page.cmake - turn net/web_page.html into a C string (web_page.h).
# Usage: cmake -DIN=<web_page.html> -DOUT=<web_page.h> -P embed_page.cmake
# Every line of the HTML becomes one "...\n" piece of a C string literal.
# Backslash, quote and newline are built from their character codes so no
# CMake escaping rules get in the way.
string(ASCII 92 BS)       # \
string(ASCII 34 QT)       # "
string(ASCII 10 NL)       # newline
string(ASCII 13 CR)

file(READ "${IN}" content)
string(REPLACE "${CR}" ""                         content "${content}")
string(REPLACE "${BS}" "${BS}${BS}"               content "${content}")  # \  -> \
string(REPLACE "${QT}" "${BS}${QT}"               content "${content}")  # "  -> \"
string(REPLACE "${NL}" "${BS}n${QT}${NL}${QT}"    content "${content}")  # EOL -> \n" "

file(WRITE "${OUT}"
"/* web_page.h - GENERATED from net/web_page.html by cmake/embed_page.cmake.\n"
" * Do not edit: change web_page.html and rebuild. */\n"
"#ifndef WEB_PAGE_H\n#define WEB_PAGE_H\n"
"static const char WEB_PAGE_HTML[] =\n${QT}${content}${QT};\n"
"#endif\n")
