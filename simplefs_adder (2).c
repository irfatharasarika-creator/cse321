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

/*
 * Convert an absolute data block number to
 * its data bitmap index.
 *
 * Block 4 -> bitmap index 0
 * Block 5 -> bitmap index 1
 * Block 6 -> bitmap index 2
 * ...
 */
int data_bitmap_index(int absolute_block_number)
{
    return absolute_block_number - DATA_REGION_BLOCK;
}

/*
 * Find the first free inode.
 *
 * Bitmap index 0 represents inode 1,
 * which is reserved for the root directory.
 *
 * Therefore start from bitmap index 1.
 */
int find_free_inode(unsigned char *bitmap)
{
    for (int i = 1; i < TOTAL_INODES; i++)
    {
        if (!is_bit_set(bitmap, i))
        {
            return i + 1;
        }
    }

    return -1;
}

/*
 * Find the first free data block.
 */
int find_free_data_block(unsigned char *bitmap)
{
    for (int i = 0; i < DATA_BLOCKS; i++)
    {
        if (!is_bit_set(bitmap, i))
        {
            return DATA_REGION_BLOCK + i;
        }
    }

    return -1;
}

/*
 * Check whether a filename already exists
 * in the root directory.
 */
int filename_exists(FILE *image, const char *filename)
{
    dirent_t entry;

    int total_entries =
        BLOCK_SIZE / sizeof(dirent_t);

    for (int i = 2; i < total_entries; i++)
    {
        long position =
            ((long)ROOT_DATA_BLOCK * BLOCK_SIZE)
            + ((long)i * sizeof(dirent_t));

        if (fseek(image, position, SEEK_SET) != 0)
        {
            return 0;
        }

        if (fread(&entry, sizeof(entry), 1, image) != 1)
        {
            return 0;
        }

        if (entry.inode_no != 0 &&
            strncmp(entry.name,
                    filename,
                    sizeof(entry.name)) == 0)
        {
            return 1;
        }
    }

    return 0;
}

/*
 * Find the first empty directory entry.
 */
int find_free_directory_entry(FILE *image)
{
    dirent_t entry;

    int total_entries =
        BLOCK_SIZE / sizeof(dirent_t);

    for (int i = 2; i < total_entries; i++)
    {
        long position =
            ((long)ROOT_DATA_BLOCK * BLOCK_SIZE)
            + ((long)i * sizeof(dirent_t));

        if (fseek(image, position, SEEK_SET) != 0)
        {
            return -1;
        }

        if (fread(&entry, sizeof(entry), 1, image) != 1)
        {
            return -1;
        }

        if (entry.inode_no == 0)
        {
            return i;
        }
    }

    return -1;
}

int main(int argc, char *argv[])
{
    FILE *image;
    FILE *source;

    char *image_name;
    char *source_name;

    superblock_t sb;

    unsigned char inode_bitmap[BLOCK_SIZE];
    unsigned char data_bitmap[BLOCK_SIZE];

    inode_t new_inode;
    inode_t root_inode;

    dirent_t new_entry;

    long file_size;

    int required_blocks;
    int free_inode;
    int directory_entry_index;

    int allocated_blocks[MAX_DIRECT_BLOCKS] = {0};

    /*
     * Check arguments.
     */
    if (argc != 5)
    {
        printf("Usage: %s --input <image> --file <file>\n",
               argv[0]);
        return 1;
    }

    if (strcmp(argv[1], "--input") != 0 ||
        strcmp(argv[3], "--file") != 0)
    {
        printf("Error: invalid command-line arguments.\n");
        return 1;
    }

    image_name = argv[2];
    source_name = argv[4];

    /*
     * Check filename length first.
     *
     * SimpleFS supports names of at most 58 characters.
     */
    if (strlen(source_name) > 58)
    {
        printf("Error: file name is too long.\n");
        return 1;
    }

    /*
     * Open filesystem image.
     */
    image = fopen(image_name, "rb+");

    if (image == NULL)
    {
        printf("Error: file-system image not found.\n");
        return 1;
    }

    /*
     * Read superblock.
     */
    if (fseek(image,
              SUPERBLOCK_BLOCK * BLOCK_SIZE,
              SEEK_SET) != 0)
    {
        printf("Error: could not seek to superblock.\n");
        fclose(image);
        return 1;
    }

    if (fread(&sb, sizeof(sb), 1, image) != 1)
    {
        printf("Error: could not read superblock.\n");
        fclose(image);
        return 1;
    }

    /*
     * Verify magic number.
     */
    if (sb.magic != MAGIC_NUMBER)
    {
        printf("Error: invalid SimpleFS image.\n");
        fclose(image);
        return 1;
    }

    /*
     * Open source file.
     */
    source = fopen(source_name, "rb");

    if (source == NULL)
    {
        printf("Error: source file not found.\n");
        fclose(image);
        return 1;
    }

    /*
     * Determine source file size.
     */
    if (fseek(source, 0, SEEK_END) != 0)
    {
        printf("Error: could not determine source file size.\n");
        fclose(source);
        fclose(image);
        return 1;
    }

    file_size = ftell(source);

    if (file_size < 0)
    {
        printf("Error: could not determine source file size.\n");
        fclose(source);
        fclose(image);
        return 1;
    }

    rewind(source);

    /*
     * Maximum file size:
     *
     * 3 direct blocks × 4096
     * = 12288 bytes
     */
    if (file_size > MAX_FILE_SIZE)
    {
        printf("Error: file is too large for SimpleFS.\n");
        fclose(source);
        fclose(image);
        return 1;
    }

    /*
     * Calculate number of required blocks.
     *
     * 0 bytes    -> 0 blocks
     * 1 byte     -> 1 block
     * 4096 bytes -> 1 block
     * 4097 bytes -> 2 blocks
     */
    if (file_size == 0)
    {
        required_blocks = 0;
    }
    else
    {
        required_blocks =
            (int)((file_size + BLOCK_SIZE - 1)
                  / BLOCK_SIZE);
    }

    /*
     * Check duplicate filename.
     */
    if (filename_exists(image, source_name))
    {
        printf("Error: file already exists in SimpleFS.\n");

        fclose(source);
        fclose(image);

        return 1;
    }

    /*
     * Read inode bitmap.
     */
    if (fseek(image,
              INODE_BITMAP_BLOCK * BLOCK_SIZE,
              SEEK_SET) != 0)
    {
        printf("Error: could not seek to inode bitmap.\n");

        fclose(source);
        fclose(image);

        return 1;
    }

    if (fread(inode_bitmap,
              BLOCK_SIZE,
              1,
              image) != 1)
    {
        printf("Error: could not read inode bitmap.\n");

        fclose(source);
        fclose(image);

        return 1;
    }

    /*
     * Find first free inode.
     */
    free_inode = find_free_inode(inode_bitmap);

    if (free_inode == -1)
    {
        printf("Error: no free inode available.\n");

        fclose(source);
        fclose(image);

        return 1;
    }

    /*
     * Read data bitmap.
     */
    if (fseek(image,
              DATA_BITMAP_BLOCK * BLOCK_SIZE,
              SEEK_SET) != 0)
    {
        printf("Error: could not seek to data bitmap.\n");

        fclose(source);
        fclose(image);

        return 1;
    }

    if (fread(data_bitmap,
              BLOCK_SIZE,
              1,
              image) != 1)
    {
        printf("Error: could not read data bitmap.\n");

        fclose(source);
        fclose(image);

        return 1;
    }

    /*
     * Find and reserve required data blocks.
     *
     * First-fit allocation.
     */
    for (int i = 0; i < required_blocks; i++)
    {
        int block =
            find_free_data_block(data_bitmap);

        if (block == -1)
        {
            printf("Error: insufficient free data blocks.\n");

            fclose(source);
            fclose(image);

            return 1;
        }

        allocated_blocks[i] = block;

        set_bit(data_bitmap,
                data_bitmap_index(block));
    }

    /*
     * Find free directory entry before modifying
     * filesystem metadata.
     */
    directory_entry_index =
        find_free_directory_entry(image);

    if (directory_entry_index == -1)
    {
        printf("Error: root directory is full.\n");

        fclose(source);
        fclose(image);

        return 1;
    }

    /*
     * Copy file data into allocated blocks.
     *
     * Every buffer starts with zeroes.
     * Therefore unused bytes in the last block
     * remain zero-filled.
     */
    for (int i = 0; i < required_blocks; i++)
    {
        unsigned char buffer[BLOCK_SIZE] = {0};

        size_t bytes_to_read = BLOCK_SIZE;

        long remaining =
            file_size - ((long)i * BLOCK_SIZE);

        if (remaining < BLOCK_SIZE)
        {
            bytes_to_read = (size_t)remaining;
        }

        if (fread(buffer,
                  1,
                  bytes_to_read,
                  source) != bytes_to_read)
        {
            printf("Error: could not read source file.");

            fclose(source);
            fclose(image);

            return 1;
        }

        long position =
            (long)allocated_blocks[i] * BLOCK_SIZE;

        if (fseek(image, position, SEEK_SET) != 0)
        {
            printf("Error: could not seek to data block.\n");

            fclose(source);
            fclose(image);

            return 1;
        }

        /*
         * Write entire block.
         */
        if (fwrite(buffer,
                   BLOCK_SIZE,
                   1,
                   image) != 1)
        {
            printf("Error: could not write file data.\n");

            fclose(source);
            fclose(image);

            return 1;
        }
    }

    /*
     * Initialize new inode.
     */
    memset(&new_inode, 0, sizeof(new_inode));

    new_inode.type = TYPE_FILE;
    new_inode.links = 1;
    new_inode.size = (uint32_t)file_size;

    for (int i = 0; i < required_blocks; i++)
    {
        new_inode.direct[i] =
            (uint32_t)allocated_blocks[i];
    }

    /*
     * Write new inode.
     */
    if (fseek(image,
              inode_offset(free_inode),
              SEEK_SET) != 0)
    {
        printf("Error: could not seek to inode.\n");

        fclose(source);
        fclose(image);

        return 1;
    }

    if (fwrite(&new_inode,
               sizeof(new_inode),
               1,
               image) != 1)
    {
        printf("Error: could not write file inode.\n");

        fclose(source);
        fclose(image);

        return 1;
    }

    /*
     * Mark inode allocated.
     *
     * inode 2 -> bitmap index 1
     * inode 3 -> bitmap index 2
     */
    set_bit(inode_bitmap, free_inode - 1);

    /*
     * Write updated inode bitmap.
     */
    if (fseek(image,
              INODE_BITMAP_BLOCK * BLOCK_SIZE,
              SEEK_SET) != 0)
    {
        printf("Error: could not seek to inode bitmap.\n");

        fclose(source);
        fclose(image);

        return 1;
    }

    if (fwrite(inode_bitmap,
               BLOCK_SIZE,
               1,
               image) != 1)
    {
        printf("Error: could not write inode bitmap.\n");

        fclose(source);
        fclose(image);

        return 1;
    }

    /*
     * Write updated data bitmap.
     */
    if (fseek(image,
              DATA_BITMAP_BLOCK * BLOCK_SIZE,
              SEEK_SET) != 0)
    {
        printf("Error: could not seek to data bitmap.\n");

        fclose(source);
        fclose(image);

        return 1;
    }

    if (fwrite(data_bitmap,
               BLOCK_SIZE,
               1,
               image) != 1)
    {
        printf("Error: could not write data bitmap.\n");

        fclose(source);
        fclose(image);

        return 1;
    }

    /*
     * Create directory entry.
     */
    memset(&new_entry, 0, sizeof(new_entry));

    new_entry.inode_no =
        (uint32_t)free_inode;

    new_entry.type = TYPE_FILE;

    strncpy(new_entry.name,
            source_name,
            sizeof(new_entry.name) - 1);

    new_entry.name[
        sizeof(new_entry.name) - 1
    ] = '\0';

    /*
     * Write directory entry.
     */
    {
        long position =
            ((long)ROOT_DATA_BLOCK * BLOCK_SIZE)
            + ((long)directory_entry_index
               * sizeof(dirent_t));

        if (fseek(image, position, SEEK_SET) != 0)
        {
            printf("Error: could not seek to directory entry.\n");

            fclose(source);
            fclose(image);

            return 1;
        }

        if (fwrite(&new_entry,
                   sizeof(new_entry),
                   1,
                   image) != 1)
        {
            printf("Error: could not write directory entry.\n");

            fclose(source);
            fclose(image);

            return 1;
        }
    }

    /*
     * Read root inode.
     */
    if (fseek(image,
              inode_offset(ROOT_INODE),
              SEEK_SET) != 0)
    {
        printf("Error: could not seek to root inode.\n");

        fclose(source);
        fclose(image);

        return 1;
    }

    if (fread(&root_inode,
              sizeof(root_inode),
              1,
              image) != 1)
    {
        printf("Error: could not read root inode.\n");

        fclose(source);
        fclose(image);

        return 1;
    }

    /*
     * Increase root directory size.
     *
     * Each directory entry = 64 bytes.
     */
    root_inode.size += sizeof(dirent_t);

    /*
     * Write updated root inode.
     */
    if (fseek(image,
              inode_offset(ROOT_INODE),
              SEEK_SET) != 0)
    {
        printf("Error: could not seek to root inode.\n");

        fclose(source);
        fclose(image);

        return 1;
    }

    if (fwrite(&root_inode,
               sizeof(root_inode),
               1,
               image) != 1)
    {
        printf("Error: could not update root inode.\n");

        fclose(source);
        fclose(image);

        return 1;
    }

    fclose(source);
    fclose(image);

    printf("%s added successfully to %s\n",
           source_name,
           image_name);

    return 0;
}
