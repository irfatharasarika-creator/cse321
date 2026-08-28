CSE 321: Operating Systems
SimpleFS Lab Term Project - Summer 2026
README.txt

------------------------------------------------------------
GROUP INFORMATION
------------------------------------------------------------
Group Number: GROUP 12

Group Members:
1. Hridika Biswas     	  Student ID: 23101285
2. Md.Ettakharul Sakib    Student ID: 23101037
3. Irfath Ara Sarika      Student ID: 22201794


------------------------------------------------------------
COMPILATION
------------------------------------------------------------

Following commands had been run in the project directory:

    gcc -Wall -Wextra -std=c11 simplefs_builder.c -o simplefs_builder
    gcc -Wall -Wextra -std=c11 simplefs_adder.c -o simplefs_adder

Both programs compiled with no warnings under -Wall -Wextra.


EXECUTION EXAMPLES------------------------------------------------------------

1) Creating a new, empty SimpleFS image:

    ./simplefs_builder --image disk.img

   (Produces a 262144-byte (256 KiB) binary image containing an
   initialized superblock, inode bitmap, data bitmap, inode table,
   and a root directory with "." and ".." entries)

2) Adding a file from the current working directory into the image:

    ./simplefs_adder --input disk.img --file test1.txt

   (Provides a free inode and the required number of data blocks
   (first-fit). Copies the file's contents into the image, creates
   a root-directory entry mapping the filename to the new inode,
   and updates the root directory's size.)

3) Verifying the image with a hex viewer:

    xxd disk.img
    hexdump -C disk.img


IMPLEMENTATION DESCRIPTION-------------------------------

SimpleFS is a flat, single-directory file system stored inside one
262144-byte binary image, divided into 64 fixed-size 4096-byte
blocks:

    Block 0        Superblock
    Block 1        Inode bitmap        (32 inodes -> 32 bits used)
    Block 2        Data bitmap         (60 data blocks -> 60 bits used)
    Block 3        Inode table         (32 inodes x 128 bytes = 1 block)
    Blocks 4-63    Data region         (60 blocks, absolute block = bitmap index +
    
    4)

simplefs_builder.c formats a new image:


  - Zero-fills all 64 blocks.
  - Writes the superblock (magic number 0x53465331, block size,
    block counts, and the fixed block numbers for each region).
  - Marks inode 1 (root) allocated in the inode bitmap.
  - Marks data block 4 (root's data block) allocated in the data
    bitmap.
  - Initializes the root inode (type = directory, links = 2,
    size = 128 bytes, direct[0] = 4).
  - Writes the "." and ".." directory entries into block 4, both
    pointing to inode 1.

simplefs_adder.c adds one regular file into an existing image:

  - Opens the image
  -verifies the magic number.
  - Validates the source file (exists, size <= 12288 bytes, name
    <= 58 characters) and rejects it if not a clear error.
  - Rejects duplicate filenames by scanning existing root directory
    entries.
  - Uses first-fit allocation to find a free inode (scanning the
    inode bitmap from index 1, since index 0 = root) and enough
    free data blocks (scanning the data bitmap from index 0, where
    bitmap index N corresponds to absolute block N + 4).
  - Copies the source file's bytes into the allocated blocks using
    a zero-initialized buffer per block, so any unused tail bytes
    in the final block remain zero.
  - Writes a new inode (type = file, links = 1, size = file size,
    direct[] populated with the allocated block numbers).
  - Updates the inode bitmap and data bitmap on disk.
  - Writes a new directory entry (inode number, type, null-terminated
    name) into the first free slot in the root directory (indices
    2 upward, since 0 and 1 are "." and "..").
  - Increases the root inode's size by 64 bytes (sizeof(dirent_t))
    to reflect the new entry.

All error conditions listed in the project specification are handled with a descriptive
error message and a normal exit.


CONTRIBUTION OF EACH MEMBER
------------------------------------------------------------
Member 1 -  Implemented simplefs_builder.c (TODO 1-6),
             tested Test Cases 1-5, wrote README
Member 2-   Implemented simplefs_adder.c allocation logic
             (TODO 1-6), tested Test Cases 6-11, wrote README
Member 3-   Implemented simplefs_adder.c write directory
             logic (TODO 7-11), tested Test Cases 12-15, wrote README


TESTING PERFORMED
------------------------------------------------------------
All 15 test cases from the project specification were run and
verified for the expected byte-level output using xxd/hexdump:

  - Empty image creation (exact 262144-byte size)
  - Superblock field correctness
  - Initial inode bitmap and data bitmap state
  - Root directory "." and ".." entries
  - Adding a single small file (bitmap updates, content verification)
  - Adding a two-block file (5000 bytes -> blocks 5 and 6)
  - Maximum file size boundary (12288 bytes accepted, 12289 rejected)
  - Adding multiple files (sequential inode allocation via first-fit)
  - Duplicate filename rejection
  - Missing source file handling
  - Missing image file handling

No crashes or segmentation faults were observed in any test case.

------------------------------------------------------------
LIMITATIONS And PROBLEMS
------------------------------------------------------------

  - As specified by the project, no support for subdirectories,
    file deletion, renaming, links, permissions, journaling,
    checksums, mounting, or caching.
  - Root directory capacity is limited to 31 user files (62 total
    entry slots minus 2 for "." and "..", and only 31 non-root
    inodes are available).
  
