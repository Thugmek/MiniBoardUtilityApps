/**
 * @file terminal.hpp
 * @brief USB CDC command terminal
 *
 * Modular command parser for USB serial terminal. Define commands with
 * mandatory and optional parameters, get automatic help generation,
 * character echo, line editing (backspace, left/right arrow cursor),
 * and command history (up/down arrow).
 *
 * Usage:
 *   static const CommandParam move_params[] = {
 *       {"steps", "Number of steps", true, nullptr},
 *       {"speed", "Steps per second", false, "1000"},
 *   };
 *
 *   void cmd_move(const std::string_view* args, uint8_t argc) {
 *       uint32_t steps = strtoul(args[0].data(), nullptr, 10);
 *       uint32_t speed = strtoul(args[1].data(), nullptr, 10);
 *   }
 *
 *   static const Command commands[] = {
 *       {"move", "Move stepper", cmd_move, move_params, 2},
 *       {"stop", "Stop",         cmd_stop, nullptr,     0},
 *   };
 *
 *   Terminal terminal(commands, 2);
 *   // In main loop: terminal.process();
 *
 * Note: Required parameters must be listed before optional ones.
 *       All args passed to handlers are null-terminated, so
 *       atoi(args[i].data()) and strtoul(args[i].data(), ...) work.
 */

#ifndef TERMINAL_HPP
#define TERMINAL_HPP

#include <cstdint>
#include <string_view>

struct CommandParam {
    const char* name;
    const char* description;
    bool required;              ///< true = mandatory, false = optional
    const char* default_value;  ///< default for optional params (nullptr for required)
};

/// Handler receives parsed args array and count. Optional params have defaults filled in.
using CommandHandler = void(*)(const std::string_view* args, uint8_t argc);

struct Command {
    const char* name;
    const char* description;
    CommandHandler handler;
    const CommandParam* params;  ///< nullptr if no params
    uint8_t param_count;         ///< 0 if no params
};

class Terminal {
public:
    Terminal(const Command* commands, uint8_t command_count);

    /// Call in main loop to read USB CDC input and dispatch commands
    void process();

    /// Write null-terminated string to terminal (for use by command handlers)
    static void write(const char* str);

    /// Write formatted string to terminal (for use by command handlers)
    static void printf(const char* fmt, ...);

private:
    static constexpr uint16_t MAX_LINE_LENGTH = 128;
    static constexpr uint8_t MAX_TOKENS = 9;   // 1 command + 8 args max
    static constexpr uint8_t HISTORY_SIZE = 8;

    const Command* commands_;
    uint8_t command_count_;

    // Line buffer and cursor
    char line_buf_[MAX_LINE_LENGTH];
    uint8_t line_pos_ = 0;     ///< total characters in line
    uint8_t cursor_pos_ = 0;   ///< cursor position within line

    // Connection state
    bool was_connected_ = false;
    bool prompt_shown_ = false;

    // Escape sequence parser (for arrow keys)
    enum class EscState : uint8_t { None, Esc, Bracket };
    EscState esc_state_ = EscState::None;

    // Command history (circular buffer)
    char history_[HISTORY_SIZE][MAX_LINE_LENGTH];
    uint8_t history_count_ = 0;   ///< entries stored (up to HISTORY_SIZE)
    uint8_t history_head_ = 0;    ///< next write index
    int8_t history_index_ = -1;   ///< browsing position (-1 = not browsing)
    char saved_line_[MAX_LINE_LENGTH]; ///< input saved when entering history
    uint8_t saved_line_pos_ = 0;

    // Command processing
    void processLine();
    const Command* findCommand(std::string_view name) const;
    uint8_t countRequired(const Command& cmd) const;
    void printHelp() const;
    void printCommandHelp(const Command& cmd) const;
    void showPrompt();

    // Line editing
    void insertChar(char c);
    void deleteCharBack();
    void refreshLine();
    void handleTab();

    // Arrow key / history
    void handleArrowKey(char key);
    void addToHistory();
    void historyUp();
    void historyDown();
};

#endif // TERMINAL_HPP
