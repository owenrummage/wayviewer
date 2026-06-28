#pragma once

#include <string>

namespace wayviewer {

enum class Quality {
    Low,
    Medium,
    High,
};

struct Options {
    std::string host;
    int port = 5900;
    std::string username;
    std::string password;
    Quality quality = Quality::Medium;
    int serverScale = 0;
    bool prompt = true;
    bool viewOnly = false;
    bool shared = false;
    std::string title = "wayviewer";
};

Options parseArgs(int argc, char** argv);
void promptForMissingOptions(Options& options);
void parseTarget(Options& options, const std::string& target);

}
