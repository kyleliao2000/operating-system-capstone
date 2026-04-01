#ifndef USER_TYPES_H
#define USER_TYPES_H

/*
 * 標準整數類型定義 - AArch64 (ARMv8) 架構
 * 
 * 這個標頭檔提供了與標準 C 庫 stdint.h 相容的類型定義
 * 適用於 AArch64 架構的裸機開發環境
 */

// 8-bit 整數類型
typedef unsigned char      uint8_t;
typedef signed char        int8_t;

// 16-bit 整數類型
typedef unsigned short     uint16_t;
typedef signed short       int16_t;

// 32-bit 整數類型
typedef unsigned int       uint32_t;
typedef signed int         int32_t;

// 64-bit 整數類型 (AArch64: long 是 64-bit)
typedef unsigned long      uint64_t;
typedef signed long        int64_t;

// 指標大小的整數類型 (AArch64: 64-bit)
typedef unsigned long      uintptr_t;
typedef signed long        intptr_t;

// 最大寬度整數類型
typedef uint64_t           uintmax_t;
typedef int64_t            intmax_t;

// 大小類型 (用於 sizeof, malloc 等)
typedef unsigned long      size_t;
typedef signed long        ssize_t;

// 布林類型
typedef unsigned char      bool;
#define true  1
#define false 0

// NULL 指標定義
#ifndef NULL
#define NULL ((void*)0)
#endif

#endif
