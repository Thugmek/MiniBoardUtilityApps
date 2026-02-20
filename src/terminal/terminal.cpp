/**
 * @file terminal.cpp
 * @brief USB CDC command terminal implementation
 */

#include "terminal/terminal.hpp"
#include "tusb.h"
#include <cstdio>
#include <cstdarg>
#include <cstring>

Terminal::Terminal(const Command* commands, uint8_t command_count)
    : commands_(commands), command_count_(command_count) {}

void Terminal::process() {
    if (!tud_mounted()) {
        line_pos_ = 0;
        cursor_pos_ = 0;
        prompt_shown_ = false;
        was_connected_ = false;
        esc_state_ = EscState::None;
        history_index_ = -1;
        return;
    }

    // Show welcome on CDC connect (DTR edge)
    bool connected = tud_cdc_connected();
    if (connected && !was_connected_) {
        write("\r\n--- Terminal Ready ---\r\n");
        write("Type 'help' for available commands.\r\n");
        showPrompt();
    }
    was_connected_ = connected;

    // Show prompt on first input if not shown yet (terminals without DTR)
    if (!prompt_shown_ && tud_cdc_available()) {
        showPrompt();
    }

    while (tud_cdc_available()) {
        char c;
        tud_cdc_read(&c, 1);

        // Escape sequence state machine for arrow keys
        if (esc_state_ == EscState::Esc) {
            esc_state_ = (c == '[') ? EscState::Bracket : EscState::None;
            continue;
        }
        if (esc_state_ == EscState::Bracket) {
            if (c >= '@' && c <= '~') {  // CSI final byte
                esc_state_ = EscState::None;
                if (c >= 'A' && c <= 'D') handleArrowKey(c);
            }
            // Intermediate bytes (digits, ';') consumed silently
            continue;
        }
        if (c == '\x1b') {
            esc_state_ = EscState::Esc;
            continue;
        }

        if (c == '\r' || c == '\n') {
            // Move cursor to end visually before output
            if (cursor_pos_ < line_pos_) {
                char esc[12];
                snprintf(esc, sizeof(esc), "\x1b[%uC", line_pos_ - cursor_pos_);
                write(esc);
            }
            write("\r\n");
            if (line_pos_ > 0) {
                line_buf_[line_pos_] = '\0';
                addToHistory();
                processLine();
            }
            line_pos_ = 0;
            cursor_pos_ = 0;
            history_index_ = -1;
            showPrompt();
        } else if (c == '\t') {
            handleTab();
        } else if (c == '\b' || c == 0x7F) {
            deleteCharBack();
        } else if (c >= ' ' && line_pos_ < MAX_LINE_LENGTH - 1) {
            insertChar(c);
        }
    }
}

// --- Line editing ---

void Terminal::insertChar(char c) {
    if (cursor_pos_ == line_pos_) {
        // Append at end
        line_buf_[line_pos_++] = c;
        cursor_pos_++;
        char echo[2] = {c, '\0'};
        write(echo);
    } else {
        // Insert in middle: shift tail right
        memmove(&line_buf_[cursor_pos_ + 1], &line_buf_[cursor_pos_], line_pos_ - cursor_pos_);
        line_buf_[cursor_pos_] = c;
        line_pos_++;
        cursor_pos_++;
        refreshLine();
    }
}

void Terminal::deleteCharBack() {
    if (cursor_pos_ == 0) return;

    if (cursor_pos_ == line_pos_) {
        // Delete at end
        line_pos_--;
        cursor_pos_--;
        write("\b \b");
    } else {
        // Delete in middle: shift tail left
        memmove(&line_buf_[cursor_pos_ - 1], &line_buf_[cursor_pos_], line_pos_ - cursor_pos_);
        line_pos_--;
        cursor_pos_--;
        refreshLine();
    }
}

void Terminal::handleTab() {
    // Only complete command name (first word, no spaces in input)
    for (uint8_t i = 0; i < line_pos_; i++) {
        if (line_buf_[i] == ' ') return;
    }

    std::string_view prefix(line_buf_, line_pos_);

    // Collect matching command names
    const char* matches[MAX_TOKENS];
    uint8_t match_count = 0;

    for (uint8_t i = 0; i < command_count_ && match_count < MAX_TOKENS; i++) {
        std::string_view name(commands_[i].name);
        if (name.size() >= prefix.size() && name.substr(0, prefix.size()) == prefix) {
            matches[match_count++] = commands_[i].name;
        }
    }
    // Include built-in "help"
    std::string_view help_sv("help");
    if (match_count < MAX_TOKENS &&
        help_sv.size() >= prefix.size() && help_sv.substr(0, prefix.size()) == prefix) {
        matches[match_count++] = "help";
    }

    if (match_count == 0) return;

    if (match_count == 1) {
        // Single match: complete and add trailing space
        uint8_t len = strlen(matches[0]);
        memcpy(line_buf_, matches[0], len);
        line_buf_[len] = ' ';
        line_pos_ = len + 1;
        cursor_pos_ = line_pos_;
        refreshLine();
        return;
    }

    // Multiple matches: find longest common prefix
    uint8_t common_len = strlen(matches[0]);
    for (uint8_t i = 1; i < match_count; i++) {
        uint8_t len = 0;
        while (len < common_len && matches[i][len] == matches[0][len]) len++;
        common_len = len;
    }

    if (common_len > line_pos_) {
        // Extend input to common prefix
        memcpy(line_buf_, matches[0], common_len);
        line_pos_ = common_len;
        cursor_pos_ = common_len;
        refreshLine();
    } else {
        // Already at common prefix: show all matches
        write("\r\n");
        for (uint8_t i = 0; i < match_count; i++) {
            printf("  %s\r\n", matches[i]);
        }
        refreshLine();
    }
}

void Terminal::refreshLine() {
    // Redraw entire line in a single USB flush
    tud_cdc_write_str("\r> ");
    if (line_pos_ > 0)
        tud_cdc_write(line_buf_, line_pos_);
    tud_cdc_write_str("\x1b[K");  // clear to end of line
    if (cursor_pos_ < line_pos_) {
        char esc[12];
        int n = snprintf(esc, sizeof(esc), "\x1b[%uD", line_pos_ - cursor_pos_);
        tud_cdc_write(esc, n);
    }
    tud_cdc_write_flush();
}

// --- Arrow keys and history ---

void Terminal::handleArrowKey(char key) {
    switch (key) {
        case 'A': historyUp(); break;
        case 'B': historyDown(); break;
        case 'C': // Right
            if (cursor_pos_ < line_pos_) {
                cursor_pos_++;
                write("\x1b[C");
            }
            break;
        case 'D': // Left
            if (cursor_pos_ > 0) {
                cursor_pos_--;
                write("\x1b[D");
            }
            break;
    }
}

void Terminal::addToHistory() {
    if (line_pos_ == 0) return;

    // Skip duplicate of most recent entry
    if (history_count_ > 0) {
        uint8_t last = (history_head_ + HISTORY_SIZE - 1) % HISTORY_SIZE;
        if (strcmp(line_buf_, history_[last]) == 0) return;
    }

    memcpy(history_[history_head_], line_buf_, line_pos_ + 1); // +1 for '\0'
    history_head_ = (history_head_ + 1) % HISTORY_SIZE;
    if (history_count_ < HISTORY_SIZE) history_count_++;
}

void Terminal::historyUp() {
    if (history_count_ == 0) return;

    if (history_index_ == -1) {
        // Save current input before browsing
        memcpy(saved_line_, line_buf_, line_pos_);
        saved_line_[line_pos_] = '\0';
        saved_line_pos_ = line_pos_;
        history_index_ = 0;
    } else if (history_index_ < (int8_t)(history_count_ - 1)) {
        history_index_++;
    } else {
        return; // already at oldest
    }

    uint8_t idx = (history_head_ + HISTORY_SIZE - 1 - history_index_) % HISTORY_SIZE;
    line_pos_ = strlen(history_[idx]);
    memcpy(line_buf_, history_[idx], line_pos_ + 1);
    cursor_pos_ = line_pos_;
    refreshLine();
}

void Terminal::historyDown() {
    if (history_index_ < 0) return;

    if (history_index_ > 0) {
        history_index_--;
        uint8_t idx = (history_head_ + HISTORY_SIZE - 1 - history_index_) % HISTORY_SIZE;
        line_pos_ = strlen(history_[idx]);
        memcpy(line_buf_, history_[idx], line_pos_ + 1);
    } else {
        // Restore saved input
        history_index_ = -1;
        memcpy(line_buf_, saved_line_, saved_line_pos_ + 1);
        line_pos_ = saved_line_pos_;
    }
    cursor_pos_ = line_pos_;
    refreshLine();
}

void Terminal::processLine() {
    // Tokenize by spaces, null-terminating each token in-place
    std::string_view tokens[MAX_TOKENS];
    uint8_t token_count = 0;

    char* ptr = line_buf_;
    while (*ptr && token_count < MAX_TOKENS) {
        while (*ptr == ' ') ptr++;
        if (!*ptr) break;

        char* start = ptr;
        while (*ptr && *ptr != ' ') ptr++;
        if (*ptr) *ptr++ = '\0';

        tokens[token_count++] = std::string_view(start);
    }

    if (token_count == 0) return;

    std::string_view cmd_name = tokens[0];

    // Built-in help command
    if (cmd_name == "help") {
        if (token_count > 1) {
            const Command* cmd = findCommand(tokens[1]);
            if (cmd) {
                printCommandHelp(*cmd);
            } else {
                printf("Unknown command: %s\r\n", tokens[1].data());
            }
        } else {
            printHelp();
        }
        return;
    }

    const Command* cmd = findCommand(cmd_name);
    if (!cmd) {
        printf("Unknown command: %s\r\n", cmd_name.data());
        write("Type 'help' for available commands.\r\n");
        return;
    }

    uint8_t user_argc = token_count - 1;
    uint8_t required = countRequired(*cmd);

    if (user_argc < required) {
        printf("Too few arguments. Expected at least %u, got %u.\r\n", required, user_argc);
        printf("Usage: %s", cmd->name);
        for (uint8_t i = 0; i < cmd->param_count; i++) {
            if (cmd->params[i].required)
                printf(" <%s>", cmd->params[i].name);
            else
                printf(" [%s=%s]", cmd->params[i].name, cmd->params[i].default_value);
        }
        write("\r\n");
        return;
    }

    if (user_argc > cmd->param_count) {
        printf("Too many arguments. Expected at most %u, got %u.\r\n",
               cmd->param_count, user_argc);
        return;
    }

    // Build args array: user-provided values + defaults for missing optional params
    std::string_view args[MAX_TOKENS - 1];
    uint8_t argc = cmd->param_count;
    for (uint8_t i = 0; i < argc; i++) {
        if (i < user_argc)
            args[i] = tokens[i + 1];
        else
            args[i] = std::string_view(cmd->params[i].default_value);
    }

    cmd->handler(args, argc);
}

const Command* Terminal::findCommand(std::string_view name) const {
    for (uint8_t i = 0; i < command_count_; i++) {
        if (name == commands_[i].name)
            return &commands_[i];
    }
    return nullptr;
}

uint8_t Terminal::countRequired(const Command& cmd) const {
    uint8_t count = 0;
    for (uint8_t i = 0; i < cmd.param_count; i++) {
        if (cmd.params[i].required) count++;
    }
    return count;
}

void Terminal::printHelp() const {
    write("Available commands:\r\n");
    for (uint8_t i = 0; i < command_count_; i++) {
        printf("  %-12s %s\r\n", commands_[i].name, commands_[i].description);
    }
    write("  help         Show this help message\r\n");
    write("\r\nType 'help <command>' for detailed usage.\r\n");
}

void Terminal::printCommandHelp(const Command& cmd) const {
    printf("%s - %s\r\n", cmd.name, cmd.description);
    printf("Usage: %s", cmd.name);
    for (uint8_t i = 0; i < cmd.param_count; i++) {
        if (cmd.params[i].required)
            printf(" <%s>", cmd.params[i].name);
        else
            printf(" [%s=%s]", cmd.params[i].name, cmd.params[i].default_value);
    }
    write("\r\n");

    if (cmd.param_count > 0) {
        write("Parameters:\r\n");
        for (uint8_t i = 0; i < cmd.param_count; i++) {
            const auto& p = cmd.params[i];
            if (p.required)
                printf("  %-12s %s (required)\r\n", p.name, p.description);
            else
                printf("  %-12s %s (default: %s)\r\n", p.name, p.description, p.default_value);
        }
    }
}

void Terminal::showPrompt() {
    write("> ");
    prompt_shown_ = true;
}

void Terminal::write(const char* str) {
    if (tud_mounted()) {
        tud_cdc_write_str(str);
        tud_cdc_write_flush();
    }
}

void Terminal::printf(const char* fmt, ...) {
    if (!tud_mounted()) return;

    char buf[256];
    va_list args;
    va_start(args, fmt);
    int len = vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);

    if (len > 0) {
        tud_cdc_write(buf, len);
        tud_cdc_write_flush();
    }
}
