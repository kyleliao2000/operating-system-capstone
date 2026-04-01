#ifndef MAILBOX_H
#define MAILBOX_H

#include "types.h"

// 1. 定義 mailbox 會用到常數
#define GET_BOARD_REVISION  0x00010002  // [Tag ID] 這是「查詢硬體版本」的代號
#define REQUEST_CODE        0x00000000  // [Message Header] 這是我們發出請求時填入的初始值
#define REQUEST_SUCCEED     0x80000000  // [Response Check] GPU 處理成功後，會把 REQUEST_CODE 改成這個值
#define REQUEST_FAILED      0x80000001  // [Response Check] GPU 處理失敗會填這個
#define TAG_REQUEST_CODE    0x00000000  // [Tag Value Buffer] 告訴 GPU 這欄位是空的，請你填資料進來
#define END_TAG             0x00000000  // [End Tag] 告訴 GPU 這是最後一個 Tag，後面沒了
#define GET_ARM_MEMORY      0x00010005  // [Tag ID] 這是「查詢 ARM 記憶體」的代號

// 2. 定義位址 (Lab 提供的 Base + Offset)
#define MMIO_BASE       0x3f000000
#define MAILBOX_BASE    (MMIO_BASE + 0xb880)

#define MAILBOX_READ    MAILBOX_BASE
#define MAILBOX_STATUS  (MAILBOX_BASE + 0x18)
#define MAILBOX_WRITE   (MAILBOX_BASE + 0x20)

#define MAILBOX_EMPTY   0x40000000
#define MAILBOX_FULL    0x80000000

int mailbox_call(uint8_t ch, volatile uint32_t *mailbox);

#endif