#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

void glue_concat(char **out_data, size_t *out_capacity, const char **out_reason, const char *str1, const char *str2) {
    if (out_data == NULL || out_capacity == NULL || out_reason == NULL) {
        return;
    }

    if (str1 == NULL || str2 == NULL) {
        *out_data = NULL;
        *out_capacity = 0;
        *out_reason = "concat: null input";
        return;
    }
    size_t len1 = strlen(str1);
    size_t len2 = strlen(str2);
    if (len1 > SIZE_MAX - len2) {
        *out_data = NULL;
        *out_capacity = 0;
        *out_reason = "concat: string too large";
        return;
    }
    size_t textLength = len1 + len2;
    if (textLength == SIZE_MAX) {
        *out_data = NULL;
        *out_capacity = 0;
        *out_reason = "concat: string too large";
        return;
    }
    char *data = malloc(textLength + 1);
    if (data == NULL) {
        *out_data = NULL;
        *out_capacity = 0;
        *out_reason = "concat: malloc failed";
        return;
    }
    memcpy(data, str1, len1);
    memcpy(data + len1, str2, len2);
    data[textLength] = '\0';
    *out_data = data;
    *out_capacity = 1;
    *out_reason = "";
}

int32_t string_length(const char *val) {
    if (val == NULL) {
        return -1;
    }
    size_t length = strlen(val);
    return length > INT32_MAX ? -1 : (int32_t)length;
}


