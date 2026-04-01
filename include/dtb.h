#ifndef DTB_H
#define DTB_H

#include "types.h"

// DTB Magic Number (用來驗證這是不是 DTB 檔)
#define FDT_HEADER_MAGIC 0xd00dfeed

// DTB 結構區塊的 Token (標記)
#define FDT_BEGIN_NODE  0x00000001
#define FDT_END_NODE    0x00000002
#define FDT_PROP        0x00000003
#define FDT_NOP         0x00000004
#define FDT_END         0x00000009

// DTB Header 結構
struct fdt_header {
    uint32_t magic;             // 必須是 0xd00dfeed
    uint32_t totalsize;         // 整個 DTB 的大小
    uint32_t off_dt_struct;     // Structure Block 的偏移量
    uint32_t off_dt_strings;    // Strings Block 的偏移量
    uint32_t off_mem_rsvmap;    // Memory Reservation Block 的偏移量
    uint32_t version;           // 版本號
    uint32_t last_comp_version; // 向下相容版本
    uint32_t boot_cpuid_phys;   // Boot CPU ID
    uint32_t size_dt_strings;   // Strings Block 大小
    uint32_t size_dt_struct;    // Structure Block 大小
};

// 定義 callback 函式指標型別
// 參數：屬性名稱, 屬性值, 屬性長度
typedef void (*dtb_callback)(char *node_name, char *prop_name, int prop_len, void *prop_value);

void fdt_traverse(void *dtb_ptr, dtb_callback callback);
uint32_t uint32_endian_swap(uint32_t val);

#endif