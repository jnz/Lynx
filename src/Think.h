#pragma once

#include "Obj.h"

#define THINK_INTERVAL           50  ///< ms

/**
 * An action of an object at some point in the future, see CThink.
 *
 * The idea of the think functions (thinkfunc) is that an
 * object will execute a piece of code at some point in the future.
 * To do this, you create a subclass of the CThinkFunc with
 * your own DoThink function (this is a virtual function) and use the
 * m_think object of the object to register your new think function.
 *
 * Example in GameObjZombie.cpp:
 *
 *  m_think.AddFunc(new CThinkFuncRespawnZombie(
 *                  GetWorld()->GetLeveltime() + 9000,
 *                  GetWorld(),
 *                  this));
 *  The custom think function object "CThinkFuncRespawnZombie" is added
 *  to the list of think functions and will be executed in 9000 ms.
 */
class CThinkFunc
{
public:
    /// @param time   leveltime when DoThink is called, in ms
    /// @param world  the world of the object
    /// @param obj    the object that thinks
    CThinkFunc(uint32_t time, CWorld* world, CObj* obj)
    {
        thinktime = time;
        m_world = world;
        m_obj = obj;
    }
    virtual ~CThinkFunc() {}
    /// Leveltime of the next call in ms
    uint32_t GetThinktime() { return thinktime; }
    /// DoThink uses this to be called again, if it returns false
    void SetThinktime(uint32_t newtime) { thinktime = newtime; }
    /// The action. true: it is done and gets deleted.
    /// false: call it again, the next time has to be set with SetThinktime
    virtual bool DoThink(uint32_t leveltime) = 0;

protected:
    /// World of the object
    CWorld* GetWorld() { return m_world; }
    /// The object that thinks
    CObj* GetObj() { return m_obj; }
private:
    uint32_t thinktime;
    CWorld* m_world;
    CObj* m_obj;
};

/// All pending actions of an object, see CThinkFunc
class CThink
{
public:
    CThink() {}
    ~CThink();
    void AddFunc(CThinkFunc* func); ///< add a new one, it is deleted by CThink
    void RemoveAll(); ///< delete all of them
    void DoThink(uint32_t leveltime); ///< run the ones whose time has come
private:
    std::list<CThinkFunc*> m_think;

    // Rule of three
    CThink(const CThink&);
    CThink& operator=(const CThink&);
};

