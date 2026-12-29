#include "Think.h"

CThink::~CThink()
{
    RemoveAll();
}

void CThink::AddFunc(CThinkFunc* func)
{
    m_think.push_back(func);
}

void CThink::RemoveAll()
{
    std::list<CThinkFunc*>::iterator iter;
    for(iter = m_think.begin(); iter != m_think.end(); iter++)
        delete (*iter);
    m_think.clear();
}

void CThink::DoThink(uint32_t leveltime)
{
    CThinkFunc* func;
    std::list<CThinkFunc*>::iterator iter;
    for(iter = m_think.begin(); iter != m_think.end();)
    {
        func = (*iter);
        if(func->GetThinktime() <= leveltime)
        {
            if(func->DoThink(leveltime))
            {
                iter = m_think.erase(iter);
                delete func;
                func = NULL;
            }
            else
            {
                iter++;
                assert(func->GetThinktime() >= leveltime); // next thinktime should not be in the past
            }
        }
        else
        {
            iter++;
        }
    }
}
