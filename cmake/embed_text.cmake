# Turns a text file into a C++ string literal that can be #included: cmake -DINPUT=... -DOUTPUT=...
# -P embed_text.cmake. Written as several raw string literals, since compilers limit the length of
# one literal (MSVC to 16 KB); adjacent literals are joined into one string.
file(READ ${INPUT} text)
string(LENGTH "${text}" length)
set(result "")
set(chunk 8000)
set(start 0)
while(start LESS length)
  string(SUBSTRING "${text}" ${start} ${chunk} piece)
  string(APPEND result "R\"embed(${piece})embed\"\n")
  math(EXPR start "${start} + ${chunk}")
endwhile()
file(WRITE ${OUTPUT} "${result}")
