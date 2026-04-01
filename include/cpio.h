#ifndef CPIO_H
#define CPIO_H

#include "types.h"

// CPIO New ASCII Format 的 Magic Number "070701"
#define CPIO_MAGIC "070701"

// 檔案類型標記 (用於解析 c_mode)
#define C_IFDIR 0040000  // 目錄
#define C_IFREG 0100000  // 一般檔案

// CPIO New ASCII Header 結構 (總長度 110 bytes)
struct cpio_newc_header {
    char c_magic[6];      // Magic Number: "070701"
    char c_ino[8];        // Inode number
    char c_mode[8];       // File mode (類型與權限)
    char c_uid[8];        // User ID
    char c_gid[8];        // Group ID
    char c_nlink[8];      // Number of links
    char c_mtime[8];      // Modification time
    char c_filesize[8];   // File size (檔案大小, 16進位字串)
    char c_devmajor[8];   // Major device number
    char c_devminor[8];   // Minor device number
    char c_rdevmajor[8];  // Major device number for special files
    char c_rdevminor[8];  // Minor device number for special files
    char c_namesize[8];   // Name size (檔名長度, 含 \0)
    char c_check[8];      // Checksum
};

// 函式宣告
void cpio_init(void *addr);     // 初始化 initramfs 位址
void cpio_ls();                 // 列出所有檔案
void cpio_cat(char *filename);  // 印出指定檔案內容
void *cpio_get_file(char *target_filename, uint64_t *filesize_out); // 取得檔案內容位址

#endif