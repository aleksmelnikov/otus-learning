cmake_minimum_required(VERSION 3.7.2)
project(crc32_crack CXX)

set(CMAKE_CXX_STANDARD 17)

# Подключаем библиотеку потоков для параллельного перебора
find_package(Threads REQUIRED)

add_executable(crc32_crack main.cpp
        CRC32.cpp
        CRC32.hpp
        IO.cpp
        IO.hpp)

# Линкуем библиотеку потоков с исполняемым файлом
target_link_libraries(crc32_crack PRIVATE Threads::Threads)

if (MSVC)
    target_compile_options(crc32_crack PRIVATE /W4)
else ()
    target_compile_options(crc32_crack PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion)
endif ()