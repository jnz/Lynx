#include <stdio.h>
#include <string.h>
#include "Stream.h"

CStream::CStream(void)
{
    m_buf = NULL; // prepare for release call
    Release(); // let release do the init
}

void CStream::Release()
{
    if(m_buf)
    {
        m_buf->ref--; // decrease ref. count
        if(m_buf->ref == 0) // we are the last one using this buffer
        {
            assert(m_buf->buffer);
            if(m_buf->buffer)
            {
                delete[] m_buf->buffer;
            }
            delete m_buf;
        }
        else if(m_buf->ref < 0) // we are using a foreign buffer
        {
            // we don't free the memory
            // but we have to free the m_buf struct.
            // If we have a foreign buffer, it is save
            // to delete this. No one else is using m_buf.
            delete m_buf;
        }
        m_buf = NULL;
    }
    m_size = 0;
    m_position = 0;
    m_used = 0;
    m_writeoverflow = false;
    m_readoverflow = false;
}

// copy constructor
CStream::CStream(const CStream& c)
{
    m_buf = NULL;
    Release(); // use Release to init

    if(c.m_buf)
    {
        if(c.m_buf->ref > 0)
        {
            // copy all the variable
            m_size = c.m_size;
            m_position = c.m_position;
            m_used = c.m_used;
            m_readoverflow = c.m_readoverflow;
            m_writeoverflow = c.m_writeoverflow;

            m_buf = c.m_buf;
            // update the ref counter
            m_buf->ref++;
        }
        else
        {
            // foreign data
            SetBuffer(c.m_buf->buffer, c.m_size, c.m_used);
        }
    }
}

CStream CStream::GetShallowCopy() const
{
    CStream c(*this);
    return c;
}

CStream::~CStream(void)
{
    Release();
}

bool CStream::SetSize(unsigned int size)
{
    Release();

    stream_buffer_t* newbuf;

    newbuf = new stream_buffer_t(); // use default constructor
    assert(newbuf);
    if(!newbuf)
        return false;

    newbuf->buffer = new uint8_t[size + 8]; // 8 bytes for a better sleep
    assert(newbuf->buffer);
    if(!newbuf->buffer)
    {
        delete newbuf;
        return false;
    }
    m_buf = newbuf;
    m_size = size;

    return true;
}

// CStream will not free the buffer!
bool CStream::SetBuffer(uint8_t* data, const unsigned int len, const unsigned int used)
{
    Release();

    stream_buffer_t* newbuf;

    newbuf = new stream_buffer_t(); // use default constructor
    assert(newbuf);
    if(!newbuf)
        return false;

    m_buf = newbuf;
    m_buf->buffer = data;
    m_buf->ref = -1; // no ref count for foreign data
    m_size = len;
    m_used = used;

    return true;
}

uint8_t* CStream::GetBuffer()
{
    assert(m_buf); // you probably want this
    if(m_buf)
        return m_buf->buffer;
    else
        return NULL;
}

unsigned int CStream::GetBufferSize() const
{
    return m_size;
}

bool CStream::GetWriteOverflow() const
{
    return m_writeoverflow;
}

void CStream::ResetWritePosition()
{
    m_used = 0;
    m_writeoverflow = false;
}

bool CStream::GetReadOverflow() const
{
    return m_readoverflow;
}

unsigned int CStream::GetSpaceLeft() const
{
    assert(m_size >= m_used);
    return m_size - m_used;
}

unsigned int CStream::GetBytesWritten() const
{
    return m_used;
}

void CStream::ResetReadPosition()
{
    m_position = 0;
}

unsigned int CStream::GetBytesToRead() const
{
    return m_used - m_position;
}

unsigned int CStream::GetBytesRead() const
{
    return m_position;
}

void CStream::WriteAdvance(unsigned int bytes)
{
    if(bytes > GetSpaceLeft())
    {
        assert(0);
        m_writeoverflow = true;
        return;
    }
    m_used += bytes;
}

template<typename T> void CStream::WriteValue(const T& value)
{
    WriteBytes((const uint8_t*)&value, sizeof(T));
}

template<typename T> void CStream::ReadValue(T* value)
{
    ReadBytes((uint8_t*)value, sizeof(T));
}

void CStream::WriteDWORD(uint32_t value) { WriteValue(value); }
void CStream::WriteInt32(int32_t value)  { WriteValue(value); }
void CStream::WriteInt16(int16_t value)  { WriteValue(value); }
void CStream::WriteWORD(uint16_t value)  { WriteValue(value); }
void CStream::WriteBYTE(uint8_t value)   { WriteValue(value); }
void CStream::WriteChar(int8_t value)    { WriteValue(value); }
void CStream::WriteFloat(float value)    { WriteValue(value); }

void CStream::WriteVarUInt(uint32_t value)
{
    while(value >= 0x80)
    {
        WriteBYTE((uint8_t)(value | 0x80)); // there is more to come
        value >>= 7;
    }
    WriteBYTE((uint8_t)value);
}

void CStream::WriteVarInt(int32_t value)
{
    // 0, -1, 1, -2, 2, ... becomes 0, 1, 2, 3, 4, ...
    WriteVarUInt(((uint32_t)value << 1) ^ (value < 0 ? 0xffffffffu : 0u));
}

void CStream::ReadVarUInt(uint32_t* value)
{
    *value = 0;
    for(int shift=0;shift<35;shift+=7)
    {
        uint8_t byte;
        ReadBYTE(&byte);
        *value |= (uint32_t)(byte & 0x7f) << shift;
        if(!(byte & 0x80))
            return;
    }
    *value = 0;
    m_readoverflow = true; // too long
}

void CStream::ReadVarInt(int32_t* value)
{
    uint32_t v;
    ReadVarUInt(&v);
    *value = (int32_t)((v >> 1) ^ ((v & 1) ? 0xffffffffu : 0u));
}

void CStream::WriteVec3(const vec3_t& value)
{
    WriteFloat(value.x);
    WriteFloat(value.y);
    WriteFloat(value.z);
}

void CStream::WriteQuat(const quaternion_t& value)
{
    WriteFloat(value.x);
    WriteFloat(value.y);
    WriteFloat(value.z);
    WriteFloat(value.w);
}

void CStream::WriteQuatUnit(const quaternion_t& value)
{
    // ReadQuatUnit computes a w <= 0, and q and -q are the same rotation
    const quaternion_t n = value.Normalized();
    const quaternion_t q = n.w > 0.0f ? quaternion_t(-n.x, -n.y, -n.z, -n.w) : n;
    WriteFloat(q.x);
    WriteFloat(q.y);
    WriteFloat(q.z);
}

void CStream::WriteBytes(const uint8_t* values, unsigned int len)
{
    if(len > GetSpaceLeft())
    {
        assert(0);
        m_writeoverflow = true;
        return;
    }
    memcpy(m_buf->buffer+m_used, values, len);
    m_used += len;
}

uint16_t CStream::WriteString(const std::string& value)
{
    if(value.size() >= USHRT_MAX)
    {
        assert(0);
        return 0;
    }
    uint16_t len = (uint16_t)value.size();
    WriteWORD(len);
    WriteBytes((uint8_t*)value.c_str(), len);
    return sizeof(uint16_t) + len;
}

void CStream::WriteStream(const CStream& stream)
{
    if(stream.GetBytesWritten() > 0)
        WriteBytes(stream.m_buf->buffer, stream.GetBytesWritten());
}

unsigned int CStream::StringSize(const std::string& value)
{
    if(value.length() >= USHRT_MAX)
    {
        assert(0);
        return 0;
    }
    return (unsigned int)(sizeof(uint16_t) + value.size());
}

void CStream::ReadAdvance(unsigned int bytes)
{
    if(bytes > GetBytesToRead())
    {
        m_readoverflow = true;
        return;
    }
    m_position += bytes;
}

void CStream::ReadDWORD(uint32_t* value) { ReadValue(value); }
void CStream::ReadInt32(int32_t* value)  { ReadValue(value); }
void CStream::ReadInt16(int16_t* value)  { ReadValue(value); }
void CStream::ReadWORD(uint16_t* value)  { ReadValue(value); }
void CStream::ReadBYTE(uint8_t* value)   { ReadValue(value); }
void CStream::ReadChar(int8_t* value)    { ReadValue(value); }
void CStream::ReadFloat(float* value)    { ReadValue(value); }

void CStream::ReadVec3(vec3_t* value)
{
    ReadFloat(&value->x);
    ReadFloat(&value->y);
    ReadFloat(&value->z);
}

void CStream::ReadQuat(quaternion_t* value)
{
    ReadFloat(&value->x);
    ReadFloat(&value->y);
    ReadFloat(&value->z);
    ReadFloat(&value->w);
}

void CStream::ReadQuatUnit(quaternion_t* value)
{
    ReadFloat(&value->x);
    ReadFloat(&value->y);
    ReadFloat(&value->z);
    value->ComputeW();
}

void CStream::ReadBytes(uint8_t* values, unsigned int len)
{
    if(len > GetBytesToRead())
    {
        m_readoverflow = true;
        memset(values, 0, len);
        return;
    }
    memcpy(values, m_buf->buffer+m_position, len);
    m_position += len;
}

void CStream::ReadString(std::string* value)
{
    uint16_t len;
    ReadWORD(&len);
    if(len > GetBytesToRead())
    {
        m_readoverflow = true;
        value->clear();
        return;
    }
    value->assign((const char*)(m_buf->buffer+m_position), len);
    m_position += len;
}
