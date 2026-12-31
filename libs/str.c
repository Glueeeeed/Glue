#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    uint8_t has_value;
    char *value;
    const char *reason;
    size_t capacity;
} GlueOwnedString;

void glue_concat(GlueOwnedString *result, const char *str1, const char *str2) {
    if (result == NULL) {
        return;
    }
    result->has_value = 0;
    result->value = NULL;
    result->capacity = 0;
    result->reason = "concat: allocation failed";

    if (str1 == NULL || str2 == NULL) {
        result->reason = "concat: null input";
        return;
    }
    size_t len1 = strlen(str1);
    size_t len2 = strlen(str2);
    if (len1 > SIZE_MAX - len2) {
        result->reason = "concat: string too large";
        return;
    }
    size_t textLength = len1 + len2;
    if (textLength == SIZE_MAX) {
        result->reason = "concat: string too large";
        return;
    }
    char *data = malloc(textLength + 1);
    if (data == NULL) {
        result->reason = "concat: malloc failed";
        return;
    }
    memcpy(data, str1, len1);
    memcpy(data + len1, str2, len2);
    data[textLength] = '\0';
    result->has_value = 1;
    result->value = data;
    result->capacity = 1;
    result->reason = "";
}

int32_t glue_string_length(const char *val) {
    if (val == NULL) {
        return -1;
    }
    size_t length = strlen(val);
    return length > INT32_MAX ? -1 : (int32_t)length;
}

void glue_to_upper(GlueOwnedString *result, const char *str) {
    if (result == NULL) {
        return;
    }
    result->has_value = 0;
    result->value = NULL;
    result->capacity = 0;
    result->reason = "toUpper: malloc failed";
    if (str == NULL) {
        result->reason = "toUpper: string is empty";
        return;
    }
    size_t length = strlen(str) + 1;
    char *data = malloc(length);
    if (data == NULL) {
        return;
    }
    memcpy(data,str,length);
    char *text = data;
    for (int i = 0; text[i] != '\0'; i++ ) {
        if (text[i] >= 'a' && text[i] <= 'z') {
            text[i] -= 32;
        }
    }

    result->has_value = 1;
    result->value = data;
    result->capacity = 1;
    result->reason = "";

}


void glue_to_lower(GlueOwnedString *result, const char *str) {
    if (result == NULL) {
        return;
    }
    result->has_value = 0;
    result->value = NULL;
    result->capacity = 0;
    result->reason = "toLower: malloc failed";
    if (str == NULL) {
        result->reason = "toLower: string is empty";
        return;
    }
    size_t length = strlen(str) + 1;
    char *data = malloc(length);
    if (data == NULL) {
        return;
    }
    memcpy(data,str,length);
    char *text = data;
    for (int i = 0; text[i] != '\0'; i++ ) {
        if (text[i] >= 'A' && text[i] <= 'Z') {
            text[i] += 32;
        }
    }

    result->has_value = 1;
    result->value = data;
    result->capacity = 1;
    result->reason = "";

}


