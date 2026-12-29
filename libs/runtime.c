#include <stdint.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


void glue_abortar(const char* msg) {
    fprintf(stderr, "Atencion: %s\n", (msg && msg[0] != '\0') ? msg : "Unknown error");
    fflush(stderr);
    exit(1);
}

void glue_check_bounds(long long index, long long length) {
    if (index < 0 || index >= length) {
        char buf[200];
        snprintf(buf, sizeof(buf), "Index %lld out of bounds for length %lld", index, length);
        glue_abortar(buf);
    }
}

void glue_check_division_by_zero(int32_t divisor) {
    if (divisor == 0) {
        glue_abortar("Division by zero");
    }
}


typedef struct ShinBufferNode {
    char *buffer;
    struct ShinBufferNode *next;
} ShinBufferNode;

static ShinBufferNode *shin_buffers = NULL;
static int shin_cleanup_registered = 0;

static void glue_cleanup_shin_buffers(void) {
    ShinBufferNode *node = shin_buffers;

    while (node != NULL) {
        ShinBufferNode *next = node->next;
        free(node->buffer);
        free(node);
        node = next;
    }

    shin_buffers = NULL;
}

int glue_register_shin_buffer(char *buffer) {
    if (buffer == NULL) return 0;

    ShinBufferNode *node = malloc(sizeof *node);
    if (node == NULL) return 0;

    if (!shin_cleanup_registered) {
        if (atexit(glue_cleanup_shin_buffers) != 0) {
            free(node);
            return 0;
        }
        shin_cleanup_registered = 1;
    }

    node->buffer = buffer;
    node->next = shin_buffers;
    shin_buffers = node;
    return 1;
}

char *glue_shin_line(char *buffer, size_t size) {
    if (!buffer || size == 0) return buffer;
    if (size > INT_MAX) size = INT_MAX;
    fflush(stdout);
    if (!fgets(buffer, (int)size, stdin)) {
        buffer[0] = '\0';
        return buffer;
    }
    buffer[strcspn(buffer, "\r\n")] = '\0';
    return buffer;
}