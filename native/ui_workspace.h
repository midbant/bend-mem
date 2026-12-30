#ifndef BEND_UI_WORKSPACE_H
#define BEND_UI_WORKSPACE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BEND_UI_WORKSPACE_PATH_CAPACITY 4096u
#define BEND_UI_WORKSPACE_NAME_CAPACITY 256u

typedef struct BendUiWorkspace {
    char root[BEND_UI_WORKSPACE_PATH_CAPACITY];
    char name[BEND_UI_WORKSPACE_NAME_CAPACITY];
    uint64_t generation;
    uint32_t is_open;
} BendUiWorkspace;

int ui_workspace_init(BendUiWorkspace *workspace);
int ui_workspace_open(BendUiWorkspace *workspace, const char *root);
int ui_workspace_close(BendUiWorkspace *workspace);
int ui_workspace_is_open(const BendUiWorkspace *workspace, uint32_t *out_is_open);
const char *ui_workspace_root(const BendUiWorkspace *workspace);
const char *ui_workspace_name(const BendUiWorkspace *workspace);
uint64_t ui_workspace_generation(const BendUiWorkspace *workspace);

#ifdef __cplusplus
}
#endif

#endif
