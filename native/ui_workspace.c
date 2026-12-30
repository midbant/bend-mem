#if !defined(_WIN32)
#define _XOPEN_SOURCE 700
#endif

#include "ui_workspace.h"

#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#if defined(_WIN32)
#include <direct.h>
typedef struct _stat BendUiWorkspaceStat;
#define BEND_UI_STAT _stat
#define BEND_UI_IS_DIRECTORY(mode) (((mode) & _S_IFMT) == _S_IFDIR)
#else
typedef struct stat BendUiWorkspaceStat;
#define BEND_UI_STAT stat
#define BEND_UI_IS_DIRECTORY(mode) S_ISDIR(mode)
#endif

static int ui_workspace_resolve_path(const char *path, char *resolved)
{
#if defined(_WIN32)
    if (_fullpath(resolved, path, BEND_UI_WORKSPACE_PATH_CAPACITY) == NULL)
        return errno != 0 ? errno : EINVAL;
#else
    if (realpath(path, resolved) == NULL)
        return errno != 0 ? errno : EINVAL;
#endif
    return 0;
}

static const char *ui_workspace_basename(const char *path)
{
    const char *base = path;
    const char *cursor = path;

    while (*cursor != '\0') {
        if (*cursor == '/' || *cursor == '\\')
            base = cursor + 1;
        ++cursor;
    }

    if (base == path && path[0] != '\0' && path[1] == ':')
        return path;
    if (*base == '\0')
        return path;
    return base;
}

int ui_workspace_init(BendUiWorkspace *workspace)
{
    if (workspace == NULL)
        return EINVAL;

    memset(workspace, 0, sizeof(*workspace));
    workspace->generation = 1u;
    return 0;
}

int ui_workspace_open(BendUiWorkspace *workspace, const char *root)
{
    char resolved[BEND_UI_WORKSPACE_PATH_CAPACITY];
    BendUiWorkspaceStat info;
    const char *name;
    size_t name_length;
    int result;

    if (workspace == NULL || root == NULL || root[0] == '\0')
        return EINVAL;
    if (workspace->generation == UINT64_MAX)
        return EOVERFLOW;

    result = ui_workspace_resolve_path(root, resolved);
    if (result != 0)
        return result;

    if (BEND_UI_STAT(resolved, &info) != 0)
        return errno != 0 ? errno : EIO;
    if (!BEND_UI_IS_DIRECTORY(info.st_mode))
        return ENOTDIR;

    name = ui_workspace_basename(resolved);
    name_length = strlen(name);
    if (name_length == 0u || name_length >= sizeof(workspace->name))
        return ENAMETOOLONG;

    memcpy(workspace->root, resolved, strlen(resolved) + 1u);
    memcpy(workspace->name, name, name_length + 1u);
    workspace->is_open = 1u;
    ++workspace->generation;
    return 0;
}

int ui_workspace_close(BendUiWorkspace *workspace)
{
    if (workspace == NULL)
        return EINVAL;
    if (workspace->generation == UINT64_MAX)
        return EOVERFLOW;

    if (workspace->is_open != 0u) {
        memset(workspace->root, 0, sizeof(workspace->root));
        memset(workspace->name, 0, sizeof(workspace->name));
        workspace->is_open = 0u;
        ++workspace->generation;
    }
    return 0;
}

int ui_workspace_is_open(const BendUiWorkspace *workspace, uint32_t *out_is_open)
{
    if (workspace == NULL || out_is_open == NULL)
        return EINVAL;

    *out_is_open = workspace->is_open != 0u ? 1u : 0u;
    return 0;
}

const char *ui_workspace_root(const BendUiWorkspace *workspace)
{
    if (workspace == NULL || workspace->is_open == 0u)
        return NULL;
    return workspace->root;
}

const char *ui_workspace_name(const BendUiWorkspace *workspace)
{
    if (workspace == NULL || workspace->is_open == 0u)
        return NULL;
    return workspace->name;
}

uint64_t ui_workspace_generation(const BendUiWorkspace *workspace)
{
    return workspace != NULL ? workspace->generation : 0u;
}
