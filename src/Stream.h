#pragma once

#include "lynx.h"
#include "math/vec3.h"
#include "math/quaternion.h"

/// Byte buffer to read and write network messages.
///
/// The read and the write position are independent. Too much data is no crash: the
/// overflow flag is set, so one test at the end is enough (GetReadOverflow,
/// GetWriteOverflow). A copy uses the same buffer (reference counter), but it has its
/// own positions.
class CStream
{
public:
    /// Starts with an empty buffer. Use SetSize() or SetBuffer() to init.
    CStream();
    ~CStream();
    CStream(const CStream& c); ///< shallow copy: the same bytes, own positions

    /// Allocate a new, empty buffer. The old one is released.
    /// Returns true, if successful.
    bool SetSize(unsigned int newsize);

    /// Copy that uses the same buffer, with the current positions
    CStream GetShallowCopy() const;

    /// Use a foreign buffer: len is its size, used is the number of valid bytes. We don't manage this buffer,
    /// so we just read/write, but we won't free the memory.
    /// Reference counting is disabled (-1).
    /// Returns true, if successful.
    bool SetBuffer(uint8_t* data, const unsigned int len, const unsigned int used);

    /// Free (if ref count is 0) the memory.
    void Release();

    uint8_t* GetBuffer(); ///< pointer to raw bytes
    unsigned int GetBufferSize() const; ///< total buffer size

    /// size in bytes the string would occupy in the stream,
    /// this is larger than the character count, as the stream
    /// needs to write the string length to the buffer.
    static unsigned int StringSize(const std::string& value);

    // WRITE FUNCTIONS
    void ResetWritePosition(); ///< Reset write pointer to start, reset overflow flag
    bool GetWriteOverflow() const; ///< returns true, if some write operation failed, because the buffer is full
    unsigned int GetSpaceLeft() const; ///< Bytes left to write
    unsigned int GetBytesWritten() const; ///< written bytes
    /// Skip bytes, they have to be written directly to the buffer
    void WriteAdvance(unsigned int bytes);
    /// 4 bytes
    void WriteDWORD(uint32_t value);
    /// 4 bytes
    void WriteInt32(int32_t value);
    /// 2 bytes
    void WriteInt16(int16_t value);
    /// 2 bytes
    void WriteWORD(uint16_t value);
    /// 1 byte
    void WriteBYTE(uint8_t value);
    void WriteChar(int8_t value); ///< note: char as in plain c, no unicode
    /// 1 to 5 bytes, small numbers need less space
    void WriteVarUInt(uint32_t value);
    void WriteVarInt(int32_t value); ///< small means close to zero
    /// 4 bytes
    void WriteFloat(float value);
    /// 12 bytes
    void WriteVec3(const vec3_t& value);
    /// 16 bytes
    void WriteQuat(const quaternion_t& value);
    /// 12 bytes, only for a quaternion with a length of 1: w is not sent
    void WriteQuatUnit(const quaternion_t& value);
    /// len bytes, the length itself is not written
    void WriteBytes(const uint8_t* values, unsigned int len);
    uint16_t WriteString(const std::string& value); ///< Max Str len: 0xffff. returns written bytes
    /// All written bytes of another stream
    void WriteStream(const CStream& stream);

// READ FUNCTIONS
    // The data normally comes from the network, so don't trust it. If there
    // are not enough bytes left, the value is set to zero and the read
    // overflow flag is set.
    void ResetReadPosition(); ///< Read from the beginning
    bool GetReadOverflow() const; ///< returns true, if some read operation failed, because there is no data left in the buffer
    unsigned int GetBytesToRead() const; ///< Bytes left in stream to read
    unsigned int GetBytesRead() const; ///< Bytes read
    void ReadAdvance(unsigned int bytes); ///< like "fseek(f, bytes, SEEK_CUR)"
    /// Counterpart of WriteDWORD. The same for the functions below
    void ReadDWORD(uint32_t* value);
    void ReadInt32(int32_t* value);
    void ReadInt16(int16_t* value);
    void ReadWORD(uint16_t* value);
    void ReadBYTE(uint8_t* value);
    void ReadChar(int8_t* value); ///< note: char as in plain c, no unicode
    void ReadVarUInt(uint32_t* value);
    void ReadVarInt(int32_t* value);
    void ReadFloat(float* value);
    void ReadVec3(vec3_t* value); ///< 3*4 Bytes
    void ReadQuat(quaternion_t* value); ///< read quaternion (16 bytes)
    void ReadQuatUnit(quaternion_t* value); ///< read unit length quaternion (12 bytes)
    void ReadBytes(uint8_t* values, unsigned int len);
    /// Counterpart of WriteString
    void ReadString(std::string* value);

protected:

    struct stream_buffer_t
    {
        stream_buffer_t()
        {
            buffer = NULL;
            ref = 1; // start with 1
        }

        uint8_t* buffer;
        int ref; ///< reference counting, -1 means a foreign buffer, that we
                 ///< don't manage
    };

    template<typename T> void WriteValue(const T& value);
    template<typename T> void ReadValue(T* value);

    stream_buffer_t* m_buf;
    unsigned int m_size;
    unsigned int m_position;
    unsigned int m_used;
    bool m_readoverflow; ///< if you try to read beyond the end of the buffer, this is set to true, until you reset the buffer
    bool m_writeoverflow; ///< the same for writing

private:
    CStream& operator=(const CStream&); ///< disable
};

