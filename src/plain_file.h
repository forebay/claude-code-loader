#ifndef PLAIN_FILE_H
#define PLAIN_FILE_H

#include <stddef.h>
#include <stdint.h>

typedef enum plain_file_state { PLAIN_FILE_READ, PLAIN_FILE_PASSED_OVER, PLAIN_FILE_TOO_LARGE, PLAIN_FILE_OUT_OF_MEMORY } plain_file_state;

/**
 * The bytes of the file at path, or that a link there leads to, freed by the caller; NULL with *state otherwise: passed over
 * for what is no file, as a folder or a pipe, or cannot be read right now, and too large above `most` bytes. Waits for nobody.
 */
uint8_t *read_plain_file(const char *path, size_t most, size_t *length, plain_file_state *state);

#endif
