#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <limits.h>
#include <errno.h>
#include <math.h>
#include <time.h>
#include <stdint.h>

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


void glue_get_reason_int(const GlueNullableInt *number) {
    if (number == NULL) {
        printf("nulo\n");
        return;
    }

    if (number->reason != NULL) {
        printf("%s\n", number->reason);
    } else {
        printf("nulo\n");
    }
}


void glue_get_reason_long(const GlueNullableLong *number) {
    if (number == NULL) {
        printf("nulo\n");
        return;
    }

    if (number->reason != NULL) {
        printf("%s\n", number->reason);
    } else {
        printf("nulo\n");
    }
}


void glue_get_reason_small(const GlueNullableSmall *number) {
    if (number == NULL) {
        printf("nulo\n");
        return;
    }

    if (number->reason != NULL) {
        printf("%s\n", number->reason);
    } else {
        printf("nulo\n");
    }
}

void glue_get_reason_byte(const GlueNullableByte *number) {
    if (number == NULL) {
        printf("nulo\n");
        return;
    }

    if (number->reason != NULL) {
        printf("%s\n", number->reason);
    } else {
        printf("nulo\n");
    }
}


void glue_get_reason_double(const GlueNullableDouble *number) {
    if (number == NULL) {
        printf("nulo\n");
        return;
    }

    if (number->reason != NULL) {
        printf("%s\n", number->reason);
    } else {
        printf("nulo\n");
    }
}
void glue_get_reason_float(const GlueNullableFloat *number) {
    if (number == NULL) {
        printf("nulo\n");
        return;
    }

    if (number->reason != NULL) {
        printf("%s\n", number->reason);
    } else {
        printf("nulo\n");
    }
}
void glue_get_reason_string(const GlueNullableString *value) {
    if (value == NULL) {
        printf("nulo\n");
        return;
    }

    if (value->reason != NULL) {
        printf("%s\n", value->reason);
    } else {
        printf("nulo\n");
    }
}






