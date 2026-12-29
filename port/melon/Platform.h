// Lo que el wifi de melonDS pide a su programa. El juego entre consolas cercanas (MP_*) no se hace: nadie contesta.
#pragma once
#include <functional>
#include "types.h"
namespace melonDS::Platform {
enum LogLevel { Debug, Info, Warn, Error };
void Log(LogLevel level, const char* fmt, ...);
using SendPacketCallback = std::function<void(const void* data, int len)>;
struct FileHandle;
u64 FileLength(FileHandle*);
void FileRewind(FileHandle*);
u64 FileRead(void*, u64, u64, FileHandle*);
bool FileWrite(const void*, u64, u64, FileHandle*);
inline void MP_Begin(void*) {}
inline void MP_End(void*) {}
inline int MP_SendPacket(u8*, int len, u64, void*) { return len; }
inline int MP_SendCmd(u8*, int len, u64, void*) { return len; }
inline int MP_SendReply(u8*, int len, u64, u16, void*) { return len; }
inline int MP_SendAck(u8*, int len, u64, void*) { return len; }
inline int MP_RecvPacket(u8*, u64*, void*) { return 0; }
inline int MP_RecvHostPacket(u8*, u64*, void*) { return 0; }
inline u16 MP_RecvReplies(u8*, u64, u16, void*) { return 0; }
int Net_SendPacket(u8* data, int len, void*);
int Net_RecvPacket(u8* data, void*);
}
