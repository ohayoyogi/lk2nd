#pragma once
#include <compat.h>
typedef uint32_t bnum_t;
typedef struct bdev { int fd; off_t size; } bdev_t;
ssize_t bio_read(bdev_t *, void *, off_t, size_t);
ssize_t bio_write(bdev_t *, const void *, off_t, size_t);
