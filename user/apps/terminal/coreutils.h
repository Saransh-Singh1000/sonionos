#pragma once
#include <stddef.h>

typedef int (*CoreUtilFn)(int argc, char **argv);

typedef struct {
    const char *name;
    CoreUtilFn  fn;
} CoreUtilEntry;

extern const CoreUtilEntry g_coreutils_fs[];
extern const CoreUtilEntry g_coreutils_text[];
extern const CoreUtilEntry g_coreutils_sys[];

void coreutils_set_cwd(const char *cwd);
const char *coreutils_get_cwd(void);
void coreutils_resolve(const char *in, char *out, size_t max_out);
int  coreutils_dispatch(int argc, char **argv, int *out_rc);
void coreutils_register_zsh_builtins(void);