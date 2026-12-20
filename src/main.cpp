/*

MACOS!
cmake -B build && cmake --build build && ./build/app

WINDOWS.
rm -rf build-win

cmake -B build-win -DCMAKE_TOOLCHAIN_FILE=toolchain-mingw.cmake
cmake --build build-win -j

*/

#include "app.h"

int main() 
{

    app APPLICATION;

    APPLICATION.run();

    return 0;
}