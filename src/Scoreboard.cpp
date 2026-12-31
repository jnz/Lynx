#include <algorithm>
#include "ClientInfo.h"
#include "Scoreboard.h"
#include "Stream.h"

void CScoreboard::Sort()
{
    std::stable_sort(m_entries.begin(), m_entries.end(), [](const entry_t& a, const entry_t& b) {
        return a.score != b.score ? a.score > b.score : a.deaths < b.deaths;
    });
}

void CScoreboard::Write(CStream* stream) const
{
    const size_t count = std::min(m_entries.size(), (size_t)SCOREBOARD_MAX_PLAYERS);
    stream->WriteBYTE((uint8_t)count);
    for(size_t i=0;i<count;i++)
    {
        const entry_t& entry = m_entries[i];
        stream->WriteDWORD(entry.objid);
        stream->WriteString(entry.name);
        stream->WriteInt16(entry.score);
        stream->WriteWORD(entry.deaths);
        stream->WriteWORD(entry.zombies);
        stream->WriteWORD(entry.players);
        stream->WriteWORD(entry.headshots);
        stream->WriteWORD(entry.multikill);
        stream->WriteChar(entry.health);
        stream->WriteBYTE(entry.downtime);
        stream->WriteBYTE(entry.items);
        stream->WriteWORD(entry.ping);
    }
}

bool CScoreboard::Read(CStream* stream)
{
    std::vector<entry_t> entries;
    uint8_t count;
    stream->ReadBYTE(&count);
    if(stream->GetReadOverflow() || count > SCOREBOARD_MAX_PLAYERS)
        return false;
    for(int i=0;i<count;i++)
    {
        entry_t entry;
        stream->ReadDWORD(&entry.objid);
        stream->ReadString(&entry.name);
        stream->ReadInt16(&entry.score);
        stream->ReadWORD(&entry.deaths);
        stream->ReadWORD(&entry.zombies);
        stream->ReadWORD(&entry.players);
        stream->ReadWORD(&entry.headshots);
        stream->ReadWORD(&entry.multikill);
        stream->ReadChar(&entry.health);
        stream->ReadBYTE(&entry.downtime);
        stream->ReadBYTE(&entry.items);
        stream->ReadWORD(&entry.ping);
        if(stream->GetReadOverflow() || entry.name.size() > MAX_CLIENT_NAME_LEN)
            return false;
        entries.push_back(entry);
    }
    m_entries.swap(entries);
    return true;
}
