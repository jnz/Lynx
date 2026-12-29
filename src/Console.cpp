#include "lynx.h"
#include <algorithm>
#include <math.h>
#include <sstream>
#include <GL/glew.h>
#include "Console.h"
#include "Draw.h"
#include "Font.h"

enum command_type_t { CMD_CONSOLE, CMD_CONNECTION, CMD_SERVER };

static const struct
{
    const char* name;
    const char* help;
    command_type_t type; // who has to do this
} g_commands[] =
{
    { "help",       "this list",                                CMD_CONSOLE },
    { "clear",      "remove the text",                          CMD_CONSOLE },
    { "quit",       "leave the game",                           CMD_CONSOLE },
    { "connect",    "<address> or <address>:<port>",            CMD_CONNECTION },
    { "reconnect",  "to the last server",                       CMD_CONNECTION },
    { "disconnect", "leave the server",                         CMD_CONNECTION },
    { "name",       "<name>: change your name",                 CMD_CONNECTION },
    { "password",   "<password>: for the next connect",         CMD_CONNECTION },
    { "say",        "<text>: chat",                             CMD_SERVER },
    { "kill",       "give up, if you are stuck",                CMD_SERVER },
    { "iddqd",      "god mode (cheat)",                         CMD_SERVER },
    { "idkfa",      "all weapons and ammo (cheat)",             CMD_SERVER },
    { "respawn",    "go to another place (cheat)",              CMD_SERVER },
    { "admin",      "<password>: become the admin of a server", CMD_SERVER },
    { "kick",       "<name> (admin)",                           CMD_SERVER },
    { "map",        "<level>: change the level (admin)",        CMD_SERVER },
    { "restart",    "start again with the first wave (admin)",  CMD_SERVER }
};

CConsole::CConsole(const console_callback_t& callback) : m_callback(callback)
{
    m_historypos = 0;
    m_scroll = 0;
    m_open = false;
    m_chat = false;
    m_height = 0.0f;
    m_time = 0.0f;
}

void CConsole::Print(const std::string& text)
{
    std::istringstream stream(text);
    std::string line;
    while(std::getline(stream, line))
    {
        m_lines.push_back({ line, 0.0f });
        if(m_scroll > 0) // stay at the same lines
            m_scroll++;
    }
    while(m_lines.size() > CONSOLE_MAX_LINES)
        m_lines.pop_front();
    m_scroll = std::min(m_scroll, std::max(0, (int)m_lines.size() - 1));
}

void CConsole::Execute(const std::string& line)
{
    std::istringstream stream(line);
    std::string name, value;
    if(!(stream >> name))
        return;
    std::getline(stream >> std::ws, value);
    value.erase(value.find_last_not_of(" \t") + 1);
    const std::string original = value;
    value.erase(std::remove(value.begin(), value.end(), '"'), value.end());
    value.erase(value.find_last_not_of(" \t") + 1);

    std::string lower = name;
    for(char& c : lower)
        c = (char)tolower((unsigned char)c);
    for(const auto& cmd : g_commands)
    {
        if(lower != cmd.name)
            continue;
        if(cmd.type == CMD_SERVER)
        {
            if(!m_callback.sendcmd(original == "" ? lower : lower + " " + original))
                Print("Start a game first");
        }
        else if(cmd.type == CMD_CONNECTION)
            Print(m_callback.connection(lower, value));
        else if(lower == "quit")
            m_callback.quit();
        else if(lower == "clear")
        {
            m_lines.clear();
            m_scroll = 0;
        }
        else
        {
            for(const auto& iter : g_commands)
                Print(std::string(iter.name) + ": " + iter.help);
            Print("<setting>: show a setting of game.cfg, <setting> <value>: change it until the game ends");
            Print("Tab: complete the word, up and down: last commands, page up and down: scroll");
        }
        return;
    }

    const cvar_t* cvar = CLynx::cfg.GetVar(name, "", false);
    if(!cvar)
    {
        Print("Unknown command: " + name);
        return;
    }
    if(name.compare(0, 3, "sv_") == 0 && m_callback.isremote()) // the server has its own ones
    {
        if(!m_callback.sendcmd("set " + name + (value == "" ? "" : " " + value)))
            Print("Start a game first");
        return;
    }
    if(value != "")
        CLynx::cfg.AddLine(name + " \"" + value + "\"");
    Print(name + " is \"" + cvar->string + "\"");
}

void CConsole::Toggle()
{
    m_open = !m_open;
    m_chat = false;
    m_input.clear();
    m_scroll = 0;
    m_historypos = m_history.size();
}

void CConsole::OpenChat()
{
    if(!m_open)
        Toggle();
    m_input = "say ";
    m_chat = true;
}

void CConsole::TextInput(const char* text)
{
    // The key for the console is a dead key on many keyboards: ^ and i is one
    // character. Take the letter.
    static const char* accents[][2] = { { "\xc3\xa2", "a" }, { "\xc3\xaa", "e" }, { "\xc3\xae", "i" },
                                        { "\xc3\xb4", "o" }, { "\xc3\xbb", "u" } };
    std::string input(text);
    for(const auto& accent : accents)
        for(size_t pos; (pos = input.find(accent[0])) != std::string::npos;)
            input.replace(pos, 2, accent[1]);
    for(const char c : input)
        if((unsigned char)c >= 32 && c != 127 && c != '^' && c != '`' && m_input.size() < CONSOLE_MAX_INPUT)
            m_input += c;
    if(m_input.size() == CONSOLE_MAX_INPUT) // half of a character at the end?
    {
        size_t start = m_input.size() - 1;
        while(start > 0 && ((unsigned char)m_input[start] & 0xc0) == 0x80)
            start--;
        const unsigned char first = (unsigned char)m_input[start];
        const size_t length = first < 0x80 ? 1 : first < 0xe0 ? 2 : first < 0xf0 ? 3 : 4;
        if(start + length > m_input.size())
            m_input.resize(start);
    }
}

void CConsole::KeyEnter()
{
    const std::string line = m_input;
    m_input.clear();
    const bool chat = m_chat;
    if(chat)
        Toggle();
    m_scroll = 0;
    if(line.find_first_not_of(' ') == std::string::npos)
        return;
    if(m_history.empty() || m_history.back() != line)
        m_history.push_back(line);
    m_historypos = m_history.size();
    if(!chat)
        Print("> " + line);
    if(line != "say ")
        Execute(line);
}

void CConsole::KeyBackspace()
{
    while(!m_input.empty() && ((unsigned char)m_input.back() & 0xc0) == 0x80) // UTF-8: more than one byte
        m_input.pop_back();
    if(!m_input.empty())
        m_input.pop_back();
}

void CConsole::KeyTab()
{
    if(m_input.empty() || m_input.find(' ') != std::string::npos)
        return;
    std::vector<std::string> found = CLynx::cfg.FindVars(m_input);
    for(const auto& cmd : g_commands)
        if(std::string(cmd.name).compare(0, m_input.size(), m_input) == 0)
            found.push_back(cmd.name);
    if(found.empty())
        return;

    std::string common = found[0], list;
    for(const std::string& name : found)
    {
        size_t i = 0;
        while(i < common.size() && i < name.size() && common[i] == name[i])
            i++;
        common.resize(i);
        list += name + "  ";
    }
    if(found.size() == 1)
        common += " ";
    else if(common == m_input)
        Print(list);
    m_input = common;
}

void CConsole::KeyHistory(const int step)
{
    const int pos = (int)m_historypos + step;
    if(pos < 0 || pos > (int)m_history.size())
        return;
    m_historypos = pos;
    m_input = m_historypos < m_history.size() ? m_history[m_historypos] : "";
}

void CConsole::KeyScroll(const int lines)
{
    m_scroll = std::max(0, std::min(m_scroll + lines, (int)m_lines.size() - 1));
}

void CConsole::Update(const float dt)
{
    m_time += dt;
    for(line_t& line : m_lines)
        line.age += dt;
    m_height += std::max(-6.0f*dt, std::min(6.0f*dt, (m_open ? 1.0f : 0.0f) - m_height));
}

void CConsole::Render(const CFont& font, const int width, const int height) const
{
    const float size = std::max(16.0f, floorf(height/32.0f));
    const float left = 0.6f*size;

    matrix_t projection;
    projection.Ortho(0.0f, (float)width, (float)height, 0.0f, 0.0f, 1.0f);
    CDraw::SetMatrix(projection);
    glDisable(GL_DEPTH_TEST);

    if(m_height <= 0.0f) // only the new lines
    {
        const int first = std::max(0, (int)m_lines.size() - 4);
        float y = left;
        for(int i=first;i<(int)m_lines.size();i++)
        {
            const float alpha = std::min(1.0f, CONSOLE_NOTIFY_TIME - m_lines[i].age);
            if(alpha <= 0.0f)
                continue;
            font.DrawGL(left, y, size, m_lines[i].text, vec3_t(1.0f, 1.0f, 1.0f), alpha);
            y += 1.1f*size;
        }
        glEnable(GL_DEPTH_TEST);
        return;
    }

    const float bottom = floorf(0.5f*height*m_height);
    const auto panel = [&](const float top, const float h, const vec3_t& color, const float alpha) {
        const draw_vertex_t quad[4] = {
            { vec3_t(0.0f,         top + h, 0.0f), 0.0f, 0.0f, {color.x, color.y, color.z, alpha} },
            { vec3_t((float)width, top + h, 0.0f), 0.0f, 0.0f, {color.x, color.y, color.z, alpha} },
            { vec3_t((float)width, top,     0.0f), 0.0f, 0.0f, {color.x, color.y, color.z, alpha} },
            { vec3_t(0.0f,         top,     0.0f), 0.0f, 0.0f, {color.x, color.y, color.z, alpha} } };
        CDraw::AddQuad(quad);
        CDraw::Flush(0);
    };
    panel(0.0f, bottom, vec3_t(0.03f, 0.03f, 0.04f), 0.88f);
    panel(bottom, 2.0f, vec3_t(0.75f, 0.2f, 0.1f), 1.0f);

    float y = bottom - 1.4f*size;
    const std::string cursor = fmodf(m_time, 1.0f) < 0.6f ? "_" : "";
    font.DrawGL(left, y, size, "> " + m_input + cursor);
    y -= 1.3f*size;
    for(int i=(int)m_lines.size()-1-m_scroll;i>=0 && y>-size;i--)
    {
        font.DrawGL(left, y, size, m_lines[i].text, vec3_t(0.8f, 0.8f, 0.8f));
        y -= 1.1f*size;
    }
    glEnable(GL_DEPTH_TEST);
}
