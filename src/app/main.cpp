// AETERNUM game executable.
#include <SDL3/SDL_main.h>

#include <iostream>
#include <string>
#include <vector>

#include "app/application.hpp"

int main(int argc, char** argv) {
    aeternum::app::Options options;
    const std::vector<std::string> args(argv + 1, argv + argc);
    if (const std::string error = aeternum::app::parse_options(args, options); !error.empty()) {
        std::cerr << error << "\n" << aeternum::app::usage();
        return 2;
    }
    if (options.help) {
        std::cout << aeternum::app::usage();
        return 0;
    }
    aeternum::app::Application application(std::move(options));
    return application.run();
}
