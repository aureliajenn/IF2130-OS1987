#ifndef USER_COMMAND_H
#define USER_COMMAND_H

#include "user-shell.h"
#include "../filesystem/ext2.h"

/**
 * @brief linux cat but only the file in the same directory
 * @param arg file to be read
 * @param curr_dir_inode file to be search in the directory
 */
void cat(char *arg, uint32_t curr_dir_inode);


/**
 * @brief linux cd
 * @param arg directory to move into
 * @param curr_inode pointer to shell_state curr_inode
 * @param parent_inode pointer to shell_state parent_inode
 */
void cd(char* arg, uint32_t* curr_inode, uint32_t* parent_inode);


/**
 * @brief linux-like copy file
 * the arguments does infact not support relative pathing
 * @param arg1 file to copy, directory currently not supported
 * @param arg2 path to be copied, no relative pathing so it's either current, parent, or arg2 directory
 * or it can be just a new file name with the same content
 */
void cp(char* arg1, char* arg2, uint32_t curr_dir_inode);
void cp_file(char* arg1, char* arg2, uint32_t curr_dir_inode);
void cp_directory(char* arg1, char* arg2, uint32_t curr_dir_inode);
void cp_directory_contents(uint32_t source_inode, uint32_t dest_inode);

/**
 * Linux ls command but only the current directory
 * @param curr_inode the current inode
 */
void ls(uint32_t curr_inode);

/**
 * @brief linux mkdir attempt
 * @param arg directory name
 * @param curr_dir_inode current directory inode to be written
 */
void mkdir(char* arg, uint32_t curr_dir_inode);


/**
 * @brief linux-like move file
 * the arguments does infact not support relative pathing
 * @param arg1 file to move, directory currently not supported
 * @param arg2 path to be moved, no relative pathing so it's either current, parent, or arg2 directory
 * or it can be just a new file name with the same content
 */
void mv(char* arg1, char* arg2, uint32_t curr_dir_inode);

/**
 * @brief linux remove implementation
 * @param arg file or dir name to be removed
 * @param curr_dir_inode current directory inode
 */
void rm(char* arg, uint32_t curr_dir_inode);
void rm_recursive(uint32_t target_inode, char* target_name, uint32_t parent_inode);

void find(char* name, uint32_t start_inode);

void grep(char* pattern, char* filename, uint32_t curr_inode);

#endif