#include "options.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cerrno>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>
#include <vector>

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

bool hasGraphicalSession()
{
    return std::getenv("WAYLAND_DISPLAY") || std::getenv("DISPLAY");
}

bool commandExists(const char* command)
{
    const char* path = std::getenv("PATH");
    if (!path) {
        return false;
    }

    std::string paths = path;
    std::size_t start = 0;
    while (start <= paths.size()) {
        const std::size_t end = paths.find(':', start);
        const std::string directory = paths.substr(start, end == std::string::npos ? std::string::npos : end - start);
        const std::string candidate = (directory.empty() ? "." : directory) + "/" + command;
        if (access(candidate.c_str(), X_OK) == 0) {
            return true;
        }
        if (end == std::string::npos) {
            break;
        }
        start = end + 1;
    }
    return false;
}

void writeAll(int fd, std::string_view data)
{
    const char* current = data.data();
    std::size_t remaining = data.size();
    while (remaining > 0) {
        const ssize_t written = write(fd, current, remaining);
        if (written < 0) {
            if (errno == EINTR) {
                continue;
            }
            return;
        }
        current += written;
        remaining -= static_cast<std::size_t>(written);
    }
}

std::string readAll(int fd)
{
    std::string output;
    std::array<char, 256> buffer {};
    while (true) {
        const ssize_t count = read(fd, buffer.data(), buffer.size());
        if (count < 0) {
            if (errno == EINTR) {
                continue;
            }
            break;
        }
        if (count == 0) {
            break;
        }
        output.append(buffer.data(), static_cast<std::size_t>(count));
    }
    return output;
}

std::string trimLineEnd(std::string value)
{
    while (!value.empty() && (value.back() == '\n' || value.back() == '\r')) {
        value.pop_back();
    }
    return value;
}

std::string runWofi(const std::vector<std::string>& args, const std::string& input)
{
    int stdinPipe[2] {};
    int stdoutPipe[2] {};
    if (pipe(stdinPipe) != 0 || pipe(stdoutPipe) != 0) {
        throw std::runtime_error("failed to open prompt pipes");
    }

    const pid_t pid = fork();
    if (pid < 0) {
        close(stdinPipe[0]);
        close(stdinPipe[1]);
        close(stdoutPipe[0]);
        close(stdoutPipe[1]);
        throw std::runtime_error("failed to launch wofi");
    }

    if (pid == 0) {
        dup2(stdinPipe[0], STDIN_FILENO);
        dup2(stdoutPipe[1], STDOUT_FILENO);
        close(stdinPipe[0]);
        close(stdinPipe[1]);
        close(stdoutPipe[0]);
        close(stdoutPipe[1]);

        std::vector<char*> argv;
        argv.push_back(const_cast<char*>("wofi"));
        for (const std::string& arg : args) {
            argv.push_back(const_cast<char*>(arg.c_str()));
        }
        argv.push_back(nullptr);
        execvp("wofi", argv.data());
        _exit(127);
    }

    close(stdinPipe[0]);
    close(stdoutPipe[1]);
    writeAll(stdinPipe[1], input);
    close(stdinPipe[1]);

    std::string output = readAll(stdoutPipe[0]);
    close(stdoutPipe[0]);

    int status = 0;
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
    }

    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        throw std::runtime_error("prompt cancelled");
    }

    return trimLineEnd(output);
}

std::string wofiTextPrompt(const std::string& label)
{
    return runWofi({"--dmenu", "--exec-search", "--prompt", label, "--lines", "1", "--width", "520"}, "\n");
}

std::string wofiPasswordPrompt(const std::string& label)
{
    return runWofi({"--dmenu", "--password", "--exec-search", "--prompt", label, "--lines", "1", "--width", "520"}, "\n");
}

Quality wofiQualityPrompt(Quality current)
{
    const char* selected = current == Quality::Low ? "low\nmedium\nhigh\n" : current == Quality::High ? "high\nmedium\nlow\n" : "medium\nhigh\nlow\n";
    return parseQuality(runWofi({"--dmenu", "--no-custom-entry", "--prompt", "Quality", "--lines", "3", "--width", "320"}, selected));
}

bool shouldUseWofi()
{
    if (const char* ui = std::getenv("WAYVIEWER_UI")) {
        return std::string(ui) == "wofi";
    }
    return hasGraphicalSession() && commandExists("wofi") && !isatty(STDIN_FILENO);
}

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

    if (shouldUseWofi()) {
        if (options.host.empty()) {
            const std::string target = wofiTextPrompt("VNC host or host:port");
            if (target.empty()) {
                throw std::runtime_error("missing VNC host");
            }
            parseTarget(options, target);
        }

        if (options.username.empty()) {
            options.username = wofiTextPrompt("Username");
        }

        if (options.password.empty()) {
            options.password = wofiPasswordPrompt("Password");
        }

        options.quality = wofiQualityPrompt(options.quality);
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
