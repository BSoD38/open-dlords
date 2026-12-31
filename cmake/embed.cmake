# Writes the bytes of the file IN to OUT as numbers with a comma after each: the initialiser of an array.
file(READ "${IN}" bytes HEX)
string(REGEX REPLACE "(..)" "0x\\1,\n" numbers "${bytes}")
file(WRITE "${OUT}" "${numbers}")
