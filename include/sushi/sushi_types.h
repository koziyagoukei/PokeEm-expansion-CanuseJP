#ifndef GUARD_SUSHI_TYPES_H
#define GUARD_SUSHI_TYPES_H

// 鮨屋ミニゲームの基本型。
// ロジック部はGBA固有APIに依存させないため、PC上の試験では SUSHI_HOST_TEST を定義して
// 標準Cの型で同じソースをビルドする。

#ifdef SUSHI_HOST_TEST
#include <stdint.h>
#include <stddef.h>
typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef int8_t   s8;
typedef int16_t  s16;
typedef int32_t  s32;
typedef u8       bool8;
typedef u32      bool32;
#ifndef TRUE
#define TRUE 1
#define FALSE 0
#endif
#ifndef ARRAY_COUNT
#define ARRAY_COUNT(a) (sizeof(a) / sizeof((a)[0]))
#endif
#else
#include "global.h"
#endif

#endif // GUARD_SUSHI_TYPES_H
