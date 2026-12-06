#include "sourcesh.h"

#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    zip_error_t error;
    zip_uint64_t length;
    zip_uint64_t offset;
} source_nul_t;

static zip_int64_t source_nul_cb(void *ud, void *data, zip_uint64_t length, zip_source_cmd_t command) {
    source_nul_t *ctx = (source_nul_t *)ud;

    switch (command) {
    case ZIP_SOURCE_CLOSE:
        return 0;

    case ZIP_SOURCE_ERROR:
        return zip_error_to_data(&ctx->error, data, length);

    case ZIP_SOURCE_FREE:
        zip_error_fini(&ctx->error);
        free(ctx);
        return 0;

    case ZIP_SOURCE_OPEN:
        ctx->offset = 0;
        return 0;

    case ZIP_SOURCE_READ:
        if (length > ZIP_INT64_MAX || length > SIZE_MAX) {
            zip_error_set(&ctx->error, ZIP_ER_INVAL, 0);
            return -1;
        }

        if (length > ctx->length - ctx->offset) {
            length = ctx->length - ctx->offset;
        }

        memset(data, 0, (size_t)length);
        ctx->offset += length;
        return (zip_int64_t)length;

    case ZIP_SOURCE_SEEK: {
        zip_int64_t new_offset = zip_source_seek_compute_offset(ctx->offset, ctx->length, data, length, &ctx->error);
        if (new_offset < 0) {
            return -1;
        }
        ctx->offset = (zip_uint64_t)new_offset;
        return 0;
    }

    case ZIP_SOURCE_STAT: {
        zip_stat_t *st = ZIP_SOURCE_GET_ARGS(zip_stat_t, data, length, &ctx->error);

        if (st == NULL) {
            return -1;
        }

        st->valid |= ZIP_STAT_SIZE;
        st->size = ctx->length;
        return sizeof(*st);
    }

    case ZIP_SOURCE_SUPPORTS:
        return ZIP_SOURCE_SUPPORTS_SEEKABLE;

    case ZIP_SOURCE_TELL:
        if (ctx->offset > ZIP_INT64_MAX) {
            zip_error_set(&ctx->error, ZIP_ER_TELL, EOVERFLOW);
            return -1;
        }
        return (zip_int64_t)ctx->offset;

    default:
        zip_error_set(&ctx->error, ZIP_ER_OPNOTSUPP, 0);
        return -1;
    }
}

/* clang-format off */

#define ARGUMENT_LENGTH 1

const argument_definition_t create_nul_arguments[] = {
    CREATE_SOURCE_ARGUMENTS,
    { "length", "length of the source", argument_type_uint64, ARGUMENT_REQUIRED, {.u64 = 0} }
};
/* clang-format on */

bool create_nul_implementation(invocation_t *invocation, error_message_t *error_message) {
    const char *source_name = invocation->arguments[ARGUMENT_SOURCE].string;
    zip_uint64_t length = invocation->arguments[ARGUMENT_LENGTH].u64;
    source_nul_t *ctx;
    zip_error_t zip_error;
    zip_source_t *source;

    if (is_source_opened(source_name)) {
        error_message_set_format(error_message, "source '%s' already created", source_name);
        return false;
    }

    if ((ctx = (source_nul_t *)malloc(sizeof(*ctx))) == NULL) {
        error_message_set(error_message, "out of memory");
        return false;
    }

    zip_error_init(&ctx->error);
    ctx->length = length;
    ctx->offset = 0;

    zip_error_init(&zip_error);
    source = zip_source_function_create(source_nul_cb, ctx, &zip_error);
    if (!source) {
        error_message_set_format(error_message, "can't create nul source: %s", zip_error_strerror(&zip_error));
        zip_error_fini(&zip_error);
        zip_error_fini(&ctx->error);
        free(ctx);
        return false;
    }
    zip_error_fini(&zip_error);

    if (!add_opened_source(source_name, source, error_message)) {
        zip_source_free(source);
        return false;
    }

    return true;
}

COMMAND_NO_OPTIONS(create_nul, "Create a seekable source of NUL bytes");
