#pragma once
// windows.h for a feature's file. Every file here gets names for the console processor's instructions, and two of them
// are also functions in the headers of Windows.
#ifdef _WIN32
#undef __crc32b
#undef __crc32h
#undef __crc32w
#undef __crc32d
#undef __crc32cb
#undef __crc32ch
#undef __crc32cw
#undef __crc32cd
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif
