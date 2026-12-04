/**
 * @file CliUtils.hpp
 * @brief Command-line interface utilities with color support.
 *
 * Colour output, help text and error handling for the CLI. Respects NO_COLOR.
 */

#pragma once
#include "CliArg.hpp"
#include <filesystem>
#include <iostream>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace vc {

/// ANSI colour codes for terminal output
namespace CliColor {
    // Check if colors should be used (respects NO_COLOR)
    bool shouldUseColor();
    
    // Reset
    inline const char* reset() { return shouldUseColor() ? "\033[0m" : ""; }
    
    // Standard colors
    inline const char* black()   { return shouldUseColor() ? "\033[30m" : ""; }
    inline const char* red()     { return shouldUseColor() ? "\033[31m" : ""; }
    inline const char* green()   { return shouldUseColor() ? "\033[32m" : ""; }
    inline const char* yellow()  { return shouldUseColor() ? "\033[33m" : ""; }
    inline const char* blue()    { return shouldUseColor() ? "\033[34m" : ""; }
    inline const char* magenta() { return shouldUseColor() ? "\033[35m" : ""; }
    inline const char* cyan()    { return shouldUseColor() ? "\033[36m" : ""; }
    inline const char* white()   { return shouldUseColor() ? "\033[37m" : ""; }
    
    // Bright colors
    inline const char* brightRed()     { return shouldUseColor() ? "\033[91m" : ""; }
    inline const char* brightGreen()   { return shouldUseColor() ? "\033[92m" : ""; }
    inline const char* brightYellow()  { return shouldUseColor() ? "\033[93m" : ""; }
    inline const char* brightBlue()    { return shouldUseColor() ? "\033[94m" : ""; }
    inline const char* brightMagenta() { return shouldUseColor() ? "\033[95m" : ""; }
    inline const char* brightCyan()    { return shouldUseColor() ? "\033[96m" : ""; }
    inline const char* brightWhite()   { return shouldUseColor() ? "\033[97m" : ""; }
    
    // Styles
    inline const char* bold()      { return shouldUseColor() ? "\033[1m" : ""; }
    inline const char* dim()       { return shouldUseColor() ? "\033[2m" : ""; }
    inline const char* italic()    { return shouldUseColor() ? "\033[3m" : ""; }
    inline const char* underline() { return shouldUseColor() ? "\033[4m" : ""; }
} // namespace CliColor

/// CLI output helpers
namespace Cli {
    /// Application version, from the build-time CHADVIS_VERSION definition.
    /// version.txt is the single source of truth (CMake validates it into
    /// PROJECT_VERSION); the user config is deliberately not consulted, being
    /// user-editable and therefore spoofable.
    [[nodiscard]] std::string_view version();

    /// Build the `--version` banner byte-for-byte as emitted; here rather than in
    /// Application so the text is testable without capturing stdout.
    [[nodiscard]] std::string versionBanner();

    /// Print an error message in red
    void printError(std::string_view message);
    
    /// Print a warning in yellow
    void printWarning(std::string_view message);
    
    /// Print a success message in green
    void printSuccess(std::string_view message);
    
    /// Print an info message in blue
    void printInfo(std::string_view message);
    
    /// Print a styled header/banner
    void printHeader(std::string_view title);
    
    /// Print a section header
    void printSection(std::string_view title);
    
    /// Print an option line with its description
    void printOption(std::string_view flags, std::string_view description, 
                     std::optional<std::string_view> defaultVal = std::nullopt);
    
    /// Print an unknown-flag error with suggestions
    void printUnknownFlagError(std::string_view flag, 
                               std::initializer_list<std::string_view> suggestions);
    
	/// Find the closest matching flag for typo correction
	std::optional<std::string> findClosestMatch(
		std::string_view input,
		std::initializer_list<std::string_view> candidates);

	/// Span overload of the typo-correction match
	std::optional<std::string> findClosestMatch(
		std::string_view input,
		std::span<const std::string_view> candidates);
    
    /// Format a boolean for display
    inline std::string formatBool(bool value) {
        return value ? std::string(CliColor::green()) + "yes" + CliColor::reset()
                     : std::string(CliColor::red()) + "no" + CliColor::reset();
    }
    
    /// Format a file path for display
    std::string formatPath(const std::filesystem::path& path);
    
    /// Generate a shell completion script. Flag lists expand from CliArgs.inc, so
    /// completion cannot go stale (T0207).
    void generateCompletionScript(std::string_view shell);

    /// The CliArgs.inc table as data, in table order (T0207): single source for
    /// --help, --help <topic> and completion, so nothing can drift.
    [[nodiscard]] const std::vector<CliArg>& cliArgTable();

    /// "-p, --preset <value>" / "--debug" — flags as help displays them. Value
    /// hints come from the arg type (INT/FLOAT <n>, STRING <value>, PATH <path>);
    /// BOOL flags show none.
    [[nodiscard]] std::string formatFlags(const CliArg& arg);

    /// Print one entry: the flag line plus, for BOOL flags that have one, a
    /// negation line derived from helpText.
    void printCliArg(const CliArg& arg);

    /// Print every table entry in `section` (T0207)
    void printOptionsForSection(std::string_view section);
} // namespace Cli

/// Help topic system for detailed documentation
class HelpSystem {
public:
    /// Available help topics
    enum class Topic {
        General,
        Audio,
        Visualizer,
        Recording,
        Suno,
        Karaoke,
        Examples,
        Config,
        All
    };
    
    /// Print help for a specific topic
    static void printHelp(Topic topic);
    
    /// Parse a topic from a string
    static std::optional<Topic> parseTopic(std::string_view name);
    
    /// Topic display name
    static std::string_view topicName(Topic topic);
    
    /// List all available topics
    static void listTopics();
};

} // namespace vc
