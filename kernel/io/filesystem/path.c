#include "../../include/base/constants.h"
#include "../../include/base/error.h"
#include "../../include/base/types.h"
#include "directory_internal.h"
#include "fs_format.h"
#include "inode_internal.h"
#include "path_internal.h"

static void path_zero(void *destination, usize length)
{
    u8 *bytes;
    usize index;

    bytes = (u8 *)destination;
    for (index = 0U; index < length; index++)
    {
        bytes[index] = 0U;
    }
}

static i32 path_validate(
    const char *path,
    usize path_length)
{
    usize index;

    if (
        path == 0 ||
        path_length == 0U ||
        path_length >= MINIRV_MAX_PATH_LENGTH)
    {
        return path_length >= MINIRV_MAX_PATH_LENGTH
            ? MINIRV_ENAMETOOLONG
            : MINIRV_EINVAL;
    }

    for (index = 0U; index < path_length; index++)
    {
        if (path[index] == '\0')
        {
            return MINIRV_EINVAL;
        }
    }

    return MINIRV_OK;
}

static i32 path_require_directory(struct minirv_inode *inode)
{
    i32 status;

    status = inode_lock(inode);
    if (status < 0)
    {
        return status;
    }
    if (inode->type != MINIRV_INODE_DIRECTORY)
    {
        inode_unlock(inode);
        return MINIRV_ENOTDIR;
    }
    inode_unlock(inode);
    return MINIRV_OK;
}

static i32 path_acquire_start(
    struct minirv_inode *start,
    i32 absolute,
    struct minirv_inode **result)
{
    i32 status;

    if (absolute != 0)
    {
        return inode_get(MINIRV_FS_ROOT_INODE, result);
    }
    if (start == 0)
    {
        return MINIRV_EINVAL;
    }
    status = inode_duplicate(start);
    if (status < 0)
    {
        return status;
    }
    *result = start;
    return MINIRV_OK;
}

i32 path_resolve(
    struct minirv_inode *start,
    const char *path,
    usize path_length,
    struct minirv_inode **result)
{
    struct minirv_inode *current;
    struct minirv_inode *next;
    usize component_start;
    usize component_length;
    usize position;
    i32 absolute;
    i32 trailing_slash;
    i32 status;

    if (result == 0)
    {
        return MINIRV_EINVAL;
    }
    status = path_validate(path, path_length);
    if (status < 0)
    {
        return status;
    }

    absolute = path[0] == '/';
    trailing_slash = path[path_length - 1U] == '/';
    status = path_acquire_start(start, absolute, &current);
    if (status < 0)
    {
        return status;
    }

    position = 0U;
    while (position < path_length)
    {
        while (
            position < path_length &&
            path[position] == '/')
        {
            position++;
        }
        if (position == path_length)
        {
            break;
        }

        component_start = position;
        while (
            position < path_length &&
            path[position] != '/')
        {
            position++;
        }
        component_length = position - component_start;
        if (component_length > MINIRV_FS_NAME_MAX)
        {
            (void)inode_put(current);
            return MINIRV_ENAMETOOLONG;
        }

        status = directory_lookup(
            current,
            path + component_start,
            component_length,
            &next);
        if (status < 0)
        {
            (void)inode_put(current);
            return status;
        }
        (void)inode_put(current);
        current = next;
    }

    if (trailing_slash != 0)
    {
        status = path_require_directory(current);
        if (status < 0)
        {
            (void)inode_put(current);
            return status;
        }
    }

    *result = current;
    return MINIRV_OK;
}

i32 path_resolve_parent(
    struct minirv_inode *start,
    const char *path,
    usize path_length,
    struct minirv_inode **parent,
    char name[MINIRV_FS_NAME_MAX],
    usize *name_length,
    i32 *trailing_slash)
{
    struct minirv_inode *resolved_parent;
    usize end;
    usize leaf_start;
    usize leaf_length;
    usize index;
    i32 had_trailing_slash;
    i32 status;

    if (
        parent == 0 ||
        name == 0 ||
        name_length == 0 ||
        trailing_slash == 0)
    {
        return MINIRV_EINVAL;
    }
    status = path_validate(path, path_length);
    if (status < 0)
    {
        return status;
    }

    had_trailing_slash = path[path_length - 1U] == '/';
    end = path_length;
    while (end != 0U && path[end - 1U] == '/')
    {
        end--;
    }
    if (end == 0U)
    {
        return MINIRV_EINVAL;
    }

    leaf_start = end;
    while (
        leaf_start != 0U &&
        path[leaf_start - 1U] != '/')
    {
        leaf_start--;
    }
    leaf_length = end - leaf_start;
    if (
        leaf_length == 0U ||
        leaf_length > MINIRV_FS_NAME_MAX)
    {
        return MINIRV_EINVAL;
    }

    if (leaf_start == 0U)
    {
        status = path_acquire_start(start, 0, &resolved_parent);
        if (status < 0)
        {
            return status;
        }
        status = path_require_directory(resolved_parent);
        if (status < 0)
        {
            (void)inode_put(resolved_parent);
            return status;
        }
    }
    else
    {
        status = path_resolve(
            start,
            path,
            leaf_start,
            &resolved_parent);
        if (status < 0)
        {
            return status;
        }
    }

    path_zero(name, MINIRV_FS_NAME_MAX);
    for (index = 0U; index < leaf_length; index++)
    {
        name[index] = path[leaf_start + index];
    }
    *parent = resolved_parent;
    *name_length = leaf_length;
    *trailing_slash = had_trailing_slash;
    return MINIRV_OK;
}
