#ifndef USER_VFS_H
#define USER_VFS_H

#include "stdint.h"

struct dirent {
    char name[128];
    uint32_t ino;
};

#endif
