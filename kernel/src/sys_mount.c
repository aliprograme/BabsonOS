#include "sys_mount.h"
#include "vfs.h"
#include "block.h"
#include "ext2.h"
#include "fat32.h"
#include "stdio.h"
#include "util.h"

int sys_mount_handler(char *source, char *target, char *fstype)
{
    printf("mount: source=%s target=%s fs=%s\n", source, target, fstype);

    // 1. Locate the block device backing node in VFS (e.g., "/dev/hda")
    fs_node_t *devnode = vfs_lookup(source);
    if (!devnode)
    {
        printf("mount: source device '%s' not found\n", source);
        return -1;
    }

    // 2. Extract raw block storage structure reference
    block_device_t *dev = (block_device_t *)devnode->ptr;
    if (!dev)
    {
        printf("mount: node '%s' is not a valid block device\n", source);
        return -1;
    }

    // 3. Mount specific filesystems based on fstype token identifier
    if (strcmp(fstype, "ext2") == 0)
    {
        // Call out driver initialization pass
        fs_node_t *ext2_root = ext2_mount(dev);
        if (!ext2_root)
        {
            printf("mount: ext2 partition parsing failed\n");
            return -1;
        }

        // 4. Delegate to the new dynamic VFS mount subsystem mapping route
        int status = vfs_mount_to(target, ext2_root);
        if (status < 0)
        {
            printf("mount: dynamic graft execution failed targeting '%s'\n", target);
            return -1;
        }

        printf("mount: ext2 successfully mounted at %s\n", target);
        return 0;
    }
    else if (strcmp(fstype, "fat32") == 0)
    {
        fs_node_t *fat32_root = fat32_mount(dev);
        if (!fat32_root)
        {
            printf("mount: fat32 partition parsing failed\n");
            return -1;
        }

        int status = vfs_mount_to(target, fat32_root);
        if (status < 0)
        {
            printf("mount: dynamic graft execution failed targeting '%s'\n", target);
            return -1;
        }

        printf("mount: fat32 successfully mounted at %s\n", target);
        return 0;
    }

    printf("mount: unknown filesystem specification '%s'\n", fstype);
    return -1;
}