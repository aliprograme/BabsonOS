#include "fat16.h"
#include "util.h"
#include "kmalloc.h"
#include "stdio.h"

// External driver wrapper from your ata.c
extern int ata_read_sectors(uint32_t lba, uint8_t sector_count, uint8_t *target_buffer);

// FAT16 BIOS Parameter Block (Sector 0) Structure
typedef struct {
    uint8_t  bootjmp[3];
    uint8_t  oem_name[8];
    uint16_t bytes_per_sector;
    uint8_t  sectors_per_cluster;
    uint16_t reserved_sector_count;
    uint8_t  num_fats;
    uint16_t root_entry_count;
    uint16_t total_sectors_16;
    uint8_t  media_type;
    uint16_t fat_size_16;
    uint16_t sectors_per_track;
    uint16_t num_heads;
    uint32_t hidden_sectors;
    uint32_t total_sectors_32;
    // Extended Boot Record fields
    uint8_t  drive_number;
    uint8_t  reserved_windows;
    uint8_t  boot_signature;
    uint32_t volume_id;
    uint8_t  volume_label[11];
    uint8_t  fs_type[8];
} __attribute__((packed)) fat16_bpb_t;

// 32-byte Directory Entry Structure
typedef struct {
    uint8_t  filename[8];
    uint8_t  extension[3];
    uint8_t  attributes;
    uint8_t  reservedNT;
    uint8_t  creation_ms;
    uint16_t creation_time;
    uint16_t creation_date;
    uint16_t last_access_date;
    uint16_t cluster_high_fat32; 
    uint16_t last_write_time;
    uint16_t last_write_date;
    uint16_t starting_cluster;   
    uint32_t file_size;
} __attribute__((packed)) fat_dir_entry_t;

// Runtime state pulled from Sector 0
static uint32_t sectors_per_cluster = 0;
static uint32_t root_dir_start_sector = 0;
static uint32_t data_start_sector = 0;
static uint32_t fat_start_sector = 0;

/**
 * Reads Sector 0 of the drive and parses the filesystem layout metrics.
 */
int init_fat16(void) {
    uint8_t sector0[512];
    
    // Read the very first sector (LBA 0) of the hard drive
    if (ata_read_sectors(0, 1, sector0) != 0) {
        printf("FAT16: Failed to read Sector 0!\n");
        return -1;
    }
    
    fat16_bpb_t *bpb = (fat16_bpb_t *)sector0;
    
    // Validate that it looks like a valid FAT filesystem
    if (bpb->boot_signature != 0x28 && bpb->boot_signature != 0x29) {
        printf("FAT16: Invalid boot signature (0x%x)!\n", bpb->boot_signature);
        return -1;
    }

    sectors_per_cluster = bpb->sectors_per_cluster;
    fat_start_sector = bpb->reserved_sector_count;
    
    // Calculate the start of the root directory array
    root_dir_start_sector = fat_start_sector + (bpb->num_fats * bpb->fat_size_16);
    
    // Calculate how many sectors the root directory array occupies
    uint32_t root_dir_sectors = ((bpb->root_entry_count * 32) + (bpb->bytes_per_sector - 1)) / bpb->bytes_per_sector;
    
    // Calculate exactly where file content clusters begin
    data_start_sector = root_dir_start_sector + root_dir_sectors;

    printf("FAT16: Initialized. Sectors/Cluster: %d, Root Sector: %d, Data Sector: %d\n", 
            sectors_per_cluster, root_dir_start_sector, data_start_sector);
            
    return 0;
}

/**
 * Searches the root directory array for an 11-byte formatted filename and reads it.
 * 'filename' must match FAT 8.3 rules padding (e.g., "SHELL   BIN").
 */
int fat16_load_file(const char *filename, uint8_t *dest_buffer) {
    uint8_t scratch[512];
    fat_dir_entry_t matched_entry;
    int found = 0;

    // Scan up to 16 sectors of the root directory (covers up to 256 root entries)
    for (uint32_t i = 0; i < 16; i++) {
        if (ata_read_sectors(root_dir_start_sector + i, 1, scratch) != 0) return -1;
        
        fat_dir_entry_t *entries = (fat_dir_entry_t *)scratch;
        for (int j = 0; j < 16; j++) {
            if (entries[j].filename[0] == 0x00) break;    // End of folder list
            if (entries[j].filename[0] == 0xE5) continue; // Deleted file slot
            
            if (memcmp(entries[j].filename, filename, 11) == 0) {
                memcpy(&matched_entry, &entries[j], sizeof(fat_dir_entry_t));
                found = 1;
                break;
            }
        }
        if (found) break;
    }

    if (!found) {
        printf("FAT16: File not found.\n");
        return -2;
    }

    // Now track the Allocation Cluster Chain
    uint16_t current_cluster = matched_entry.starting_cluster;
    uint32_t bytes_left = matched_entry.file_size;
    uint8_t *output = dest_buffer;

    while (current_cluster < 0xFFF8) { // 0xFFF8-0xFFFF indicates end of file stream
        // Map cluster index to its exact hardware LBA sector address
        uint32_t lba = data_start_sector + ((current_cluster - 2) * sectors_per_cluster);
        
        // Read the cluster content into the execution buffer
        if (ata_read_sectors(lba, sectors_per_cluster, scratch) != 0) return -3;
        
        // Copy only what's needed out of the chunk block
        uint32_t chunk_size = sectors_per_cluster * 512;
        if (bytes_left < chunk_size) chunk_size = bytes_left;
        
        memcpy(output, scratch, chunk_size);
        output += chunk_size;
        bytes_left -= chunk_size;
        
        if (bytes_left == 0) break;

        // Fetch the next cluster from the File Allocation Table (FAT)
        // FAT16 uses 2 bytes per cluster index entry
        uint32_t fat_offset = current_cluster * 2;
        uint32_t fat_sector = fat_start_sector + (fat_offset / 512);
        uint32_t fat_ent_idx = (fat_offset % 512) / 2;
        
        if (ata_read_sectors(fat_sector, 1, scratch) != 0) return -4;
        uint16_t *fat_table = (uint16_t *)scratch;
        current_cluster = fat_table[fat_ent_idx];
    }

    return 0; // Success! File fully fetched into system memory
}