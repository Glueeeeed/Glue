#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <limits.h>
#include <errno.h>
#include <math.h>
#include <time.h>
#include <stdint.h>

void glue_abortar(const char *msg);

/** 

    Glue Core Library
    Runtime C for Glue Core Library

    Created By Glueeed 

*/


typedef struct {
    uint8_t has_value;
    int64_t value;
    const char *reason;
} GlueNullableLong;


typedef struct {
    uint8_t has_value;
    int32_t value;
    const char *reason;
} GlueNullableInt;


typedef struct {
    uint8_t has_value;
    int16_t value;
    const char *reason;
} GlueNullableSmall;

typedef struct {
    uint8_t has_value;
    int8_t value;
    const char *reason;
} GlueNullableByte;


typedef struct {
    uint8_t has_value;
    double value;
    const char *reason;
} GlueNullableDouble;


typedef struct {
    uint8_t has_value;
    float value;
    const char *reason;
} GlueNullableFloat;

typedef struct {
    uint8_t has_value;
    const char *value;
    const char *reason;
} GlueNullableString;

typedef struct {
    uint8_t has_value;
    void *value;
    const char *reason;
} GlueNullablePtr;




static void init_random(void) {
    static int seeded = 0;
    if (!seeded) {
        srand((unsigned int)time(NULL));
        seeded = 1;
    }
}


int glue_eq(const char *str1, const char *str2) {
    return strcmp(str1, str2) == 0;
}


bool glue_is_numeric(const char *value) {
    if (value == NULL || *value == '\0') {
        return false;
    }

    errno = 0;
    char *end = NULL;
    double num = strtod(value, &end);

    if (end == value || *end != '\0') {
        return false;
    }

    if (errno == ERANGE || !isfinite(num)) {
        return false;
    }

    return true;
}


int glue_string_to_int(const char* value) {
    return atoi(value);
}
int glue_double_to_int(double value) {
    return (int) value;
}
int glue_float_to_int(float value) {
    return (int) value;
}


double glue_string_to_double(const char* value) {
    return atof(value);
}
double glue_int_to_double(int value) {
    return (double) value;
}


float glue_string_to_float(const char* value) {
    return (float) atof(value);
}

float glue_int_to_float(int value) {
      return (float) value;
}


int random_int(int min, int max) {
    init_random();
    if (min > max) {
        int tmp = min;
        min = max;
        max = tmp;
    }
    return min + rand() % (max - min + 1);
}


const char* glue_get_reason_int(const GlueNullableInt *number) {
    return number->reason;
}


const char* glue_get_reason_long(const GlueNullableLong *number) {
    return number->reason;
}


const char* glue_get_reason_small(const GlueNullableSmall *number) {
    return number->reason;
}

const char*  glue_get_reason_byte(const GlueNullableByte *number) {
    return number->reason;
}


const char* glue_get_reason_double(const GlueNullableDouble *number) {
    return number->reason;
}
const char* glue_get_reason_float(const GlueNullableFloat *number) {
    return number->reason;
}
const char* glue_get_reason_string(const GlueNullableString *value) {
    return value->reason;
}

bool glue_is_nulo_long(const GlueNullableLong *value) {
    if (!value->has_value) {
        return true;
    } 

    return false;
}

bool glue_is_nulo_int(const GlueNullableInt *value) {
    if (!value->has_value) {
        return true;
    } 

    return false;
}

bool glue_is_nulo_small(const GlueNullableSmall *value) {
    if (!value->has_value) {
        return true;
    } 

    return false;
}


bool glue_is_nulo_byte(const GlueNullableByte *value) {
    if (!value->has_value) {
        return true;
    } 

    return false;
}



bool glue_is_nulo_double(const GlueNullableDouble *value) {
    if (!value->has_value) {
        return true;
    } 

    return false;
}


bool glue_is_nulo_float(const GlueNullableFloat *value) {
    if (!value->has_value) {
        return true;
    } 

    return false;
}



bool glue_is_nulo_string(const GlueNullableString *value) {
    if (!value->has_value) {
        return true;
    } 

    return false;
}

int glue_no_nulo_int(const GlueNullableInt *value) {
    return value->value;
}

int64_t glue_no_nulo_long(const GlueNullableLong *value) {
    return value->value;
}

int16_t glue_no_nulo_small(const GlueNullableSmall *value) {
    return value->value;
}


int8_t glue_no_nulo_byte(const GlueNullableByte *value) {
    return value->value;
}



double glue_no_nulo_double(const GlueNullableDouble *value) {
    return value->value;
}


float glue_no_nulo_float(const GlueNullableFloat *value) {
    return value->value;
}

  const char * glue_no_nulo_string(const GlueNullableString *value) {
    return value->value;
}



// void glue_concat(GlueNullablePtr *out, const char *str1, const char *str2) {
//     if (out == NULL) return;
//     out->has_value = 0;
//     out->value = NULL;
//     out->reason = NULL;
//     if (str1 == NULL || str2 == NULL) {
//         out->reason = "concat: null input";
//         return;
//     }
//     size_t len1 = strlen(str1);
//     size_t len2 = strlen(str2);
//     if (len1 > SIZE_MAX - len2) {
//         out->reason = "concat: string too large";
//         return;
//     }
//     size_t textLength = len1 + len2;
//     if (textLength > SIZE_MAX - sizeof(char *) - 1) {
//         out->reason = "concat: string too large";
//         return;
//     }
//     char **slot = malloc(sizeof *slot + textLength + 1);
//     if (slot == NULL) {
//         out->reason = "concat: malloc failed";
//         return;
//     }
//     char *text = (char *)(slot + 1);
//     memcpy(text, str1, len1);
//     memcpy(text + len1, str2, len2 + 1);
//     *slot = text;
//     out->value = slot;
//     out->has_value = 1;
// }

// void glue_alloc(GlueNullablePtr *out, int64_t size) {
//     if (out == NULL) return;
//     out->has_value = 0;
//     out->value = NULL;
//     out->reason = NULL;

//     if (size < 0) {
//         out->reason = "alloc: size cannot be negative";
//         return;
//     }
//     if ((uint64_t)size > SIZE_MAX) {
//         out->reason = "alloc: size is too large";
//         return;
//     }

//     void *memory = malloc(size == 0 ? 1 : (size_t)size);
//     if (memory == NULL) {
//         out->reason = "alloc: malloc failed";
//         return;
//     }
//     out->value = memory;
//     out->has_value = 1;
// }


// void glue_free_string(GlueNullablePtr *value) {
//     if (value == NULL) return;
//     if (value->has_value && value->value != NULL) {
//         free(value->value);
//     }
// }


// void glue_alloc_int(GlueNullablePtr *out, int64_t count) {
//     if (out == NULL) return;
//     out->has_value = 0;
//     out->value = NULL;
//     out->reason = NULL;

//     if (count < 0) {
//         out->reason = "allocInts: count cannot be negative";
//         return;
//     }
//     if ((uint64_t)count > SIZE_MAX / sizeof(int32_t)) {
//         out->reason = "allocInts: count is too large";
//         return;
//     }

//     int32_t *values = calloc(count == 0 ? 1 : (size_t)count, sizeof *values);
//     if (values == NULL) {
//         out->reason = "allocInts: allocation failed";
//         return;
//     }
//     out->value = values;
//     out->has_value = 1;
// }












