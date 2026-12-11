# Her derlemede çalışır: derleme zamanını BuildStamp.h'ye yazar.
string(TIMESTAMP GMT_STAMP "%d.%m.%Y %H:%M:%S")
file(WRITE "${OUT}.tmp" "// Otomatik üretilir. Elle düzenlemeyin.\n#pragma once\n#define GMT_BUILD_TIMESTAMP \"${GMT_STAMP}\"\n")
execute_process(COMMAND ${CMAKE_COMMAND} -E copy_if_different "${OUT}.tmp" "${OUT}")
file(REMOVE "${OUT}.tmp")
