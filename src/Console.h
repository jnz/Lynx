#pragma once

#include <stdint.h>
#include <deque>
#include <functional>
#include <string>
#include <vector>

class CFont;

#define CONSOLE_MAX_LINES   200
#define CONSOLE_MAX_INPUT   100
#define CONSOLE_NOTIFY_TIME 5.0f // s, new lines are visible without the console

// What the console needs from the rest of the game
struct console_callback_t
{
    std::function<void()> quit;
    std::function<bool(const std::string& cmd)> sendcmd; // to the server. false: not in a game
    // connect, disconnect, reconnect, name, password: returns a text for the player
    std::function<std::string(const std::string& cmd, const std::string& value)> connection;
    std::function<bool()> isremote; // is the server somewhere else? Then it has its own settings
};

// Quake like console: change settings and enter commands
class CConsole
{
public:
    CConsole(const console_callback_t& callback);

    void          Print(const std::string& text); // UTF-8, one line for every \n
    void          Execute(const std::string& line);

    void          Toggle();
    void          OpenChat(); // open the console with the command "say"
    bool          IsOpen() const { return m_open; }

    // Keyboard
    void          TextInput(const char* text); // UTF-8
    void          KeyEnter();
    void          KeyBackspace();
    void          KeyTab(); // complete the word
    void          KeyHistory(const int step); // -1: older
    void          KeyScroll(const int lines); // > 0: older lines

    void          Update(const float dt);
    void          Render(const CFont& font, const int width, const int height) const;

    const std::string& GetInput() const { return m_input; }
    std::string   GetLine(const size_t i) const { return i < m_lines.size() ? m_lines[m_lines.size()-1-i].text : ""; } // 0 = latest

private:
    struct line_t
    {
        std::string text;
        float       age; // in s
    };

    console_callback_t m_callback;
    std::deque<line_t> m_lines; // the latest one is the last
    std::vector<std::string> m_history;
    size_t        m_historypos;
    std::string   m_input;
    int           m_scroll;
    bool          m_open;
    bool          m_chat; // close the console after this line
    float         m_height; // 0 = closed, 1 = open
    float         m_time;
};
