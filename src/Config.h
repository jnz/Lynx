#pragma once
#include <string>
#include <map>
#include <vector>

/// One setting. It is safe to keep a pointer to it, see CConfig::GetVar
struct cvar_t
{
    std::string name; ///< e.g. "width"
    std::string string; ///< the value as text
    float       value; ///< the same as a number, 0 if it is not a number
};

/**
 *   The Lynx config system.
*   Steps: Load a file with AddFile:
 *
 *   <code>
 *     CConfig cfg;
 *     cfg.AddFile("game.cfg");
 *   </code>
 *
 *   Example: static check for screen width, default value is 1024:
 *
 *   <code>
 *     int screen_width;
 *     const int screen_width_default = 1024;
 *     const bool createnew = true;
 *     screen_width = cfg.GetVarAsInt("width", screen_width_default, createnew);
 *   </code>
 *
 *   The parameter createnew tells the config system to create a cvar_t for
 *   if it is not already in the system. The new cvar_t is then set to the
 *   supplied default value (here 1024).
 *
 *   Example cfg file:
 *
 *   <code>
 *     width     1024
 *     height    768
 *     level     "crossing/crossing.lbsp"
 *   </code>
 *
 */

class CConfig
{
public:
    CConfig(void);
    virtual ~CConfig(void);

    // Cleanup
    void          Unload(); ///< be careful when calling this, make sure no one is using the cvar_ts anymore

    bool          AddFile(const std::string& file); ///< add every line from the file to the config system. e.g. "game.cfg". '#' starts a comment. false: file not found
    bool          AddLine(const std::string& line); ///< add a single line to the config system. e.g. "width 1024". false: this is not a setting


    /// Access variables directly: the pointer stays valid until Unload, and it
    /// always has the current value.
    /// createnew: create a cvar_t, if there is no cvar_t with the variable name.
    /// this is normally what you want. Otherwise the result is NULL.
    cvar_t*       GetVar(const std::string& name,
                         const std::string default_value,
                         bool createnew=true);
    /// The same with a number as default value
    cvar_t*       GetVarFloat(const std::string& name,
                              const float default_value,
                              bool createnew=true);
    /// One time, static access. The value is rounded, but only correct for numbers >= 0
    int           GetVarAsInt(const std::string& name,
                              const int default_value,
                              bool createnew=true);
    /// One time, static access to the text
    std::string   GetVarAsStr(const std::string& name,
                              const std::string& default_value,
                              bool createnew=true);

    std::vector<std::string> FindVars(const std::string& prefix) const; ///< names of the variables that start with prefix, sorted

private:
    /// Create or change a variable
    cvar_t*       AddVarFloat(const std::string& name, const float value);
    /// Create or change a variable
    cvar_t*       AddVar(const std::string& name, const std::string& value);

    std::map<std::string, cvar_t*> m_var;

    // Rule of three
    CConfig(const CConfig&);
    CConfig& operator=(const CConfig&);
};

