#include "dtb.h"
#include "uart.h" // 用於 debug 輸出

// Big Endian <-> Little Endian 轉換
uint32_t uint32_endian_swap(uint32_t val) {
    return ((val & 0x000000FF) << 24) |
           ((val & 0x0000FF00) << 8)  |
           ((val & 0x00FF0000) >> 8)  |
           ((val & 0xFF000000) >> 24);
}

// 輔助函式：計算對齊後的長度 (Alignment 4 bytes)
// 例如：len=3 -> return 4; len=4 -> return 4; len=5 -> return 8
static uint32_t align_up(uint32_t len, uint32_t align) {
    return (len + align - 1) & ~(align - 1);
}

void fdt_traverse(void *dtb_ptr, dtb_callback callback) {
    struct fdt_header *header = (struct fdt_header *)dtb_ptr;

    // 1. 驗證 Magic Number
    if (uint32_endian_swap(header->magic) != FDT_HEADER_MAGIC) {
        uart_puts("Invalid DTB Magic!\r\n");
        return;
    }

    // 2. 算出各個 Block 的絕對位址
    uint8_t *struct_ptr = (uint8_t *)dtb_ptr + uint32_endian_swap(header->off_dt_struct);
    uint8_t *strings_ptr = (uint8_t *)dtb_ptr + uint32_endian_swap(header->off_dt_strings);

    // 3. 開始 Parse Structure Block
    uint32_t token;
    uint8_t *curr_ptr = struct_ptr; // 當前讀取到的位置

    // 用來記錄當前節點名稱的指標
    char *current_node_name = "";

    while (1) {
        // 讀取 Token (記得轉 Endian)
        // 這裡用 (uint32_t *) 強制轉型讀取 4 bytes
        token = uint32_endian_swap(*(uint32_t *)curr_ptr);
        curr_ptr += 4; // 移動指標

        if (token == FDT_BEGIN_NODE) {
            // Token 後面緊接著是 Node Name (字串)
            current_node_name = (char *)curr_ptr;
            
            // 移動指標：跳過字串長度 (含 padding)
            int len = 0;
            while(curr_ptr[len] != '\0') len++; // 計算字串長度
            curr_ptr += align_up(len + 1, 4);   // +1 是為了含 '\0'

        } else if (token == FDT_END_NODE) {
            // 節點結束，沒事做
        } else if (token == FDT_PROP) {
            // --- 這是我們要找的資料！ ---
            // 格式：[len (4)] [name_offset (4)] [value (len)]
            
            uint32_t len = uint32_endian_swap(*(uint32_t *)curr_ptr);
            curr_ptr += 4;
            
            uint32_t name_off = uint32_endian_swap(*(uint32_t *)curr_ptr);
            curr_ptr += 4;
            
            // 取得屬性名稱 (去 Strings Block 找)
            char *prop_name = (char *)(strings_ptr + name_off);
            
            // 取得屬性值 (就在目前位置)
            void *prop_value = (void *)curr_ptr;
            
            // ** 呼叫 Callback！讓外部決定要不要這個資料 **
            callback(current_node_name, prop_name, len, prop_value);
            
            // 移動指標：跳過 Value 長度 (含 padding)
            curr_ptr += align_up(len, 4);

        } else if (token == FDT_NOP) {
            // 忽略
        } else if (token == FDT_END) {
            // 結束
            break;
        } else {
            uart_puts("Unknown Token!\r\n");
            break;
        }
    }
}