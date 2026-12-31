#pragma once

#include <assert.h>
#include <vector>

/// Receives the events of type TObservation, see CSubject
template<typename TObservation>
class CObserver
{
public:
    /// Something has happened
    virtual void Notify(TObservation){}
};

/// Observer pattern: tells everybody who is interested about an event.
/// CServer uses this to inform the game logic about new players.
template<typename TObservation>
class CSubject
{
public:
    /// The observer has to stay alive until it is removed. No ownership is taken
    void AddObserver(CObserver<TObservation>* observer)
    {
        assert(observer);
        m_list.push_back(observer);
    }
    /// Nothing happens, if it was not added before
    void RemoveObserver(CObserver<TObservation>* observer)
    {
        typename std::vector<CObserver<TObservation>*>::iterator it;

        for(it=m_list.begin();it!=m_list.end();it++)
        {
            if(*it==observer)
            {
                m_list.erase(it);
                break;
            }
        }
    }
    /// Nobody gets events any more
    void RemoveAllObserver()
    {
        m_list.clear();
    }

    /// Send the event to all observers, in the order they were added
    void NotifyAll(TObservation observation)
    {
        typename std::vector<CObserver<TObservation>*>::iterator iter;
        for(iter=m_list.begin();iter!=m_list.end();iter++)
            (*iter)->Notify(observation);
    }

protected:
    std::vector<CObserver<TObservation>*> m_list;
};
