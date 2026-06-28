#include "options.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <termios.h>
#include <unistd.h>

#include "ui_prompt.hpp"

namespace wayviewer {
namespace {

[[noreturn]] void usage(const char* program, int code)
{
    std::ostream& out = code == 0 ? std::cout : std::cerr;
    out << "Usage: " << program << " [options]\n"
        << "       " << program << " --host HOST [--port PORT] [options]\n"
        << "       " << program << " HOST[:PORT] [options]\n\n"
        << "Options:\n"
        << "  --host HOST          VNC server host\n"
        << "  --port PORT          VNC server port, default 5900\n"
        << "  --username USER      VNC username for servers that request one\n"
        << "  --password PASS      VNC password\n"
        << "  --password-file PATH Read the first line of PATH as the VNC password\n"
        << "  --quality LEVEL      low, medium, or high; default medium\n"
        << "  --server-scale N     Ask server for 1/N framebuffer scaling if supported\n"
        << "  --no-prompt          Fail instead of prompting for missing values\n"
        << "  --view-only          Do not send keyboard or pointer input\n"
        << "  --shared             Ask the server for a shared session\n"
        << "  --title TITLE        Window title\n"
        << "  --help               Show this help\n";
    std::exit(code);
}

int parsePort(const std::string& value)
{
    try {
        const int port = std::stoi(value);
        if (port <= 0 || port > 65535) {
            throw std::out_of_range("port");
        }
        return port;
    } catch (const std::exception&) {
        throw std::runtime_error("invalid port: " + value);
    }
}

int parseScale(const std::string& value)
{
    try {
        const int scale = std::stoi(value);
        if (scale < 1 || scale > 16) {
            throw std::out_of_range("scale");
        }
        return scale;
    } catch (const std::exception&) {
        throw std::runtime_error("invalid server scale: " + value + " (expected 1 through 16)");
    }
}

std::string lower(std::string value)
{
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return value;
}

Quality parseQuality(const std::string& value)
{
    const std::string normalized = lower(value);
    if (normalized == "low") {
        return Quality::Low;
    }
    if (normalized == "medium" || normalized == "med") {
        return Quality::Medium;
    }
    if (normalized == "high") {
        return Quality::High;
    }
    throw std::runtime_error("invalid quality: " + value + " (expected low, medium, or high)");
}

std::string readPasswordFile(const std::string& path)
{
    std::ifstream file(path);
    if (!file) {
        throw std::runtime_error("failed to open password file: " + path);
    }

    std::string password;
    std::getline(file, password);
    return password;
}

std::string promptLine(const std::string& label, const std::string& defaultValue = {})
{
    std::cout << label;
    if (!defaultValue.empty()) {
        std::cout << " [" << defaultValue << "]";
    }
    std::cout << ": " << std::flush;

    std::string value;
    std::getline(std::cin, value);
    return value.empty() ? defaultValue : value;
}

std::string promptPassword(const std::string& label)
{
    std::cout << label << ": " << std::flush;

    termios oldTerm {};
    const bool canHide = isatty(STDIN_FILENO) && tcgetattr(STDIN_FILENO, &oldTerm) == 0;
    if (canHide) {
        termios newTerm = oldTerm;
        newTerm.c_lflag &= ~ECHO;
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &newTerm);
    }

    std::string value;
    std::getline(std::cin, value);

    if (canHide) {
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &oldTerm);
        std::cout << '\n';
    }

    return value;
}

}

void parseTarget(Options& options, const std::string& target)
{
    const auto colon = target.rfind(':');
    if (colon == std::string::npos || colon == 0 || colon == target.size() - 1) {
        options.host = target;
        return;
    }

    options.host = target.substr(0, colon);
    options.port = parsePort(target.substr(colon + 1));
}

Options parseArgs(int argc, char** argv)
{
    Options options;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        const auto requireValue = [&](const char* name) -> std::string {
            if (i + 1 >= argc) {
                throw std::runtime_error(std::string("missing value for ") + name);
            }
            return argv[++i];
        };

        if (arg == "--help" || arg == "-h") {
            usage(argv[0], 0);
        } else if (arg == "--host") {
            options.host = requireValue("--host");
        } else if (arg == "--port") {
            options.port = parsePort(requireValue("--port"));
        } else if (arg == "--username") {
            options.username = requireValue("--username");
        } else if (arg == "--password") {
            options.password = requireValue("--password");
        } else if (arg == "--password-file") {
            options.password = readPasswordFile(requireValue("--password-file"));
        } else if (arg == "--quality") {
            options.quality = parseQuality(requireValue("--quality"));
        } else if (arg == "--server-scale") {
            options.serverScale = parseScale(requireValue("--server-scale"));
        } else if (arg == "--no-prompt") {
            options.prompt = false;
        } else if (arg == "--view-only") {
            options.viewOnly = true;
        } else if (arg == "--shared") {
            options.shared = true;
        } else if (arg == "--title") {
            options.title = requireValue("--title");
        } else if (!arg.empty() && arg[0] == '-') {
            throw std::runtime_error("unknown option: " + arg);
        } else if (options.host.empty()) {
            parseTarget(options, arg);
        } else {
            throw std::runtime_error("unexpected argument: " + arg);
        }
    }

    if (const char* envUsername = std::getenv("WAYVIEWER_USERNAME")) {
        if (options.username.empty()) {
            options.username = envUsername;
        }
    }

    if (const char* envPassword = std::getenv("WAYVIEWER_PASSWORD")) {
        if (options.password.empty()) {
            options.password = envPassword;
        }
    }

    return options;
}

void promptForMissingOptions(Options& options)
{
    if (!options.prompt) {
        if (options.host.empty()) {
            throw std::runtime_error("missing VNC host");
        }
        return;
    }

    if (shouldUseOptionsWindow()) {
        showOptionsWindow(options);
        return;
    }

    if (options.host.empty()) {
        const std::string target = promptLine("VNC host or host:port");
        if (target.empty()) {
            throw std::runtime_error("missing VNC host");
        }
        parseTarget(options, target);
    }

    if (options.username.empty()) {
        options.username = promptLine("Username (blank if not required)");
    }

    if (options.password.empty()) {
        options.password = promptPassword("Password");
    }
}

}
