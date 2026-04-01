#include "cpio.h"
#include "uart.h"
#include "utils.h"  // compare_str_len

static void *ramfs_base = 0;

// 輔助函式：將 16 進位字串轉換為 uint64_t 整數
// 例如: "0000000A" -> 10
static uint64_t parse_hex_str(char *s, uint32_t max_len) {
    uint64_t r = 0;
    for (uint32_t i = 0; i < max_len; i++) {
        r *= 16;
        if (s[i] >= '0' && s[i] <= '9') {
            r += s[i] - '0';
        } else if (s[i] >= 'a' && s[i] <= 'f') {
            r += s[i] - 'a' + 10;
        } else if (s[i] >= 'A' && s[i] <= 'F') {
            r += s[i] - 'A' + 10;
        }
    }
    return r;
}

void cpio_init(void *addr) {
    ramfs_base = addr;
}

// 列出 CPIO 檔案中的所有檔名 (類似 ls)
void cpio_ls() {
    if (ramfs_base == 0) {
        uart_puts_async("Error: Initramfs not initialized.\r\n");
        return;
    }
    
    uint64_t current_ptr = (uint64_t)ramfs_base;
    struct cpio_newc_header *header;

    while (1) {
        header = (struct cpio_newc_header *)current_ptr;

        // 1. 檢查 Magic Number
        // 如果前 6 個字元不是 "070701"，代表不是合法的 CPIO 檔或已經讀壞了
        if (compare_str_len(header->c_magic, CPIO_MAGIC, 6) != 0) {
            uart_puts_async("Error: Invalid CPIO magic or end of file.\r\n");
            break;
        }

        // 2. 解析 Header 數值
        unsigned long namesize = parse_hex_str(header->c_namesize, 8);
        unsigned long filesize = parse_hex_str(header->c_filesize, 8);
        unsigned long mode     = parse_hex_str(header->c_mode, 8);

        // 3. 取得檔名 (Header 後面緊接著就是檔名)
        char *filename = (char *)(current_ptr + sizeof(struct cpio_newc_header));

        // 4. 檢查結束標記 "TRAILER!!!"
        if (compare_str(filename, "TRAILER!!!") == 0) {
            break;
        }

        // 5. 根據 mode 判斷是目錄還是檔案
        // 0170000 是檔案類型的遮罩，mode 本身還包含權限 bits
        if ((mode & 0170000) == C_IFDIR) {
            uart_puts_async("[DIR]  ");
        } else {
            uart_puts_async("[FILE] ");
        }
        uart_puts_async(filename);
        uart_puts_async("\r\n");

        // 6. 計算下一個 Header 的位置
        // 公式：Header + 檔名 + Padding + 檔案內容 + Padding
        
        // A. 跳過 Header
        uint64_t offset = sizeof(struct cpio_newc_header);
        
        // B. 跳過檔名 (含 Padding)
        offset += namesize;
        offset = align_up(offset, 4); // 這裡必須對齊 4 bytes

        // C. 跳過檔案內容 (含 Padding)
        offset += filesize;
        offset = align_up(offset, 4); // 這裡也必須對齊 4 bytes

        // 移動指標
        current_ptr += offset;
    }
}

// 顯示指定檔案的內容 (類似 cat)
void cpio_cat(char *target_filename) {
    if (ramfs_base == 0) {
        uart_puts_async("Error: Initramfs not initialized.\r\n");
        return;
    }

    uint64_t current_ptr = (uint64_t)ramfs_base;
    struct cpio_newc_header *header;
    int found = 0;

    while (1) {
        header = (struct cpio_newc_header *)current_ptr;

        // 1. 檢查 Magic
        if (compare_str_len(header->c_magic, CPIO_MAGIC, 6) != 0) break;

        // 2. 解析數值
        unsigned long namesize = parse_hex_str(header->c_namesize, 8);
        unsigned long filesize = parse_hex_str(header->c_filesize, 8);
        unsigned long mode     = parse_hex_str(header->c_mode, 8);

        // 3. 取得檔名與檔案內容指標
        char *filename = (char *)(current_ptr + sizeof(struct cpio_newc_header));
        
        // 計算檔案內容的起始位置
        // 內容位址 = 目前位址 + Header大小 + 檔名長度 (需 Padding 對齊)
        uint64_t content_offset = sizeof(struct cpio_newc_header) + namesize;
        content_offset = align_up(content_offset, 4);
        char *file_content = (char *)(current_ptr + content_offset);

        // 4. 檢查結束標記
        if (compare_str(filename, "TRAILER!!!") == 0) break;

        // 5. 比對檔名 (是否為使用者想找的檔案)
        if (compare_str(filename, target_filename) == 0) {
            // 檢查是否為目錄，目錄不能 cat
            if ((mode & 0170000) == C_IFDIR) {
                uart_puts_async("Error: Is a directory.\r\n");
            } else {
                // 印出檔案內容
                // 注意：這裡不能用 uart_puts，因為檔案內容中間可能包含 \0 (雖然文字檔通常不會)
                // 或是結尾沒有 \0。最保險是用迴圈印出 filesize 個字元。
                for (uint64_t i = 0; i < filesize; i++) {
                    if (file_content[i] == '\n') uart_putc_async('\r'); // 處理換行
                    uart_putc_async(file_content[i]);
                }
                uart_puts_async("\r\n");
            }
            found = 1;
            break;
        }

        // 6. 移動到下一個 Header
        uint64_t next_header_offset = content_offset + filesize;
        next_header_offset = align_up(next_header_offset, 4);
        current_ptr += next_header_offset;
    }

    if (!found) {
        uart_puts_async("Error: File not found.\r\n");
    }
}

// 回傳檔案內容的記憶體起始位址，如果找不到則回傳 NULL
void *cpio_get_file(char *target_filename, uint64_t *filesize_out) {
    if (ramfs_base == 0) return 0; // 尚未初始化

    uint64_t current_ptr = (uint64_t)ramfs_base;
    struct cpio_newc_header *header;

    while (1) {
        header = (struct cpio_newc_header *)current_ptr;

        if (compare_str_len(header->c_magic, CPIO_MAGIC, 6) != 0) return 0;

        unsigned long namesize = parse_hex_str(header->c_namesize, 8);
        unsigned long filesize = parse_hex_str(header->c_filesize, 8);
        
        char *filename = (char *)(current_ptr + sizeof(struct cpio_newc_header));
        
        // 內容的起始位置
        uint64_t content_offset = sizeof(struct cpio_newc_header) + namesize;
        content_offset = align_up(content_offset, 4);
        char *file_content = (char *)(current_ptr + content_offset);

        if (compare_str(filename, "TRAILER!!!") == 0) return 0; // 找遍了沒找到

        if (compare_str(filename, target_filename) == 0) {
            // 找到了！
            if (filesize_out) *filesize_out = filesize;
            return (void *)file_content;
        }

        // 移動到下一個
        uint64_t next_header_offset = content_offset + filesize;
        next_header_offset = align_up(next_header_offset, 4);
        current_ptr += next_header_offset;
    }
}