#include "sdl_app.hpp"

#include <exception>
#include <iostream>

int main(int argc, char** argv)
{
    try {
        return wayviewer::runViewer(argc, argv);
    } catch (const std::exception& e) {
        std::cerr << "wayviewer: " << e.what() << '\n';
        return 1;
    }
}
