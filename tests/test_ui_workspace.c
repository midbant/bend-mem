#define _XOPEN_SOURCE 700

#include "ui_workspace.h"

#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

int main(void)
{
    BendUiWorkspace workspace;
    char temporary[] = "/tmp/bend-ui-workspace-XXXXXX";
    char alias_path[BEND_UI_WORKSPACE_PATH_CAPACITY];
    char file_path[BEND_UI_WORKSPACE_PATH_CAPACITY];
    char opened_path[BEND_UI_WORKSPACE_PATH_CAPACITY];
    uint32_t is_open = 1u;
    uint64_t initial_generation;

    assert(ui_workspace_init(NULL) == EINVAL);
    assert(ui_workspace_init(&workspace) == 0);
    assert(ui_workspace_generation(&workspace) == 1u);
    assert(ui_workspace_is_open(&workspace, &is_open) == 0);
    assert(is_open == 0u);
    assert(ui_workspace_root(&workspace) == NULL);
    assert(ui_workspace_name(&workspace) == NULL);
    assert(ui_workspace_open(&workspace, NULL) == EINVAL);
    assert(ui_workspace_open(&workspace, "") == EINVAL);

    assert(mkdtemp(temporary) != NULL);
    assert(snprintf(alias_path, sizeof(alias_path), "%s/./", temporary) > 0);
    assert(snprintf(file_path, sizeof(file_path), "%s/project.txt", temporary) > 0);
    FILE *file = fopen(file_path, "w");
    assert(file != NULL);
    assert(fputs("workspace test", file) >= 0);
    assert(fclose(file) == 0);

    assert(ui_workspace_open(&workspace, alias_path) == 0);
    assert(ui_workspace_is_open(&workspace, &is_open) == 0);
    assert(is_open == 1u);
    assert(strcmp(ui_workspace_name(&workspace), strrchr(temporary, '/') + 1) == 0);
    assert(ui_workspace_root(&workspace) != NULL);
    assert(strstr(ui_workspace_root(&workspace), "/./") == NULL);
    assert(strlen(ui_workspace_root(&workspace)) < sizeof(opened_path));
    memcpy(opened_path, ui_workspace_root(&workspace),
           strlen(ui_workspace_root(&workspace)) + 1u);

    initial_generation = ui_workspace_generation(&workspace);
    assert(ui_workspace_open(&workspace, file_path) == ENOTDIR);
    assert(strcmp(ui_workspace_root(&workspace), opened_path) == 0);
    assert(ui_workspace_generation(&workspace) == initial_generation);
    assert(ui_workspace_open(&workspace, "/path/that/does/not/exist") != 0);
    assert(strcmp(ui_workspace_root(&workspace), opened_path) == 0);

    assert(ui_workspace_close(&workspace) == 0);
    assert(ui_workspace_is_open(&workspace, &is_open) == 0);
    assert(is_open == 0u);
    assert(ui_workspace_root(&workspace) == NULL);
    assert(ui_workspace_name(&workspace) == NULL);
    assert(ui_workspace_generation(&workspace) == initial_generation + 1u);
    assert(ui_workspace_close(&workspace) == 0);
    assert(ui_workspace_generation(&workspace) == initial_generation + 1u);

    assert(unlink(file_path) == 0);
    assert(rmdir(temporary) == 0);
    puts("ui workspace tests passed");
    return 0;
}
