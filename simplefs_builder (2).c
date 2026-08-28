#include "simplefs.h"

void set_bit(unsigned char *bitmap, int index)
{
    bitmap[index / 8] |= (1u << (index % 8));
}

int is_bit_set(unsigned char *bitmap, int index)
{
    return (bitmap[index / 8] & (1u << (index % 8))) != 0;
}

long inode_offset(int inode_number)
{
    return ((long)INODE_TABLE_BLOCK * BLOCK_SIZE)
         + ((long)(inode_number - 1) * sizeof(inode_t));
}

int find_free_inode(unsigned char *bitmap)
{
    for (int i = 1; i < TOTAL_INODES; i++)
    {
        if (!is_bit_set(bitmap, i))
            return i + 1;
    }

    return -1;
}

int find_free_data_block(unsigned char *bitmap)
{
    for (int i = 0; i < DATA_BLOCKS; i++)
    {
        if (!is_bit_set(bitmap, i))
            return DATA_REGION_BLOCK + i;
    }

    return -1;
}

int main(int argc, char *argv[])
{
    FILE *fp;

    unsigned char zero_block[BLOCK_SIZE] = {0};
    unsigned char inode_bitmap[BLOCK_SIZE] = {0};
    unsigned char data_bitmap[BLOCK_SIZE] = {0};

    superblock_t sb;
    inode_t root_inode;
    dirent_t dot;
    dirent_t dotdot;

    if (argc != 3)
    {
        printf("Usage: %s --image <image_name>\n", argv[0]);
        return 1;
    }

    if (strcmp(argv[1], "--image") != 0)
    {
        printf("Error: expected --image option.\n");
        return 1;
    }

    /*
     * Create the filesystem image.
     */
    fp = fopen(argv[2], "wb+");

    if (fp == NULL)
    {
        printf("Error: could not create image file.\n");
        return 1;
    }

    /*
     * Initialize all 64 blocks with zero.
     */
    for (int i = 0; i < TOTAL_BLOCKS; i++)
    {
        if (fwrite(zero_block, BLOCK_SIZE, 1, fp) != 1)
        {
            printf("Error: could not initialize image.\n");
            fclose(fp);
            return 1;
        }
    }

    /*
     * Initialize superblock.
     */
    memset(&sb, 0, sizeof(sb));

    sb.magic = MAGIC_NUMBER;
    sb.block_size = BLOCK_SIZE;
    sb.total_blocks = TOTAL_BLOCKS;
    sb.inode_count = TOTAL_INODES;

    sb.inode_bitmap_block = INODE_BITMAP_BLOCK;
    sb.data_bitmap_block = DATA_BITMAP_BLOCK;
    sb.inode_table_block = INODE_TABLE_BLOCK;
    sb.data_region_block = DATA_REGION_BLOCK;

    sb.root_inode = ROOT_INODE;

    fseek(fp, SUPERBLOCK_BLOCK * BLOCK_SIZE, SEEK_SET);

    if (fwrite(&sb, sizeof(sb), 1, fp) != 1)
    {
        printf("Error: could not write superblock.\n");
        fclose(fp);
        return 1;
    }

    /*
     * Allocate inode 1 for root directory.
     *
     * Inode 1 -> bitmap index 0
     */
    set_bit(inode_bitmap, 0);

    fseek(fp, INODE_BITMAP_BLOCK * BLOCK_SIZE, SEEK_SET);

    if (fwrite(inode_bitmap, BLOCK_SIZE, 1, fp) != 1)
    {
        printf("Error: could not write inode bitmap.\n");
        fclose(fp);
        return 1;
    }

    /*
     * Allocate Block 4 for root directory.
     *
     * Data bitmap index 0 -> Block 4
     */
    set_bit(data_bitmap, 0);

    fseek(fp, DATA_BITMAP_BLOCK * BLOCK_SIZE, SEEK_SET);

    if (fwrite(data_bitmap, BLOCK_SIZE, 1, fp) != 1)
    {
        printf("Error: could not write data bitmap.\n");
        fclose(fp);
        return 1;
    }

    /*
     * Initialize root inode.
     */
    memset(&root_inode, 0, sizeof(root_inode));

    root_inode.type = TYPE_DIRECTORY;
    root_inode.links = 2;

    /*
     * "." and ".." = 2 directory entries.
     */
    root_inode.size = 2 * sizeof(dirent_t);

    root_inode.direct[0] = ROOT_DATA_BLOCK;
    root_inode.direct[1] = 0;
    root_inode.direct[2] = 0;

    fseek(fp, inode_offset(ROOT_INODE), SEEK_SET);

    if (fwrite(&root_inode, sizeof(root_inode), 1, fp) != 1)
    {
        printf("Error: could not write root inode.\n");
        fclose(fp);
        return 1;
    }

    /*
     * Create "." entry.
     */
    memset(&dot, 0, sizeof(dot));

    dot.inode_no = ROOT_INODE;
    dot.type = TYPE_DIRECTORY;

    strncpy(dot.name, ".", sizeof(dot.name) - 1);
    dot.name[sizeof(dot.name) - 1] = '\0';

    /*
     * Create ".." entry.
     */
    memset(&dotdot, 0, sizeof(dotdot));

    dotdot.inode_no = ROOT_INODE;
    dotdot.type = TYPE_DIRECTORY;

    strncpy(dotdot.name, "..", sizeof(dotdot.name) - 1);
    dotdot.name[sizeof(dotdot.name) - 1] = '\0';

    /*
     * Write both entries to Block 4.
     */
    fseek(fp, ROOT_DATA_BLOCK * BLOCK_SIZE, SEEK_SET);

    if (fwrite(&dot, sizeof(dot), 1, fp) != 1)
    {
        printf("Error: could not write '.' entry.\n");
        fclose(fp);
        return 1;
    }

    if (fwrite(&dotdot, sizeof(dotdot), 1, fp) != 1)
    {
        printf("Error: could not write '..' entry.\n");
        fclose(fp);
        return 1;
    }

    fclose(fp);

    printf("SimpleFS image created successfully: %s\n", argv[2]);

    return 0;
}
